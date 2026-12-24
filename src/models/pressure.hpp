#pragma once

namespace computer_center::models
{
    // pressure stall information: share of time tasks were waiting for a resource
    struct PressureInfo
    {
        double someAvg10{0.0};
        double someAvg60{0.0};
        double someAvg300{0.0};
        double fullAvg10{0.0};
        double fullAvg60{0.0};
        double fullAvg300{0.0};
        bool available{false};
        bool fullAvailable{false};
    };
}
