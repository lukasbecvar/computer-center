#include "pages/disks/tab.hpp"
#include "utils/format.hpp"
#include "utils/fs.hpp"
#include <algorithm>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;
        constexpr float kBar = 62.0F;

        std::string plural(std::uint64_t count, const char* one, const char* many)
        {
            return utils::formatCount(static_cast<double>(count)) + " " + (count == 1 ? one : many);
        }
    }

    ScanView::ScanView(Services& services): m_services(services), m_scanner(services.wake)
    {
        m_path.setText(services.config.scanPath.empty() ? utils::homeDirectory() : services.config.scanPath);
    }

    void ScanView::start(const std::string& path)
    {
        if (path.empty())
        {
            return;
        }
        std::string target = path;
        if (target == "~" || target.starts_with("~/"))
        {
            target = utils::homeDirectory() + target.substr(1);
        }
        m_path.setText(target);
        m_path.blur();
        m_choosing = false;
        m_scroll.offset = 0.0F;
        m_scanner.start(target);
        m_services.config.scanPath = target;
        m_services.saveConfig();
    }

    bool ScanView::onEvent(const SDL_Event& event)
    {
        if (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE && m_scanner.running())
        {
            m_scanner.cancel();
            return true;
        }
        if (!m_path.focused())
        {
            return false;
        }
        const auto handled = m_path.onEvent(event);
        if (handled == ui::TextField::Result::Submitted)
        {
            start(m_path.text());
        }
        else if (handled == ui::TextField::Result::Cancelled)
        {
            m_path.blur();
        }
        return handled != ui::TextField::Result::Ignored;
    }

    void ScanView::renderChooser(ui::UiContext& ctx, const ui::Rect& rect)
    {
        const auto& t = ctx.theme;
        struct Place
        {
            std::string title;
            std::string path;
            std::string detail;
            double fraction = -1.0;
        };
        std::vector<Place> places = {{"Home folder", utils::homeDirectory(), "Your own files"}};
        if (const auto disks = m_services.facts.disks(); disks != nullptr)
        {
            for (const auto& disk : *disks)
            {
                for (const auto& volume : disk.volumes)
                {
                    if (volume.mountpoints.empty() || volume.totalBytes == 0)
                    {
                        continue;
                    }
                    const std::string& mountpoint = volume.mountpoints.front();
                    places.push_back({mountpoint == "/" ? "System" : mountpoint.substr(mountpoint.rfind('/') + 1), mountpoint,
                        utils::formatBytes(volume.usedBytes) + " of " + utils::formatBytes(volume.totalBytes) + " used, " + volume.filesystem, static_cast<double>(volume.usedBytes) / static_cast<double>(volume.totalBytes)});
                }
            }
        }
        constexpr float kPlace = 58.0F;
        const float w = std::min(rect.w, 720.0F);
        const float content = 150.0F + static_cast<float>(places.size()) * (kPlace + 8.0F);
        (void)ctx.beginScroll(rect, content, m_scroll);
        const float x = rect.x + (rect.w - w) / 2.0F;
        float y = rect.y + std::max(10.0F, (rect.h - content) * 0.3F) - m_scroll.offset;
        ctx.r.drawText("What should be analysed?", x, y, t.text, 15.0F);
        if (result() != nullptr)
        {
            ui::button(ctx, ui::Rect{x + w - 130.0F, y - 6.0F, 130.0F, 30.0F}, "Back to results", ui::ButtonKind::Secondary, [this] { m_choosing = false; });
        }
        ctx.r.drawText(ui::fitText(ctx.r, "Files are only counted. Nothing is changed and other mounted disks are left out.", w, 12.0F), x, y + 24.0F, t.textDim, 12.0F);
        y += 54.0F;
        m_path.render(ctx, ui::Rect{x, y, w - 108.0F, 34.0F}, "Path to a folder");
        ui::button(ctx, ui::Rect{x + w - 98.0F, y, 98.0F, 34.0F}, "Scan", ui::ButtonKind::Primary, [this] { start(m_path.text()); });
        y += 50.0F;
        for (const auto& place : places)
        {
            const ui::Rect row{x, y, w, kPlace};
            ui::drawPanel(ctx.r, row, t, ctx.hovered(row));
            ctx.r.drawText(ui::fitText(ctx.r, place.title, w * 0.4F, 13.0F), row.x + 16.0F, row.y + 11.0F, t.text, 13.0F);
            ctx.r.drawText(ui::fitPath(ctx.r, place.path, w * 0.45F, 11.0F), row.x + 16.0F, row.y + 32.0F, t.textFaint, 11.0F);
            const float barW = w * 0.42F;
            ui::drawTextRight(ctx.r, row.right() - 16.0F, row.y + 13.0F, ui::fitText(ctx.r, place.detail, barW, 11.0F), t.textDim, 11.0F);
            if (place.fraction >= 0.0)
            {
                ui::drawBar(ctx.r, ui::Rect{row.right() - 16.0F - barW, row.y + 36.0F, barW, 5.0F}, place.fraction, ui::usageColor(place.fraction * 100.0, t.accent, t), t);
            }
            ctx.addHit(row, [this, path = place.path](const ui::MouseClick&) { start(path); });
            y += kPlace + 8.0F;
        }
        ctx.endScroll();
    }

    void ScanView::renderProgress(ui::UiContext& ctx, const ui::Rect& rect)
    {
        const auto& t = ctx.theme;
        const auto progress = m_scanner.progress();
        const float w = std::min(rect.w, 560.0F);
        const ui::Rect card{rect.x + (rect.w - w) / 2.0F, rect.y + std::max(0.0F, (rect.h - 190.0F) * 0.35F), w, 190.0F};
        ui::drawPanel(ctx.r, card, t);
        const float x = card.x + 22.0F;
        const float inner = card.w - 44.0F;
        ctx.r.drawText("Scanning " + ui::fitPath(ctx.r, m_path.text(), inner - 90.0F, 15.0F), x, card.y + 18.0F, t.text, 15.0F);
        ctx.r.drawText(utils::formatBytes(progress.bytes), x, card.y + 46.0F, t.text, 22.0F);
        std::string counts = plural(progress.files, "file", "files") + "   " + plural(progress.directories, "folder", "folders");
        if (progress.inaccessible > 0)
        {
            counts += "   " + plural(progress.inaccessible, "folder", "folders") + " without access";
        }
        ctx.r.drawText(ui::fitText(ctx.r, counts, inner, 12.0F), x, card.y + 78.0F, t.textDim, 12.0F);
        ctx.r.drawText(ui::fitPath(ctx.r, progress.current, inner, 11.0F), x, card.y + 100.0F, t.textFaint, 11.0F);
        // the total is unknown, so the bar only shows that work is going on
        const ui::Rect track{x, card.y + 126.0F, inner, 4.0F};
        ctx.r.fillRoundRect(track, 2.0F, t.track);
        const float phase = static_cast<float>(SDL_GetTicks() % 1600) / 1600.0F;
        const float segment = inner * 0.25F;
        ctx.pushClip(track);
        ctx.r.fillRoundRect(ui::Rect{track.x - segment + (inner + segment) * phase, track.y, segment, track.h}, 2.0F, t.accent);
        ctx.popClip();
        ui::button(ctx, ui::Rect{card.right() - 22.0F - 90.0F, card.y + 144.0F, 90.0F, 30.0F}, "Cancel", ui::ButtonKind::Secondary, [this] { m_scanner.cancel(); });
        char seconds[32];
        std::snprintf(seconds, sizeof(seconds), "%.0f s", progress.seconds);
        ctx.r.drawText(seconds, x, card.y + 151.0F, t.textFaint, 12.0F);
        ctx.requestFrameIn(60);
    }

    std::optional<ui::Rect> ScanView::render(ui::UiContext& ctx, const ui::Rect& rect)
    {
        const auto& t = ctx.theme;
        if (m_scanner.running())
        {
            renderProgress(ctx, rect);
            return std::nullopt;
        }
        const auto scan = result();
        if (m_choosing || scan == nullptr)
        {
            renderChooser(ctx, rect);
            return std::nullopt;
        }

        const ui::Rect bar{rect.x, rect.y, rect.w, kBar};
        ui::drawPanel(ctx.r, bar, t);
        constexpr float kBack = 104.0F;
        ui::button(ctx, ui::Rect{bar.x + 14.0F, bar.y + 15.0F, kBack, 32.0F}, "\xE2\x86\x90  All disks", ui::ButtonKind::Secondary, [this] { showPlaces(); });
        const float textX = bar.x + 14.0F + kBack + 18.0F;
        ui::button(ctx, ui::Rect{bar.right() - 14.0F - 84.0F, bar.y + 15.0F, 84.0F, 32.0F}, "Rescan", ui::ButtonKind::Secondary, [this, root = scan->root] { start(root); });
        const float textW = bar.right() - 14.0F - 84.0F - 16.0F - textX;
        const std::string total = utils::formatBytes(scan->totalBytes());
        const float totalW = ctx.r.textWidth(total, 15.0F) + 12.0F;
        ctx.r.drawText(total, textX, bar.y + 11.0F, t.text, 15.0F);
        ctx.r.drawText(ui::fitPath(ctx.r, scan->root, textW - totalW, 13.0F), textX + totalW, bar.y + 13.0F, t.textDim, 13.0F);

        ui::TextParts notes;
        if (scan->cancelled)
        {
            notes.emplace_back("Cancelled, only a part was counted", t.warn);
        }
        notes.emplace_back(plural(scan->directories.empty() ? 0 : scan->directories.front().totalFiles, "file", "files"), t.textDim);
        if (scan->inaccessible > 0)
        {
            notes.emplace_back(plural(scan->inaccessible, "folder", "folders") + " without access", t.warn);
        }
        if (scan->filesystemUsed > 0)
        {
            notes.emplace_back("File system uses " + utils::formatBytes(scan->filesystemUsed), t.textDim);
        }
        if (scan->skippedMounts > 0)
        {
            notes.emplace_back(plural(scan->skippedMounts, "mounted disk", "mounted disks") + " left out", t.textDim);
        }
        while (notes.size() > 1 && ui::metaLineWidth(ctx.r, notes, 11.0F) > textW)
        {
            notes.pop_back();
        }
        ui::drawMetaLine(ctx.r, textX, bar.y + 48.0F, notes, t.textFaint, 11.0F);
        if (ctx.hovered(ui::Rect{textX, bar.y, textW, bar.h}))
        {
            std::string help = "The sum counts the space of every file below the folder, hard links once.\n"
                "The file system also stores metadata, deleted files that are still open, and folders without access.";
            if (scan->filesystemType == "btrfs" || scan->filesystemType == "zfs" || scan->filesystemType == "xfs")
            {
                help += "\nOn " + scan->filesystemType + " compression, shared copies and snapshots make both numbers differ further.";
            }
            ctx.setTooltip(help);
        }

        const ui::Rect body{rect.x, bar.bottom() + kGap, rect.w, rect.bottom() - bar.bottom() - kGap};
        if (!scan->error.empty())
        {
            ui::drawMessage(ctx.r, body, "The folder cannot be read", scan->error, t);
            return std::nullopt;
        }
        return body;
    }
}
