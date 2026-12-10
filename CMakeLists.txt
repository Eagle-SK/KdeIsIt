cmake_minimum_required(VERSION 3.22)
project(KdeIsIt VERSION 0.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

# Len server (bez Qt a KDE): cmake -DKDEISIT_SERVER_ONLY=ON → engine + kdeisit-server
option(KDEISIT_SERVER_ONLY "Build only kdeisit-server (no Qt/KDE)" OFF)

# Balík .deb sa dá nainštalovať len na vydaní, na ktorom vznikol (verzie knižníc v závislostiach),
# preto má vydanie v názve súboru, napr. kdeisit_0.2.0_ubuntu26.04_amd64.deb. Prípona sa berie
# z /etc/os-release; iná sa dá vnútiť cez -DKDEISIT_DEB_SUFFIX=…
set(KDEISIT_DEB_SUFFIX "" CACHE STRING "Suffix of the .deb file name (default: distribution and release, e.g. ubuntu26.04)")
if(NOT KDEISIT_DEB_SUFFIX AND EXISTS /etc/os-release)
    file(STRINGS /etc/os-release _os_id REGEX "^ID=")
    file(STRINGS /etc/os-release _os_version REGEX "^VERSION_ID=")
    string(REGEX REPLACE "^ID=\"?([^\"]*)\"?$" "\\1" _os_id "${_os_id}")
    string(REGEX REPLACE "^VERSION_ID=\"?([^\"]*)\"?$" "\\1" _os_version "${_os_version}")
    set(KDEISIT_DEB_SUFFIX "${_os_id}${_os_version}")
endif()

if(KDEISIT_SERVER_ONLY)
    include(GNUInstallDirs)
    set(KDE_INSTALL_TARGETS_DEFAULT_ARGS RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    add_subdirectory(src/engine)
    add_subdirectory(src/core)
    add_subdirectory(src/server)

    # balík kdeisit-server: cmake -B build -DKDEISIT_SERVER_ONLY=ON -DCMAKE_INSTALL_PREFIX=/usr … && cd build && cpack
    set(CPACK_PACKAGE_NAME kdeisit-server)
    set(CPACK_PACKAGE_VENDOR "Jozef Martinský")
    set(CPACK_PACKAGE_CONTACT "Jozef Martinský <martinsky@speedex.sk>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Server-side index for KdeIsIt network drives")
    set(CPACK_PACKAGE_DESCRIPTION "kdeisit-server indexes folders on a server and keeps the index up to date.\n KdeIsIt on a computer that mounts these folders with sshfs downloads the index\n over SSH and finds files on the network drive instantly. No graphics needed.")
    set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/Eagle-SK/KdeIsIt")
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    set(CPACK_GENERATOR DEB)
    if(KDEISIT_DEB_SUFFIX)
        set(CPACK_DEBIAN_FILE_NAME "kdeisit-server_${PROJECT_VERSION}_${KDEISIT_DEB_SUFFIX}_amd64.deb")
    else()
        set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
    endif()
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
    set(CPACK_DEBIAN_PACKAGE_DEPENDS "rsync, systemd")
    set(CPACK_DEBIAN_PACKAGE_SECTION utils)
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        "${CMAKE_CURRENT_SOURCE_DIR}/src/server/postinst;${CMAKE_CURRENT_SOURCE_DIR}/src/server/prerm;${CMAKE_CURRENT_SOURCE_DIR}/src/server/postrm;${CMAKE_CURRENT_SOURCE_DIR}/src/server/conffiles")
    set(CPACK_INSTALL_DEFAULT_DIRECTORY_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
    set(CPACK_DEBIAN_PACKAGE_CONTROL_STRICT_PERMISSION ON)
    include(CPack)
    return()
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
add_subdirectory(src/server)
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
if(KDEISIT_DEB_SUFFIX)
    set(CPACK_DEBIAN_FILE_NAME "kdeisit_${PROJECT_VERSION}_${KDEISIT_DEB_SUFFIX}_amd64.deb")
else()
    set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
endif()
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_SECTION utils)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "dolphin")
include(CPack)
