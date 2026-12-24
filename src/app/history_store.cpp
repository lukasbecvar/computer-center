#include "app/history_store.hpp"

namespace computer_center
{
    void HistoryStore::push(const std::string& key, double value)
    {
        std::shared_ptr<HistoryBuffer> buffer;
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            auto& slot = m_buffers[key];
            if (!slot)
            {
                slot = std::make_shared<HistoryBuffer>();
            }
            buffer = slot;
        }
        buffer->push(value);
    }

    std::vector<HistorySample> HistoryStore::samples(const std::string& key, int windowSec) const
    {
        std::shared_ptr<HistoryBuffer> buffer;
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            const auto it = m_buffers.find(key);
            if (it == m_buffers.end())
            {
                return {};
            }
            buffer = it->second;
        }
        return windowSec > 0 ? buffer->samples(std::chrono::seconds(windowSec)) : buffer->allSamples();
    }
}
