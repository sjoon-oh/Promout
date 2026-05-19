set(PROMOUT_TARGET Promout)
set(PROMOUT_CORE_TARGET Promout_core)
set(PROMOUT_URI Promout)
set(PROMOUT_BACKEND_URI Promout.Backend)
set(PROMOUT_APP_ID com.promout.app)

add_library(${PROMOUT_CORE_TARGET} STATIC
    core/appcore.cpp
    core/appcore.h
    prompt/promptcommandregistry.cpp
    prompt/promptcommandregistry.h
    prompt/promptcontroller.cpp
    prompt/promptcontroller.h
    prompt/promptdatabasemigrator.cpp
    prompt/promptdatabasemigrator.h
    prompt/promptgraphmodel.cpp
    prompt/promptgraphmodel.h
    prompt/promptmarkdownworkspace.cpp
    prompt/promptmarkdownworkspace.h
    prompt/promptnode.h
    prompt/promptrepository.cpp
    prompt/promptrepository.h
    prompt/promptrevision.h
    prompt/prompttreemodel.cpp
    prompt/prompttreemodel.h
    storage/databasemanager.cpp
    storage/databasemanager.h
)

target_include_directories(${PROMOUT_CORE_TARGET}
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(${PROMOUT_CORE_TARGET}
    PUBLIC
        Qt6::Core
        Qt6::Gui
        Qt6::Sql
)

qt_add_executable(${PROMOUT_TARGET}
    MACOSX_BUNDLE
    main.cpp
)

set(PROMOUT_ICON_PNG "${CMAKE_CURRENT_SOURCE_DIR}/../data/icons/promout-256.png")
set_source_files_properties(${PROMOUT_ICON_PNG} PROPERTIES QT_RESOURCE_ALIAS icons/promout-256.png)
qt_add_resources(${PROMOUT_TARGET} "promout_resources"
    PREFIX "/"
    FILES
        ${PROMOUT_ICON_PNG}
)

if(APPLE)
    set(PROMOUT_MACOS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/../data/icons/promout.icns")
    set_source_files_properties(${PROMOUT_MACOS_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
    target_sources(${PROMOUT_TARGET} PRIVATE ${PROMOUT_MACOS_ICON})
endif()

if(WIN32)
    target_sources(${PROMOUT_TARGET} PRIVATE promout.rc)
endif()

target_compile_definitions(${PROMOUT_TARGET}
    PRIVATE
        PROMOUT_URI="${PROMOUT_URI}"
        PROMOUT_BACKEND_URI="${PROMOUT_BACKEND_URI}"
        PROMOUT_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(${PROMOUT_TARGET}
    PRIVATE
        ${PROMOUT_CORE_TARGET}
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::QuickDialogs2
        Qt6::Sql
)

qt_add_qml_module(${PROMOUT_TARGET}
    URI ${PROMOUT_URI}
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/components/CommandPalette.qml
        qml/components/CustomCopyDialog.qml
        qml/components/PromptEditor.qml
        qml/components/PromptEditPopup.qml
        qml/components/PromptInspector.qml
        qml/components/PromptMapView.qml
        qml/components/PromptNavigator.qml
        qml/components/PromoutIcon.qml
        qml/components/PromoutMessageWindow.qml
        qml/components/PromoutTheme.qml
        qml/components/PromoutToolButton.qml
        qml/components/PromptNodeCard.qml
        qml/components/PromptOutlineView.qml
        qml/components/StatusPanel.qml
)

set_target_properties(${PROMOUT_TARGET} PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "Promout"
    MACOSX_BUNDLE_DISPLAY_NAME "Promout"
    MACOSX_BUNDLE_ICON_FILE "promout.icns"
    MACOSX_BUNDLE_GUI_IDENTIFIER "${PROMOUT_APP_ID}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
)

include(GNUInstallDirs)
install(TARGETS ${PROMOUT_TARGET}
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
