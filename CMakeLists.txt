cmake_minimum_required(VERSION 3.16)

project(FlowForge VERSION 0.1 LANGUAGES CXX)

set(CMAKE_FIND_PACKAGE_PREFER_CONFIG ON)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Quick)

qt_standard_project_setup(REQUIRES 6.8)

qt_add_executable(appFlowForge
    main.cpp
)

qt_add_qml_module(appFlowForge
    URI FlowForge
    VERSION 1.0
    QML_FILES
        Main.qml
        SOURCES VpnService.hpp VpnService.cpp PluginWrapper.hpp PluginWrapper.cpp Config.hpp Config.cpp
)
set_property(TARGET appFlowForge
             PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR
             "${CMAKE_SOURCE_DIR}/android")


set_source_files_properties(assets/icons/icon.png
    PROPERTIES QT_RESOURCE_ALIAS "icons/icon.png")
set_source_files_properties(assets/fonts/Inter-SemiBold.ttf
    PROPERTIES QT_RESOURCE_ALIAS "fonts/Inter-SemiBold.ttf")

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
# If you are developing for iOS or macOS you should consider setting an
# explicit, fixed bundle identifier manually though.
set_target_properties(appFlowForge PROPERTIES
#    MACOSX_BUNDLE_GUI_IDENTIFIER com.example.appFlowForge
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_link_directories(appFlowForge PRIVATE "C:/vcpkg/installed/arm64-android/lib")

target_link_libraries(appFlowForge
    PRIVATE Qt6::Quick boost_json
)

target_include_directories(appFlowForge
  PUBLIC "C:\\vcpkg\\installed\\arm64-android\\include")

include(GNUInstallDirs)
install(TARGETS appFlowForge
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

add_subdirectory(flowforge-plugins)

add_dependencies(appFlowForge PlugSRT)
set_property(TARGET appFlowForge
             PROPERTY QT_ANDROID_EXTRA_LIBS "$<TARGET_FILE:PlugSRT>")
