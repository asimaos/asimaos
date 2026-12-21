#pragma once

#include <QQmlEngine>
#include <QtQml/qqmlregistration.h>

#include <QObject>
#include <QVariantMap>

class ServiceClient;

// This computer as the host of containers and virtual machines (Asima OS Manager, D69; the storage
// pages moved from Asima Dev): their disk use and its limits (D55, through asimaos-maintenanced,
// which owns the disk), a graphics card kept for virtual machines (a system unit; polkit asks for
// the administrator's password), and what listens for connections. Making containers and virtual
// machines is Setup Asima's (DistroShelf, virt-manager). Demo mode: sample disk use and graphics
// cards.
class HostEngine : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Host)
    QML_SINGLETON
    Q_PROPERTY(bool demo READ demo CONSTANT)
    // GPU passthrough: { iommu, kept, gpus: [{ address, slot, name, screen, driver, kept, ready,
    // shared: [names] }] }.
    Q_PROPERTY(QVariantMap passthrough READ passthrough NOTIFY changed)
    // Disk use and limits: { available, counted, areas: [{ id, person, separate, used, limit }] }:
    // containers, virtual machines and Nix programs, the system's and each person's.
    Q_PROPERTY(QVariantMap storage READ storage NOTIFY changed)
    // What listens for connections: [{ port, protocol, local (this computer only), program, kind
    // (yours, system, container) }]; read when the Ports page opens.
    Q_PROPERTY(QVariantList ports READ ports NOTIFY portsChanged)

public:
    static inline HostEngine *instance = nullptr;
    static HostEngine *create(QQmlEngine *, QJSEngine *)
    {
        QJSEngine::setObjectOwnership(instance, QJSEngine::CppOwnership);
        return instance;
    }

    explicit HostEngine(bool demo, QObject *parent = nullptr);
    bool demo() const { return m_demo; }
    QVariantMap passthrough() const { return m_passthrough; }
    QVariantMap storage() const { return m_storage; }
    QVariantList ports() const { return m_ports; }

    Q_INVOKABLE void readPorts();
    // Keep a second graphics card for virtual machines, or give it back (both after a restart).
    Q_INVOKABLE void keepGpu(const QString &address);
    Q_INVOKABLE void releaseGpu();
    Q_INVOKABLE void openUrl(const QString &url);
    // Disk use: read again; a limit in GB for an area ("nix", "vm:asha" …), 0 for none, after
    // the administrator's password.
    Q_INVOKABLE void readStorage();
    Q_INVOKABLE void setStorageLimit(const QString &area, double gb);
    // Container images no container uses any more (podman image prune -a); the containers
    // themselves and virtual machines' disks are never touched.
    Q_INVOKABLE void freeUpSpace();
    void setDemoGpuReady();   // screenshots: the second card kept and on vfio-pci

signals:
    void changed();
    void toast(const QString &message, const QString &tone);
    void portsChanged();

private:
    void readPassthrough();
    void startUnit(const QString &unit, const QString &started);

    bool m_demo;
    QVariantMap m_passthrough;
    QVariantMap m_storage;
    QVariantList m_ports;
    ServiceClient *m_maintenance = nullptr;   // asimaos-maintenanced, for disk use and limits
};
