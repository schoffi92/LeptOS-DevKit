# leptos.cmake - a CMake toolchain file: build a CMake project for LeptOS
# with the devkit (docs/libraries.md).
#
#   cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=<devkit>/cmake/leptos.cmake
#   cmake --build build
#
# The compiler is the devkit's leptos-cc (this machine's gcc with LeptOS's
# headers and libraries), or with -DLEPTOS_CLANG=ON (or LEPTOS_CLANG=1 in
# the environment) leptos-clang, clang for LeptOS; C++ goes to leptos-c++ or
# leptos-clang++. Those come with the LeptOS DevKit repository's ports
# (docs/cpp.md there). find_package(PkgConfig) finds the devkit's
# libraries through its lib/pkgconfig, find_path and find_library look only
# in the devkit. CMake builds programs and static libraries with it; a shared
# library of your own is leptos-cc -shared (docs/libraries.md, "A pack's own
# libraries"). In CMakeLists.txt, LEPTOS is true.

set(CMAKE_SYSTEM_NAME Generic)          # no shared libraries, no rpaths
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(LEPTOS TRUE)

get_filename_component(LEPTOS_DEVKIT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)

# try_compile projects read this file again: they get LEPTOS_CLANG too.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES LEPTOS_CLANG)
if(NOT DEFINED LEPTOS_CLANG AND "$ENV{LEPTOS_CLANG}")
    set(LEPTOS_CLANG ON)
endif()
if(LEPTOS_CLANG)
    if(NOT EXISTS "${LEPTOS_DEVKIT}/clang/bin/clang")
        message(FATAL_ERROR "LEPTOS_CLANG: clang is not in the devkit: run ports/clang/build.sh")
    endif()
    set(CMAKE_C_COMPILER "${LEPTOS_DEVKIT}/bin/leptos-clang")
    # C++: leptos-clang++ (clang++ and its own libc++, from the same build).
    if(EXISTS "${LEPTOS_DEVKIT}/clang/leptos/include/c++/v1/__config")
        set(CMAKE_CXX_COMPILER "${LEPTOS_DEVKIT}/bin/leptos-clang++")
    endif()
else()
    set(CMAKE_C_COMPILER "${LEPTOS_DEVKIT}/bin/leptos-cc")
    # C++: leptos-c++ (this machine's g++ and libc++), once
    # ports/libcxx/build.sh has put libc++ in the devkit (docs/cpp.md).
    if(EXISTS "${LEPTOS_DEVKIT}/include/c++/v1/__config")
        set(CMAKE_CXX_COMPILER "${LEPTOS_DEVKIT}/bin/leptos-c++")
    endif()
endif()
set(CMAKE_EXECUTABLE_SUFFIX "")

# From the name leptos-cc (or leptos-clang) CMake guesses a "leptos-" tool
# prefix and looks for leptos-ar and leptos-ranlib, which don't exist:
# static libraries are made with this machine's own ar and ranlib (AR and
# RANLIB choose others).
if(DEFINED ENV{AR})
    set(CMAKE_AR "$ENV{AR}" CACHE FILEPATH "Archiver")
else()
    find_program(CMAKE_AR NAMES ar)
endif()
if(DEFINED ENV{RANLIB})
    set(CMAKE_RANLIB "$ENV{RANLIB}" CACHE FILEPATH "Ranlib")
else()
    find_program(CMAKE_RANLIB NAMES ranlib)
endif()

# Look for headers, libraries and packages in the devkit, never in this
# machine's /usr; programs (code generators, say) on this machine.
set(CMAKE_FIND_ROOT_PATH "${LEPTOS_DEVKIT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# pkg-config: the devkit's .pc files only.
set(ENV{PKG_CONFIG_LIBDIR} "${LEPTOS_DEVKIT}/lib/pkgconfig")
set(ENV{PKG_CONFIG_PATH} "")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "")
