#include "platform/worker.hpp"
#include "utils/logger.hpp"
#include <exception>

namespace computer_center
{
    Worker::Worker(): m_thread([this] { run(); }) {}

    Worker::~Worker()
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_stop = true;
            m_tasks.clear();
        }
        m_wake.notify_all();
        m_thread.join();
    }

    void Worker::post(std::function<void()> task)
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_tasks.push_back(std::move(task));
        }
        m_wake.notify_one();
    }

    void Worker::run()
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        while (true)
        {
            m_wake.wait(lock, [this] { return m_stop || !m_tasks.empty(); });
            if (m_stop)
            {
                return;
            }
            const auto task = std::move(m_tasks.front());
            m_tasks.pop_front();
            lock.unlock();
            try
            {
                task();
            }
            catch (const std::exception& error)
            {
                utils::logError(std::string("background task: ") + error.what());
            }
            lock.lock();
        }
    }
}
