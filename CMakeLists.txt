cmake_minimum_required(VERSION 3.10)
project(NGCorector LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt5 REQUIRED COMPONENTS Widgets Core Gui)

# pxlib: по умолчанию берём из соседнего Raz_Geo_converter.
# При необходимости переопределить: cmake -DPX_ROOT=/path/to/px ..
# pxlib: локальная сборка из соседнего Raz_Geo_converter
set(PX_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../Raz_Geo_converter/thirdparty/px"
    CACHE PATH "Path to locally built pxlib (with include/ and lib/)")

# ВНИМАНИЕ: главный заголовок pxlib называется paradox.h
if(NOT EXISTS "${PX_ROOT}/include/paradox.h")
    message(FATAL_ERROR
        "paradox.h not found in ${PX_ROOT}/include. Pass -DPX_ROOT=<path>.")
endif()

# Сборка статическая (libpx.a) — подтягиваем зависимости через pxlib.pc
find_library(PX_LIBRARY
    NAMES libpx.a px
    PATHS "${PX_ROOT}/lib"
    NO_DEFAULT_PATH REQUIRED)

set(ENV{PKG_CONFIG_PATH} "${PX_ROOT}/lib/pkgconfig:$ENV{PKG_CONFIG_PATH}")
find_package(PkgConfig QUIET)
set(PX_DEPS "")
set(PX_DEP_INCLUDES "")
if(PKG_CONFIG_FOUND)
    pkg_check_modules(PX QUIET pxlib)
    if(PX_FOUND)
        set(PX_DEPS ${PX_STATIC_LIBRARIES})
        list(REMOVE_ITEM PX_DEPS px)          # сам px линкуем по полному пути
        set(PX_DEP_INCLUDES ${PX_STATIC_INCLUDE_DIRS})
    endif()
endif()

add_executable(NGCorector
    main.cpp
    pxdocument.cpp
    paradoxmodel.cpp
    sensorsdictionary.cpp
    logconfig.cpp
    curvedialog.cpp
    logview.cpp
    undomanager.cpp
    recalcdialog.cpp
    mainwindow.cpp
    mainwindow.ui
)

target_include_directories(NGCorector PRIVATE
    "${PX_ROOT}/include" ${PX_DEP_INCLUDES})
target_link_libraries(NGCorector PRIVATE
    Qt5::Widgets Qt5::Core Qt5::Gui
    "${PX_LIBRARY}" ${PX_DEPS} m)

# pxlib собрана с поддержкой libgsf, но pxlib.pc не описывает Libs.private.
# Подтягиваем зависимости явно (gsf-1 -> glib-2.0, gobject-2.0, libxml-2.0, z).
find_package(PkgConfig REQUIRED)
pkg_check_modules(GSF REQUIRED IMPORTED_TARGET libgsf-1)
target_link_libraries(NGCorector PRIVATE PkgConfig::GSF)

target_compile_definitions(NGCorector PRIVATE SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

if(WIN32)
    target_sources(NGCorector PRIVATE ngcorector.rc)
endif()
