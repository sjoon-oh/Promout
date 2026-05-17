cmake_minimum_required(VERSION 3.21)

project(Promout
    VERSION 0.8.0
    DESCRIPTION "Promout Qt/QML desktop application"
    LANGUAGES CXX
)

# Kdenlive uses a root CMakeLists.txt that configures options/dependencies and then
# delegates to subdirectories such as src, data, and tests. This project keeps that
# maintainable high-level shape while avoiding Kdenlive-specific dependencies.

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Qml
    Quick
    QuickControls2
    QuickDialogs2
    Sql
)

qt_standard_project_setup(REQUIRES 6.5)

add_subdirectory(src)
add_subdirectory(data)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()

include(GNUInstallDirs)
install(FILES README.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
install(DIRECTORY LICENSES DESTINATION ${CMAKE_INSTALL_DOCDIR})
