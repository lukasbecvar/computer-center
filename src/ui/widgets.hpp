#pragma once

#include "ui/context.hpp"
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace computer_center::ui
{
    enum class ButtonKind
    {
        Secondary, // subtle filled
        Primary, // accent filled
        Ghost // transparent until hovered
    };

    void drawPanel(Renderer& r, const Rect& rect, const Theme& t, bool highlight = false);
    void drawTextCentered(Renderer& r, const Rect& rect, std::string_view text, const Color& c, float sizePx);
    void drawTextRight(Renderer& r, float right, float y, std::string_view text, const Color& c, float sizePx);
    // shortens the text with an ellipsis so that it fits the width
    [[nodiscard]] std::string fitText(const Renderer& r, std::string_view text, float maxW, float sizePx);
    // shortens a path in the middle, keeping the file name visible
    [[nodiscard]] std::string fitPath(const Renderer& r, const std::string& path, float maxW, float sizePx);
    [[nodiscard]] float pillWidth(const Renderer& r, std::string_view text, float h, float textSize = 11.0F, bool dot = false);
    float drawPill(Renderer& r, float x, float y, float h, std::string_view text, const Color& fg, const Color& bg, float textSize = 11.0F, bool dot = false);
    // horizontal usage bar, fraction 0..1
    void drawBar(Renderer& r, const Rect& rect, double fraction, const Color& fill, const Theme& t);
    // colour of a fill level: neutral until it gets critical
    [[nodiscard]] Color usageColor(double percent, const Color& normal, const Theme& t);

    using TextParts = std::vector<std::pair<std::string, Color>>;
    [[nodiscard]] float metaLineWidth(const Renderer& r, const TextParts& parts, float sizePx);
    // texts separated by small dots; returns the end position
    float drawMetaLine(Renderer& r, float x, float baseline, const TextParts& parts, const Color& separator, float sizePx);

    // interactive widgets
    void button(UiContext& ctx, const Rect& rect, std::string_view label, ButtonKind kind, std::function<void()> onClick, float textSize = 13.0F, bool enabled = true);
    void segmented(UiContext& ctx, const Rect& rect, const std::vector<std::string>& labels, int activeIndex, const std::function<void(int)>& onSelect, float textSize = 12.0F);
    void toggle(UiContext& ctx, const Rect& rect, bool on, bool hovered);
    void checkbox(UiContext& ctx, const Rect& rect, bool checked, std::function<void()> onClick);
    // underlined tabs, used inside a page
    void tabBar(UiContext& ctx, const Rect& rect, const std::vector<std::string>& labels, int activeIndex, const std::function<void(int)>& onSelect);
    // centered message with an optional second line, for empty and error states
    void drawMessage(Renderer& r, const Rect& rect, std::string_view title, std::string_view detail, const Theme& t);

    struct KeyValue
    {
        std::string key;
        std::string value;
        Color color;
    };
    inline constexpr float kKeyValueRowHeight = 26.0F;
    [[nodiscard]] float keyValueCardHeight(std::size_t rows, bool title = true);
    void drawKeyValueRows(UiContext& ctx, const Rect& rect, const std::vector<KeyValue>& rows, float labelWidth = 0.0F);
    void keyValueCard(UiContext& ctx, const Rect& rect, std::string_view title, const std::vector<KeyValue>& rows, float labelWidth = 0.0F);
}
