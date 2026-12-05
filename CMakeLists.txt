cmake_minimum_required(VERSION 3.16)
project(EmeraldFormats
    VERSION 0.0.0 #neo: unversioned
    DESCRIPTION "Library for modifying and parsing LCE formats"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
find_package(ZLIB REQUIRED)

add_library(emerald_formats
    src/Pck.cpp
    src/Col.cpp
    src/Arc.cpp
    src/Loc.cpp
    src/Grf.cpp
    src/LzxXmem.cpp
)
add_library(EmeraldFormats::emerald_formats ALIAS emerald_formats)
target_include_directories(emerald_formats
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(emerald_formats PUBLIC ZLIB::ZLIB)

install(TARGETS emerald_formats
    EXPORT EmeraldFormatsTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)
install(DIRECTORY include/ DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES README.md LICENSE DESTINATION "${CMAKE_INSTALL_DOCDIR}")
install(EXPORT EmeraldFormatsTargets
    FILE EmeraldFormatsTargets.cmake
    NAMESPACE EmeraldFormats::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/EmeraldFormats"
)

configure_package_config_file(
    cmake/EmeraldFormatsConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/EmeraldFormatsConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/EmeraldFormats"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/EmeraldFormatsConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/EmeraldFormatsConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/EmeraldFormatsConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/EmeraldFormats"
)
