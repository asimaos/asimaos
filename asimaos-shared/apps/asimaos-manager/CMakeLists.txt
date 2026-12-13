# Asima OS Manager (D69): Asima Maintenance and Asima Manager in one app, with Asima Dev's disk use,
# ports and graphics card for virtual machines. Its engines: ManagerEngine (Backend), the
# fingerprint and face sign-in (Fingerprint, Face), MaintenanceEngine (Maintenance) and HostEngine
# (Host); the system services stay split as they are (D57).
qt_add_executable(asimaos-manager
    src/main.cpp
    src/managerengine.h
    src/managerengine.cpp
    src/fingerprint.h
    src/fingerprint.cpp
    src/faceunlock.h
    src/faceunlock.cpp
    src/maintenanceengine.h
    src/maintenanceengine.cpp
    src/healthextras.cpp
    src/networkupdate.cpp
    src/hostengine.h
    src/hostengine.cpp
)

# The QML type registration (generated) includes the singletons' headers from src/.
target_include_directories(asimaos-manager PRIVATE src)

qt_add_qml_module(asimaos-manager
    URI AsimaManager
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/AsimaManager
    QML_FILES
        Main.qml
        DeviceArt.qml
        FaceScan.qml
        HomePage.qml
        PowerPage.qml
        DisplayPage.qml
        BiometricsPage.qml
        HardwarePage.qml
        GpuCard.qml
        ShieldPage.qml
        OverviewPage.qml
        HealthPage.qml
        VersionsPage.qml
        SecurityPage.qml
        SnapshotsPage.qml
        ChangesPage.qml
        ResetPage.qml
        StoragePage.qml
        PortsPage.qml
)

target_link_libraries(asimaos-manager PRIVATE
    Qt6::Gui Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Network
    asimaos_ui
    asimaos_uiplugin
    asimaos_common
)

install(TARGETS asimaos-manager RUNTIME DESTINATION bin)
install(FILES io.github.asimaos.Manager.desktop DESTINATION share/applications)
