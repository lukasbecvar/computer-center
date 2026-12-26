#include "pages/page.hpp"
#include "pages/services.hpp"
#include "ui/components.hpp"
#include "ui/icons.hpp"
#include "utils/format.hpp"
#include <algorithm>
#include <cstdio>

namespace computer_center::pages
{
    namespace
    {
        constexpr float kGap = 14.0F;
        constexpr float kChart = 270.0F;
        constexpr float kCard = 146.0F;

        std::string speedText(int megabits)
        {
            char text[32];
            std::snprintf(text, sizeof(text), megabits >= 1000 ? "%.3g Gbit/s" : "%.0f Mbit/s", megabits >= 1000 ? megabits / 1000.0 : static_cast<double>(megabits));
            return text;
        }

        class NetworkPage final : public Page
        {
            public:
                using Page::Page;
                const char* id() const override { return "network"; }
                const char* title() const override { return "Network"; }
                bool hasCharts() const override { return true; }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    const auto network = m_services.state.system.latest()->network;
                    const auto active = std::count_if(network->interfaces.begin(), network->interfaces.end(), [](const auto& item) { return physical(item) && item.up; });
                    return {{std::to_string(active) + (active == 1 ? " active interface" : " active interfaces"), t.textDim}};
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    m_services.facts.refreshLinksAfter(std::chrono::seconds(5));
                    const auto network = m_services.state.system.latest()->network;
                    const auto links = m_services.facts.links();

                    std::vector<const models::NetInterface*> shown;
                    std::size_t hidden = 0;
                    const models::NetInterface* selected = nullptr;
                    for (const auto& interface : network->interfaces)
                    {
                        const bool wanted = physical(interface) || (m_showVirtual && !interface.loopback);
                        hidden += !physical(interface) && !interface.loopback ? 1 : 0;
                        if (wanted)
                        {
                            shown.push_back(&interface);
                            selected = interface.name == m_selected ? &interface : selected;
                        }
                    }
                    // connected ones first
                    std::stable_sort(shown.begin(), shown.end(), [](const auto* a, const auto* b) { return a->up > b->up; });

                    const std::size_t columns = rect.w >= 760.0F ? 2 : 1;
                    const auto rows = (shown.size() + columns - 1) / columns;
                    const float content = kChart + kGap + 40.0F + static_cast<float>(std::max<std::size_t>(rows, 1)) * (kCard + kGap) - kGap;
                    const float width = ctx.beginScroll(rect, content, m_scroll);
                    float y = rect.y - m_scroll.offset;
                    const bool side = width >= 760.0F;
                    const float factsW = 270.0F;
                    chart(ctx, ui::Rect{rect.x, y, width - (side ? factsW + kGap : 0.0F), kChart}, *network, selected);
                    if (side)
                    {
                        ui::keyValueCard(ctx, ui::Rect{rect.x + width - factsW, y, factsW, kChart}, selected != nullptr ? selected->name : "All interfaces", facts(*network, selected, ctx.theme));
                    }
                    y += kChart + kGap;

                    ctx.r.drawText("Interfaces", rect.x + 2.0F, y + 9.0F, ctx.theme.text, 13.0F);
                    ctx.r.drawText("Click one to see only its traffic", rect.x + 2.0F + ctx.r.textWidth("Interfaces", 13.0F) + 14.0F, y + 10.0F, ctx.theme.textFaint, 11.0F);
                    if (hidden > 0)
                    {
                        const std::string label = m_showVirtual ? "Hide virtual" : "Show virtual (" + std::to_string(hidden) + ")";
                        const float w = ctx.r.textWidth(label, 12.0F) + 24.0F;
                        ui::button(ctx, ui::Rect{rect.x + width - w, y + 2.0F, w, 28.0F}, label, ui::ButtonKind::Secondary, [this] { m_showVirtual = !m_showVirtual; }, 12.0F);
                    }
                    y += 40.0F;
                    if (shown.empty())
                    {
                        ui::drawMessage(ctx.r, ui::Rect{rect.x, y, width, kCard}, "No network interface found", {}, ctx.theme);
                    }
                    const float w = (width - kGap * static_cast<float>(columns - 1)) / static_cast<float>(columns);
                    for (std::size_t i = 0; i < shown.size(); ++i)
                    {
                        const ui::Rect card{rect.x + static_cast<float>(i % columns) * (w + kGap), y + static_cast<float>(i / columns) * (kCard + kGap), w, kCard};
                        const auto link = links != nullptr ? links->find(shown[i]->name) : decltype(links->end()){};
                        interfaceCard(ctx, card, *shown[i], links != nullptr && link != links->end() ? &link->second : nullptr);
                    }
                    ctx.endScroll();
                }

            private:
                static bool physical(const models::NetInterface& interface) { return !interface.loopback && !interface.virtualDevice; }

                void chart(ui::UiContext& ctx, const ui::Rect& rect, const models::NetworkSnapshot& network, const models::NetInterface* selected) const
                {
                    const auto& t = ctx.theme;
                    ui::drawPanel(ctx.r, rect, t);
                    double rx = 0.0;
                    double tx = 0.0;
                    for (const auto& interface : network.interfaces)
                    {
                        if (selected != nullptr ? &interface == selected : physical(interface))
                        {
                            rx += interface.rxRate;
                            tx += interface.txRate;
                        }
                    }
                    const auto value = [&](float x, const char* mark, const char* name, double rate, const ui::Color& color)
                    {
                        ctx.r.drawText(mark, x, rect.y + 17.0F, color, 20.0F);
                        ctx.r.drawText(utils::formatRate(rate), x + 24.0F, rect.y + 17.0F, t.text, 20.0F);
                        ctx.r.drawText(name, x + 24.0F, rect.y + 44.0F, t.textDim, 11.0F);
                    };
                    value(rect.x + 18.0F, "\xE2\x86\x93", "Download", rx, t.read);
                    value(rect.x + 198.0F, "\xE2\x86\x91", "Upload", tx, t.write);
                    const std::string key = selected != nullptr ? "network." + selected->name : "network";
                    ui::ChartOptions options;
                    options.unit = ui::Unit::BytesPerSecond;
                    options.windowSec = m_services.windowSeconds();
                    options.fixedMin = 0.0;
                    options.minSpan = 100.0 * 1024.0;
                    ui::drawTimeSeriesChart(ctx, ui::Rect{rect.x + 10.0F, rect.y + 68.0F, rect.w - 24.0F, rect.h - 78.0F},
                        {{"Download", t.read, m_services.history(key + ".rx")}, {"Upload", t.write, m_services.history(key + ".tx"), false}}, options);
                }

                static std::vector<ui::KeyValue> facts(const models::NetworkSnapshot& network, const models::NetInterface* selected, const ui::Theme& t)
                {
                    double rxPackets = 0.0;
                    double txPackets = 0.0;
                    models::NetCounters sum;
                    for (const auto& interface : network.interfaces)
                    {
                        if (selected != nullptr ? &interface == selected : physical(interface))
                        {
                            rxPackets += interface.rxPps;
                            txPackets += interface.txPps;
                            sum.rxBytes += interface.counters.rxBytes;
                            sum.txBytes += interface.counters.txBytes;
                            sum.rxErrors += interface.counters.rxErrors + interface.counters.txErrors;
                            sum.rxDropped += interface.counters.rxDropped + interface.counters.txDropped;
                        }
                    }
                    return {
                        {"Downloaded", utils::formatBytes(sum.rxBytes), t.text},
                        {"Uploaded", utils::formatBytes(sum.txBytes), t.text},
                        {"Packets in", utils::formatCount(rxPackets) + "/s", t.text},
                        {"Packets out", utils::formatCount(txPackets) + "/s", t.text},
                        {"Errors", utils::formatCount(static_cast<double>(sum.rxErrors)), sum.rxErrors > 0 ? t.warn : t.textDim},
                        {"Dropped packets", utils::formatCount(static_cast<double>(sum.rxDropped)), t.textDim},
                    };
                }

                void interfaceCard(ui::UiContext& ctx, const ui::Rect& card, const models::NetInterface& interface, const sysinfo::NetworkLink* link)
                {
                    ui::Renderer& r = ctx.r;
                    const auto& t = ctx.theme;
                    const bool selected = interface.name == m_selected;
                    ui::drawPanel(r, card, t, ctx.hovered(card));
                    if (selected)
                    {
                        r.strokeRoundRect(card, t.radius, ui::withAlpha(t.accent, 170), 1.3F);
                    }
                    ctx.addHit(card, [this, name = interface.name](const ui::MouseClick&) { m_selected = m_selected == name ? "" : name; });
                    ui::drawIconTile(r, ui::Rect{card.x + 16.0F, card.y + 14.0F, 38.0F, 38.0F}, ui::Icon::Globe, interface.up ? t.accent : t.muted);
                    const std::string state = interface.up ? "Connected" : "Not connected";
                    const ui::Color color = interface.up ? t.good : t.muted;
                    const float pill = ui::pillWidth(r, state, 20.0F, 11.0F, true);
                    ui::drawPill(r, card.right() - 16.0F - pill, card.y + 16.0F, 20.0F, state, color, ui::withAlpha(color, 26), 11.0F, true);
                    const float x = card.x + 66.0F;
                    const float w = card.right() - 16.0F - pill - 12.0F - x;
                    r.drawText(ui::fitText(r, interface.name, w, 15.0F), x, card.y + 14.0F, t.text, 15.0F);
                    std::string kind = link != nullptr ? link->kind : "";
                    if (link != nullptr && link->speedMbit > 0)
                    {
                        kind += "  \xE2\x80\xA2  " + speedText(link->speedMbit);
                    }
                    r.drawText(ui::fitText(r, kind, w, 11.0F), x, card.y + 36.0F, t.textDim, 11.0F);

                    const float half = (card.w - 32.0F) / 2.0F;
                    const auto rate = [&](float left, const char* mark, double value, std::uint64_t total, const ui::Color& tint)
                    {
                        r.drawText(mark, left, card.y + 64.0F, tint, 13.0F);
                        const std::string text = utils::formatRate(value);
                        r.drawText(text, left + 18.0F, card.y + 64.0F, t.text, 13.0F);
                        r.drawText(ui::fitText(r, utils::formatBytes(total) + " total", half - 34.0F - r.textWidth(text, 13.0F), 11.0F), left + 28.0F + r.textWidth(text, 13.0F), card.y + 66.0F, t.textFaint, 11.0F);
                    };
                    rate(card.x + 16.0F, "\xE2\x86\x93", interface.rxRate, interface.counters.rxBytes, t.read);
                    rate(card.x + 16.0F + half, "\xE2\x86\x91", interface.txRate, interface.counters.txBytes, t.write);
                    r.fillRect(ui::Rect{card.x + 16.0F, card.y + 90.0F, card.w - 32.0F, 1.0F}, t.borderSoft);

                    std::string addresses;
                    std::string mac;
                    if (link != nullptr)
                    {
                        mac = link->mac;
                        for (const auto& address : link->addresses)
                        {
                            addresses += (addresses.empty() ? "" : ",  ") + address;
                        }
                    }
                    const std::string fitted = ui::fitText(r, addresses.empty() ? "No address" : addresses, card.w - 32.0F, 12.0F);
                    r.drawText(fitted, card.x + 16.0F, card.y + 99.0F, addresses.empty() ? t.textFaint : t.text, 12.0F);
                    r.drawText(mac.empty() ? "" : "MAC  " + mac, card.x + 16.0F, card.y + 119.0F, t.textFaint, 11.0F);
                    if (!addresses.empty() && fitted != addresses && ctx.hovered(ui::Rect{card.x, card.y + 92.0F, card.w, 24.0F}))
                    {
                        std::string lines;
                        for (const auto& address : link->addresses)
                        {
                            lines += (lines.empty() ? "" : "\n") + address;
                        }
                        ctx.setTooltip(lines);
                    }
                }

                std::string m_selected; // empty = all physical interfaces together
                bool m_showVirtual = false;
                ui::ScrollState m_scroll;
        };
    }

    std::unique_ptr<Page> makeNetworkPage(Services& services)
    {
        return std::make_unique<NetworkPage>(services);
    }
}
