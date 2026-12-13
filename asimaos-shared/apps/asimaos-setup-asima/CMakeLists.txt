# Setup Asima (D69): every set-up that brings something in from outside, after sign-in. The set-ups
# of the kinds of software run in Asima App Center's engine, built in here too (its sources), so
# the two apps share one tested queue while App Center itself only installs and removes.
set(APPCENTER ${CMAKE_CURRENT_SOURCE_DIR}/../asimaos-appcenter/src)

qt_add_executable(asimaos-setup-asima
    src/main.cpp
    src/setupengine.h
    src/setupengine.cpp
    ${APPCENTER}/appcenterengine.h
    ${APPCENTER}/appcenterengine.cpp
    ${APPCENTER}/snapd.h
    ${APPCENTER}/snapd.cpp
    ${APPCENTER}/appdetails.cpp
    ${APPCENTER}/look.cpp
)

# The QML type registration (generated) includes the singletons' headers.
target_include_directories(asimaos-setup-asima PRIVATE src ${APPCENTER})

qt_add_qml_module(asimaos-setup-asima
    URI AsimaSetupAsima
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/AsimaSetupAsima
    QML_FILES
        Main.qml
        JobCard.qml
        AppRow.qml
        StartPage.qml
        WindowsPage.qml
        AndroidPage.qml
        ToolsPage.qml
        ContainersPage.qml
        MachinesPage.qml
        CategoryPage.qml
        DesignPage.qml
        MaintenancePage.qml
)

target_link_libraries(asimaos-setup-asima PRIVATE
    Qt6::Gui Qt6::Quick Qt6::QuickControls2 Qt6::DBus Qt6::Network
    asimaos_ui
    asimaos_uiplugin
    asimaos_common
)

install(TARGETS asimaos-setup-asima RUNTIME DESTINATION bin)
install(FILES io.github.asimaos.SetupAsima.desktop DESTINATION share/applications)
# At sign-in, until the person's own copy hides it ("Don't show this again"): KDE and COSMIC both
# read /etc/xdg/autostart.
install(FILES io.github.asimaos.SetupAsima-autostart.desktop DESTINATION /etc/xdg/autostart RENAME io.github.asimaos.SetupAsima.desktop)
