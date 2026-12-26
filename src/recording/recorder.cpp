#include "recording/recorder.hpp"
#include "utils/logger.hpp"
#include <algorithm>
#include <exception>
#include <filesystem>
#include <utility>

namespace computer_center
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        constexpr std::uint64_t kLargestFile = 50U * 1024U * 1024U; // still opens in a spreadsheet
        constexpr std::uint64_t kKeepFree = 200U * 1024U * 1024U;
    }

    std::vector<RecordedValue> collectRecordedValues(const SystemSnapshot& snapshot, const std::vector<std::shared_ptr<Sensor>>& sensors, const std::vector<ElectricalInput>& electrical)
    {
        std::vector<RecordedValue> values;
        const auto add = [&values](std::string key, std::string name, const char* unit, int decimals, std::optional<double> value)
        {
            values.push_back({std::move(key), std::move(name), unit, decimals, value});
        };
        const auto when = [](bool valid, double value) { return valid ? std::optional<double>(value) : std::nullopt; };
        // shows restarts of the computer
        add("uptime", "Uptime", "s", 0, snapshot.uptimeSeconds);
        for (const auto& sensor : sensors)
        {
            add("sensor:" + sensor->id(), sensor->displayName(), sensor->isFan() ? "RPM" : "\xC2\xB0\x43", sensor->isFan() ? 0 : 1, when(sensor->available(), sensor->current()));
        }
        for (const auto& input : electrical)
        {
            add("electrical:" + input.id, input.name, input.unit.c_str(), input.unit == "%" ? 0 : 3, input.read());
        }
        const auto& cpu = *snapshot.cpu;
        add("cpu.load", "CPU load", "%", 1, when(cpu.usage.valid, cpu.usage.total));
        add("cpu.clock", "CPU clock", "MHz", 0, when(cpu.averageFrequencyMhz > 0.0, cpu.averageFrequencyMhz));
        add("cpu.average", "Load average 1 min", "", 2, when(cpu.available, cpu.loadAverage[0]));
        const auto& memory = *snapshot.memory;
        add("memory.used", "Memory used", "%", 1, when(memory.available, memory.usedPercent));
        add("memory.swap", "Swap used", "%", 1, when(memory.available, memory.swapUsedPercent));
        const auto& gpus = snapshot.gpu->devices;
        for (const auto& gpu : gpus)
        {
            const std::string number = std::to_string(gpu.index);
            const std::string key = "gpu" + number;
            const std::string name = gpus.size() > 1 ? "GPU " + number : "GPU";
            add(key + ".load", name + " load", "%", 1, gpu.utilizationPercent);
            add(key + ".memory", name + " memory used", "MiB", 0, gpu.memoryUsedMb);
            add(key + ".power", name + " power", "W", 1, gpu.powerW);
            add(key + ".clock", name + " core clock", "MHz", 0, gpu.coreClockMhz);
            add(key + ".memory_clock", name + " memory clock", "MHz", 0, gpu.memoryClockMhz);
        }
        constexpr double kMebi = 1048576.0;
        double read = 0.0;
        double written = 0.0;
        for (const auto& disk : snapshot.disk->devices)
        {
            read += disk.readRate;
            written += disk.writeRate;
        }
        const bool disks = snapshot.disk->elapsedSeconds > 0.0;
        add("disk.read", "Disk read", "MiB/s", 2, when(disks, read / kMebi));
        add("disk.write", "Disk write", "MiB/s", 2, when(disks, written / kMebi));
        double down = 0.0;
        double up = 0.0;
        for (const auto& interface : snapshot.network->interfaces)
        {
            if (!interface.loopback && !interface.virtualDevice)
            {
                down += interface.rxRate;
                up += interface.txRate;
            }
        }
        const bool network = snapshot.network->elapsedSeconds > 0.0;
        add("network.down", "Network download", "MiB/s", 3, when(network, down / kMebi));
        add("network.up", "Network upload", "MiB/s", 3, when(network, up / kMebi));
        return values;
    }

    Recorder::Recorder(const SystemState& state, const SensorManager& sensors, std::function<void()> onUpdate): m_state(state), m_sensors(sensors), m_onUpdate(std::move(onUpdate)) {}

    Recorder::~Recorder()
    {
        stop();
    }

    void Recorder::start(const std::string& directory)
    {
        if (!m_thread.joinable())
        {
            m_directory = directory;
            m_stop = false;
            m_thread = std::thread([this] { run(); });
        }
    }

    void Recorder::stop()
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_stop = true;
        }
        m_wake.notify_all();
        if (m_thread.joinable())
        {
            m_thread.join();
        }
    }

    void Recorder::configure(bool enabled, int intervalSeconds, bool paused)
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            if (enabled != m_status.recording)
            {
                m_status = Status{};
                m_status.recording = enabled;
                m_status.since = Clock::now();
            }
            m_intervalSeconds = std::max(1, intervalSeconds);
            m_paused = paused;
            m_changed = true;
        }
        m_wake.notify_all();
    }

    void Recorder::setWatched(bool watched)
    {
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            m_watched = watched;
            m_changed = true;
        }
        m_wake.notify_all();
    }

    Recorder::Status Recorder::status() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return m_status;
    }

    std::vector<RecordedValue> Recorder::values() const
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        return m_values;
    }

    void Recorder::write(const std::vector<RecordedValue>& values)
    {
        const auto now = std::chrono::system_clock::now();
        std::string error;
        std::error_code code;
        bool done = true;
        if (m_file.isOpen() && m_file.bytes() >= kLargestFile)
        {
            m_file.close();
        }
        if (!m_file.isOpen())
        {
            done = m_file.open(m_directory, now, error);
        }
        if (done)
        {
            const auto space = std::filesystem::space(m_directory, code);
            if (!code && space.available < kKeepFree)
            {
                error = "Logging stopped, the disk is almost full";
                done = false;
            }
        }
        done = done && m_file.append(now, values, error);

        const std::lock_guard<std::mutex> lock(m_mutex);
        if (done)
        {
            ++m_status.rows;
            m_status.path = m_file.path();
            m_status.bytes = m_file.bytes();
        }
        else
        {
            m_file.close();
            m_status.recording = false;
            m_status.error = error;
            utils::logError("recording: " + error);
        }
    }

    void Recorder::run()
    {
        std::vector<ElectricalInput> electrical;
        Clock::time_point discovered{};
        Clock::time_point nextRow{};
        Clock::time_point nextLook{};
        Clock::time_point session{};
        std::unique_lock<std::mutex> lock(m_mutex);
        while (!m_stop)
        {
            const bool recording = m_status.recording;
            const bool writing = recording && !m_paused;
            const bool watched = m_watched;
            const auto interval = std::chrono::seconds(m_intervalSeconds);
            const auto since = m_status.since;
            m_changed = false;
            lock.unlock();

            auto now = Clock::now();
            if (!recording || since != session)
            {
                m_file.close();
                session = recording ? since : Clock::time_point{};
                nextRow = now;
            }
            // a shorter interval applies immediately
            nextRow = std::min(nextRow, now + interval);
            const bool row = writing && now >= nextRow;
            try
            {
                if (row || (watched && now >= nextLook))
                {
                    if (discovered == Clock::time_point{} || now - discovered > std::chrono::seconds(30))
                    {
                        electrical = discoverElectricalInputs(); // devices come and go
                        discovered = now;
                    }
                    const auto snapshot = m_state.latest();
                    const auto sensors = m_sensors.all();
                    auto values = collectRecordedValues(*snapshot, sensors, electrical);
                    // the first readings after the start take a moment
                    const bool ready = snapshot->sequence > 0 && std::any_of(sensors.begin(), sensors.end(), [](const auto& sensor) { return sensor->hasValue(); });
                    const bool late = now - since > std::chrono::seconds(10);
                    if (row && (ready || late))
                    {
                        write(values);
                        nextRow += interval;
                        nextRow = nextRow < now ? now + interval : nextRow; // no burst after a suspend
                    }
                    else if (row)
                    {
                        nextRow = now + std::chrono::milliseconds(250);
                    }
                    nextLook = now + std::chrono::seconds(1);
                    {
                        const std::lock_guard<std::mutex> guard(m_mutex);
                        m_values = std::move(values);
                    }
                    m_onUpdate();
                }
            }
            catch (const std::exception& error)
            {
                utils::logError(std::string("recording: ") + error.what());
                nextRow = now + interval;
                nextLook = now + std::chrono::seconds(1);
            }

            lock.lock();
            const auto changed = [this] { return m_stop || m_changed; };
            if (!m_status.recording && !m_watched)
            {
                m_wake.wait(lock, changed);
            }
            else if (m_status.recording && !m_paused)
            {
                m_wake.wait_until(lock, m_watched ? std::min(nextRow, nextLook) : nextRow, changed);
            }
            else if (m_watched)
            {
                m_wake.wait_until(lock, nextLook, changed);
            }
            else
            {
                m_wake.wait(lock, changed);
            }
        }
        lock.unlock();
        m_file.close();
    }
}
