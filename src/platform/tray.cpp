#include "platform/tray.hpp"
#include "utils/fs.hpp"
#include "utils/logger.hpp"
#include <dbus/dbus.h>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string_view>
#include <vector>
#include <unistd.h>

namespace computer_center
{
    namespace
    {
        constexpr const char* kItemPath = "/StatusNotifierItem";
        constexpr const char* kMenuPath = "/MenuBar";
        constexpr const char* kItemInterface = "org.kde.StatusNotifierItem";
        constexpr const char* kMenuInterface = "com.canonical.dbusmenu";
        constexpr const char* kWatcher = "org.kde.StatusNotifierWatcher";
        constexpr const char* kProperties = "org.freedesktop.DBus.Properties";

        enum class MenuId
        {
            Window = 1,
            Monitoring = 2,
            Autostart = 3,
            Separator = 4,
            Exit = 5,
            ReadingsSeparator = 6,
            Logging = 7
        };
        constexpr int kFirstReading = 100;

        void appendString(DBusMessageIter& iter, const std::string& value, int type = DBUS_TYPE_STRING)
        {
            const char* text = value.c_str();
            dbus_message_iter_append_basic(&iter, type, &text);
        }

        template <typename Writer>
        void appendContainer(DBusMessageIter& iter, int type, const char* signature, Writer&& writer)
        {
            DBusMessageIter child;
            dbus_message_iter_open_container(&iter, type, signature, &child);
            writer(child);
            dbus_message_iter_close_container(&iter, &child);
        }

        void appendVariantString(DBusMessageIter& iter, const std::string& value)
        {
            appendContainer(iter, DBUS_TYPE_VARIANT, "s", [&](DBusMessageIter& variant) { appendString(variant, value); });
        }

        void appendVariantBool(DBusMessageIter& iter, bool value)
        {
            appendContainer(iter, DBUS_TYPE_VARIANT, "b", [&](DBusMessageIter& variant)
            {
                const dbus_bool_t raw = value ? TRUE : FALSE;
                dbus_message_iter_append_basic(&variant, DBUS_TYPE_BOOLEAN, &raw);
            });
        }

        template <typename Writer>
        void appendEntry(DBusMessageIter& dict, const std::string& key, Writer&& writer)
        {
            appendContainer(dict, DBUS_TYPE_DICT_ENTRY, nullptr, [&](DBusMessageIter& entry)
            {
                appendString(entry, key);
                writer(entry);
            });
        }

        double distanceToSegment(double px, double py, double ax, double ay, double bx, double by)
        {
            const double dx = bx - ax;
            const double dy = by - ay;
            const double t = std::clamp(((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy), 0.0, 1.0);
            return std::hypot(px - ax - t * dx, py - ay - t * dy);
        }

        // a plain light line like the other tray icons, as ARGB32 in network byte order,
        // for desktops without the installed icon
        std::vector<unsigned char> renderIcon(int size)
        {
            constexpr double points[][2] = {{3, 12.5}, {7, 12.5}, {10, 5}, {14, 19}, {17, 10}, {18.5, 12.5}, {21, 12.5}};
            std::vector<unsigned char> pixels;
            pixels.reserve(static_cast<std::size_t>(size) * static_cast<std::size_t>(size) * 4);
            for (int row = 0; row < size; ++row)
            {
                for (int column = 0; column < size; ++column)
                {
                    const double x = (column + 0.5) * 24.0 / size;
                    const double y = (row + 0.5) * 24.0 / size;
                    double line = 1e9;
                    for (std::size_t i = 0; i + 1 < std::size(points); ++i)
                    {
                        line = std::min(line, distanceToSegment(x, y, points[i][0], points[i][1], points[i + 1][0], points[i + 1][1]));
                    }
                    const double alpha = std::clamp((0.9 - line) * size / 24.0 + 0.5, 0.0, 1.0);
                    pixels.push_back(static_cast<unsigned char>(std::lround(alpha * 255.0)));
                    pixels.push_back(0xE4);
                    pixels.push_back(0xE7);
                    pixels.push_back(0xEC);
                }
            }
            return pixels;
        }

        void appendIconPixmaps(DBusMessageIter& iter)
        {
            appendContainer(iter, DBUS_TYPE_VARIANT, "a(iiay)", [](DBusMessageIter& variant)
            {
                appendContainer(variant, DBUS_TYPE_ARRAY, "(iiay)", [](DBusMessageIter& icons)
                {
                    for (const dbus_int32_t size : {22, 32, 48})
                    {
                        appendContainer(icons, DBUS_TYPE_STRUCT, nullptr, [size](DBusMessageIter& icon)
                        {
                            const auto pixels = renderIcon(size);
                            dbus_message_iter_append_basic(&icon, DBUS_TYPE_INT32, &size);
                            dbus_message_iter_append_basic(&icon, DBUS_TYPE_INT32, &size);
                            appendContainer(icon, DBUS_TYPE_ARRAY, "y", [&pixels](DBusMessageIter& bytes)
                            {
                                const unsigned char* data = pixels.data();
                                dbus_message_iter_append_fixed_array(&bytes, DBUS_TYPE_BYTE, &data, static_cast<int>(pixels.size()));
                            });
                        });
                    }
                });
            });
        }

        // a theme name that does not resolve would leave an empty spot in the tray
        std::string installedIconName()
        {
            const char* dataDirs = std::getenv("XDG_DATA_DIRS");
            std::istringstream directories(dataDirs != nullptr && *dataDirs != '\0' ? dataDirs : "/usr/local/share:/usr/share");
            for (std::string directory; std::getline(directories, directory, ':');)
            {
                if (utils::pathExists(directory + "/icons/hicolor/symbolic/apps/computercenter-symbolic.svg"))
                {
                    return "computercenter-symbolic"; // the panel recolours it to its theme
                }
            }
            return {};
        }

        void send(DBusConnection* connection, DBusMessage* message)
        {
            if (message != nullptr)
            {
                dbus_connection_send(connection, message, nullptr);
                dbus_message_unref(message);
            }
        }

        constexpr const char* kItemXml = R"xml(<!DOCTYPE node PUBLIC "-//freedesktop//DTD D-BUS Object Introspection 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd">
<node><interface name="org.kde.StatusNotifierItem">
<property name="Category" type="s" access="read"/><property name="Id" type="s" access="read"/><property name="Title" type="s" access="read"/>
<property name="Status" type="s" access="read"/><property name="IconName" type="s" access="read"/><property name="IconPixmap" type="a(iiay)" access="read"/>
<property name="ToolTip" type="(sa(iiay)ss)" access="read"/><property name="ItemIsMenu" type="b" access="read"/><property name="Menu" type="o" access="read"/>
<method name="Activate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
<method name="SecondaryActivate"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
<method name="ContextMenu"><arg name="x" type="i" direction="in"/><arg name="y" type="i" direction="in"/></method>
<method name="Scroll"><arg name="delta" type="i" direction="in"/><arg name="orientation" type="s" direction="in"/></method>
<signal name="NewToolTip"/></interface></node>)xml";

        constexpr const char* kMenuXml = R"xml(<!DOCTYPE node PUBLIC "-//freedesktop//DTD D-BUS Object Introspection 1.0//EN" "http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd">
<node><interface name="com.canonical.dbusmenu">
<property name="Version" type="u" access="read"/><property name="Status" type="s" access="read"/>
<method name="GetLayout"><arg name="parentId" type="i" direction="in"/><arg name="recursionDepth" type="i" direction="in"/><arg name="propertyNames" type="as" direction="in"/>
<arg name="revision" type="u" direction="out"/><arg name="layout" type="(ia{sv}av)" direction="out"/></method>
<method name="GetGroupProperties"><arg name="ids" type="ai" direction="in"/><arg name="propertyNames" type="as" direction="in"/><arg name="properties" type="a(ia{sv})" direction="out"/></method>
<method name="Event"><arg name="id" type="i" direction="in"/><arg name="eventId" type="s" direction="in"/><arg name="data" type="v" direction="in"/><arg name="timestamp" type="u" direction="in"/></method>
<method name="AboutToShow"><arg name="id" type="i" direction="in"/><arg name="needUpdate" type="b" direction="out"/></method>
<signal name="ItemsPropertiesUpdated"><arg name="updatedProps" type="a(ia{sv})"/><arg name="removedProps" type="a(ias)"/></signal>
<signal name="LayoutUpdated"><arg name="revision" type="u"/><arg name="parent" type="i"/></signal></interface></node>)xml";
    }

    Tray::~Tray()
    {
        stop();
    }

    void Tray::start(Callbacks callbacks)
    {
        if (m_thread.joinable())
        {
            return;
        }
        m_callbacks = std::move(callbacks);
        m_stop = false;
        m_thread = std::thread([this] { run(); });
    }

    void Tray::stop()
    {
        m_stop = true;
        if (m_thread.joinable())
        {
            m_thread.join();
        }
        m_registered = false;
    }

    void Tray::setTooltip(const std::string& text)
    {
        const std::lock_guard<std::mutex> lock(m_mutex);
        if (text != m_tooltip)
        {
            m_tooltip = text;
            m_tooltipChanged = true;
        }
    }

    void Tray::registerItem()
    {
        DBusError error;
        dbus_error_init(&error);
        if (dbus_bus_name_has_owner(m_connection, kWatcher, &error) == FALSE)
        {
            dbus_error_free(&error);
            m_registered = false;
            return;
        }
        DBusMessage* message = dbus_message_new_method_call(kWatcher, "/StatusNotifierWatcher", kWatcher, "RegisterStatusNotifierItem");
        const char* service = m_serviceName.c_str();
        dbus_message_append_args(message, DBUS_TYPE_STRING, &service, DBUS_TYPE_INVALID);
        dbus_message_set_no_reply(message, TRUE);
        send(m_connection, message);
        dbus_connection_flush(m_connection);
        m_registered = true;
        utils::logInfo("tray icon registered");
    }

    void Tray::run()
    {
        dbus_threads_init_default();
        DBusError error;
        dbus_error_init(&error);
        // a private connection: a shared one would hand our calls to other users of libdbus
        m_connection = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
        if (m_connection == nullptr)
        {
            utils::logWarn(std::string("tray: no session bus: ") + (error.message != nullptr ? error.message : "unknown error"));
            dbus_error_free(&error);
            return;
        }
        dbus_connection_set_exit_on_disconnect(m_connection, FALSE);
        m_iconName = installedIconName();
        m_serviceName = "org.kde.StatusNotifierItem-" + std::to_string(::getpid()) + "-1";
        dbus_bus_request_name(m_connection, m_serviceName.c_str(), DBUS_NAME_FLAG_DO_NOT_QUEUE, nullptr);
        // the panel may start later than we do, or restart
        dbus_bus_add_match(m_connection, "type='signal',sender='org.freedesktop.DBus',interface='org.freedesktop.DBus',member='NameOwnerChanged',arg0='org.kde.StatusNotifierWatcher'", nullptr);
        registerItem();
        while (!m_stop && dbus_connection_read_write(m_connection, 200) != FALSE)
        {
            while (DBusMessage* message = dbus_connection_pop_message(m_connection))
            {
                handle(message);
                dbus_message_unref(message);
            }
            updateReadings();
            emitSignals();
        }
        m_registered = false;
        dbus_connection_close(m_connection);
        dbus_connection_unref(m_connection);
        m_connection = nullptr;
    }

    void Tray::emitSignals()
    {
        if (m_menuChanged.exchange(false))
        {
            ++m_menuRevision;
            DBusMessage* signal = dbus_message_new_signal(kMenuPath, kMenuInterface, "LayoutUpdated");
            const dbus_uint32_t revision = m_menuRevision;
            const dbus_int32_t parent = 0;
            dbus_message_append_args(signal, DBUS_TYPE_UINT32, &revision, DBUS_TYPE_INT32, &parent, DBUS_TYPE_INVALID);
            send(m_connection, signal);
        }
        if (m_tooltipChanged.exchange(false))
        {
            send(m_connection, dbus_message_new_signal(kItemPath, kItemInterface, "NewToolTip"));
        }
    }

    void Tray::handle(DBusMessage* message)
    {
        if (dbus_message_is_signal(message, "org.freedesktop.DBus", "NameOwnerChanged") != FALSE)
        {
            registerItem();
            return;
        }
        if (dbus_message_get_type(message) != DBUS_MESSAGE_TYPE_METHOD_CALL)
        {
            return;
        }
        const auto is = [message](const char* interface, const char* member) { return dbus_message_is_method_call(message, interface, member) != FALSE; };
        const std::string_view path = dbus_message_get_path(message) != nullptr ? dbus_message_get_path(message) : "";
        if (is("org.freedesktop.DBus.Introspectable", "Introspect"))
        {
            DBusMessage* reply = dbus_message_new_method_return(message);
            const char* xml = path == kMenuPath ? kMenuXml : (path == kItemPath ? kItemXml : "<node><node name=\"StatusNotifierItem\"/><node name=\"MenuBar\"/></node>");
            dbus_message_append_args(reply, DBUS_TYPE_STRING, &xml, DBUS_TYPE_INVALID);
            send(m_connection, reply);
        }
        else if (is(kProperties, "GetAll"))
        {
            replyProperty(message, true);
        }
        else if (is(kProperties, "Get"))
        {
            replyProperty(message, false);
        }
        else if (is(kItemInterface, "Activate"))
        {
            m_callbacks.onToggleWindow();
            send(m_connection, dbus_message_new_method_return(message));
        }
        else if (is(kItemInterface, "SecondaryActivate") || is(kItemInterface, "ContextMenu") || is(kItemInterface, "Scroll"))
        {
            send(m_connection, dbus_message_new_method_return(message));
        }
        else if (is(kMenuInterface, "GetLayout"))
        {
            replyMenuLayout(message);
        }
        else if (is(kMenuInterface, "GetGroupProperties"))
        {
            replyMenuProperties(message);
        }
        else if (is(kMenuInterface, "AboutToShow"))
        {
            m_menuUsed = std::chrono::steady_clock::now();
            DBusMessage* reply = dbus_message_new_method_return(message);
            const dbus_bool_t update = TRUE;
            dbus_message_append_args(reply, DBUS_TYPE_BOOLEAN, &update, DBUS_TYPE_INVALID);
            send(m_connection, reply);
        }
        else if (is(kMenuInterface, "Event"))
        {
            DBusMessageIter args;
            dbus_int32_t id = 0;
            const char* event = "";
            if (dbus_message_iter_init(message, &args) != FALSE && dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_INT32)
            {
                dbus_message_iter_get_basic(&args, &id);
                if (dbus_message_iter_next(&args) != FALSE && dbus_message_iter_get_arg_type(&args) == DBUS_TYPE_STRING)
                {
                    dbus_message_iter_get_basic(&args, &event);
                }
            }
            send(m_connection, dbus_message_new_method_return(message));
            if (std::string_view(event) == "clicked")
            {
                onMenuClicked(id);
            }
        }
        else if (dbus_message_get_no_reply(message) == FALSE)
        {
            send(m_connection, dbus_message_new_error(message, DBUS_ERROR_UNKNOWN_METHOD, "Unknown method"));
        }
    }

    void Tray::replyProperty(DBusMessage* message, bool all)
    {
        const char* interface = "";
        const char* name = "";
        const int lastType = all ? DBUS_TYPE_INVALID : DBUS_TYPE_STRING;
        const bool valid = dbus_message_get_args(message, nullptr, DBUS_TYPE_STRING, &interface, lastType, &name, DBUS_TYPE_INVALID) != FALSE;
        if (!valid)
        {
            send(m_connection, dbus_message_new_error(message, DBUS_ERROR_INVALID_ARGS, "Invalid arguments"));
            return;
        }
        std::string tooltip;
        {
            const std::lock_guard<std::mutex> lock(m_mutex);
            tooltip = m_tooltip;
        }
        using Writer = std::function<void(DBusMessageIter&)>;
        const auto text = [](std::string value) -> Writer { return [value = std::move(value)](DBusMessageIter& iter) { appendVariantString(iter, value); }; };
        std::vector<std::pair<std::string, Writer>> properties;
        if (std::string_view(interface) == kMenuInterface)
        {
            properties = {
                {"Version", [](DBusMessageIter& iter)
                {
                    appendContainer(iter, DBUS_TYPE_VARIANT, "u", [](DBusMessageIter& variant)
                    {
                        const dbus_uint32_t version = 3;
                        dbus_message_iter_append_basic(&variant, DBUS_TYPE_UINT32, &version);
                    });
                }},
                {"Status", text("normal")},
            };
        }
        else
        {
            properties = {
                {"Category", text("ApplicationStatus")}, // Plasma sorts by it: next to other applications, not system icons
                {"Id", text("computer-center")},
                {"Title", text("Computer Center")},
                {"Status", text("Active")},
                {"IconName", text(m_iconName)},
                {"IconPixmap", appendIconPixmaps},
                {"ItemIsMenu", [](DBusMessageIter& iter) { appendVariantBool(iter, false); }},
                {"Menu", [](DBusMessageIter& iter)
                {
                    appendContainer(iter, DBUS_TYPE_VARIANT, "o", [](DBusMessageIter& variant) { appendString(variant, kMenuPath, DBUS_TYPE_OBJECT_PATH); });
                }},
                {"ToolTip", [&tooltip](DBusMessageIter& iter)
                {
                    appendContainer(iter, DBUS_TYPE_VARIANT, "(sa(iiay)ss)", [&tooltip](DBusMessageIter& variant)
                    {
                        appendContainer(variant, DBUS_TYPE_STRUCT, nullptr, [&tooltip](DBusMessageIter& parts)
                        {
                            appendString(parts, "");
                            appendContainer(parts, DBUS_TYPE_ARRAY, "(iiay)", [](DBusMessageIter&) {});
                            appendString(parts, "Computer Center");
                            appendString(parts, tooltip);
                        });
                    });
                }},
            };
        }
        if (all)
        {
            DBusMessage* reply = dbus_message_new_method_return(message);
            DBusMessageIter args;
            dbus_message_iter_init_append(reply, &args);
            appendContainer(args, DBUS_TYPE_ARRAY, "{sv}", [&properties](DBusMessageIter& dict)
            {
                for (const auto& [key, writer] : properties)
                {
                    appendEntry(dict, key, writer);
                }
            });
            send(m_connection, reply);
            return;
        }
        for (const auto& [key, writer] : properties)
        {
            if (key == name)
            {
                DBusMessage* reply = dbus_message_new_method_return(message);
                DBusMessageIter args;
                dbus_message_iter_init_append(reply, &args);
                writer(args);
                send(m_connection, reply);
                return;
            }
        }
        send(m_connection, dbus_message_new_error(message, DBUS_ERROR_UNKNOWN_PROPERTY, "Unknown property"));
    }

    namespace
    {
        void appendMenuProperties(DBusMessageIter& iter, const std::string& label)
        {
            appendContainer(iter, DBUS_TYPE_ARRAY, "{sv}", [&label](DBusMessageIter& dict)
            {
                if (label.empty())
                {
                    appendEntry(dict, "type", [](DBusMessageIter& entry) { appendVariantString(entry, "separator"); });
                }
                else
                {
                    std::string text;
                    for (const char c : label)
                    {
                        text += c == '_' ? "__" : std::string(1, c); // a single one marks a keyboard shortcut
                    }
                    appendEntry(dict, "label", [&text](DBusMessageIter& entry) { appendVariantString(entry, text); });
                    appendEntry(dict, "enabled", [](DBusMessageIter& entry) { appendVariantBool(entry, true); });
                }
                appendEntry(dict, "visible", [](DBusMessageIter& entry) { appendVariantBool(entry, true); });
            });
        }

        std::vector<std::pair<int, std::string>> menuItems(const Tray::Callbacks& callbacks, const std::vector<std::string>& readings)
        {
            std::vector<std::pair<int, std::string>> items;
            for (std::size_t i = 0; i < readings.size(); ++i)
            {
                items.emplace_back(kFirstReading + static_cast<int>(i), readings[i]);
            }
            const auto add = [&items](MenuId id, const char* label) { items.emplace_back(static_cast<int>(id), label); };
            if (!readings.empty())
            {
                add(MenuId::ReadingsSeparator, "");
            }
            add(MenuId::Window, callbacks.isWindowVisible() ? "Hide window" : "Open Computer Center");
            add(MenuId::Monitoring, callbacks.isMonitoring() ? "Pause monitoring" : "Resume monitoring");
            add(MenuId::Logging, callbacks.isLogging() ? "Stop logging" : "Start logging");
            add(MenuId::Autostart, callbacks.isAutostart() ? "Disable start with system" : "Enable start with system");
            add(MenuId::Separator, "");
            add(MenuId::Exit, "Quit");
            return items;
        }
    }

    // keeps the values of an open menu current; nothing is sent while nobody looks at it
    void Tray::updateReadings()
    {
        const auto now = std::chrono::steady_clock::now();
        if (now - m_menuUsed > std::chrono::minutes(1) || now - m_readingsChecked < std::chrono::seconds(1))
        {
            return;
        }
        m_readingsChecked = now;
        auto readings = m_callbacks.readings();
        if (readings.size() != m_shownReadings.size())
        {
            m_menuChanged = true; // the panel asks for the whole menu
            return;
        }
        if (readings == m_shownReadings)
        {
            return;
        }
        DBusMessage* signal = dbus_message_new_signal(kMenuPath, kMenuInterface, "ItemsPropertiesUpdated");
        DBusMessageIter args;
        dbus_message_iter_init_append(signal, &args);
        appendContainer(args, DBUS_TYPE_ARRAY, "(ia{sv})", [this, &readings](DBusMessageIter& list)
        {
            for (std::size_t i = 0; i < readings.size(); ++i)
            {
                if (readings[i] == m_shownReadings[i])
                {
                    continue;
                }
                appendContainer(list, DBUS_TYPE_STRUCT, nullptr, [i, &readings](DBusMessageIter& item)
                {
                    const dbus_int32_t id = kFirstReading + static_cast<dbus_int32_t>(i);
                    dbus_message_iter_append_basic(&item, DBUS_TYPE_INT32, &id);
                    appendMenuProperties(item, readings[i]);
                });
            }
        });
        appendContainer(args, DBUS_TYPE_ARRAY, "(ias)", [](DBusMessageIter&) {});
        send(m_connection, signal);
        m_shownReadings = std::move(readings);
    }

    void Tray::replyMenuLayout(DBusMessage* message)
    {
        m_menuUsed = std::chrono::steady_clock::now();
        m_shownReadings = m_callbacks.readings();
        DBusMessage* reply = dbus_message_new_method_return(message);
        DBusMessageIter args;
        dbus_message_iter_init_append(reply, &args);
        const dbus_uint32_t revision = m_menuRevision;
        dbus_message_iter_append_basic(&args, DBUS_TYPE_UINT32, &revision);
        appendContainer(args, DBUS_TYPE_STRUCT, nullptr, [this](DBusMessageIter& root)
        {
            const dbus_int32_t rootId = 0;
            dbus_message_iter_append_basic(&root, DBUS_TYPE_INT32, &rootId);
            appendContainer(root, DBUS_TYPE_ARRAY, "{sv}", [](DBusMessageIter& dict)
            {
                appendEntry(dict, "children-display", [](DBusMessageIter& entry) { appendVariantString(entry, "submenu"); });
            });
            appendContainer(root, DBUS_TYPE_ARRAY, "v", [this](DBusMessageIter& children)
            {
                for (const auto& [id, label] : menuItems(m_callbacks, m_shownReadings))
                {
                    appendContainer(children, DBUS_TYPE_VARIANT, "(ia{sv}av)", [&id, &label](DBusMessageIter& variant)
                    {
                        appendContainer(variant, DBUS_TYPE_STRUCT, nullptr, [&id, &label](DBusMessageIter& item)
                        {
                            const dbus_int32_t raw = id;
                            dbus_message_iter_append_basic(&item, DBUS_TYPE_INT32, &raw);
                            appendMenuProperties(item, label);
                            appendContainer(item, DBUS_TYPE_ARRAY, "v", [](DBusMessageIter&) {});
                        });
                    });
                }
            });
        });
        send(m_connection, reply);
    }

    void Tray::replyMenuProperties(DBusMessage* message)
    {
        std::vector<int> requested;
        DBusMessageIter query;
        if (dbus_message_iter_init(message, &query) != FALSE && dbus_message_iter_get_arg_type(&query) == DBUS_TYPE_ARRAY)
        {
            DBusMessageIter ids;
            dbus_message_iter_recurse(&query, &ids);
            for (; dbus_message_iter_get_arg_type(&ids) == DBUS_TYPE_INT32; dbus_message_iter_next(&ids))
            {
                dbus_int32_t id = 0;
                dbus_message_iter_get_basic(&ids, &id);
                requested.push_back(id);
            }
        }
        DBusMessage* reply = dbus_message_new_method_return(message);
        DBusMessageIter args;
        dbus_message_iter_init_append(reply, &args);
        appendContainer(args, DBUS_TYPE_ARRAY, "(ia{sv})", [this, &requested](DBusMessageIter& list)
        {
            for (const auto& [id, label] : menuItems(m_callbacks, m_shownReadings))
            {
                if (!requested.empty() && std::find(requested.begin(), requested.end(), id) == requested.end())
                {
                    continue;
                }
                appendContainer(list, DBUS_TYPE_STRUCT, nullptr, [&id, &label](DBusMessageIter& item)
                {
                    const dbus_int32_t raw = id;
                    dbus_message_iter_append_basic(&item, DBUS_TYPE_INT32, &raw);
                    appendMenuProperties(item, label);
                });
            }
        });
        send(m_connection, reply);
    }

    void Tray::onMenuClicked(int id) const
    {
        if (id >= kFirstReading)
        {
            m_callbacks.onShowReadings();
            return;
        }
        switch (static_cast<MenuId>(id))
        {
            case MenuId::Window: m_callbacks.onToggleWindow(); break;
            case MenuId::Monitoring: m_callbacks.onToggleMonitoring(); break;
            case MenuId::Logging: m_callbacks.onToggleLogging(); break;
            case MenuId::Autostart: m_callbacks.onToggleAutostart(); break;
            case MenuId::Exit: m_callbacks.onExit(); break;
            default: break;
        }
    }
}
