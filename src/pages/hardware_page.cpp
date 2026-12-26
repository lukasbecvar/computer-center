#include "pages/card_flow.hpp"
#include "pages/page.hpp"
#include "pages/services.hpp"
#include "platform/helper_client.hpp"
#include "platform/process.hpp"
#include "ui/units.hpp"
#include "utils/format.hpp"
#include <algorithm>
#include <cstdio>

namespace computer_center::pages
{
    namespace
    {
        std::string join(std::initializer_list<std::string> parts, const char* separator = " ")
        {
            std::string result;
            for (const auto& part : parts)
            {
                if (!part.empty())
                {
                    result += (result.empty() ? "" : separator) + part;
                }
            }
            return result;
        }

        std::string watts(double value)
        {
            char text[32];
            std::snprintf(text, sizeof(text), "%.1f W", value);
            return text;
        }

        std::string wattHours(double value)
        {
            char text[32];
            std::snprintf(text, sizeof(text), "%.1f Wh", value);
            return text;
        }

        class HardwarePage final : public Page
        {
            public:
                using Page::Page;
                const char* id() const override { return "hardware"; }
                const char* title() const override { return "Hardware"; }
                void onShow() override { m_services.facts.refreshHardware(); }
                void onRefresh() override
                {
                    m_services.facts.refreshHardware();
                    m_services.facts.refreshBatteriesAfter(std::chrono::seconds(0));
                }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    const auto hardware = m_services.facts.hardware();
                    if (hardware == nullptr)
                    {
                        return {};
                    }
                    const std::string name = join({hardware->board.systemVendor, hardware->board.systemVersion.empty() ? hardware->board.systemName : hardware->board.systemVersion});
                    return name.empty() ? ui::TextParts{} : ui::TextParts{{name, t.textDim}};
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto& t = ctx.theme;
                    m_services.facts.refreshBatteriesAfter(std::chrono::seconds(10));
                    m_services.facts.refreshDisksAfter(std::chrono::seconds(60));
                    const auto hardware = m_services.facts.hardware();
                    if (hardware == nullptr)
                    {
                        ui::drawMessage(ctx.r, rect, "Reading hardware\xE2\x80\xA6", {}, t);
                        return;
                    }
                    m_theme = &t;
                    m_width = rect.w;
                    const auto batteries = m_services.facts.batteries();
                    std::vector<FlowCard> cards;
                    cards.push_back(overviewCard(*hardware, batteries.get()));
                    cards.push_back(cpuCard(hardware->cpu));
                    addGpus(cards, *hardware);
                    cards.push_back(memoryCard(hardware->memoryBytes));
                    if (batteries != nullptr)
                    {
                        for (const auto& battery : *batteries)
                        {
                            cards.push_back(batteryCard(battery));
                        }
                    }
                    cards.push_back(boardCard(hardware->board));
                    cards.push_back(pciCard(hardware));
                    cards.push_back(usbCard(hardware));
                    cardFlow(ctx, rect, cards, m_scroll);
                }

            private:
                Fact fact(std::string label, std::string value, bool wide = false) const
                {
                    const bool missing = value.empty();
                    return {std::move(label), missing ? "N/A" : std::move(value), missing ? m_theme->textFaint : m_theme->text, wide};
                }

                FlowCard makeCard(ui::Icon icon, const ui::Color& color, std::string subtitle, const std::string& title) const
                {
                    FlowCard card;
                    card.icon = icon;
                    card.color = color;
                    card.title = title.empty() ? "N/A" : title;
                    card.subtitle = std::move(subtitle);
                    return card;
                }

                FlowCard overviewCard(const sysinfo::HardwareInfo& hardware, const std::vector<sysinfo::Battery>* batteries) const
                {
                    const auto& board = hardware.board;
                    const std::string model = board.systemVersion.empty() ? board.systemName : board.systemVersion;
                    FlowCard card = makeCard(ui::Icon::Computer, m_theme->accent, join({board.chassis, board.systemVersion.empty() ? "" : board.systemName}, "  \xE2\x80\xA2  "), join({board.systemVendor, model}));
                    card.hero = true;
                    card.wide = true;
                    card.tiles.push_back(fact("Processor", hardware.cpu.cores > 0 ? std::to_string(hardware.cpu.cores) + " cores, " + std::to_string(hardware.cpu.threads) + " threads" : ""));
                    card.tiles.push_back(fact("Memory", hardware.memoryBytes > 0 ? utils::formatBytes(hardware.memoryBytes) : ""));
                    std::uint64_t storageBytes = 0;
                    std::size_t drives = 0;
                    if (const auto disks = m_services.facts.disks(); disks != nullptr)
                    {
                        for (const auto& disk : *disks)
                        {
                            storageBytes += disk.sizeBytes;
                            ++drives;
                        }
                    }
                    card.tiles.push_back(fact("Storage", drives > 0 ? utils::formatBytes(storageBytes) + (drives > 1 ? " in " + std::to_string(drives) + " disks" : "") : ""));
                    if (batteries != nullptr)
                    {
                        const auto own = std::find_if(batteries->begin(), batteries->end(), [](const auto& battery) { return !battery.peripheral; });
                        if (own != batteries->end())
                        {
                            card.tiles.push_back(fact("Battery", own->chargePercent.has_value() ? utils::formatPercent(*own->chargePercent, 0) : own->status));
                        }
                    }
                    return card;
                }

                FlowCard cpuCard(const sysinfo::CpuInfo& cpu) const
                {
                    FlowCard card = makeCard(ui::Icon::Cpu, m_theme->cpu, "Processor", cpu.model);
                    if (const auto live = m_services.state.system.latest()->cpu; live->usage.valid)
                    {
                        card.meters.push_back({"Load", utils::formatPercent(live->usage.total), live->usage.total / 100.0, m_theme->cpu});
                    }
                    std::string clocks;
                    if (cpu.maxMhz.has_value())
                    {
                        clocks = (cpu.minMhz.has_value() ? ui::formatValue(*cpu.minMhz, ui::Unit::Megahertz) + " \xE2\x80\x93 " : "") + ui::formatValue(*cpu.maxMhz, ui::Unit::Megahertz);
                    }
                    const std::string sockets = cpu.sockets > 1 ? " in " + std::to_string(cpu.sockets) + " sockets" : "";
                    card.facts = {fact("Cores / threads", cpu.threads > 0 ? (cpu.cores > 0 ? std::to_string(cpu.cores) : "N/A") + " / " + std::to_string(cpu.threads) + sockets : ""), fact("Clock range", clocks)};
                    for (const auto& cache : cpu.caches)
                    {
                        const std::string kind = cache.type == "Unified" ? "" : (cache.type == "Data" ? " data" : " instructions");
                        card.facts.push_back(fact("L" + std::to_string(cache.level) + " cache" + kind, (cache.instances > 1 ? std::to_string(cache.instances) + " x " : "") + utils::formatBytes(cache.bytes)));
                    }
                    card.facts.push_back(fact("Virtualization", cpu.virtualization ? "Supported" : "Not reported"));
                    card.facts.push_back(fact("Clock driver", join({cpu.driver, cpu.governor}, ", ")));
                    card.facts.push_back(fact("Microcode", cpu.microcode));
                    card.chips = cpu.features;
                    return card;
                }

                FlowCard boardCard(const sysinfo::BoardInfo& board) const
                {
                    FlowCard card = makeCard(ui::Icon::Board, m_theme->warn, "Main board and firmware", join({board.boardVendor, board.boardName}));
                    card.wide = true;
                    card.facts = {fact("BIOS version", board.biosVersion), fact("BIOS date", board.biosDate), fact("BIOS vendor", board.biosVendor), fact("Board version", board.boardVersion)};
                    return card;
                }

                void addGpus(std::vector<FlowCard>& cards, const sysinfo::HardwareInfo& hardware) const
                {
                    const auto live = m_services.state.system.latest()->gpu;
                    for (const auto& gpu : hardware.gpus)
                    {
                        const auto it = std::find_if(live->devices.begin(), live->devices.end(), [&gpu](const auto& device) { return device.pciId == gpu.slot; });
                        const models::GpuInfo* now = it != live->devices.end() ? &*it : nullptr;
                        FlowCard card = makeCard(ui::Icon::Gpu, m_theme->gpu, now != nullptr && now->sleeping ? "Graphics card, powered down" : "Graphics card", gpu.name);
                        std::string memory = gpu.memoryBytes.has_value() ? utils::formatBytes(*gpu.memoryBytes) : "";
                        std::string version = gpu.driverVersion;
                        if (now != nullptr)
                        {
                            const auto megabytes = [](double value) { return utils::formatBytes(static_cast<std::uint64_t>(value * 1048576.0)); };
                            version = version.empty() ? now->driverVersion : version;
                            if (now->memoryTotalMb.has_value())
                            {
                                memory = megabytes(*now->memoryTotalMb);
                            }
                            if (now->utilizationPercent.has_value())
                            {
                                card.meters.push_back({"Load", utils::formatPercent(*now->utilizationPercent), *now->utilizationPercent / 100.0, m_theme->gpu});
                            }
                            if (now->memoryUsedMb.has_value() && now->memoryTotalMb.value_or(0.0) > 0.0)
                            {
                                card.meters.push_back({"Memory", megabytes(*now->memoryUsedMb) + " of " + memory, *now->memoryUsedMb / *now->memoryTotalMb, m_theme->gpu});
                            }
                        }
                        card.facts = {fact("Memory", memory), fact("Driver", join({gpu.driver, version}))};
                        if (now != nullptr && !now->sleeping)
                        {
                            card.facts.push_back(fact("Temperature", now->temperatureC.has_value() ? ui::formatValue(*now->temperatureC, ui::Unit::Celsius) : ""));
                            card.facts.push_back(fact("Power", now->powerW.has_value() ? watts(*now->powerW) + (now->powerLimitW.has_value() ? " of " + watts(*now->powerLimitW) : "") : ""));
                            card.facts.push_back(fact("Core clock", now->coreClockMhz.has_value() ? ui::formatValue(*now->coreClockMhz, ui::Unit::Megahertz) : ""));
                            card.facts.push_back(fact("Memory clock", now->memoryClockMhz.has_value() ? ui::formatValue(*now->memoryClockMhz, ui::Unit::Megahertz) : ""));
                        }
                        card.facts.push_back(fact("Connection", gpu.link));
                        card.facts.push_back(fact("Slot", gpu.slot));
                        cards.push_back(std::move(card));
                    }
                }

                FlowCard memoryCard(std::uint64_t total) const
                {
                    FlowCard card = makeCard(ui::Icon::Memory, m_theme->memory, "Memory", total > 0 ? utils::formatBytes(total) : "");
                    card.wide = true;
                    if (const auto live = m_services.state.system.latest()->memory; live->available)
                    {
                        card.meters.push_back({"In use", utils::formatPercent(live->usedPercent), live->usedPercent / 100.0, m_theme->memory});
                    }
                    const auto modules = m_services.facts.modules();
                    if (modules != nullptr)
                    {
                        const auto used = std::count_if(modules->begin(), modules->end(), [](const auto& module) { return !module.empty(); });
                        card.subtitle = "Memory, " + std::to_string(used) + " of " + std::to_string(modules->size()) + " slots used";
                        card.height = static_cast<float>((modules->size() + 1) / 2) * 76.0F;
                        card.draw = [modules](ui::UiContext& ctx, const ui::Rect& rect) { drawModules(ctx, rect, *modules); };
                        return card;
                    }
                    const bool busy = m_loading->load();
                    const auto failure = m_lastError->get();
                    card.action = "Read modules";
                    card.actionEnabled = !busy;
                    card.onAction = [this] { loadModules(); };
                    card.height = 28.0F;
                    card.draw = [text = busy ? std::string("Waiting for permission\xE2\x80\xA6") : (failure != nullptr ? *failure : "Slots, type and speed need administrator rights")](ui::UiContext& ctx, const ui::Rect& rect)
                    {
                        ctx.r.drawText(ui::fitText(ctx.r, text, rect.w, 12.0F), rect.x, rect.y + 2.0F, ctx.theme.textDim, 12.0F);
                    };
                    return card;
                }

                // the slots as they sit on the board
                static void drawModules(ui::UiContext& ctx, const ui::Rect& rect, const std::vector<sysinfo::MemoryModule>& modules)
                {
                    const auto& t = ctx.theme;
                    const float w = (rect.w - 10.0F) / 2.0F;
                    for (std::size_t i = 0; i < modules.size(); ++i)
                    {
                        const auto& module = modules[i];
                        const ui::Rect slot{rect.x + static_cast<float>(i % 2) * (w + 10.0F), rect.y + static_cast<float>(i / 2) * 76.0F, w, 68.0F};
                        ctx.r.fillRoundRect(slot, t.radiusSmall, t.inset);
                        ctx.r.strokeRoundRect(slot, t.radiusSmall, module.empty() ? t.borderSoft : ui::withAlpha(t.memory, 110));
                        const float inner = w - 24.0F;
                        ctx.r.drawText(ui::fitText(ctx.r, module.locator.empty() ? "Module" : module.locator, inner, 11.0F), slot.x + 12.0F, slot.y + 9.0F, t.textFaint, 11.0F);
                        if (module.empty())
                        {
                            ctx.r.drawText("Empty", slot.x + 12.0F, slot.y + 26.0F, t.textFaint, 13.0F);
                            continue;
                        }
                        ctx.r.drawText(ui::fitText(ctx.r, join({module.size, module.type}), inner, 13.0F), slot.x + 12.0F, slot.y + 26.0F, t.text, 13.0F);
                        const std::string detail = join({module.configuredSpeed.empty() ? module.speed : module.configuredSpeed, module.manufacturer, module.partNumber});
                        const std::string fitted = ui::fitText(ctx.r, detail, inner, 11.0F);
                        ctx.r.drawText(fitted, slot.x + 12.0F, slot.y + 46.0F, t.textDim, 11.0F);
                        if (fitted != detail && ctx.hovered(slot))
                        {
                            ctx.setTooltip(detail);
                        }
                    }
                }

                void loadModules() const
                {
                    if (m_loading->exchange(true))
                    {
                        return;
                    }
                    m_services.privileged.post([loading = m_loading, failure = m_lastError, facts = m_services.facts, wake = m_services.wake, quitting = m_services.quitting]
                    {
                        const auto result = runHelper({"memory"}, quitting.get());
                        auto modules = sysinfo::parseMemoryModules(result.output);
                        if (result.ok && !modules.empty())
                        {
                            facts.setModules(std::move(modules));
                        }
                        else if (!result.ok)
                        {
                            failure->set(result.message);
                        }
                        else
                        {
                            failure->set(result.output.find("dmidecode is not installed") != std::string::npos ? "Install the package dmidecode to see the modules" : "The firmware does not describe the modules");
                        }
                        *loading = false;
                        wake();
                    });
                }

                FlowCard batteryCard(const sysinfo::Battery& battery) const
                {
                    const std::string status = battery.status == "Unknown" ? "" : battery.status;
                    FlowCard card = makeCard(ui::Icon::Battery, m_theme->good, join({battery.peripheral ? "Battery of a device" : "Battery", status}, ", "), join({battery.vendor, battery.model.empty() ? battery.name : battery.model}));
                    card.wide = true;
                    if (battery.chargePercent.has_value())
                    {
                        card.meters.push_back({"Charge", utils::formatPercent(*battery.chargePercent, 0), *battery.chargePercent / 100.0, *battery.chargePercent < 15.0 ? m_theme->crit : m_theme->good});
                    }
                    if (battery.peripheral)
                    {
                        return card;
                    }
                    if (battery.healthPercent.has_value())
                    {
                        card.meters.push_back({"Health", utils::formatPercent(*battery.healthPercent, 0), *battery.healthPercent / 100.0, *battery.healthPercent < 60.0 ? m_theme->warn : m_theme->accent});
                    }
                    card.facts = {
                        fact("Capacity now", battery.energyFullWh.has_value() ? wattHours(*battery.energyFullWh) : ""), fact("Capacity when new", battery.energyDesignWh.has_value() ? wattHours(*battery.energyDesignWh) : ""),
                        fact("Charge cycles", battery.cycles.has_value() ? std::to_string(*battery.cycles) : ""), fact("Power", battery.powerW.has_value() ? watts(*battery.powerW) : ""),
                        fact("Chemistry", battery.technology == "Unknown" ? "" : battery.technology),
                    };
                    return card;
                }

                struct Device
                {
                    std::string name;
                    std::string detail;
                    std::string driver;
                };

                // one or two columns of devices with the driver as a label
                static void drawDevices(ui::UiContext& ctx, const ui::Rect& rect, const std::vector<Device>& devices)
                {
                    const auto& t = ctx.theme;
                    const std::size_t columns = deviceColumns(rect.w);
                    const float w = (rect.w - 24.0F * static_cast<float>(columns - 1)) / static_cast<float>(columns);
                    for (std::size_t i = 0; i < devices.size(); ++i)
                    {
                        const auto& device = devices[i];
                        const ui::Rect line{rect.x + static_cast<float>(i % columns) * (w + 24.0F), rect.y + static_cast<float>(i / columns) * kLine, w, kLine};
                        if (i >= columns)
                        {
                            ctx.r.fillRect(ui::Rect{line.x, line.y, line.w, 1.0F}, t.borderSoft);
                        }
                        const std::string driver = ui::fitText(ctx.r, device.driver.empty() ? "no driver" : device.driver, w * 0.35F, 11.0F);
                        const float pill = ui::pillWidth(ctx.r, driver, 20.0F);
                        ui::drawPill(ctx.r, line.right() - pill, line.y + 12.0F, 20.0F, driver, device.driver.empty() ? t.textFaint : t.textDim, t.panelAlt);
                        const std::string name = ui::fitText(ctx.r, device.name, w - pill - 14.0F, 12.0F);
                        ctx.r.drawText(name, line.x, line.y + 7.0F, t.text, 12.0F);
                        ctx.r.drawText(ui::fitText(ctx.r, device.detail, w - pill - 14.0F, 11.0F), line.x, line.y + 24.0F, t.textFaint, 11.0F);
                        if (name != device.name && ctx.hovered(line))
                        {
                            ctx.setTooltip(device.name);
                        }
                    }
                }

                static std::size_t deviceColumns(float width) { return width >= 700.0F ? 2 : 1; }

                // the card does not know its width yet, so the height is decided by the width of the page
                FlowCard deviceCard(ui::Icon icon, const ui::Color& color, const std::string& kind, std::vector<Device> devices, std::size_t total, bool& showAll) const
                {
                    FlowCard card = makeCard(icon, color, "Connected devices", kind);
                    card.wide = true;
                    if (devices.size() < total || showAll)
                    {
                        card.action = showAll ? "Show less" : "Show all " + std::to_string(total);
                        card.onAction = [&showAll] { showAll = !showAll; };
                    }
                    const std::size_t columns = deviceColumns(m_width - 50.0F);
                    card.height = std::max(1.0F, static_cast<float>((devices.size() + columns - 1) / columns)) * kLine;
                    card.draw = [devices = std::move(devices)](ui::UiContext& ctx, const ui::Rect& rect)
                    {
                        if (devices.empty())
                        {
                            ctx.r.drawText("None found", rect.x, rect.y + 10.0F, ctx.theme.textFaint, 12.0F);
                        }
                        drawDevices(ctx, rect, devices);
                    };
                    return card;
                }

                FlowCard pciCard(const std::shared_ptr<const sysinfo::HardwareInfo>& hardware)
                {
                    std::vector<Device> devices;
                    for (const auto& device : hardware->pci)
                    {
                        // bridges, bus controllers and similar parts of the chipset only on request
                        const std::uint32_t kind = device.classId >> 16;
                        const bool interesting = (kind >= 0x01 && kind <= 0x04) || kind == 0x0D;
                        if (interesting || m_allPci)
                        {
                            devices.push_back({device.vendor + " " + device.device, device.className + "  \xE2\x80\xA2  " + device.slot, device.driver});
                        }
                    }
                    FlowCard card = deviceCard(ui::Icon::Board, m_theme->accent, "PCI", std::move(devices), hardware->pci.size(), m_allPci);
                    if (!hardware->idDatabase)
                    {
                        card.subtitle = "Install the package hwdata to see the names of the devices";
                    }
                    return card;
                }

                FlowCard usbCard(const std::shared_ptr<const sysinfo::HardwareInfo>& hardware)
                {
                    std::vector<Device> devices;
                    for (const auto& device : hardware->usb)
                    {
                        if (!device.hub || m_allUsb)
                        {
                            char ids[24];
                            std::snprintf(ids, sizeof(ids), "%04x:%04x", device.vendorId, device.productId);
                            devices.push_back({device.vendor + " " + device.product, join({"Port " + device.port, ids, device.speed}, "  \xE2\x80\xA2  "), device.driver});
                        }
                    }
                    return deviceCard(ui::Icon::Usb, m_theme->gpu, "USB", std::move(devices), hardware->usb.size(), m_allUsb);
                }

                static constexpr float kLine = 46.0F;
                float m_width = 0.0F; // of the page
                bool m_allPci = false;
                bool m_allUsb = false;
                const ui::Theme* m_theme = nullptr; // valid while rendering
                ui::ScrollState m_scroll;
                std::shared_ptr<std::atomic<bool>> m_loading = std::make_shared<std::atomic<bool>>(false);
                std::shared_ptr<AsyncValue<std::string>> m_lastError = std::make_shared<AsyncValue<std::string>>();
        };
    }

    std::unique_ptr<Page> makeHardwarePage(Services& services)
    {
        return std::make_unique<HardwarePage>(services);
    }
}
