#pragma once

#include "ui/geometry.hpp"
#include "ui/renderer.hpp"
#include "ui/theme.hpp"
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace computer_center::ui
{
    struct MouseClick
    {
        float x = 0;
        float y = 0;
        int clicks = 1;
        bool shift = false;
    };

    struct ScrollState
    {
        float offset = 0.0F;
        float max = 0.0F;
    };

    // interactive regions of one frame, registered while rendering, the last registered one gets the input
    class UiContext
    {
        public:
            using ClickHandler = std::function<void(const MouseClick&)>;
            using DragHandler = std::function<void(float x, float y)>;

            UiContext(Renderer& renderer, const Theme& colors): r(renderer), theme(colors) {}
            Renderer& r;
            const Theme& theme;

            // used by pages and components while rendering
            void addHit(const Rect& rect, ClickHandler onClick, bool pointer = true);
            // makes everything registered so far below the rectangle unreachable
            void addBlocker(const Rect& rect);
            [[nodiscard]] bool hovered(const Rect& rect) const;
            [[nodiscard]] float mouseX() const { return m_mouseX; }
            [[nodiscard]] float mouseY() const { return m_mouseY; }
            void pushClip(const Rect& rect);
            void popClip();
            void resetClips(); // after an interrupted page
            // clips to the viewport, draws the scrollbar and returns the usable content width
            float beginScroll(const Rect& viewport, float contentHeight, ScrollState& state);
            void endScroll();
            void setTooltip(std::string text) { m_tooltip = std::move(text); }
            // asks for another frame although no event arrives (cursor blinking, progress)
            void requestFrameIn(int milliseconds);
            // disables hover and clicks for content below a modal panel
            void setInputBlocked(bool blocked) { m_blocked = blocked; }
            void captureDrag(DragHandler handler) { m_drag = std::move(handler); }

            // used by the application
            void beginFrame();
            void drawTooltip(const Rect& window);
            [[nodiscard]] std::optional<int> nextFrameIn() const { return m_nextFrame; }
            void setMouse(float x, float y)
            {
                m_mouseX = x;
                m_mouseY = y;
            }
            bool click(const MouseClick& event);
            bool wheel(float dy);
            bool drag(float x, float y);
            void releaseDrag() { m_drag = nullptr; }
            [[nodiscard]] bool wantsPointerCursor() const;

        private:
            struct Hit
            {
                Rect rect;
                ClickHandler onClick;
                bool pointer;
            };
            struct Scrollable
            {
                Rect rect;
                ScrollState* state;
            };
            [[nodiscard]] Rect clipped(const Rect& rect) const;
            std::vector<Hit> m_hits;
            std::vector<Scrollable> m_scrollables;
            std::vector<Rect> m_clips;
            DragHandler m_drag;
            std::string m_tooltip;
            std::optional<int> m_nextFrame;
            float m_mouseX = -1.0F;
            float m_mouseY = -1.0F;
            bool m_blocked = false;
    };
}
