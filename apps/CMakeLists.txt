cmake_minimum_required(VERSION 3.24)
# One version for every Asima OS app, shown on each app's About page. It is the public version in
# this flavour's builder/asimaos.conf (ASIMAOS_VERSION, 2027.01.03 for this build);
# ASIMAOS_APPS_VERSION in the
# environment overrides it (each flavour's builder sets its own).
if(DEFINED ENV{ASIMAOS_APPS_VERSION} AND NOT "$ENV{ASIMAOS_APPS_VERSION}" STREQUAL "")
    set(ASIMAOS_APPS_VERSION "$ENV{ASIMAOS_APPS_VERSION}")
else()
    file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/../builder/asimaos.conf ASIMAOS_VERSION_LINE REGEX "^ASIMAOS_VERSION=")
    string(REGEX MATCH "[0-9]+(\\.[0-9]+)*" ASIMAOS_APPS_VERSION "${ASIMAOS_VERSION_LINE}")
endif()
if(NOT ASIMAOS_APPS_VERSION)
    message(FATAL_ERROR "apps version not set: set ASIMAOS_APPS_VERSION or builder/asimaos.conf's ASIMAOS_VERSION")
endif()
project(asimaos-apps VERSION ${ASIMAOS_APPS_VERSION} LANGUAGES CXX)
add_compile_definitions(ASIMAOS_APPS_VERSION="${ASIMAOS_APPS_VERSION}")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Quick QuickControls2 Svg DBus Network LinguistTools)
# Translations: the installer's languages, bn hi ja, for every app.
qt_standard_project_setup(REQUIRES 6.8 I18N_SOURCE_LANGUAGE en I18N_TRANSLATED_LANGUAGES bn hi ja)

# Every QML module is built under one folder, which qmllint and the QML compiler then use as an
# import path (builder/apps-build.sh qmllint), so the apps' imports of Asima.Ui resolve.
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)

# Shared design system (QML module "Asima.Ui"), hardware facts and the engines' plumbing (service
# client, power modes, device readings), linked statically into the apps that use them.
add_subdirectory(ui)
add_subdirectory(sysinfo)
add_subdirectory(common)

# System apps, one job each (apps/DESIGN.md), so each can be finished and left alone on its own
add_subdirectory(asimaos-updater)
add_subdirectory(asimaos-manager)
add_subdirectory(asimaos-gaming)
add_subdirectory(asimaos-appcenter)
add_subdirectory(asimaos-setup-asima)
# The password dialog for administrator tasks, with fingerprint and face buttons (D37)
add_subdirectory(asimaos-polkit-agent)
# Installing and repairing; the first start's set-up (D59)
add_subdirectory(asimaos-installer)
add_subdirectory(asimaos-rescue)
add_subdirectory(asimaos-setup)

# Translations: one set of files for every app, apps/i18n/asimaos_<lang>.ts, built into
# each app (":/i18n"). `cmake --build build/apps --target update_translations` collects new strings.
qt_add_translations(TARGETS asimaos-updater asimaos-manager asimaos-gaming asimaos-appcenter asimaos-setup-asima
                            asimaos-polkit-agent asimaos-installer asimaos-rescue asimaos-setup
                    TS_FILE_BASE asimaos TS_FILE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/i18n RESOURCE_PREFIX /i18n)
