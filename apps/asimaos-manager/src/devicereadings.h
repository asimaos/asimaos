#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>

// Readings for single pages of Asima Manager (Stable 1.12), read when the page opens. Each reads
// what KDE, the kernel or the system's own services already know; the settings stay where they
// are kept (plain KDE, D48, D51), and the pages open them.
namespace DeviceReadings {

// KDE's night light (KWin): { available, enabled, state ("On now, until 06:51"…) }.
QVariantMap nightLight();

// What the lid and the power button do, as Plasma's power settings have them:
// { hasLid, lidPlugged, lidBattery, button, notWithScreen }.
QVariantMap buttons();

// The radios: { wifi, wifiBlocked ("", "soft" or "hard"), network, bluetooth, bluetoothBlocked,
// airplane, devices: [{ name, icon, battery }] (Bluetooth devices connected now) }.
QVariantMap radios();

// Wired networks and Wake-on-LAN (NetworkManager): [{ uuid, name, device, mac, wake }].
QVariantList wired();
bool setWakeOnLan(const QString &uuid, bool on);

// Fan curves and water coolers through CoolerControl's service: { installed, running }.
QVariantMap fanControl();

// The camera and the microphone: { mic, micMuted, recording: [{ name, icon, what (camera,
// microphone) }], cameraApps: [{ id, name, icon, allowed }] (Flatpak apps' camera permission) }.
QVariantMap privacy();
void setMicrophoneMuted(bool muted);
void forgetCameraPermission(const QString &app);

// Printers (CUPS): [{ name, title, model, state (idle, printing, stopped), reason, jobs, isDefault,
// ink: [{ name, level (0–100, -1 unknown), color }] }].
QVariantList printers();

// Every sensor the kernel reads (hwmon), by chip: [{ chip, title, readings: [{ kind (temp, fan,
// volt, power), label, value, unit, tone, limit }] }].
QVariantList sensors();

// Gaming mice (libratbag's ratbagd): [{ path, name, profile, levels: [{ path, dpi, active }],
// dpis: [allowed], rate, rates: [allowed] }].
QVariantList mice();
bool setMouseLevel(const QString &device, const QString &level);
bool setMouseDpi(const QString &device, const QString &level, int dpi);
bool setMouseRate(const QString &device, const QString &profile, int rate);

// All of the above for demo mode.
QVariantMap demo(const QString &kind);

} // namespace DeviceReadings
