#pragma once

#include <memory>
#include <mutex>

namespace computer_center
{
    // a result computed in the background and read by the UI; empty until ready
    template <typename T>
    class AsyncValue
    {
        public:
            void set(T value)
            {
                auto next = std::make_shared<const T>(std::move(value));
                const std::lock_guard<std::mutex> lock(m_mutex);
                m_value = std::move(next);
            }

            void reset()
            {
                const std::lock_guard<std::mutex> lock(m_mutex);
                m_value.reset();
            }

            [[nodiscard]] std::shared_ptr<const T> get() const
            {
                const std::lock_guard<std::mutex> lock(m_mutex);
                return m_value;
            }

        private:
            mutable std::mutex m_mutex;
            std::shared_ptr<const T> m_value;
    };
}
