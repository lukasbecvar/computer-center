#include "ui/text_field.hpp"
#include "ui/font.hpp"
#include "ui/widgets.hpp"

namespace computer_center::ui
{
    namespace
    {
        SDL_Window* activeWindow()
        {
            int count = 0;
            SDL_Window** windows = SDL_GetWindows(&count);
            SDL_Window* window = windows != nullptr && count > 0 ? windows[0] : nullptr;
            SDL_free(windows);
            return window;
        }
    }

    void TextField::focus()
    {
        if (!m_focused)
        {
            m_focused = true;
            if (auto* window = activeWindow(); window != nullptr)
            {
                SDL_StartTextInput(window);
            }
        }
    }

    void TextField::blur()
    {
        if (m_focused)
        {
            m_focused = false;
            if (auto* window = activeWindow(); window != nullptr)
            {
                SDL_StopTextInput(window);
            }
        }
    }

    void TextField::insert(std::string_view text)
    {
        for (std::size_t i = 0; i < text.size();)
        {
            const std::size_t start = i;
            const std::uint32_t cp = decodeUtf8(text, i);
            if (cp < 0x20 || cp == 0x7F)
            {
                continue;
            }
            if (m_text.size() + (i - start) > m_maxLength)
            {
                return;
            }
            m_text.append(text.substr(start, i - start));
        }
    }

    TextField::Result TextField::onEvent(const SDL_Event& event)
    {
        if (!m_focused)
        {
            return Result::Ignored;
        }
        if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN && !m_area.contains(event.button.x, event.button.y))
        {
            blur();
            return Result::Ignored;
        }
        if (event.type == SDL_EVENT_TEXT_INPUT)
        {
            insert(event.text.text != nullptr ? event.text.text : "");
            return Result::Handled;
        }
        if (event.type != SDL_EVENT_KEY_DOWN)
        {
            return Result::Ignored;
        }
        const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
        switch (event.key.key)
        {
            case SDLK_ESCAPE:
                blur();
                return Result::Cancelled;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
                blur();
                return Result::Submitted;
            case SDLK_BACKSPACE:
                popUtf8Char(m_text);
                return Result::Handled;
            case SDLK_U:
                if (ctrl)
                {
                    m_text.clear();
                }
                return Result::Handled;
            case SDLK_C:
                if (ctrl)
                {
                    SDL_SetClipboardText(m_text.c_str());
                }
                return Result::Handled;
            case SDLK_V:
                if (ctrl)
                {
                    char* clipboard = SDL_GetClipboardText();
                    insert(clipboard != nullptr ? clipboard : "");
                    SDL_free(clipboard);
                }
                return Result::Handled;
            default:
                // function keys keep working, letters must not trigger shortcuts
                return event.key.key >= SDLK_F1 && event.key.key <= SDLK_F12 ? Result::Ignored : Result::Handled;
        }
    }

    void TextField::render(UiContext& ctx, const Rect& rect, const std::string& placeholder)
    {
        Renderer& r = ctx.r;
        const Theme& t = ctx.theme;
        m_area = rect;
        r.fillRoundRect(rect, t.radiusSmall, t.inset);
        r.strokeRoundRect(rect, t.radiusSmall, m_focused ? t.accent : (ctx.hovered(rect) ? mix(t.border, t.text, 0.15F) : t.border), m_focused ? 1.3F : 1.0F);
        const float x = rect.x + 10.0F;
        const float y = rect.y + (rect.h - r.textHeight(13.0F)) / 2.0F;
        const Rect inner{x, rect.y, rect.w - 20.0F, rect.h};
        const float width = r.textWidth(m_text, 13.0F);
        // keep the end visible while typing
        const float shift = m_focused ? std::max(0.0F, width + 3.0F - inner.w) : 0.0F;
        ctx.pushClip(inner);
        if (m_text.empty())
        {
            r.drawText(placeholder, x, y, t.textFaint, 13.0F);
        }
        else
        {
            r.drawText(m_focused ? m_text : fitText(r, m_text, inner.w, 13.0F), x - shift, y, t.text, 13.0F);
        }
        if (m_focused)
        {
            if ((SDL_GetTicks() / 500) % 2 == 0)
            {
                r.fillRect(Rect{x - shift + width + 1.0F, rect.y + 7.0F, 1.5F, rect.h - 14.0F}, t.accent);
            }
            ctx.requestFrameIn(500);
        }
        ctx.popClip();
        ctx.addHit(rect, [this](const MouseClick&) { focus(); }, false);
    }
}
