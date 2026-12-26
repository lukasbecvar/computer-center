#pragma once

#include "app/state.hpp"
#include "recording/recording_file.hpp"
#include "sensors/electrical.hpp"
#include "sensors/sensor_manager.hpp"
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace computer_center
{
    // everything a row of a log contains
    [[nodiscard]] std::vector<RecordedValue> collectRecordedValues(const SystemSnapshot& snapshot, const std::vector<std::shared_ptr<Sensor>>& sensors, const std::vector<ElectricalInput>& electrical);

    // writes the state of the computer to a file at a fixed interval, on its own thread
    class Recorder
    {
        public:
            struct Status
            {
                bool recording = false;
                std::string path; // empty until the first row
                std::uint64_t rows = 0;
                std::uint64_t bytes = 0;
                std::chrono::steady_clock::time_point since{};
                std::string error; // why it stopped by itself
            };

            Recorder(const SystemState& state, const SensorManager& sensors, std::function<void()> onUpdate);
            ~Recorder();
            Recorder(const Recorder&) = delete;
            Recorder& operator=(const Recorder&) = delete;
            void start(const std::string& directory);
            void stop();
            // enabling starts a new file; a pause leaves a gap in the current one
            void configure(bool enabled, int intervalSeconds, bool paused);
            // reads the values also without recording, for the page that shows them
            void setWatched(bool watched);
            [[nodiscard]] Status status() const;
            [[nodiscard]] std::vector<RecordedValue> values() const;
            [[nodiscard]] const std::string& directory() const { return m_directory; }

        private:
            void run();
            void write(const std::vector<RecordedValue>& values);
            const SystemState& m_state;
            const SensorManager& m_sensors;
            std::function<void()> m_onUpdate;
            std::string m_directory;
            RecordingFile m_file; // used by the thread only
            mutable std::mutex m_mutex; // guards everything below
            std::condition_variable m_wake;
            Status m_status;
            std::vector<RecordedValue> m_values;
            int m_intervalSeconds = 5;
            bool m_paused = false;
            bool m_watched = false;
            bool m_stop = false;
            bool m_changed = false;
            std::thread m_thread;
    };
}
