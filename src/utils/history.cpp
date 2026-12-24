#include "utils/history.hpp"
#include <algorithm>

namespace computer_center
{
    HistoryBuffer::HistoryBuffer(size_t maxSamples, size_t maxLongTermSamples, std::chrono::seconds longTermBucket): m_maxSamples(std::max<size_t>(1, maxSamples)),
        m_maxLongTerm(std::max<size_t>(4, maxLongTermSamples)),
        m_bucketWidth(std::max<std::chrono::seconds>(std::chrono::seconds(1), longTermBucket))
    {
        m_longTerm.reserve(m_maxLongTerm + 1);
    }

    void HistoryBuffer::push(double value)
    {
        pushAt(Clock::now(), value);
    }

    void HistoryBuffer::pushAt(Clock::time_point t, double value)
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        HistorySample s;
        s.t = t;
        s.value = value;
        m_data.push_back(s);
        while (m_data.size() > m_maxSamples)
        {
            m_data.pop_front();
        }

        if (m_bucketCount > 0 && (t - m_bucketStart) >= m_bucketWidth)
        {
            flushBucketLocked();
        }
        if (m_bucketCount == 0)
        {
            m_bucketStart = t;
        }
        m_bucketSum += value;
        m_bucketTimeSum += std::chrono::duration<double>(t - m_bucketStart).count();
        ++m_bucketCount;
    }

    void HistoryBuffer::flushBucketLocked()
    {
        if (m_bucketCount == 0)
        {
            return;
        }
        const double n = static_cast<double>(m_bucketCount);
        HistorySample s;
        s.t = m_bucketStart + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(m_bucketTimeSum / n));
        s.value = m_bucketSum / n;
        m_longTerm.push_back(s);
        m_bucketSum = 0.0;
        m_bucketTimeSum = 0.0;
        m_bucketCount = 0;
        if (m_longTerm.size() > m_maxLongTerm)
        {
            compactLongTermLocked();
        }
    }

    void HistoryBuffer::compactLongTermLocked()
    {
        // merge pairs of neighbouring buckets -> half the points, double the bucket width
        std::vector<HistorySample> merged;
        merged.reserve(m_maxLongTerm + 1);
        size_t i = 0;
        for (; i + 1 < m_longTerm.size(); i += 2)
        {
            const auto& a = m_longTerm[i];
            const auto& b = m_longTerm[i + 1];
            HistorySample m;
            m.t = a.t + (b.t - a.t) / 2;
            m.value = (a.value + b.value) / 2.0;
            merged.push_back(m);
        }
        if (i < m_longTerm.size())
        {
            merged.push_back(m_longTerm[i]);
        }
        m_longTerm.swap(merged);
        m_bucketWidth *= 2.0;
    }

    std::vector<HistorySample> HistoryBuffer::samples(std::chrono::seconds window) const
    {
        const auto cutoff = Clock::now() - window;
        std::vector<HistorySample> all = allSamples();
        const auto first = std::lower_bound(all.begin(), all.end(), cutoff, [](const HistorySample& s, Clock::time_point t) { return s.t < t; });
        all.erase(all.begin(), first);
        return all;
    }

    std::vector<HistorySample> HistoryBuffer::allSamples() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        std::vector<HistorySample> out;
        if (m_data.empty())
        {
            return out;
        }
        // raw data has the best resolution: only use long-term buckets older than it
        const auto rawStart = m_data.front().t;
        out.reserve(m_longTerm.size() + m_data.size() + 1);
        for (const auto& s : m_longTerm)
        {
            if (s.t < rawStart)
            {
                out.push_back(s);
            }
        }
        if (m_bucketCount > 0 && m_bucketStart < rawStart)
        {
            const double n = static_cast<double>(m_bucketCount);
            HistorySample p;
            p.t = m_bucketStart + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(m_bucketTimeSum / n));
            p.value = m_bucketSum / n;
            if (p.t < rawStart && (out.empty() || p.t > out.back().t))
            {
                out.push_back(p);
            }
        }
        out.insert(out.end(), m_data.begin(), m_data.end());
        return out;
    }

    size_t HistoryBuffer::longTermSize() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_longTerm.size();
    }

    std::chrono::duration<double> HistoryBuffer::longTermBucketWidth() const
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        return m_bucketWidth;
    }

    void HistoryBuffer::clear()
    {
        const std::lock_guard<std::mutex> lock(m_mu);
        m_data.clear();
        m_longTerm.clear();
        m_bucketSum = 0.0;
        m_bucketTimeSum = 0.0;
        m_bucketCount = 0;
    }
}
