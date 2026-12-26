#include "app/app.hpp"
#include "platform/autostart.hpp"
#include "ui/units.hpp"
#include "utils/fs.hpp"
#include "utils/logger.hpp"
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <iostream>

namespace computer_center
{
    namespace
    {
        constexpr int kMinWidth = 900;
        constexpr int kMinHeight = 620;
        constexpr float kTitleHeight = 44.0F;
        constexpr float kWindowButton = 46.0F;

        SDL_HitTestResult hitTest(SDL_Window* window, const SDL_Point* point, void*)
        {
            int w = 0;
            int h = 0;
            SDL_GetWindowSize(window, &w, &h);
            if ((SDL_GetWindowFlags(window) & (SDL_WINDOW_MAXIMIZED | SDL_WINDOW_FULLSCREEN)) == 0)
            {
                constexpr int kBorder = 6;
                const bool left = point->x < kBorder;
                const bool right = point->x >= w - kBorder;
                const bool top = point->y < kBorder;
                const bool bottom = point->y >= h - kBorder;
                if (top && left)
                {
                    return SDL_HITTEST_RESIZE_TOPLEFT;
                }
                if (top && right)
                {
                    return SDL_HITTEST_RESIZE_TOPRIGHT;
                }
                if (bottom && left)
                {
                    return SDL_HITTEST_RESIZE_BOTTOMLEFT;
                }
                if (bottom && right)
                {
                    return SDL_HITTEST_RESIZE_BOTTOMRIGHT;
                }
                if (left)
                {
                    return SDL_HITTEST_RESIZE_LEFT;
                }
                if (right)
                {
                    return SDL_HITTEST_RESIZE_RIGHT;
                }
                if (top)
                {
                    return SDL_HITTEST_RESIZE_TOP;
                }
                if (bottom)
                {
                    return SDL_HITTEST_RESIZE_BOTTOM;
                }
            }
            const bool title = static_cast<float>(point->y) < kTitleHeight && static_cast<float>(point->x) < static_cast<float>(w) - kWindowButton * 3.0F;
            return title ? SDL_HITTEST_DRAGGABLE : SDL_HITTEST_NORMAL;
        }
    }

    App::App(): m_notifications(&m_dbus), m_alarms(&m_notifications), m_monitor(m_sensors, m_state.history, m_alarms, [this] { wake(); }), m_sampler(m_state, [this] { wake(); }), m_recorder(m_state.system, m_sensors, [this] { wake(); })
    {
    }

    App::~App()
    {
        *m_quitting = true;
        m_instance.reset();
        m_tray.stop();
        m_recorder.stop();
        m_sampler.stop();
        m_monitor.stop();
        m_pages.clear();
        m_ctx.reset();
        m_renderer.reset();
        SDL_DestroyCursor(m_cursorDefault);
        SDL_DestroyCursor(m_cursorPointer);
        if (m_sdlRenderer != nullptr)
        {
            SDL_DestroyRenderer(m_sdlRenderer);
        }
        if (m_window != nullptr)
        {
            SDL_DestroyWindow(m_window);
        }
    }

    void App::post(Request request) const
    {
        SDL_Event event{};
        event.type = m_eventType;
        event.user.code = static_cast<int>(request);
        SDL_PushEvent(&event);
    }

    void App::wake()
    {
        // several updates before the next frame need only one event
        if (!m_redrawPending.exchange(true))
        {
            post(Request::Redraw);
        }
    }

    int App::run(const CliOptions& options)
    {
        m_screenshotMode = !options.screenshot.empty();
        if (!m_screenshotMode)
        {
            m_instance = std::make_unique<SingleInstance>("computer-center");
            if (!m_instance->acquire())
            {
                m_instance->notifyExisting();
                std::cout << "Computer Center is already running, showing its window.\n";
                return 0;
            }
        }
        m_configPath = Config::defaultPath();
        m_config = Config::load(m_configPath);
        if (!m_screenshotMode)
        {
            Logger::instance().init(utils::xdgDataDir() + "/logs", Logger::parseLevel(m_config.logLevel), static_cast<std::size_t>(m_config.logMaxBytes), m_config.logMaxFiles);
        }
        utils::logInfo(std::string("Computer Center ") + COMPUTER_CENTER_VERSION + " starting");
        std::error_code error;
        m_executable = std::filesystem::canonical("/proc/self/exe", error).string();

        SDL_SetHint(SDL_HINT_APP_ID, "computer-center");
        SDL_SetHint(SDL_HINT_APP_NAME, "Computer Center");
        SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
        SDL_SetHint(SDL_HINT_QUIT_ON_LAST_WINDOW_CLOSE, "0");
        if (!SDL_Init(SDL_INIT_VIDEO))
        {
            std::cerr << "Cannot start the graphics: " << SDL_GetError() << "\n";
            utils::logError(std::string("SDL_Init: ") + SDL_GetError());
            return 1;
        }
        m_eventType = SDL_RegisterEvents(1);
        if (!createWindow(options))
        {
            std::cerr << "Cannot open the window: " << SDL_GetError() << "\n";
            utils::logError(std::string("window: ") + SDL_GetError());
            return 1;
        }

        (void)m_dbus.connect();
        m_sensors.addSource([] { return discoverSysfsSensors(); });
        m_sensors.addSource(makeNvidiaSensorSource());
        m_sensors.setConfigs(m_config.sensors);
        m_autostart = Autostart::isEnabled();
        m_config.startWithSystem = m_autostart;

        m_facts = std::make_unique<pages::Facts>(m_worker, [this] { wake(); });
        m_services = std::make_unique<pages::Services>(pages::Services{
            m_state, m_config, m_sensors, m_monitor, m_alarms, m_recorder, m_dbus, m_worker, m_privileged, m_quitting, *m_facts,
            [this](const std::string& page) { selectPage(page); },
            [this](const std::string& message) { setMessage(message); },
            [this] { saveConfig(); },
            [this](bool enabled) { setLogging(enabled); },
            [this] { return m_monitoring.load(); },
            [this] { wake(); }
        });
        m_pages.push_back(pages::makeDashboardPage(*m_services));
        m_pages.push_back(pages::makeCpuPage(*m_services));
        m_pages.push_back(pages::makeMemoryPage(*m_services));
        m_pages.push_back(pages::makeGpuPage(*m_services));
        m_pages.push_back(pages::makeDisksPage(*m_services));
        m_pages.push_back(pages::makeNetworkPage(*m_services));
        m_pages.push_back(pages::makeTemperaturesPage(*m_services));
        m_pages.push_back(pages::makeLoggingPage(*m_services));
        m_pages.push_back(pages::makeHardwarePage(*m_services));
        m_pages.push_back(pages::makeSystemPage(*m_services));
        m_pages.push_back(pages::makeJournalPage(*m_services));
        m_facts->refreshOs();
        m_facts->refreshHardware();
        m_recorder.start(utils::xdgDataDir() + "/recordings");
        applyConfig();
        m_monitor.start();
        m_sampler.start();
        m_pages[m_current]->onShow();
        if (!options.page.empty())
        {
            selectPage(options.page);
        }

        if (m_screenshotMode)
        {
            showWindow(true);
            const Uint64 end = SDL_GetTicks() + static_cast<Uint64>(options.delayMs);
            while (m_running && SDL_GetTicks() < end)
            {
                SDL_Event event;
                if (SDL_WaitEventTimeout(&event, 50))
                {
                    handleEvent(event);
                }
                m_windowVisible = true;
                render();
            }
            takeScreenshot(options.screenshot);
            return 0;
        }

        if (m_config.showTray)
        {
            startTray();
        }
        m_instance->listen([this] { post(Request::ShowWindow); });
        // without a tray a hidden window could never be found again, so wait for it briefly
        bool hidden = options.minimized || m_config.startMinimized;
        if (hidden && m_config.showTray)
        {
            for (int i = 0; i < 100 && !m_tray.isAvailable(); ++i)
            {
                SDL_Delay(50);
            }
        }
        hidden = hidden && m_tray.isAvailable();
        showWindow(!hidden);
        loop();

        if (!m_maximized)
        {
            m_config.windowWidth = static_cast<int>(m_width);
            m_config.windowHeight = static_cast<int>(m_height);
        }
        saveConfig();
        utils::logInfo("Computer Center stopped");
        return 0;
    }

    bool App::createWindow(const CliOptions& options)
    {
        const int w = std::max(kMinWidth, options.width > 0 ? options.width : m_config.windowWidth);
        const int h = std::max(kMinHeight, options.height > 0 ? options.height : m_config.windowHeight);
        m_window = SDL_CreateWindow("Computer Center", w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_BORDERLESS | SDL_WINDOW_HIDDEN);
        if (m_window == nullptr)
        {
            return false;
        }
        SDL_SetWindowMinimumSize(m_window, kMinWidth, kMinHeight);
        SDL_SetWindowHitTest(m_window, hitTest, nullptr);
        m_sdlRenderer = SDL_CreateRenderer(m_window, nullptr);
        if (m_sdlRenderer == nullptr)
        {
            return false;
        }
        SDL_SetRenderVSync(m_sdlRenderer, 1);
        SDL_SetRenderDrawBlendMode(m_sdlRenderer, SDL_BLENDMODE_BLEND);
        m_renderer = std::make_unique<ui::Renderer>(m_sdlRenderer);
        m_ctx = std::make_unique<ui::UiContext>(*m_renderer, m_theme);
        m_cursorDefault = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);
        m_cursorPointer = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_POINTER);
        m_width = static_cast<float>(w);
        m_height = static_cast<float>(h);
        return true;
    }

    void App::loop()
    {
        while (m_running)
        {
            // sleep until something happens; an idle window costs nothing
            int timeout = -1;
            if (m_windowVisible)
            {
                if (m_dirty)
                {
                    timeout = 0;
                }
                else if (const auto next = m_ctx->nextFrameIn(); next.has_value())
                {
                    timeout = *next;
                }
                if (!m_message.empty())
                {
                    const Uint64 now = SDL_GetTicks();
                    const int left = m_messageUntil > now ? static_cast<int>(m_messageUntil - now) : 0;
                    timeout = timeout < 0 ? left : std::min(timeout, left);
                }
            }
            SDL_Event event;
            bool received = timeout < 0 ? SDL_WaitEvent(&event) : SDL_WaitEventTimeout(&event, timeout);
            if (!received)
            {
                m_dirty = true; // an animation frame is due
            }
            while (received)
            {
                handleEvent(event);
                received = m_running && SDL_PollEvent(&event);
            }
            if (!m_message.empty() && SDL_GetTicks() >= m_messageUntil)
            {
                m_message.clear();
                m_dirty = true;
            }
            if (m_running && m_windowVisible && m_dirty)
            {
                m_dirty = false;
                render();
                updateCursor();
            }
        }
    }

    void App::handleEvent(const SDL_Event& event)
    {
        if (event.type == m_eventType)
        {
            handleRequest(static_cast<Request>(event.user.code));
            return;
        }
        pages::Page& page = *m_pages[m_current];
        switch (event.type)
        {
            case SDL_EVENT_QUIT:
                m_running = false;
                break;
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                requestClose();
                break;
            case SDL_EVENT_WINDOW_SHOWN:
            case SDL_EVENT_WINDOW_HIDDEN:
            case SDL_EVENT_WINDOW_MINIMIZED:
            case SDL_EVENT_WINDOW_MAXIMIZED:
            case SDL_EVENT_WINDOW_RESTORED:
            case SDL_EVENT_WINDOW_OCCLUDED:
            case SDL_EVENT_WINDOW_EXPOSED:
                updateVisibility();
                m_dirty = true;
                break;
            case SDL_EVENT_WINDOW_RESIZED:
            case SDL_EVENT_WINDOW_FOCUS_GAINED:
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                m_dirty = true;
                break;
            case SDL_EVENT_WINDOW_MOUSE_LEAVE:
                m_ctx->setMouse(-1.0F, -1.0F);
                m_dirty = true;
                break;
            case SDL_EVENT_MOUSE_MOTION:
                m_ctx->setMouse(event.motion.x, event.motion.y);
                (void)m_ctx->drag(event.motion.x, event.motion.y);
                m_dirty = true;
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                (void)m_ctx->wheel(event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y);
                m_dirty = true;
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (event.button.button == SDL_BUTTON_LEFT)
                {
                    m_ctx->setMouse(event.button.x, event.button.y);
                    if (!m_settingsOpen)
                    {
                        (void)page.onEvent(event); // a click outside ends text input
                    }
                    (void)m_ctx->click(ui::MouseClick{event.button.x, event.button.y, event.button.clicks, (SDL_GetModState() & SDL_KMOD_SHIFT) != 0});
                    m_dirty = true;
                }
                break;
            case SDL_EVENT_MOUSE_BUTTON_UP:
                m_ctx->releaseDrag();
                m_dirty = true;
                break;
            case SDL_EVENT_KEY_DOWN:
                handleKey(event);
                m_dirty = true;
                break;
            case SDL_EVENT_TEXT_INPUT:
                if (!m_settingsOpen)
                {
                    (void)page.onEvent(event);
                }
                m_dirty = true;
                break;
            case SDL_EVENT_RENDER_TARGETS_RESET:
            case SDL_EVENT_RENDER_DEVICE_RESET:
                // the textures are gone; they are created again on demand
                m_renderer = nullptr;
                m_ctx = nullptr;
                m_renderer = std::make_unique<ui::Renderer>(m_sdlRenderer);
                m_ctx = std::make_unique<ui::UiContext>(*m_renderer, m_theme);
                m_dirty = true;
                break;
            default:
                break;
        }
    }

    void App::handleKey(const SDL_Event& event)
    {
        const SDL_Keycode key = event.key.key;
        const bool ctrl = (event.key.mod & SDL_KMOD_CTRL) != 0;
        if (m_settingsOpen)
        {
            if (key == SDLK_ESCAPE || (ctrl && key == SDLK_COMMA))
            {
                m_settingsOpen = false;
            }
            return;
        }
        if (m_pages[m_current]->onEvent(event))
        {
            return;
        }
        if (ctrl && key >= SDLK_1 && key <= SDLK_9)
        {
            switchToVisiblePage(static_cast<int>(key - SDLK_1));
        }
        else if (ctrl && key == SDLK_0)
        {
            switchToVisiblePage(9);
        }
        else if (ctrl && key == SDLK_COMMA)
        {
            m_settingsOpen = true;
        }
        else if (ctrl && key == SDLK_Q)
        {
            m_running = false;
        }
        else if (ctrl && key == SDLK_W)
        {
            requestClose();
        }
        else if (key == SDLK_F5)
        {
            m_pages[m_current]->onRefresh();
        }
        else if (key == SDLK_F11)
        {
            toggleMaximized();
        }
    }

    void App::handleRequest(Request request)
    {
        switch (request)
        {
            case Request::Redraw:
                m_redrawPending = false;
                m_dirty = true;
                break;
            case Request::ShowWindow:
                showWindow(true);
                break;
            case Request::ToggleWindow:
                showWindow(!m_windowShown);
                break;
            case Request::ToggleMonitoring:
                setMonitoring(!m_monitoring);
                break;
            case Request::ToggleAutostart:
                m_config.startWithSystem = !m_config.startWithSystem;
                configChanged();
                break;
            case Request::ToggleLogging:
                setLogging(!m_recorder.status().recording);
                break;
            case Request::ShowTemperatures:
                if (!m_config.hiddenPages.contains("temperatures"))
                {
                    selectPage("temperatures");
                }
                showWindow(true);
                break;
            case Request::Quit:
                m_running = false;
                break;
        }
    }

    void App::applySampling()
    {
        SamplerConfig sampling;
        sampling.intervalMs = m_config.refreshIntervalMs;
        sampling.paused = !m_monitoring;
        sampling.processes = m_windowVisible || m_screenshotMode;
        m_sampler.configure(sampling);
    }

    void App::applyConfig()
    {
        m_sensors.setDefaultThresholds(m_config.warningTempC, m_config.warningTempC + 5.0);
        m_monitor.setIntervalMs(m_config.sensorIntervalMs);
        m_monitor.setPaused(!m_monitoring);
        m_alarms.setCooldownSeconds(m_config.alarmCooldownSeconds);
        m_alarms.setEnabled(m_config.enableNotifications && !m_screenshotMode);
        m_notifications.setEnabled(m_config.enableNotifications && !m_screenshotMode);
        m_recorder.configure(m_config.loggingEnabled && !m_screenshotMode, m_config.loggingIntervalSeconds, !m_monitoring);
        applySampling();
        m_dirty = true;
    }

    void App::configChanged()
    {
        if (m_config.startWithSystem != m_autostart)
        {
            const bool done = m_config.startWithSystem ? Autostart::enable(m_executable) : Autostart::disable();
            if (!done)
            {
                setMessage("Cannot change the autostart entry");
            }
            m_autostart = Autostart::isEnabled();
            m_config.startWithSystem = m_autostart;
        }
        if (m_config.showTray)
        {
            startTray();
        }
        else
        {
            m_tray.stop();
        }
        m_tray.refreshMenu();
        if (!pageVisible(*m_pages[m_current]))
        {
            selectPage("dashboard");
        }
        applyConfig();
        saveConfig();
    }

    void App::saveConfig()
    {
        if (m_screenshotMode)
        {
            return;
        }
        m_config.sensors = m_sensors.collectConfigs();
        if (!Config::save(m_configPath, m_config))
        {
            setMessage("Cannot save the settings");
        }
    }

    void App::startTray()
    {
        Tray::Callbacks callbacks;
        callbacks.onToggleWindow = [this] { post(Request::ToggleWindow); };
        callbacks.onToggleMonitoring = [this] { post(Request::ToggleMonitoring); };
        callbacks.onToggleAutostart = [this] { post(Request::ToggleAutostart); };
        callbacks.onToggleLogging = [this] { post(Request::ToggleLogging); };
        callbacks.onExit = [this] { post(Request::Quit); };
        callbacks.onShowReadings = [this] { post(Request::ShowTemperatures); };
        callbacks.readings = [this]
        {
            std::vector<std::string> lines;
            for (const auto& sensor : m_sensors.all())
            {
                if (sensor->visible() && sensor->available())
                {
                    lines.push_back(sensor->displayName() + ":  " + ui::formatValue(sensor->current(), sensor->isFan() ? ui::Unit::Rpm : ui::Unit::Celsius));
                }
            }
            return lines;
        };
        callbacks.isWindowVisible = [this] { return m_windowShown.load(); };
        callbacks.isMonitoring = [this] { return m_monitoring.load(); };
        callbacks.isLogging = [this] { return m_recorder.status().recording; };
        callbacks.isAutostart = [this] { return m_autostart.load(); };
        m_tray.start(std::move(callbacks));
    }

    void App::showWindow(bool visible)
    {
        if (visible)
        {
            SDL_ShowWindow(m_window);
            if ((SDL_GetWindowFlags(m_window) & SDL_WINDOW_MINIMIZED) != 0)
            {
                SDL_RestoreWindow(m_window);
            }
            if (!m_screenshotMode)
            {
                SDL_RaiseWindow(m_window);
            }
        }
        else
        {
            SDL_HideWindow(m_window);
        }
        m_windowShown = visible;
        m_tray.refreshMenu();
        updateVisibility();
        m_dirty = true;
    }

    void App::updateVisibility()
    {
        const SDL_WindowFlags flags = SDL_GetWindowFlags(m_window);
        m_maximized = (flags & SDL_WINDOW_MAXIMIZED) != 0;
        const bool visible = (flags & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED)) == 0;
        if (visible != m_windowVisible)
        {
            m_windowVisible = visible;
            applySampling();
        }
    }

    void App::requestClose()
    {
        if (m_config.showTray && m_config.closeToTray && m_tray.isAvailable())
        {
            showWindow(false);
        }
        else
        {
            m_running = false;
        }
    }

    void App::toggleMaximized()
    {
        if ((SDL_GetWindowFlags(m_window) & SDL_WINDOW_MAXIMIZED) != 0)
        {
            SDL_RestoreWindow(m_window);
        }
        else
        {
            SDL_MaximizeWindow(m_window);
        }
    }

    void App::setMonitoring(bool enabled)
    {
        m_monitoring = enabled;
        applyConfig();
        m_tray.refreshMenu();
        setMessage(enabled ? "Monitoring resumed" : "Monitoring paused");
    }

    void App::setLogging(bool enabled)
    {
        const bool changed = enabled != m_recorder.status().recording;
        m_config.loggingEnabled = enabled;
        applyConfig();
        saveConfig();
        m_tray.refreshMenu();
        if (changed)
        {
            setMessage(enabled ? "Logging started" : "Logging stopped, the file is on the page Logging");
        }
    }

    void App::selectPage(const std::string& id)
    {
        for (std::size_t i = 0; i < m_pages.size(); ++i)
        {
            if (id == m_pages[i]->id() && pageVisible(*m_pages[i]))
            {
                if (i != m_current)
                {
                    m_pages[m_current]->onHide();
                    m_current = i;
                    m_pages[m_current]->onShow();
                }
                m_settingsOpen = false;
                m_dirty = true;
                return;
            }
        }
        setMessage("The page is switched off in the settings");
    }

    void App::switchToVisiblePage(int index)
    {
        for (const auto& page : m_pages)
        {
            if (pageVisible(*page) && index-- == 0)
            {
                selectPage(page->id());
                return;
            }
        }
    }

    void App::setMessage(const std::string& message)
    {
        m_message = message;
        m_messageUntil = SDL_GetTicks() + 4000;
        m_dirty = true;
    }

    void App::takeScreenshot(const std::string& path)
    {
        render();
        SDL_Surface* surface = SDL_RenderReadPixels(m_sdlRenderer, nullptr);
        if (surface == nullptr || !SDL_SaveBMP(surface, path.c_str()))
        {
            std::cerr << "Cannot save the screenshot: " << SDL_GetError() << "\n";
        }
        SDL_DestroySurface(surface);
    }

    void App::updateCursor()
    {
        const bool pointer = m_ctx->wantsPointerCursor();
        if (pointer != m_pointerShown)
        {
            m_pointerShown = pointer;
            SDL_SetCursor(pointer ? m_cursorPointer : m_cursorDefault);
        }
    }
}
