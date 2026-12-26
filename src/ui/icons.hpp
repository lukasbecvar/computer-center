#pragma once

#include "ui/renderer.hpp"

namespace computer_center::ui
{
    enum class Icon
    {
        Computer,
        Cpu,
        Gpu,
        Memory,
        Battery,
        Board,
        Usb,
        System,
        Kernel,
        Power,
        Desktop,
        Globe,
        Parameters
    };

    // line icon drawn from primitives, so it stays sharp at any size
    void drawIcon(Renderer& r, const Rect& rect, Icon icon, const Color& c);
    // the icon on a tinted rounded square
    void drawIconTile(Renderer& r, const Rect& rect, Icon icon, const Color& c);
}
