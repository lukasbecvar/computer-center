#include "ui/widgets.hpp"
#include "ui/font.hpp"
#include <algorithm>
#include <cmath>

namespace computer_center::ui
{
    namespace
    {
        constexpr Color kWhite{255, 255, 255, 255};
        constexpr std::string_view kEllipsis = "\xE2\x80\xA6";
    }

    void drawPanel(Renderer& r, const Rect& rect, const Theme& t, bool highlight)
    {
        r.fillRoundRect(rect, t.radius, highlight ? t.panelAlt : t.panel);
        r.strokeRoundRect(rect, t.radius, highlight ? mix(t.border, t.accent, 0.35F) : t.borderSoft, 1.0F);
    }

    void drawTextCentered(Renderer& r, const Rect& rect, std::string_view text, const Color& c, float sizePx)
    {
        const float x = rect.x + (rect.w - r.textWidth(text, sizePx)) / 2.0F;
        const float y = rect.y + (rect.h - r.textHeight(sizePx)) / 2.0F;
        r.drawText(text, x, y, c, sizePx);
    }

    void drawTextRight(Renderer& r, float right, float y, std::string_view text, const Color& c, float sizePx)
    {
        r.drawText(text, right - r.textWidth(text, sizePx), y, c, sizePx);
    }

    std::string fitText(const Renderer& r, std::string_view text, float maxW, float sizePx)
    {
        if (maxW <= 0.0F)
        {
            return {};
        }
        if (r.textWidth(text, sizePx) <= maxW)
        {
            return std::string(text);
        }
        const float budget = maxW - r.textWidth(kEllipsis, sizePx);
        if (budget <= 0.0F)
        {
            return {};
        }
        float width = 0.0F;
        std::size_t end = 0;
        for (std::size_t i = 0; i < text.size();)
        {
            const std::size_t start = i;
            (void)decodeUtf8(text, i);
            width += r.textWidth(text.substr(start, i - start), sizePx);
            if (width > budget)
            {
                break;
            }
            end = i;
        }
        return std::string(text.substr(0, end)) + std::string(kEllipsis);
    }

    std::string fitPath(const Renderer& r, const std::string& path, float maxW, float sizePx)
    {
        if (r.textWidth(path, sizePx) <= maxW)
        {
            return path;
        }
        // drop leading directories until the rest fits
        std::size_t slash = path.find('/', 1);
        while (slash != std::string::npos)
        {
            const std::string shortened = std::string(kEllipsis) + path.substr(slash);
            if (r.textWidth(shortened, sizePx) <= maxW)
            {
                return shortened;
            }
            slash = path.find('/', slash + 1);
        }
        const std::size_t last = path.rfind('/');
        return fitText(r, last == std::string::npos ? path : path.substr(last + 1), maxW, sizePx);
    }

    float pillWidth(const Renderer& r, std::string_view text, float h, float textSize, bool dot)
    {
        return h + r.textWidth(text, textSize) + (dot ? 12.0F : 0.0F);
    }

    float drawPill(Renderer& r, float x, float y, float h, std::string_view text, const Color& fg, const Color& bg, float textSize, bool dot)
    {
        const float w = pillWidth(r, text, h, textSize, dot);
        r.fillRoundRect(Rect{x, y, w, h}, h * 0.5F, bg);
        float tx = x + h * 0.5F;
        if (dot)
        {
            r.fillCircle(tx + 3.0F, y + h * 0.5F, 3.0F, fg);
            tx += 12.0F;
        }
        r.drawText(text, tx, y + (h - r.textHeight(textSize)) / 2.0F, fg, textSize);
        return w;
    }

    void drawBar(Renderer& r, const Rect& rect, double fraction, const Color& fill, const Theme& t)
    {
        const float radius = rect.h * 0.5F;
        r.fillRoundRect(rect, radius, t.track);
        const auto value = static_cast<float>(std::isfinite(fraction) ? std::clamp(fraction, 0.0, 1.0) : 0.0);
        if (value > 0.0F)
        {
            r.fillRoundRect(Rect{rect.x, rect.y, std::max(rect.h, rect.w * value), rect.h}, radius, fill);
        }
    }

    Color usageColor(double percent, const Color& normal, const Theme& t)
    {
        return percent >= 95.0 ? t.crit : (percent >= 85.0 ? t.warn : normal);
    }

    float metaLineWidth(const Renderer& r, const TextParts& parts, float sizePx)
    {
        float w = 0.0F;
        for (std::size_t i = 0; i < parts.size(); ++i)
        {
            w += r.textWidth(parts[i].first, sizePx) + (i > 0 ? 14.0F : 0.0F);
        }
        return w;
    }

    float drawMetaLine(Renderer& r, float x, float baseline, const TextParts& parts, const Color& separator, float sizePx)
    {
        const float ascent = r.textAscent(sizePx);
        for (std::size_t i = 0; i < parts.size(); ++i)
        {
            if (i > 0)
            {
                r.fillCircle(x + 7.0F, baseline - ascent * 0.38F, 1.5F, separator);
                x += 14.0F;
            }
            r.drawText(parts[i].first, x, baseline - ascent, parts[i].second, sizePx);
            x += r.textWidth(parts[i].first, sizePx);
        }
        return x;
    }

    void button(UiContext& ctx, const Rect& rect, std::string_view label, ButtonKind kind, std::function<void()> onClick, float textSize, bool enabled)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        const bool hover = enabled && ctx.hovered(rect);
        Color text = enabled ? t.text : t.textFaint;
        switch (kind)
        {
            case ButtonKind::Primary:
            {
                const Color base = !enabled ? mix(t.accent, t.panel, 0.6F) : (hover ? mix(t.accent, kWhite, 0.12F) : t.accent);
                r.fillRoundRectGradient(rect, t.radiusSmall, mix(base, kWhite, 0.06F), base);
                text = enabled ? kWhite : t.textDim;
            }
            break;
            case ButtonKind::Secondary:
                r.fillRoundRect(rect, t.radiusSmall, hover ? t.panelAlt : Color{25, 29, 37, 255});
                r.strokeRoundRect(rect, t.radiusSmall, hover ? mix(t.border, t.text, 0.12F) : t.border, 1.0F);
                break;
            case ButtonKind::Ghost:
                if (hover)
                {
                    r.fillRoundRect(rect, t.radiusSmall, t.panelAlt);
                }
                text = hover ? t.text : (enabled ? t.textDim : t.textFaint);
                break;
        }
        drawTextCentered(r, rect, fitText(r, label, rect.w - 8.0F, textSize), text, textSize);
        if (enabled)
        {
            ctx.addHit(rect, [action = std::move(onClick)](const MouseClick&)
            {
                if (action)
                {
                    action();
                }
            });
        }
    }

    void segmented(UiContext& ctx, const Rect& rect, const std::vector<std::string>& labels, int activeIndex, const std::function<void(int)>& onSelect, float textSize)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        r.fillRoundRect(rect, t.radiusSmall + 1.0F, t.inset);
        r.strokeRoundRect(rect, t.radiusSmall + 1.0F, t.borderSoft, 1.0F);
        const int count = static_cast<int>(labels.size());
        constexpr float pad = 3.0F;
        const float w = (rect.w - pad * 2.0F) / static_cast<float>(std::max(1, count));
        for (int i = 0; i < count; ++i)
        {
            const Rect cell{rect.x + pad + w * static_cast<float>(i), rect.y + pad, w, rect.h - pad * 2.0F};
            const bool active = i == activeIndex;
            const bool hover = ctx.hovered(cell);
            if (active)
            {
                r.fillRoundRect(cell, t.radiusSmall - 1.0F, withAlpha(t.accent, 46));
                r.strokeRoundRect(cell, t.radiusSmall - 1.0F, withAlpha(t.accent, 120), 1.0F);
            }
            else if (hover)
            {
                r.fillRoundRect(cell, t.radiusSmall - 1.0F, t.panelAlt);
            }
            drawTextCentered(r, cell, labels[static_cast<std::size_t>(i)], active || hover ? t.text : t.textDim, textSize);
            ctx.addHit(cell, [onSelect, i](const MouseClick&) { onSelect(i); });
        }
    }

    void toggle(UiContext& ctx, const Rect& rect, bool on, bool hovered)
    {
        Renderer& r = ctx.r;
        const float radius = rect.h * 0.5F;
        Color track = on ? ctx.theme.accent : Color{44, 50, 62, 255};
        if (hovered)
        {
            track = mix(track, kWhite, 0.08F);
        }
        r.fillRoundRect(rect, radius, track);
        const float knob = radius - 3.0F;
        const float cx = on ? rect.right() - radius : rect.x + radius;
        r.fillCircle(cx, rect.y + radius + 0.5F, knob + 0.5F, Color{0, 0, 0, 60});
        r.fillCircle(cx, rect.y + radius, knob, Color{248, 250, 252, 255});
    }

    void checkbox(UiContext& ctx, const Rect& rect, bool checked, std::function<void()> onClick)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        const bool hover = ctx.hovered(rect);
        if (checked)
        {
            r.fillRoundRect(rect, 5.0F, hover ? mix(t.accent, kWhite, 0.12F) : t.accent);
            const float s = rect.w;
            r.drawPolyline({SDL_FPoint{rect.x + s * 0.26F, rect.y + s * 0.52F}, SDL_FPoint{rect.x + s * 0.43F, rect.y + s * 0.68F}, SDL_FPoint{rect.x + s * 0.74F, rect.y + s * 0.34F}}, {}, kWhite, 1.8F);
        }
        else
        {
            r.fillRoundRect(rect, 5.0F, t.inset);
            r.strokeRoundRect(rect, 5.0F, hover ? mix(t.border, t.text, 0.25F) : t.border, 1.2F);
        }
        if (onClick)
        {
            ctx.addHit(rect, [action = std::move(onClick)](const MouseClick&) { action(); });
        }
    }

    void tabBar(UiContext& ctx, const Rect& rect, const std::vector<std::string>& labels, int activeIndex, const std::function<void(int)>& onSelect)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        r.fillRect(Rect{rect.x, rect.bottom() - 1.0F, rect.w, 1.0F}, t.borderSoft);
        float x = rect.x;
        for (int i = 0; i < static_cast<int>(labels.size()); ++i)
        {
            const auto& label = labels[static_cast<std::size_t>(i)];
            const Rect cell{x, rect.y, r.textWidth(label, 13.0F) + 28.0F, rect.h};
            const bool active = i == activeIndex;
            const bool hover = ctx.hovered(cell);
            drawTextCentered(r, cell, label, active || hover ? t.text : t.textDim, 13.0F);
            if (active)
            {
                r.fillRoundRect(Rect{cell.x + 10.0F, cell.bottom() - 3.0F, cell.w - 20.0F, 3.0F}, 1.5F, t.accent);
            }
            ctx.addHit(cell, [onSelect, i](const MouseClick&) { onSelect(i); });
            x += cell.w;
        }
    }

    void drawMessage(Renderer& r, const Rect& rect, std::string_view title, std::string_view detail, const Theme& t)
    {
        const float block = detail.empty() ? 0.0F : 22.0F;
        const float y = rect.y + (rect.h - r.textHeight(13.0F) - block) / 2.0F;
        const std::string main = fitText(r, title, rect.w - 24.0F, 13.0F);
        r.drawText(main, rect.x + (rect.w - r.textWidth(main, 13.0F)) / 2.0F, y, t.textDim, 13.0F);
        if (!detail.empty())
        {
            const std::string second = fitText(r, detail, rect.w - 24.0F, 12.0F);
            r.drawText(second, rect.x + (rect.w - r.textWidth(second, 12.0F)) / 2.0F, y + block, t.textFaint, 12.0F);
        }
    }

    float keyValueCardHeight(std::size_t rows, bool title)
    {
        return (title ? 46.0F : 14.0F) + static_cast<float>(rows) * kKeyValueRowHeight + 10.0F;
    }

    void drawKeyValueRows(UiContext& ctx, const Rect& rect, const std::vector<KeyValue>& rows, float labelWidth)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        float y = rect.y;
        for (std::size_t i = 0; i < rows.size(); ++i)
        {
            const auto& row = rows[i];
            if (i > 0)
            {
                r.fillRect(Rect{rect.x, y, rect.w, 1.0F}, t.borderSoft);
            }
            const float ty = y + (kKeyValueRowHeight - r.textHeight(12.0F)) / 2.0F;
            const std::string label = fitText(r, row.key, rect.w * 0.6F, 12.0F);
            r.drawText(label, rect.x, ty, t.textDim, 12.0F);
            const float reserved = std::max(labelWidth, r.textWidth(label, 12.0F) + 14.0F);
            const std::string value = fitText(r, row.value, rect.w - reserved, 12.0F);
            drawTextRight(r, rect.right(), ty, value, row.color, 12.0F);
            if (value != row.value && ctx.hovered(Rect{rect.x, y, rect.w, kKeyValueRowHeight}))
            {
                ctx.setTooltip(row.value);
            }
            y += kKeyValueRowHeight;
        }
    }

    void keyValueCard(UiContext& ctx, const Rect& rect, std::string_view title, const std::vector<KeyValue>& rows, float labelWidth)
    {
        drawPanel(ctx.r, rect, ctx.theme);
        ctx.r.drawText(title, rect.x + 18.0F, rect.y + 15.0F, ctx.theme.text, 13.0F);
        ctx.pushClip(rect);
        drawKeyValueRows(ctx, Rect{rect.x + 18.0F, rect.y + 42.0F, rect.w - 36.0F, rect.h - 48.0F}, rows, labelWidth);
        ctx.popClip();
    }
}
