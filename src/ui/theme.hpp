#pragma once

#include "ui/geometry.hpp"

namespace computer_center::ui
{
    struct Theme
    {
        Color bg{12, 14, 18, 255};
        Color chrome{16, 18, 23, 255}; // title bar + sidebar
        Color panel{21, 24, 31, 255}; // cards
        Color panelAlt{28, 32, 41, 255}; // hovered / selected card
        Color inset{15, 17, 22, 255}; // inputs, chart plot, tracks
        Color border{37, 42, 53, 255};
        Color borderSoft{29, 33, 42, 255};
        Color text{233, 236, 242, 255};
        Color textDim{142, 150, 166, 255};
        Color textFaint{94, 101, 116, 255};
        Color accent{99, 152, 255, 255};
        Color good{52, 211, 153, 255};
        Color warn{251, 191, 36, 255};
        Color crit{248, 113, 113, 255};
        Color muted{100, 108, 122, 255};
        Color track{37, 42, 53, 255};
        // metrics keep the colours of system-watch
        Color cpu{99, 152, 255, 255};
        Color memory{52, 211, 153, 255};
        Color gpu{167, 139, 250, 255};
        Color read{52, 211, 153, 255}; // disk reads, downloads
        Color write{99, 152, 255, 255}; // disk writes, uploads
        float radius = 10.0F;
        float radiusSmall = 7.0F;
    };
}
