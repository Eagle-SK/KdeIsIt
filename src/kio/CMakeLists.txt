# KIO worker kdeisit: (Dolphin, okná Otvoriť/Uložiť). Index nemá — pýta sa
# bežiaceho KdeIsIt cez D-Bus (src/app/searchservice.h).
add_library(kio_kdeisit MODULE kdeisitworker.cpp)
set_target_properties(kio_kdeisit PROPERTIES OUTPUT_NAME "kdeisit" AUTOMOC ON PREFIX "")
target_compile_definitions(kio_kdeisit PRIVATE TRANSLATION_DOMAIN="kdeisit")
target_link_libraries(kio_kdeisit PRIVATE Qt6::Core Qt6::DBus KF6::KIOCore KF6::I18n)
# KIO hľadá workery len v priečinkoch Qt pluginov. Pri inštalácii do /usr ide
# priamo tam; pri vývojovej inštalácii do ~/.local sa uloží vedľa a do systému
# sa skopíruje ručne (sudo install … /usr/lib/…/qt6/plugins/kf6/kio/), aby
# `cmake --install` nepadal na právach.
if(CMAKE_INSTALL_PREFIX STREQUAL "/usr")
    install(TARGETS kio_kdeisit DESTINATION ${KDE_INSTALL_PLUGINDIR}/kf6/kio)
else()
    install(TARGETS kio_kdeisit DESTINATION ${KDE_INSTALL_LIBDIR}/plugins/kf6/kio)
endif()
