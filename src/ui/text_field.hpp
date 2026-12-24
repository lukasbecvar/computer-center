#pragma once

#include "ui/context.hpp"
#include <string>

namespace computer_center::ui
{
    // single line text input; the caret always stays at the end
    class TextField
    {
        public:
            enum class Result
            {
                Ignored,
                Handled,
                Submitted,
                Cancelled
            };

            [[nodiscard]] const std::string& text() const { return m_text; }
            void setText(std::string text) { m_text = std::move(text); }
            [[nodiscard]] bool focused() const { return m_focused; }
            void focus();
            void blur();
            void setMaxLength(std::size_t bytes) { m_maxLength = bytes; }
            Result onEvent(const SDL_Event& event);
            void render(UiContext& ctx, const Rect& rect, const std::string& placeholder = {});

        private:
            void insert(std::string_view text);
            std::string m_text;
            std::size_t m_maxLength = 4096;
            bool m_focused = false;
            Rect m_area; // of the last frame
    };
}
