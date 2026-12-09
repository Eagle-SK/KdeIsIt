add_executable(kdeisit
    main.cpp
    mainwindow.cpp mainwindow.h
    resultsmodel.cpp resultsmodel.h
    searchservice.cpp searchservice.h
    remotesources.cpp remotesources.h
    kdeisit.qrc
)
set_target_properties(kdeisit PROPERTIES AUTOMOC ON AUTORCC ON)
target_compile_definitions(kdeisit PRIVATE KDEISIT_VERSION="${PROJECT_VERSION}" TRANSLATION_DOMAIN="kdeisit")
target_link_libraries(kdeisit PRIVATE
    kdeisit_core
    Qt6::Widgets
    Qt6::DBus
    KF6::CoreAddons
    KF6::ConfigCore
    KF6::I18n
    KF6::XmlGui
    KF6::WidgetsAddons
    KF6::DBusAddons
    KF6::KIOCore
    KF6::KIOGui
    KF6::KIOWidgets
)
install(TARGETS kdeisit ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES sk.martinsky.kdeisit.desktop DESTINATION ${KDE_INSTALL_APPDIR})

# D-Bus aktivácia: doplnok kdeisit: spustí KdeIsIt na pozadí, ak nebeží
configure_file(sk.martinsky.kdeisit.service.in ${CMAKE_CURRENT_BINARY_DIR}/sk.martinsky.kdeisit.service)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/sk.martinsky.kdeisit.service DESTINATION ${KDE_INSTALL_DBUSSERVICEDIR})

# pravý klik na priečinok v Dolphine (lokálne service menu musí byť spustiteľné)
install(PROGRAMS kdeisit-search-folder.desktop DESTINATION ${KDE_INSTALL_DATADIR}/kio/servicemenus)
install(FILES sk.martinsky.kdeisit.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
