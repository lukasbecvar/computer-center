#include "pages/page.hpp"
#include "pages/services.hpp"
#include "recording/recorder.hpp"
#include "ui/widgets.hpp"
#include "utils/format.hpp"
#include "utils/fs.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;
        constexpr float kRow = 58.0F;
        constexpr float kValueRow = 24.0F;
        constexpr std::array<std::pair<const char*, int>, 4> kIntervals{{{"1 s", 1}, {"5 s", 5}, {"10 s", 10}, {"1 min", 60}}};

        std::string duration(double seconds)
        {
            const auto total = static_cast<long long>(std::max(0.0, seconds));
            char text[64];
            if (total >= 3600)
            {
                std::snprintf(text, sizeof(text), "%lld h %02lld min", total / 3600, total / 60 % 60);
            }
            else if (total >= 60)
            {
                std::snprintf(text, sizeof(text), "%lld min %02lld s", total / 60, total % 60);
            }
            else
            {
                std::snprintf(text, sizeof(text), "%lld s", total);
            }
            return text;
        }

        std::string valueText(const RecordedValue& item)
        {
            if (!item.value.has_value())
            {
                return "N/A";
            }
            char text[64];
            std::snprintf(text, sizeof(text), "%.*f", item.decimals, *item.value);
            return item.unit.empty() ? text : std::string(text) + (item.unit == "%" ? "" : " ") + item.unit;
        }

        class LoggingPage final : public Page
        {
            public:
                using Page::Page;
                ~LoggingPage() override { m_services.recorder.setWatched(false); }
                const char* id() const override { return "logging"; }
                const char* title() const override { return "Logging"; }

                void onShow() override
                {
                    m_services.recorder.setWatched(true);
                    m_confirm.clear();
                    refresh();
                }

                void onHide() override { m_services.recorder.setWatched(false); }
                void onRefresh() override { refresh(); }

                ui::TextParts summary(const ui::Theme& t) const override { return {{"temperatures, voltages and load in a file", t.textDim}}; }

                std::vector<HeaderAction> actions() override
                {
                    const auto files = m_shared->files.get();
                    return {{"Open folder", [this] { m_services.showInFileManager(m_services.recorder.directory()); }, files != nullptr && !files->empty()}};
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    if (const auto result = m_shared->takeResult(); !result.empty())
                    {
                        m_services.message(result);
                    }
                    const auto status = m_services.recorder.status();
                    // a finished log gets its final length, a new one appears
                    if (status.recording != m_wasRecording || (status.path != m_lastPath))
                    {
                        m_wasRecording = status.recording;
                        m_lastPath = status.path;
                        refresh();
                    }
                    constexpr float kControl = 128.0F;
                    controlPanel(ctx, ui::Rect{rect.x, rect.y, rect.w, kControl}, status);
                    const ui::Rect below{rect.x, rect.y + kControl + kGap, rect.w, rect.h - kControl - kGap};
                    const float valuesW = std::clamp(rect.w * 0.38F, 290.0F, 420.0F);
                    filesPanel(ctx, ui::Rect{below.x, below.y, below.w - valuesW - kGap, below.h}, status);
                    valuesPanel(ctx, ui::Rect{below.right() - valuesW, below.y, valuesW, below.h});
                }

            private:
                // filled by the worker and by the save dialog, which may outlive this page
                struct Shared
                {
                    AsyncValue<std::vector<RecordingInfo>> files;
                    std::mutex mutex;
                    std::string result;

                    void setResult(const std::string& text)
                    {
                        const std::lock_guard<std::mutex> lock(mutex);
                        result = text;
                    }
                    std::string takeResult()
                    {
                        const std::lock_guard<std::mutex> lock(mutex);
                        return std::exchange(result, {});
                    }
                };

                struct ExportRequest
                {
                    std::string source;
                    std::string fallback;
                    std::shared_ptr<Shared> shared;
                    Worker& worker;
                    std::function<void()> wake;

                    void copyTo(const std::string& target) const
                    {
                        worker.post([source = source, target, shared = shared, wake = wake]
                        {
                            std::string error;
                            shared->setResult(exportRecording(source, target, error) ? "Exported to " + target : error);
                            wake();
                        });
                    }
                };

                void refresh()
                {
                    m_services.worker.post([shared = m_shared, directory = m_services.recorder.directory(), wake = m_services.wake]
                    {
                        shared->files.set(listRecordings(directory));
                        wake();
                    });
                }

                void exportFile(const std::string& path)
                {
                    const char* downloads = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS);
                    std::filesystem::path folder = downloads != nullptr ? downloads : utils::homeDirectory();
                    auto request = std::make_unique<ExportRequest>(ExportRequest{path, (folder / std::filesystem::path(path).filename()).string(), m_shared, m_services.worker, m_services.wake});
                    static constexpr SDL_DialogFileFilter kFilter{"CSV table", "csv"};
                    const std::string suggested = request->fallback;
                    SDL_ShowSaveFileDialog([](void* data, const char* const* files, int)
                    {
                        const std::unique_ptr<ExportRequest> chosen(static_cast<ExportRequest*>(data));
                        if (files == nullptr)
                        {
                            chosen->copyTo(chosen->fallback); // the desktop has no file dialog
                        }
                        else if (*files != nullptr)
                        {
                            chosen->copyTo(*files);
                        }
                    }, request.release(), SDL_GetMouseFocus(), &kFilter, 1, suggested.c_str());
                }

                void removeFile(const std::string& path)
                {
                    m_confirm.clear();
                    m_services.worker.post([shared = m_shared, directory = m_services.recorder.directory(), path, wake = m_services.wake]
                    {
                        std::string error;
                        shared->setResult(removeRecording(path, error) ? "The log was deleted" : error);
                        shared->files.set(listRecordings(directory));
                        wake();
                    });
                }

                void controlPanel(ui::UiContext& ctx, const ui::Rect& rect, const Recorder::Status& status)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    ui::drawPanel(r, rect, t);
                    const bool paused = status.recording && !m_services.isMonitoring();
                    const float x = rect.x + 20.0F;
                    r.fillCircle(x + 6.0F, rect.y + 32.0F, 6.0F, !status.recording ? t.muted : (paused ? t.warn : t.crit));
                    r.drawText(!status.recording ? "Logging is off" : (paused ? "Paused together with monitoring" : "Logging"), x + 24.0F, rect.y + 20.0F, t.text, 20.0F);

                    std::string detail = "Saves the values on the right to a CSV table for a spreadsheet or a script.";
                    ui::Color color = t.textDim;
                    if (!status.error.empty())
                    {
                        detail = status.error;
                        color = t.crit;
                    }
                    else if (status.recording && status.rows == 0)
                    {
                        detail = "Waiting for the first values";
                    }
                    else if (status.recording)
                    {
                        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - status.since).count();
                        detail = duration(seconds) + "   " + std::to_string(status.rows) + (status.rows == 1 ? " row   " : " rows   ") + utils::formatBytes(status.bytes);
                    }
                    const float buttonW = 140.0F;
                    r.drawText(ui::fitText(r, detail, rect.w - buttonW - 60.0F, 12.0F), x, rect.y + 53.0F, color, 12.0F);
                    ui::button(ctx, ui::Rect{rect.right() - 20.0F - buttonW, rect.y + 20.0F, buttonW, 38.0F}, status.recording ? "Stop logging" : "Start logging", status.recording ? ui::ButtonKind::Secondary : ui::ButtonKind::Primary,
                        [this, on = !status.recording] { m_services.setLogging(on); });

                    const float y = rect.y + 84.0F;
                    r.drawText("Every", x, y + 7.0F, t.textDim, 12.0F);
                    std::vector<std::string> labels;
                    int active = -1;
                    for (std::size_t i = 0; i < kIntervals.size(); ++i)
                    {
                        labels.emplace_back(kIntervals[i].first);
                        active = kIntervals[i].second == m_services.config.loggingIntervalSeconds ? static_cast<int>(i) : active;
                    }
                    ui::segmented(ctx, ui::Rect{x + 46.0F, y, 220.0F, 28.0F}, labels, active, [this](int index)
                    {
                        m_services.config.loggingIntervalSeconds = kIntervals[static_cast<std::size_t>(index)].second;
                        m_services.setLogging(m_services.recorder.status().recording);
                    });
                    const float hintX = x + 284.0F;
                    r.drawText(ui::fitText(r, "Goes on in the tray, and after a restart once the application runs again", rect.right() - 20.0F - hintX, 11.0F), hintX, y + 8.0F, t.textFaint, 11.0F);
                }

                void filesPanel(ui::UiContext& ctx, const ui::Rect& rect, const Recorder::Status& status)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    ui::drawPanel(r, rect, t);
                    r.drawText("Saved logs", rect.x + 18.0F, rect.y + 15.0F, t.text, 13.0F);
                    const ui::Rect body{rect.x + 18.0F, rect.y + 42.0F, rect.w - 30.0F, rect.h - 52.0F};
                    const auto files = m_shared->files.get();
                    if (files == nullptr || files->empty())
                    {
                        ui::drawMessage(r, body, files == nullptr ? "Reading logs\xE2\x80\xA6" : "No logs yet", files == nullptr ? "" : "Start logging and the file appears here", t);
                        return;
                    }
                    const float width = ctx.beginScroll(body, static_cast<float>(files->size()) * kRow, m_filesScroll) - 6.0F;
                    float y = body.y - m_filesScroll.offset;
                    for (const auto& file : *files)
                    {
                        const ui::Rect row{body.x, y, width, kRow};
                        y += kRow;
                        if (row.intersect(body).empty())
                        {
                            continue;
                        }
                        const bool current = status.recording && file.path == status.path;
                        r.fillRect(ui::Rect{row.x, row.y, row.w, 1.0F}, t.borderSoft);
                        float right = row.right();
                        const auto action = [&](const std::string& label, ui::ButtonKind kind, std::function<void()> run)
                        {
                            const float w = r.textWidth(label, 12.0F) + 22.0F;
                            right -= w;
                            ui::button(ctx, ui::Rect{right, row.y + 15.0F, w, 28.0F}, label, kind, std::move(run), 12.0F);
                            right -= 8.0F;
                        };
                        if (current)
                        {
                            const float w = ui::pillWidth(r, "Logging", 20.0F, 11.0F, true);
                            right -= w;
                            ui::drawPill(r, right, row.y + 19.0F, 20.0F, "Logging", t.crit, ui::withAlpha(t.crit, 26), 11.0F, true);
                            right -= 10.0F;
                        }
                        else if (m_confirm == file.path)
                        {
                            action("Keep", ui::ButtonKind::Ghost, [this] { m_confirm.clear(); });
                            action("Really delete", ui::ButtonKind::Secondary, [this, path = file.path] { removeFile(path); });
                        }
                        else
                        {
                            action("Delete", ui::ButtonKind::Ghost, [this, path = file.path] { m_confirm = path; });
                        }
                        if (m_confirm != file.path)
                        {
                            action("Export\xE2\x80\xA6", ui::ButtonKind::Secondary, [this, path = file.path] { exportFile(path); });
                        }
                        const float textW = right - row.x - 6.0F;
                        const std::string name = file.started.empty() ? std::filesystem::path(file.path).filename().string() : file.started.substr(0, 16);
                        r.drawText(ui::fitText(r, name, textW, 13.0F), row.x, row.y + 12.0F, t.text, 13.0F);
                        const std::string size = utils::formatBytes(current ? status.bytes : file.bytes);
                        const std::string detail = file.started.empty() ? "Empty" : (current ? size : duration(file.seconds) + "   " + size);
                        r.drawText(ui::fitText(r, detail, textW, 11.0F), row.x, row.y + 32.0F, t.textDim, 11.0F);
                    }
                    ctx.endScroll();
                }

                void valuesPanel(ui::UiContext& ctx, const ui::Rect& rect)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    ui::drawPanel(r, rect, t);
                    const auto values = m_services.recorder.values();
                    r.drawText("What is saved", rect.x + 18.0F, rect.y + 15.0F, t.text, 13.0F);
                    const ui::Rect body{rect.x + 18.0F, rect.y + 42.0F, rect.w - 30.0F, rect.h - 52.0F};
                    if (values.empty())
                    {
                        ui::drawMessage(r, body, "Reading values\xE2\x80\xA6", {}, t);
                        return;
                    }
                    const float width = ctx.beginScroll(body, static_cast<float>(values.size()) * kValueRow, m_valuesScroll) - 6.0F;
                    float y = body.y - m_valuesScroll.offset;
                    for (const auto& item : values)
                    {
                        const std::string value = valueText(item);
                        ui::drawTextRight(r, body.x + width, y + 5.0F, value, item.value.has_value() ? t.text : t.textFaint, 12.0F);
                        const std::string name = ui::fitText(r, item.name, width - r.textWidth(value, 12.0F) - 14.0F, 12.0F);
                        r.drawText(name, body.x, y + 5.0F, t.textDim, 12.0F);
                        if (name != item.name && ctx.hovered(ui::Rect{body.x, y, width, kValueRow}))
                        {
                            ctx.setTooltip(item.name);
                        }
                        y += kValueRow;
                    }
                    ctx.endScroll();
                }

                std::shared_ptr<Shared> m_shared = std::make_shared<Shared>();
                std::string m_confirm; // path of the log to be deleted
                std::string m_lastPath;
                bool m_wasRecording = false;
                ui::ScrollState m_filesScroll;
                ui::ScrollState m_valuesScroll;
        };
    }

    std::unique_ptr<Page> makeLoggingPage(Services& services)
    {
        return std::make_unique<LoggingPage>(services);
    }
}
