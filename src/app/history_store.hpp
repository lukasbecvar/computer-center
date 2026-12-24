#pragma once

#include "utils/history.hpp"
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace computer_center
{
    // named time series kept in memory for the running session
    class HistoryStore
    {
        public:
            void push(const std::string& key, double value);
            // samples of the last window_sec seconds, 0 = everything
            [[nodiscard]] std::vector<HistorySample> samples(const std::string& key, int windowSec) const;

        private:
            mutable std::mutex m_mutex;
            std::map<std::string, std::shared_ptr<HistoryBuffer>> m_buffers;
    };
}
