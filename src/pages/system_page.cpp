#include "pages/card_flow.hpp"
#include "pages/page.hpp"
#include "pages/services.hpp"
#include "utils/format.hpp"
#include <algorithm>
#include <ctime>
#include <iterator>
#include <sstream>

namespace computer_center::pages
{
    namespace
    {
        std::vector<std::string> words(const std::string& text)
        {
            std::istringstream stream(text);
            return {std::istream_iterator<std::string>(stream), std::istream_iterator<std::string>()};
        }

        class SystemPage final : public Page
        {
            public:
                using Page::Page;
                const char* id() const override { return "system"; }
                const char* title() const override { return "System"; }
                void onShow() override { m_services.facts.refreshOs(); }
                void onRefresh() override { m_services.facts.refreshOs(); }

                ui::TextParts summary(const ui::Theme& t) const override
                {
                    const auto os = m_services.facts.os();
                    return os != nullptr ? ui::TextParts{{os->hostname, t.textDim}} : ui::TextParts{};
                }

                std::vector<HeaderAction> actions() override
                {
                    return {{"Copy report", [this] { copyReport(); }, m_services.facts.os() != nullptr}};
                }

                void render(ui::UiContext& ctx, const ui::Rect& rect) override
                {
                    const auto& t = ctx.theme;
                    const auto os = m_services.facts.os();
                    if (os == nullptr)
                    {
                        ui::drawMessage(ctx.r, rect, "Reading system information\xE2\x80\xA6", {}, t);
                        return;
                    }
                    const auto fact = [&t](std::string label, const std::string& value, bool wide = false) -> Fact { return {std::move(label), value.empty() ? "N/A" : value, value.empty() ? t.textFaint : t.text, wide}; };
                    std::string boot;
                    if (os->bootTime > 0)
                    {
                        const auto time = static_cast<std::time_t>(os->bootTime);
                        std::tm local{};
                        char text[48];
                        if (::localtime_r(&time, &local) != nullptr && std::strftime(text, sizeof(text), "%Y-%m-%d %H:%M", &local) > 0)
                        {
                            boot = text;
                        }
                    }
                    const std::string secureBoot = os->secureBoot.has_value() ? (*os->secureBoot ? "On" : "Off") : "";
                    const auto makeCard = [](ui::Icon icon, const ui::Color& color, std::string subtitle, const std::string& title)
                    {
                        FlowCard card;
                        card.icon = icon;
                        card.color = color;
                        card.title = title.empty() ? "N/A" : title;
                        card.subtitle = std::move(subtitle);
                        return card;
                    };
                    const std::string session = os->desktop + (os->session.empty() ? "" : (os->desktop.empty() ? "" : " on ") + os->session);

                    FlowCard overview = makeCard(ui::Icon::System, t.accent, os->hostname + (session.empty() ? "" : "  \xE2\x80\xA2  " + session), os->distro);
                    overview.hero = true;
                    overview.wide = true;
                    overview.tiles = {fact("Uptime", utils::formatUptime(m_services.state.system.latest()->uptimeSeconds)), fact("Installed packages", os->packages), fact("Architecture", os->architecture), fact("Secure Boot", secureBoot)};
                    if (os->secureBoot.value_or(false))
                    {
                        overview.tiles.back().color = t.good;
                    }

                    FlowCard kernel = makeCard(ui::Icon::Kernel, t.gpu, "Linux kernel", os->kernel);
                    kernel.facts = {fact("Loaded modules", os->modules > 0 ? std::to_string(os->modules) : ""), fact("Service manager", os->init)};
                    FlowCard start = makeCard(ui::Icon::Power, t.good, "Last start", boot);
                    start.facts = {fact("Firmware", os->firmware)};
                    FlowCard desktop = makeCard(ui::Icon::Desktop, t.accent, "Desktop", os->desktop);
                    desktop.facts = {fact("Display server", os->session), fact("Shell", os->shell)};
                    FlowCard region = makeCard(ui::Icon::Globe, t.warn, "Language and time", os->locale);
                    region.facts = {fact("Time zone", os->timezone), fact("Host name", os->hostname)};
                    FlowCard parameters = makeCard(ui::Icon::Parameters, t.textDim, "Linux kernel", "Build and start parameters");
                    parameters.wide = true;
                    parameters.facts = {fact("Build", os->kernelBuild, true)};
                    parameters.chips = words(os->kernelParameters);
                    const std::vector<FlowCard> cards = {overview, kernel, desktop, start, region, parameters};
                    cardFlow(ctx, rect, cards, m_scroll);
                }

            private:
                void copyReport() const
                {
                    const auto os = m_services.facts.os();
                    const auto hardware = m_services.facts.hardware();
                    if (os == nullptr || hardware == nullptr)
                    {
                        return;
                    }
                    std::vector<std::pair<std::string, std::string>> disks;
                    if (const auto list = m_services.facts.disks(); list != nullptr)
                    {
                        for (const auto& disk : *list)
                        {
                            disks.emplace_back(disk.name, disk.model + ", " + storage::diskKind(disk) + ", " + utils::formatBytes(disk.sizeBytes));
                        }
                    }
                    const auto modules = m_services.facts.modules();
                    const std::string report = sysinfo::buildReport(*os, *hardware, modules != nullptr ? *modules : std::vector<sysinfo::MemoryModule>{}, disks, m_services.state.system.latest()->uptimeSeconds);
                    m_services.message(SDL_SetClipboardText(report.c_str()) ? "Report copied to the clipboard" : std::string("Cannot use the clipboard: ") + SDL_GetError());
                }

                ui::ScrollState m_scroll;
        };
    }

    std::unique_ptr<Page> makeSystemPage(Services& services)
    {
        return std::make_unique<SystemPage>(services);
    }
}
