#include "ui/context.hpp"
#include <utility>

namespace computer_center::ui
{
    void UiContext::beginFrame()
    {
        m_hits.clear();
        m_scrollables.clear();
        m_clips.clear();
        m_tooltip.clear();
        m_nextFrame.reset();
        m_blocked = false;
        r.resetClip();
    }

    Rect UiContext::clipped(const Rect& rect) const
    {
        return m_clips.empty() ? rect : rect.intersect(m_clips.back());
    }

    void UiContext::addHit(const Rect& rect, ClickHandler onClick, bool pointer)
    {
        const Rect area = clipped(rect);
        if (!area.empty() && !m_blocked)
        {
            m_hits.push_back(Hit{area, std::move(onClick), pointer});
        }
    }

    void UiContext::addBlocker(const Rect& rect)
    {
        m_hits.push_back(Hit{rect, nullptr, false});
        std::erase_if(m_scrollables, [&rect](const Scrollable& item) { return !item.rect.intersect(rect).empty(); });
    }

    bool UiContext::hovered(const Rect& rect) const
    {
        return !m_blocked && clipped(rect).contains(m_mouseX, m_mouseY);
    }

    void UiContext::pushClip(const Rect& rect)
    {
        m_clips.push_back(clipped(rect));
        r.pushClip(rect);
    }

    void UiContext::popClip()
    {
        if (!m_clips.empty())
        {
            m_clips.pop_back();
        }
        r.popClip();
    }

    void UiContext::resetClips()
    {
        m_clips.clear();
        r.resetClip();
    }

    float UiContext::beginScroll(const Rect& viewport, float contentHeight, ScrollState& state)
    {
        state.max = std::max(0.0F, contentHeight - viewport.h);
        state.offset = std::clamp(state.offset, 0.0F, state.max);
        float width = viewport.w;
        if (state.max > 0.5F)
        {
            width -= 14.0F;
            const Rect track{viewport.right() - 6.0F, viewport.y, 6.0F, viewport.h};
            const float thumbH = std::clamp(viewport.h * viewport.h / contentHeight, std::min(36.0F, viewport.h), viewport.h);
            const float travel = std::max(1.0F, viewport.h - thumbH);
            const Rect thumb{track.x, viewport.y + state.offset / state.max * travel, track.w, thumbH};
            const Rect grab{track.x - 5.0F, track.y, track.w + 8.0F, track.h};
            const bool active = hovered(grab) || m_drag != nullptr;
            r.fillRoundRect(track, 3.0F, withAlpha(theme.border, 90));
            r.fillRoundRect(thumb, 3.0F, active ? theme.textDim : (hovered(viewport) ? theme.textFaint : theme.border));
            ScrollState* target = &state;
            const float max = state.max;
            addHit(grab, [this, target, thumb, travel, max, top = viewport.y](const MouseClick& event)
            {
                // clicking beside the thumb jumps there first
                const float grip = thumb.contains(thumb.x, event.y) ? event.y - thumb.y : thumb.h * 0.5F;
                const auto move = [target, grip, travel, max, top](float, float y)
                {
                    target->offset = std::clamp((y - grip - top) / travel * max, 0.0F, max);
                };
                move(event.x, event.y);
                captureDrag(move);
            }, false);
            if (!m_blocked)
            {
                m_scrollables.push_back(Scrollable{clipped(viewport), &state});
            }
        }
        pushClip(viewport);
        return width;
    }

    void UiContext::endScroll()
    {
        popClip();
    }

    void UiContext::requestFrameIn(int milliseconds)
    {
        m_nextFrame = m_nextFrame.has_value() ? std::min(*m_nextFrame, milliseconds) : milliseconds;
    }

    bool UiContext::click(const MouseClick& event)
    {
        for (auto it = m_hits.rbegin(); it != m_hits.rend(); ++it)
        {
            if (it->rect.contains(event.x, event.y))
            {
                const auto action = it->onClick; // regions are rebuilt on the next frame
                if (action)
                {
                    action(event);
                }
                return true;
            }
        }
        return false;
    }

    bool UiContext::wheel(float dy)
    {
        // innermost region first; at its end the surrounding one scrolls
        for (auto it = m_scrollables.rbegin(); it != m_scrollables.rend(); ++it)
        {
            if (!it->rect.contains(m_mouseX, m_mouseY))
            {
                continue;
            }
            const float before = it->state->offset;
            it->state->offset = std::clamp(before - dy * 48.0F, 0.0F, it->state->max);
            if (it->state->offset != before)
            {
                return true;
            }
        }
        return false;
    }

    bool UiContext::drag(float x, float y)
    {
        if (!m_drag)
        {
            return false;
        }
        m_drag(x, y);
        return true;
    }

    bool UiContext::wantsPointerCursor() const
    {
        for (auto it = m_hits.rbegin(); it != m_hits.rend(); ++it)
        {
            if (it->rect.contains(m_mouseX, m_mouseY))
            {
                return it->pointer;
            }
        }
        return false;
    }

    void UiContext::drawTooltip(const Rect& window)
    {
        if (m_tooltip.empty())
        {
            return;
        }
        const float w = r.textWidth(m_tooltip, 12.0F) + 20.0F;
        const float lines = 1.0F + static_cast<float>(std::count(m_tooltip.begin(), m_tooltip.end(), '\n'));
        const float h = lines * r.textHeight(12.0F) + 14.0F;
        const float x = std::clamp(m_mouseX + 14.0F, window.x + 6.0F, std::max(window.x + 6.0F, window.right() - w - 6.0F));
        float y = m_mouseY + 18.0F;
        if (y + h > window.bottom() - 6.0F)
        {
            y = m_mouseY - h - 8.0F;
        }
        const Rect box{x, y, w, h};
        r.fillRoundRect(Rect{x, y + 2.0F, w, h}, 8.0F, Color{0, 0, 0, 90});
        r.fillRoundRect(box, 8.0F, theme.panelAlt);
        r.strokeRoundRect(box, 8.0F, theme.border, 1.0F);
        r.drawText(m_tooltip, x + 10.0F, y + 7.0F, theme.text, 12.0F);
    }
}
