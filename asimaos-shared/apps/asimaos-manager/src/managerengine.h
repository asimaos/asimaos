#pragma once

#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

class ServiceClient;

// Data and actions behind Asima OS Manager: the settings of this computer. Power modes and battery
// care, the display and keyboard light, sign-in with face and fingerprint, the hardware, and
// Asima Shield. RGB lighting and Android apps are set up in Setup Asima (D69).
//
// System mode: reads what the hardware and session expose without root (sysfs, power-profiles,
// UPower). Settings that need root go to asimaos-managerd (io.github.asimaos.Manager1), authorised by
// polkit. Demo mode: a complete sample device, a gaming handheld or a laptop.
class ManagerEngine : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Backend)
    QML_SINGLETON
    Q_PROPERTY(bool demo READ demo CONSTANT)
    Q_PROPERTY(QVariantMap device READ device NOTIFY changed)
    Q_PROPERTY(QVariantMap battery READ battery NOTIFY changed)
    Q_PROPERTY(QVariantMap power READ power NOTIFY changed)
    Q_PROPERTY(QVariantMap display READ display NOTIFY changed)
    Q_PROPERTY(QVariantMap biometrics READ biometrics NOTIFY changed)
    Q_PROPERTY(QVariantMap shield READ shield NOTIFY changed)
    // Asima Hub, the online app (D39), is installed (its Flatpak's desktop file is there).
    Q_PROPERTY(bool hubInstalled READ hubInstalled NOTIFY changed)
    // The battery's health over time (Stable 1.12): { health: [{ t (seconds), v (% of what it held
    // new), cycles }] (noted once a day by asimaos-battery-log.timer) }; read when the Power page
    // opens. The charge over the day is KDE Info Center's (UPower's history).
    Q_PROPERTY(QVariantMap batteryHistory READ batteryHistory NOTIFY batteryHistoryChanged)
    // Read when the Hardware page opens: { fanControl: { installed, running } } (CoolerControl's
    // service). What KDE or an app from Flathub keeps (night light, the lid, the radios, printers,
    // sensors, mice…) isn't repeated here (2026-12-02).
    Q_PROPERTY(QVariantMap extras READ extras NOTIFY extrasChanged)

public:
    // The one instance main() makes; QML gets it as the Backend singleton (known at build time,
    // so qmllint and the QML compiler see its properties).
    static inline ManagerEngine *instance = nullptr;
    static ManagerEngine *create(QQmlEngine *, QJSEngine *)
    {
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }

    explicit ManagerEngine(bool demo, QObject *parent = nullptr);
    void setDemoDevice(const QString &kind);   // "handheld" (default) or "laptop"

    bool demo() const { return m_demo; }
    QVariantMap device() const { return m_device; }
    QVariantMap battery() const { return m_battery; }
    QVariantMap power() const { return m_power; }
    QVariantMap display() const { return m_display; }
    QVariantMap biometrics() const { return m_biometrics; }
    QVariantMap shield() const { return m_shield; }
    bool hubInstalled() const { return m_hubInstalled; }

    Q_INVOKABLE void setPowerProfile(const QString &profile);
    // Settings kept by asimaos-managerd (area: shield | power | biometrics).
    Q_INVOKABLE void set(const QString &area, const QString &key, const QVariant &value);
    Q_INVOKABLE void setKeyboardLight(int level);
    // A screen's brightness: Plasma's org.kde.ScreenBrightness (external monitors over DDC/CI too);
    // on other desktops (COSMIC) the backlight through logind and external monitors through ddcutil.
    Q_INVOKABLE void setMonitorBrightness(const QString &name, int value);
    // Looks for external monitors again where the desktop doesn't keep them (COSMIC: ddcutil, in
    // the background; display.searching meanwhile). The Display page asks when it opens.
    Q_INVOKABLE void refreshMonitors();
    Q_INVOKABLE void openSettings(const QString &module);
    Q_INVOKABLE void copyReport();
    // Opens another Asima OS app, e.g. "asimaos-setup-asima --page maintenance".
    Q_INVOKABLE void openApp(const QString &command);
    // Asima Hub is never part of the system (D3) and Asima OS Manager never goes online (D2): this
    // only opens the Hub's always-latest download in the browser; Asima App Center installs the file (D39, D56).
    Q_INVOKABLE void getHub();
    Q_INVOKABLE void openHub();
    Q_INVOKABLE void readBatteryHistory();
    QVariantMap batteryHistory() const { return m_batteryHistory; }
    Q_INVOKABLE void readExtras(const QStringList &which);
    QVariantMap extras() const { return m_extras; }
    Q_INVOKABLE void startFanControl();
    Q_INVOKABLE void openFanControl();

signals:
    void changed();
    void toast(const QString &message, const QString &tone);
    void batteryHistoryChanged();
    void extrasChanged();

private slots:
    void onServiceChanged(const QString &area);

private:
    void applyServiceStatus(const QJsonObject &s);
    void applySetting(const QString &area, const QString &key, const QVariant &value);
    void loadDemo();
    void loadSystem();
    void readLive();          // battery, temperatures and screen brightness: refreshed every few seconds
    QVariantList readMonitors() const;
    static QVariantList readBacklights();   // the built-in screen on desktops other than KDE
    // ddcutil, one at a time (it talks to the monitors over their cables); DONE gets the exit code
    // (-1: it didn't start, or was stopped) and what it printed.
    void runDdc(const QStringList &args, const std::function<void(int, const QString &)> &done);
    void readDdcLevels(QList<std::pair<int, QString>> left, QVariantList found);
    void nextDdcSet();
    void needsService(const QString &what);

    ServiceClient *m_service = nullptr;   // asimaos-managerd; none in demo mode or when it's missing
    bool m_demo;
    QVariantMap m_device, m_battery, m_power, m_display, m_biometrics, m_shield;
    QVariantMap m_batteryHistory;
    QVariantMap m_extras;
    bool m_hubInstalled = false;
    QTimer m_liveTimer;
    QVariantList m_ddc;            // external monitors that ddcutil found (COSMIC)
    QMap<int, int> m_ddcPending;   // I2C bus → the brightness still to send
    bool m_ddcBusy = false;
};
