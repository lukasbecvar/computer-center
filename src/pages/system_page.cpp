#include "pages/card_flow.hpp"
#include "pages/page.hpp"
#include "pages/services.hpp"
#include "ui/font.hpp"
#include "utils/format.hpp"
#include <algorithm>
#include <ctime>

namespace computer_center::pages
{
    namespace
    {
        // breaks a long line at spaces
        std::vector<std::string> wrap(const ui::Renderer& r, const std::string& text, float width, float size)
        {
            std::vector<std::string> lines;
            std::string line;
            std::size_t start = 0;
            while (start < text.size())
            {
                const std::size_t space = std::min(text.find(' ', start), text.size());
                const std::string word = text.substr(start, space - start);
                start = space + 1;
                const std::string longer = line.empty() ? word : line + " " + word;
                if (!line.empty() && r.textWidth(longer, size) > width)
                {
                    lines.push_back(line);
                    line = word;
                }
                else
                {
                    line = longer;
                }
            }
            if (!line.empty())
            {
                lines.push_back(line);
            }
            return lines;
        }

        class SystemPage final : public Page
        {
            public:
                using Page::Page;
                const char* id() const override { return "system"; }
                const char* title() const override { return "System"; }
                void onShow() override { m_services.facts.refreshOs(); }
                void onRefresh() override { m_services.facts.refreshOs(); }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    const auto os = m_services.facts.os();
                    return os != nullptr ? ui::TextParts{{os->hostname, t.textDim}} : ui::TextParts{};
                }

                std::vector<HeaderAction> actions() override
                {
                    return {{"Copy report", [this] { copyReport(); }, m_services.facts.os() != nullptr}};
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto& t = ctx.theme;
                    const auto os = m_services.facts.os();
                    if (os == nullptr)
                    {
                        ui::drawMessage(ctx.r, rect, "Reading system information\xE2\x80\xA6", {}, t);
                        return;
                    }
                    const auto row = [&t](std::string key, const std::string& value) -> ui::KeyValue { return {std::move(key), value.empty() ? "N/A" : value, value.empty() ? t.textFaint : t.text}; };
                    std::string boot;
                    if (os->bootTime > 0)
                    {
                        const auto time = static_cast<std::time_t>(os->bootTime);
                        std::tm local{};
                        char text[48];
                        if (::localtime_r(&time, &local) != nullptr && std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local) > 0)
                        {
                            boot = text;
                        }
                    }
                    const std::string secureBoot = os->secureBoot.has_value() ? (*os->secureBoot ? "On" : "Off") : "";
                    std::vector<FlowCard> cards = {
                        {"Operating system", {row("Distribution", os->distro), row("Host name", os->hostname), row("Architecture", os->architecture), row("Service manager", os->init),
                            row("Installed packages", os->packages), row("Language", os->locale), row("Time zone", os->timezone)}},
                        {"Start", {row("Uptime", utils::formatUptime(m_services.state.system.latest()->uptimeSeconds)), row("Started", boot), row("Firmware", os->firmware), row("Secure Boot", secureBoot)}},
                        {"Session", {row("Desktop", os->desktop), row("Display server", os->session), row("Shell", os->shell)}},
                        {"Kernel", {row("Version", os->kernel), row("Build", os->kernelBuild), row("Loaded modules", os->modules > 0 ? std::to_string(os->modules) : "")}},
                    };
                    const auto lines = wrap(ctx.r, os->kernelParameters.empty() ? "N/A" : os->kernelParameters, rect.w - 60.0F, 12.0F);
                    FlowCard parameters{"Kernel parameters", {}, true, static_cast<float>(lines.size()) * 20.0F + 8.0F};
                    parameters.draw = [lines](ui::UiContext& context, const ui::Rect& area)
                    {
                        float y = area.y + 2.0F;
                        for (const auto& line : lines)
                        {
                            context.r.drawText(ui::fitText(context.r, line, area.w, 12.0F), area.x, y, context.theme.textDim, 12.0F);
                            y += 20.0F;
                        }
                    };
                    cards.push_back(std::move(parameters));
                    cardFlow(ctx, rect, cards, m_scroll);
                }

            private:
                void copyReport() const
                {
                    const auto os = m_services.facts.os();
                    const auto hardware = m_services.facts.hardware();
                    if (os == nullptr || hardware == nullptr)
                    {
                        return;
                    }
                    std::vector<std::pair<std::string, std::string>> disks;
                    if (const auto list = m_services.facts.disks(); list != nullptr)
                    {
                        for (const auto& disk : *list)
                        {
                            disks.emplace_back(disk.name, disk.model + ", " + storage::diskKind(disk) + ", " + utils::formatBytes(disk.sizeBytes));
                        }
                    }
                    const auto modules = m_services.facts.modules();
                    const std::string report = sysinfo::buildReport(*os, *hardware, modules != nullptr ? *modules : std::vector<sysinfo::MemoryModule>{}, disks, m_services.state.system.latest()->uptimeSeconds);
                    m_services.message(SDL_SetClipboardText(report.c_str()) ? "Report copied to the clipboard" : std::string("Cannot use the clipboard: ") + SDL_GetError());
                }

                ui::ScrollState m_scroll;
        };
    }

    std::unique_ptr<Page> makeSystemPage(Services& services)
    {
        return std::make_unique<SystemPage>(services);
    }
}
