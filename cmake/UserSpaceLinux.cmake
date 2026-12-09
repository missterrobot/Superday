# User-space Linux toolchain.
# The conda compiler defaults to its own sysroot, which hides the Ubuntu
# libraries Qt 6 is linked against. Force the host sysroot.

if(NOT DEFINED IC_DEPS_ROOT)
    get_filename_component(IC_DEPS_ROOT "${CMAKE_CURRENT_LIST_DIR}/../.deps" ABSOLUTE)
endif()

set(CMAKE_CXX_COMPILER "${IC_DEPS_ROOT}/env/bin/x86_64-conda-linux-gnu-g++" CACHE FILEPATH "" FORCE)
set(CMAKE_C_COMPILER "${IC_DEPS_ROOT}/env/bin/x86_64-conda-linux-gnu-gcc" CACHE FILEPATH "" FORCE)

set(QT_PREFIX "${IC_DEPS_ROOT}/root/usr")
set(Qt6_DIR "${QT_PREFIX}/lib/x86_64-linux-gnu/cmake/Qt6" CACHE PATH "" FORCE)
list(PREPEND CMAKE_PREFIX_PATH "${QT_PREFIX}")

set(CMAKE_CXX_FLAGS_INIT "--sysroot=/")
set(CMAKE_C_FLAGS_INIT "--sysroot=/")
set(CMAKE_EXE_LINKER_FLAGS_INIT "--sysroot=/ -Wl,-rpath-link,/usr/lib/x86_64-linux-gnu")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "--sysroot=/ -Wl,-rpath-link,/usr/lib/x86_64-linux-gnu")

set(ENV{PKG_CONFIG_PATH} "${QT_PREFIX}/lib/x86_64-linux-gnu/pkgconfig:${QT_PREFIX}/lib/pkgconfig")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "/")
