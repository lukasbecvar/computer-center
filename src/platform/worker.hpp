#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace computer_center
{
    // runs short tasks one after another away from the UI thread
    class Worker
    {
        public:
            Worker();
            ~Worker();
            Worker(const Worker&) = delete;
            Worker& operator=(const Worker&) = delete;
            void post(std::function<void()> task);

        private:
            void run();
            std::mutex m_mutex;
            std::condition_variable m_wake;
            std::deque<std::function<void()>> m_tasks;
            bool m_stop = false;
            std::thread m_thread;
    };
}
