#pragma once
#include <chrono>
#include <cstddef>
#include <deque>
#include <mutex>
#include <vector>

namespace computer_center
{
    struct HistorySample
    {
        std::chrono::steady_clock::time_point t;
        double value = 0.0;
    };

    class HistoryBuffer
    {
        public:
            using Clock = std::chrono::steady_clock;
            explicit HistoryBuffer(size_t maxSamples = 7200, size_t maxLongTermSamples = 2048, std::chrono::seconds longTermBucket = std::chrono::seconds(10));
            void push(double value);
            void pushAt(Clock::time_point t, double value);
            std::vector<HistorySample> samples(std::chrono::seconds window) const;
            std::vector<HistorySample> allSamples() const;
            void clear();
            size_t maxSamples() const { return m_maxSamples; }
            size_t longTermSize() const;
            std::chrono::duration<double> longTermBucketWidth() const;

        private:
            void flushBucketLocked();
            void compactLongTermLocked();
            mutable std::mutex m_mu;
            std::deque<HistorySample> m_data;
            size_t m_maxSamples;
            std::vector<HistorySample> m_longTerm;
            size_t m_maxLongTerm;
            std::chrono::duration<double> m_bucketWidth;
            Clock::time_point m_bucketStart{};
            double m_bucketSum = 0.0;
            double m_bucketTimeSum = 0.0; // seconds relative to m_bucketStart
            size_t m_bucketCount = 0;
    };
}
