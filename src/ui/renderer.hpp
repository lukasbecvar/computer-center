#pragma once

#include "ui/geometry.hpp"
#include <SDL3/SDL.h>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace computer_center::ui
{
    namespace fontdata
    {
        struct Font;
    }

    class Renderer
    {
        public:
            explicit Renderer(SDL_Renderer* r);
            ~Renderer();
            Renderer(const Renderer&) = delete;
            Renderer& operator=(const Renderer&) = delete;
            void clear(const Color& c);
            void present();
            void fillRect(const Rect& rect, const Color& c);
            void drawRect(const Rect& rect, const Color& c);
            void drawLine(float x1, float y1, float x2, float y2, const Color& c);
            void fillRoundRect(const Rect& rect, float radius, const Color& c);
            void strokeRoundRect(const Rect& rect, float radius, const Color& c, float thickness = 1.0F);
            void fillRoundRectGradient(const Rect& rect, float radius, const Color& top, const Color& bottom);
            void fillCircle(float cx, float cy, float radius, const Color& c);
            void drawLineAA(float x1, float y1, float x2, float y2, const Color& c, float thickness = 1.5F);
            void drawPolyline(const std::vector<SDL_FPoint>& points, const std::vector<Color>& colors, const Color& c, float thickness = 2.0F);
            void fillAreaGradient(const std::vector<SDL_FPoint>& points, float baselineY, const Color& top, const Color& bottom);
            void drawText(std::string_view text, float x, float y, const Color& c, float sizePx = 13.0F);
            [[nodiscard]] float textWidth(std::string_view text, float sizePx = 13.0F) const;
            [[nodiscard]] float textHeight(float sizePx = 13.0F) const;
            [[nodiscard]] float textAscent(float sizePx = 13.0F) const;
            // clip rectangles nest: the effective clip is the intersection of all of them
            void pushClip(const Rect& rect);
            void popClip();
            void resetClip();
            [[nodiscard]] SDL_Renderer* raw() const { return m_r; }

        private:
            [[nodiscard]] SDL_Texture* atlasTexture(const fontdata::Font& font);
            void applyClip();
            SDL_Renderer* m_r = nullptr;
            std::map<const fontdata::Font*, SDL_Texture*> m_atlases;
            std::vector<Rect> m_clips;
    };
}
