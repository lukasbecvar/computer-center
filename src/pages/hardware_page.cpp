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
                    const auto hardware = m_services.facts.hardware();
                    if (hardware == nullptr)
                    {
                        ui::drawMessage(ctx.r, rect, "Reading hardware\xE2\x80\xA6", {}, t);
                        return;
                    }
                    m_theme = &t;
                    std::vector<FlowCard> cards;
                    cards.push_back(cpuCard(hardware->cpu));
                    cards.push_back(boardCard(hardware->board));
                    addGpus(cards, *hardware);
                    cards.push_back(memoryCard(hardware->memoryBytes));
                    if (const auto batteries = m_services.facts.batteries(); batteries != nullptr)
                    {
                        for (const auto& battery : *batteries)
                        {
                            cards.push_back(batteryCard(battery));
                        }
                    }
                    cards.push_back(pciCard(hardware));
                    cards.push_back(usbCard(hardware));
                    cardFlow(ctx, rect, cards, m_scroll);
                }

            private:
                ui::KeyValue row(std::string key, std::string value, bool strong = true) const
                {
                    const bool missing = value.empty();
                    return {std::move(key), missing ? "N/A" : std::move(value), missing ? m_theme->textFaint : (strong ? m_theme->text : m_theme->textDim)};
                }

                FlowCard cpuCard(const sysinfo::CpuInfo& cpu) const
                {
                    std::string clocks;
                    if (cpu.maxMhz.has_value())
                    {
                        clocks = (cpu.minMhz.has_value() ? ui::formatValue(*cpu.minMhz, ui::Unit::Megahertz) + " to " : "") + ui::formatValue(*cpu.maxMhz, ui::Unit::Megahertz);
                    }
                    FlowCard card{"Processor", {}};
                    card.rows.push_back(row("Model", cpu.model));
                    const std::string cores = cpu.cores > 0 ? std::to_string(cpu.cores) : "N/A";
                    const std::string sockets = cpu.sockets > 1 ? "  in " + std::to_string(cpu.sockets) + " sockets" : "";
                    card.rows.push_back(row("Cores / threads", cpu.threads > 0 ? cores + " / " + std::to_string(cpu.threads) + sockets : ""));
                    card.rows.push_back(row("Clock range", clocks));
                    for (const auto& cache : cpu.caches)
                    {
                        const std::string kind = cache.type == "Unified" ? "" : (cache.type == "Data" ? " data" : " instructions");
                        card.rows.push_back(row("Cache L" + std::to_string(cache.level) + kind, (cache.instances > 1 ? std::to_string(cache.instances) + " x " : "") + utils::formatBytes(cache.bytes)));
                    }
                    std::string features;
                    for (const auto& feature : cpu.features)
                    {
                        features += (features.empty() ? "" : ", ") + feature;
                    }
                    card.rows.push_back(row("Instruction sets", features, false));
                    card.rows.push_back(row("Virtualization", cpu.virtualization ? "Supported" : "Not reported", false));
                    card.rows.push_back(row("Clock driver", join({cpu.driver, cpu.governor}, ", "), false));
                    card.rows.push_back(row("Microcode", cpu.microcode, false));
                    return card;
                }

                FlowCard boardCard(const sysinfo::BoardInfo& board) const
                {
                    FlowCard card{"Computer", {}};
                    card.rows = {
                        row("Manufacturer", board.systemVendor), row("Model", join({board.systemName, board.systemVersion}, ", ")), row("Type", board.chassis), row("Board", join({board.boardVendor, board.boardName})),
                        row("Board version", board.boardVersion, false), row("BIOS vendor", board.biosVendor, false), row("BIOS version", board.biosVersion), row("BIOS date", board.biosDate, false),
                    };
                    return card;
                }

                void addGpus(std::vector<FlowCard>& cards, const sysinfo::HardwareInfo& hardware) const
                {
                    const auto live = m_services.state.system.latest()->gpu;
                    if (hardware.gpus.empty())
                    {
                        cards.push_back(FlowCard{"Graphics card", {row("Name", "")}});
                    }
                    for (const auto& gpu : hardware.gpus)
                    {
                        const auto it = std::find_if(live->devices.begin(), live->devices.end(), [&gpu](const auto& device) { return device.pciId == gpu.slot; });
                        const models::GpuInfo* now = it != live->devices.end() ? &*it : nullptr;
                        std::string memory = gpu.memoryBytes.has_value() ? utils::formatBytes(*gpu.memoryBytes) : "";
                        if (now != nullptr && now->memoryTotalMb.has_value())
                        {
                            memory = utils::formatBytes(static_cast<std::uint64_t>(*now->memoryTotalMb * 1048576.0));
                        }
                        std::string version = gpu.driverVersion;
                        if (version.empty() && now != nullptr)
                        {
                            version = now->driverVersion;
                        }
                        FlowCard card{"Graphics card", {row("Name", gpu.name), row("Memory", memory), row("Driver", join({gpu.driver, version})), row("Slot", join({gpu.slot, gpu.link}, ", "), false)}};
                        if (now != nullptr && now->sleeping)
                        {
                            card.rows.push_back(row("State", "Powered down"));
                        }
                        else if (now != nullptr)
                        {
                            card.rows.push_back(row("Load", now->utilizationPercent.has_value() ? utils::formatPercent(*now->utilizationPercent) : ""));
                            card.rows.push_back(row("Temperature", now->temperatureC.has_value() ? ui::formatValue(*now->temperatureC, ui::Unit::Celsius) : ""));
                            card.rows.push_back(row("Power", now->powerW.has_value() ? watts(*now->powerW) + (now->powerLimitW.has_value() ? " of " + watts(*now->powerLimitW) : "") : ""));
                            const std::string memoryClock = now->memoryClockMhz.has_value() ? " / " + ui::formatValue(*now->memoryClockMhz, ui::Unit::Megahertz) : "";
                            card.rows.push_back(row("Clock core / memory", now->coreClockMhz.has_value() ? ui::formatValue(*now->coreClockMhz, ui::Unit::Megahertz) + memoryClock : "", false));
                        }
                        cards.push_back(std::move(card));
                    }
                }

                FlowCard memoryCard(std::uint64_t total) const
                {
                    FlowCard card{"Memory", {}};
                    const auto modules = m_services.facts.modules();
                    if (modules != nullptr)
                    {
                        card.rows.push_back(row("Usable by the system", total > 0 ? utils::formatBytes(total) : ""));
                        const auto used = std::count_if(modules->begin(), modules->end(), [](const auto& module) { return !module.empty(); });
                        card.rows.push_back(row("Slots", std::to_string(used) + " of " + std::to_string(modules->size()) + " used"));
                        for (const auto& module : *modules)
                        {
                            const std::string slot = module.locator.empty() ? "Module" : module.locator;
                            if (module.empty())
                            {
                                card.rows.push_back({slot, "Empty", m_theme->textFaint});
                                continue;
                            }
                            card.rows.push_back(row(slot, join({module.size, module.type, module.configuredSpeed.empty() ? module.speed : module.configuredSpeed})));
                            card.rows.push_back(row("    Maker", join({module.manufacturer, module.partNumber}), false));
                        }
                        return card;
                    }
                    card.height = 96.0F;
                    card.draw = [this, total](ui::UiContext& ctx, const ui::Rect& rect)
                    {
                        const auto& t = ctx.theme;
                        ui::drawKeyValueRows(ctx, rect, {row("Usable by the system", total > 0 ? utils::formatBytes(total) : "")});
                        const bool busy = m_loading->load();
                        const std::string text = busy ? "Waiting for permission\xE2\x80\xA6" : (m_lastError->get() != nullptr ? *m_lastError->get() : "Slots, type and speed need administrator rights");
                        ctx.r.drawText(ui::fitText(ctx.r, text, rect.w - 130.0F, 12.0F), rect.x, rect.y + 52.0F, t.textDim, 12.0F);
                        ui::button(ctx, ui::Rect{rect.right() - 118.0F, rect.y + 44.0F, 118.0F, 30.0F}, "Read modules", ui::ButtonKind::Secondary, [this] { loadModules(); }, 12.0F, !busy);
                    };
                    return card;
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
                    FlowCard card{battery.peripheral ? "Battery of a device" : "Battery", {}};
                    card.rows.push_back(row("Name", join({battery.vendor, battery.model.empty() ? battery.name : battery.model})));
                    card.rows.push_back(row("Charge", battery.chargePercent.has_value() ? utils::formatPercent(*battery.chargePercent, 0) + (battery.status.empty() || battery.status == "Unknown" ? "" : ", " + battery.status) : battery.status));
                    if (battery.peripheral)
                    {
                        return card;
                    }
                    ui::KeyValue health = row("Health", battery.healthPercent.has_value() ? utils::formatPercent(*battery.healthPercent, 0) : "");
                    if (battery.healthPercent.value_or(100.0) < 60.0)
                    {
                        health.color = m_theme->warn;
                    }
                    card.rows.push_back(health);
                    card.rows.push_back(row("Capacity now / new", battery.energyFullWh.has_value() && battery.energyDesignWh.has_value() ? wattHours(*battery.energyFullWh) + " / " + wattHours(*battery.energyDesignWh) : ""));
                    card.rows.push_back(row("Charge cycles", battery.cycles.has_value() ? std::to_string(*battery.cycles) : ""));
                    card.rows.push_back(row("Power", battery.powerW.has_value() ? watts(*battery.powerW) : ""));
                    card.rows.push_back(row("Chemistry", battery.technology == "Unknown" ? "" : battery.technology, false));
                    return card;
                }

                static constexpr float kLine = 40.0F;

                static void deviceLine(ui::UiContext& ctx, const ui::Rect& rect, std::size_t index, const std::string& name, const std::string& detail, const std::string& right)
                {
                    const auto& t = ctx.theme;
                    const float y = rect.y + static_cast<float>(index) * kLine;
                    if (index > 0)
                    {
                        ctx.r.fillRect(ui::Rect{rect.x, y, rect.w, 1.0F}, t.borderSoft);
                    }
                    const std::string driver = ui::fitText(ctx.r, right, rect.w * 0.35F, 12.0F);
                    ui::drawTextRight(ctx.r, rect.right(), y + 12.0F, driver, right == "No driver" ? t.textFaint : t.textDim, 12.0F);
                    const float w = rect.w - ctx.r.textWidth(driver, 12.0F) - 16.0F;
                    ctx.r.drawText(ui::fitText(ctx.r, name, w, 12.0F), rect.x, y + 5.0F, t.text, 12.0F);
                    ctx.r.drawText(ui::fitText(ctx.r, detail, w, 11.0F), rect.x, y + 21.0F, t.textFaint, 11.0F);
                }

                FlowCard pciCard(const std::shared_ptr<const sysinfo::HardwareInfo>& hardware) const
                {
                    FlowCard card{"PCI devices  " + std::to_string(hardware->pci.size()), {}};
                    card.wide = true;
                    card.height = std::max(1.0F, static_cast<float>(hardware->pci.size())) * kLine + (hardware->idDatabase ? 0.0F : 26.0F);
                    card.draw = [hardware](ui::UiContext& ctx, const ui::Rect& rect)
                    {
                        ui::Rect list = rect;
                        if (!hardware->idDatabase)
                        {
                            ctx.r.drawText("Install the package hwdata to see the names of the devices", rect.x, rect.y + 2.0F, ctx.theme.warn, 12.0F);
                            list.y += 26.0F;
                        }
                        if (hardware->pci.empty())
                        {
                            ctx.r.drawText("N/A", list.x, list.y + 10.0F, ctx.theme.textFaint, 12.0F);
                        }
                        for (std::size_t i = 0; i < hardware->pci.size(); ++i)
                        {
                            const auto& device = hardware->pci[i];
                            deviceLine(ctx, list, i, device.vendor + " " + device.device, device.slot + "  " + device.className, device.driver.empty() ? "No driver" : device.driver);
                        }
                    };
                    return card;
                }

                FlowCard usbCard(const std::shared_ptr<const sysinfo::HardwareInfo>& hardware) const
                {
                    FlowCard card{"USB devices  " + std::to_string(hardware->usb.size()), {}};
                    card.wide = true;
                    card.height = std::max(1.0F, static_cast<float>(hardware->usb.size())) * kLine;
                    card.draw = [hardware](ui::UiContext& ctx, const ui::Rect& rect)
                    {
                        if (hardware->usb.empty())
                        {
                            ctx.r.drawText("N/A", rect.x, rect.y + 10.0F, ctx.theme.textFaint, 12.0F);
                        }
                        for (std::size_t i = 0; i < hardware->usb.size(); ++i)
                        {
                            const auto& device = hardware->usb[i];
                            char ids[24];
                            std::snprintf(ids, sizeof(ids), "%04x:%04x", device.vendorId, device.productId);
                            deviceLine(ctx, rect, i, device.vendor + " " + device.product, join({"Port " + device.port, ids, device.speed}, "  "), device.driver.empty() ? "No driver" : device.driver);
                        }
                    };
                    return card;
                }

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
