#pragma once

#include "app/config.hpp"
#include "app/state.hpp"
#include "platform/async_value.hpp"
#include "platform/dbus_client.hpp"
#include "platform/worker.hpp"
#include "recording/recorder.hpp"
#include "sensors/alarm_manager.hpp"
#include "sensors/sensor_manager.hpp"
#include "sensors/sensor_monitor.hpp"
#include "storage/block_devices.hpp"
#include "sysinfo/links.hpp"
#include "sysinfo/system.hpp"
#include <atomic>
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace computer_center::pages
{
    // slow facts about the computer, read in the background and shared by the pages
    class Facts
    {
        public:
            Facts(Worker& worker, std::function<void()> wake): m_worker(worker), m_wake(std::move(wake)) {}
            [[nodiscard]] std::shared_ptr<const std::vector<storage::Disk>> disks() const { return m_data->disks.get(); }
            [[nodiscard]] std::shared_ptr<const sysinfo::HardwareInfo> hardware() const { return m_data->hardware.get(); }
            [[nodiscard]] std::shared_ptr<const std::vector<sysinfo::Battery>> batteries() const { return m_data->batteries.get(); }
            [[nodiscard]] std::shared_ptr<const sysinfo::OsInfo> os() const { return m_data->os.get(); }
            [[nodiscard]] std::shared_ptr<const std::vector<sysinfo::MemoryModule>> modules() const { return m_data->modules.get(); }
            [[nodiscard]] std::shared_ptr<const std::map<std::string, sysinfo::NetworkLink>> links() const { return m_data->links.get(); }
            void setModules(std::vector<sysinfo::MemoryModule> modules) const { m_data->modules.set(std::move(modules)); }
            void refreshHardware();
            void refreshOs();
            // called while rendering; reads again only when the data are older
            void refreshDisksAfter(std::chrono::seconds age);
            void refreshBatteriesAfter(std::chrono::seconds age);
            void refreshLinksAfter(std::chrono::seconds age);

        private:
            // shared with queued tasks, which may outlive this object
            struct Data
            {
                AsyncValue<std::vector<storage::Disk>> disks;
                AsyncValue<sysinfo::HardwareInfo> hardware;
                AsyncValue<std::vector<sysinfo::Battery>> batteries;
                AsyncValue<sysinfo::OsInfo> os;
                AsyncValue<std::map<std::string, sysinfo::NetworkLink>> links;
                AsyncValue<std::vector<sysinfo::MemoryModule>> modules;
            };
            using Clock = std::chrono::steady_clock;
            Worker& m_worker;
            std::function<void()> m_wake;
            std::shared_ptr<Data> m_data = std::make_shared<Data>();
            Clock::time_point m_disksAt{};
            Clock::time_point m_batteriesAt{};
            Clock::time_point m_linksAt{};
    };

    // everything a page may use; owned by the application
    struct Services
    {
        AppState& state;
        AppConfig& config;
        SensorManager& sensors;
        SensorMonitor& monitor;
        AlarmManager& alarms;
        Recorder& recorder;
        DBusClient& dbus;
        Worker& worker; // short background work
        Worker& privileged; // waits for password dialogs, so it must not block the other one
        std::shared_ptr<std::atomic<bool>> quitting; // aborts waiting for a password dialog
        Facts& facts;
        std::function<void(const std::string& page)> navigate;
        std::function<void(const std::string& message)> message; // status bar
        std::function<void()> saveConfig;
        std::function<void(bool enabled)> setLogging; // also applies a changed interval
        std::function<bool()> isMonitoring;
        std::function<void()> wake; // redraw; callable from any thread

        [[nodiscard]] int windowSeconds() const { return config.historyMinutes * 60; }
        [[nodiscard]] std::vector<HistorySample> history(const std::string& key) const { return state.history.samples(key, windowSeconds()); }
        // opens the folder and selects the item, in the background
        void showInFileManager(const std::string& path) const;
    };
}
