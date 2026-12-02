qt_add_executable(asimaos-setup
    src/main.cpp
    src/setupengine.h
    src/setupengine.cpp
)

# The QML type registration (generated) includes the singletons' headers from src/.
target_include_directories(asimaos-setup PRIVATE src)

qt_add_qml_module(asimaos-setup
    URI AsimaSetup
    VERSION 1.0
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/AsimaSetup
    QML_FILES
        Main.qml
        LanguagePage.qml
        AccountPage.qml
        FinishPage.qml
)

target_link_libraries(asimaos-setup PRIVATE
    Qt6::Gui Qt6::Quick Qt6::QuickControls2 Qt6::DBus
    asimaos_ui
    asimaos_uiplugin
    asimaos_sysinfo
)

install(TARGETS asimaos-setup RUNTIME DESTINATION bin)
