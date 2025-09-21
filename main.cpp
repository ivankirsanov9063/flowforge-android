#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQmlEngine>              // ← нужно для qmlRegisterSingletonInstance
#include <QObject>
#include <QSettings>
#include <QCoreApplication>
#include <QLibrary>
#include <QStringList>
#include <android/log.h>
#include <boost/json.hpp>
#include "Config.hpp"

#include "VpnService.hpp"
#include "PluginWrapper.hpp"

#include <atomic>
#include <thread>
#include <vector>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>

class AppController : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool vpnEnabled READ vpnEnabled NOTIFY vpnEnabledChanged)
    Q_PROPERTY(QString configText READ configText WRITE setConfigText NOTIFY configTextChanged)
public:
    explicit AppController(QObject* parent=nullptr) : QObject(parent)
    {
        // автозагрузка сохранённого текста
        QSettings s;                          // org/app берутся из QCoreApplication
        const QString saved = s.value(QStringLiteral("configText")).toString();
        m_configText = saved;
        emit configTextChanged();
    }

    QString configText() const { return m_configText; }

    void setConfigText(const QString& t) {
        if (m_configText == t) return;
        m_configText = t;
        // автосохранение при любой модификации
        QSettings s;
        s.setValue(QStringLiteral("configText"), m_configText);
        s.sync();   // форсируем запись
        emit configTextChanged();
    }

    Q_SIGNAL void configTextChanged();


    Q_INVOKABLE void toggleEnable() {
        if (!m_enabled) {
            if (startVpn()) {
                m_enabled = true;
                emit vpnEnabledChanged();
            }
        } else {
            stopVpn();
            m_enabled = false;
            emit vpnEnabledChanged();
        }
    }

    bool vpnEnabled() const { return m_enabled; }

signals:
    void vpnEnabledChanged();

private:
    bool m_enabled = false;
    QString m_configText;

#ifdef Q_OS_ANDROID
    std::atomic_bool m_working{false};
    volatile sig_atomic_t m_working_flag{0};  // то, что ждёт плагин
    int              m_tunFd{-1};
    std::thread      m_plugThread;
    PluginWrapper::Plugin m_plugin;
#endif

    inline void SetNonBlock(int fd)
    {
        int flags = fcntl(fd, F_GETFL, 0);
        if (flags >= 0) fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    }


    bool startVpn() {
        __android_log_print(ANDROID_LOG_INFO, "FlowForge", "Starting\n");

        // 0) Забираем JSON-конфиг из UI (многострочное поле)
        if (m_configText.trimmed().isEmpty())
        {
            __android_log_print(ANDROID_LOG_ERROR, "FlowForge", "[VPN] Empty config JSON in UI");
            return false;
        }

        boost::json::value jv;
        const boost::json::object* po = nullptr;
        try
        {
            const std::string cfg = m_configText.toStdString();
            jv = boost::json::parse(cfg);
            po = &jv.as_object();
        }
        catch (const std::exception& e)
        {
            __android_log_print(ANDROID_LOG_ERROR, "FlowForge", "[VPN] Bad JSON: %s", e.what());
            return false;
        }
        boost::json::object o = *po;

        // 0.1) Проверка обязательных полей (их использует транспорт)
        try {
            (void)Config::RequireString(o, "server");
            (void)Config::RequireInt(o, "port");
        } catch (const std::exception& e) {
            __android_log_print(ANDROID_LOG_ERROR, "FlowForge", "[VPN] Config validation failed: %s", e.what());
            return false;
        }

        // 1) Consent (покажет системный диалог если нужно)
        if (!VpnService::Prepare(/*requestCode*/4242))
        {
            __android_log_print(ANDROID_LOG_INFO, "FlowForge", "[VPN] User consent requested (press enable again after granting)");
            return false;
        }

        __android_log_print(ANDROID_LOG_INFO, "FlowForge", "It's OK 1\n");

        // 2) Start foreground service
        VpnService::StartService();

        __android_log_print(ANDROID_LOG_INFO, "FlowForge", "It's OK 2\n");

        // 2.5) Динамическая загрузка транспорта (можно переопределить через "plugin" в JSON)
        std::string libName;
#if defined(__ANDROID__) || defined(Q_OS_ANDROID)
        libName = "libPlugSRT.so";
#elif defined(_WIN32)
        libName = "PlugSRT.dll";
#elif defined(__APPLE__)
        libName = "libPlugSRT.dylib";
#else
        libName = "libPlugSRT.so";
#endif
        if (const auto* pv = o.if_contains("plugin"); pv && pv->is_string())
        {
            std::string from_cfg = boost::json::value_to<std::string>(*pv);
#if defined(__ANDROID__) || defined(Q_OS_ANDROID)
            // если по ошибке прислали .dll — заменим на .so
            if (from_cfg.size() >= 4 && from_cfg.rfind(".dll") == from_cfg.size() - 4)
                from_cfg = "libPlugSRT.so";
#endif
            if (!from_cfg.empty())
                libName = std::move(from_cfg);
        }
        m_plugin = PluginWrapper::Load(libName);
        if (!m_plugin.handle) { __android_log_print(ANDROID_LOG_ERROR, "FlowForge", "[VPN] dlopen failed"); return false; }

        // 3) Подготовка параметров для VpnService::Establish из JSON
        auto opt_int = [&](const char* key, int def) -> int {
            if (const auto* v = o.if_contains(key)) {
                if (v->is_int64())  return static_cast<int>(v->as_int64());
                if (v->is_uint64()) return static_cast<int>(v->as_uint64());
                if (v->is_string()) { try { return std::stoi(boost::json::value_to<std::string>(*v)); } catch (...) {} }
            }
            return def;
        };
        auto arr_qstrings = [&](const char* key) -> QStringList {
            QStringList out;
            if (const auto* v = o.if_contains(key); v && v->is_array()) {
                for (const auto& it : v->as_array()) {
                    if (it.is_string())
                        out << QString::fromUtf8(boost::json::value_to<std::string>(it).c_str());
                }
            }
            return out;
        };

        std::string addr4, addr6;
        if (const auto* v = o.if_contains("local4"); v && v->is_string()) addr4 = boost::json::value_to<std::string>(*v);
        if (const auto* v = o.if_contains("local6"); v && v->is_string()) addr6 = boost::json::value_to<std::string>(*v);

        if (addr4.empty() && addr6.empty()) {
            __android_log_print(ANDROID_LOG_ERROR, "FlowForge", "[VPN] Need at least one of local4/local6");
            VpnService::StopService();
            return false;
        }

        const int prefix4 = opt_int("prefix4", 32);
        const int prefix6 = opt_int("prefix6", 64);
        int mtu = opt_int("mtu", 1400);
        if (mtu <= 0) mtu = 1400;

        QStringList routes = arr_qstrings("routes");
        if (routes.isEmpty()) { routes << QStringLiteral("0.0.0.0/0") << QStringLiteral("::/0"); }
        QStringList dns = arr_qstrings("dns");
        if (dns.isEmpty()) { dns << QStringLiteral("1.1.1.1"); }

        // 3.1) Establish TUN → fd
        const int tun_fd = VpnService::Establish(
            /*session*/ "FlowForge",
            /*addr4*/   addr4.c_str(), prefix4,
            /*addr6*/   addr6.c_str(), prefix6,
            /*mtu*/     mtu,
            /*routes*/  routes,
            /*dns*/     dns
            );

        __android_log_print(ANDROID_LOG_INFO, "FlowForge", "It's OK 3\n");

        if (tun_fd < 0)
        {
            __android_log_print(ANDROID_LOG_INFO, "FlowForge", "[VPN] Failed to establish TUN\n");
            VpnService::StopService();
            return false;
        }

        __android_log_print(ANDROID_LOG_INFO, "FlowForge", "It's OK 4\n");

        m_tunFd = tun_fd;
        SetNonBlock(m_tunFd);
        m_working.store(true, std::memory_order_relaxed);
        m_working_flag = 1;

        // 4) Подключаемся транспортом плагина (использует объект o)
        if (!PluginWrapper::Client_Connect(m_plugin, o))
        {
            __android_log_print(ANDROID_LOG_ERROR, "FlowForge", "[VPN] PlugSRT connect failed");
            VpnService::StopService();
            ::close(m_tunFd);
            m_tunFd = -1;
            m_working.store(false, std::memory_order_relaxed);
            m_working_flag = 0;
            return false;
        }

        // 5) Колбэки: плагин забирает пакеты из TUN и кладёт обратно
        auto read_from_tun = [this](std::uint8_t* dst, std::size_t cap) -> ssize_t {
            return ::read(m_tunFd, dst, cap);   // из TUN → в сеть
        };
        auto write_to_tun = [this](const std::uint8_t* src, std::size_t len) -> ssize_t {
            return ::write(m_tunFd, src, len);  // из сети → в TUN
        };

        // 6) Запускаем сервисную петлю транспорта (блокирующая) в отдельном потоке
        m_plugThread = std::thread([this, read_from_tun, write_to_tun]{
            (void)PluginWrapper::Client_Serve(m_plugin, read_from_tun, write_to_tun, &m_working_flag);
        });

        return true;
    }

    void stopVpn() {
#ifdef Q_OS_ANDROID
        m_working.store(false, std::memory_order_relaxed);
        m_working_flag = 0;

        if (m_plugThread.joinable()) m_plugThread.join();

        PluginWrapper::Client_Disconnect(m_plugin);
        PluginWrapper::Unload(m_plugin);


        if (m_tunFd >= 0) { ::close(m_tunFd); m_tunFd = -1; }
        VpnService::StopService();

#endif
    }
};

int main(int argc, char *argv[]) {
    QCoreApplication::setOrganizationName(QStringLiteral("FlowForge"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("flowforge.local"));
    QCoreApplication::setApplicationName(QStringLiteral("FlowForge"));

    QGuiApplication app(argc, argv);
    __android_log_print(ANDROID_LOG_INFO, "FlowForge", "main\n");

    QQmlApplicationEngine engine;
    AppController controller;

    // Регистрируем singleton "App" в модуле FlowForge 1.0
    qmlRegisterSingletonInstance("FlowForge", 1, 0, "App", &controller);

    // Грузим корневой QML из модуля FlowForge
    engine.loadFromModule("FlowForge", "Main");

    if (engine.rootObjects().isEmpty()) return -1;
    return app.exec();
}

#include "main.moc"
