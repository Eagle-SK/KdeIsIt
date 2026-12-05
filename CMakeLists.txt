cmake_minimum_required(VERSION 3.22)
project(KdeIsIt VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(ECM 6.0 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets DBus)
find_package(KF6 6.0 REQUIRED COMPONENTS CoreAddons Config I18n XmlGui DBusAddons KIO WidgetsAddons)
# GLib má člen `signals` — Qt kľúčové slová vypnuté, používa sa Q_SIGNALS/Q_EMIT
add_compile_definitions(QT_NO_KEYWORDS)

add_subdirectory(src/engine)
add_subdirectory(src/core)
add_subdirectory(src/cli)
add_subdirectory(src/app)
add_subdirectory(src/kio)

ki18n_install(po)

# --- balík .deb (cpack) -------------------------------------------------------
# cmake -B build -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release && cmake --build build && cd build && cpack
set(KDEISIT_HOMEPAGE "https://github.com/Eagle-SK/KdeIsIt" CACHE STRING "Domovská stránka projektu")
set(CPACK_PACKAGE_NAME kdeisit)
set(CPACK_PACKAGE_VENDOR "Jozef Martinský")
set(CPACK_PACKAGE_CONTACT "Jozef Martinský <martinsky@speedex.sk>")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Lightning-fast file search by name for KDE Plasma")
set(CPACK_PACKAGE_DESCRIPTION "KdeIsIt finds files and folders by name instantly, like Everything on Windows.\n It keeps an index in memory, updates it live without root and integrates with Dolphin.")
set(CPACK_PACKAGE_HOMEPAGE_URL "${KDEISIT_HOMEPAGE}")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_GENERATOR DEB)
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_SECTION utils)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "dolphin")
include(CPack)
