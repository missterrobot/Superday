# Linux build

This machine has no root and no system `g++`, CMake, or Qt development packages. The reproducible path is the user-space toolchain. A machine with Ubuntu Qt 6 development packages can use the `linux-system` preset instead.

## User-space dependencies

```bash
scripts/linux/bootstrap-dev-deps.sh
```

The script installs micromamba under `.deps/`, creates a conda environment with GCC, CMake, and Ninja, and extracts Ubuntu Qt, PulseAudio, libsecret, and related `-dev` packages into `.deps/root` without installing them system-wide. `.deps/` is gitignored.

The conda compiler must use the host sysroot. `cmake/UserSpaceLinux.cmake` sets `--sysroot=/` and `-Wl,-rpath-link,/usr/lib/x86_64-linux-gnu`. Configure through the preset so those flags are applied. `CMAKE_PREFIX_PATH` alone does not find the multiarch Qt package; the preset sets `Qt6_DIR`.

## Configure, build, test

```bash
export PATH="$PWD/.deps/env/bin:$PATH"
export LD_LIBRARY_PATH="$PWD/.deps/root/usr/lib/x86_64-linux-gnu:/usr/lib/x86_64-linux-gnu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
cmake --preset linux-userspace
cmake --build builds/linux-userspace --parallel
ctest --preset linux-userspace
```

`LD_LIBRARY_PATH` is required at build time so `qmltyperegistrar` can load `libQt6QmlCompiler.so.6` from the extracted Qt tree. Configure and build must run outside a sandbox that blocks `linkat` on `/proc/self/fd`, or Qt's QML tools fail while writing their temporary files.

Run the application against the system Qt plugins:

```bash
export QT_PLUGIN_PATH=/usr/lib/x86_64-linux-gnu/qt6/plugins
export QML_IMPORT_PATH="/usr/lib/x86_64-linux-gnu/qt6/qml:$PWD/builds/linux-userspace/src"
./builds/linux-userspace/src/interview-copilot
```

An offscreen check uses `QT_QPA_PLATFORM=offscreen`. That does not verify Wayland overlay behavior.

## What is linked

Qt 6.10 Core, Gui, Qml, Quick, QuickControls2 (Basic), Sql, Network, WebSockets, Concurrent, and Test. zlib. libcrypto (`libcrypto.so.3`) for ChatGPT ID-token checks. libpulse and libsecret when their extracted headers exist (`IC_HAVE_PULSE`, `IC_HAVE_LIBSECRET`). Include `secret.h` before Qt headers and undefine Qt's `signals` macro; GLib uses that identifier.

OpenSSL headers are not in `/usr/include` on this machine. `libssl-dev` was extracted into `.deps/root`, and the multiarch directory `.deps/root/usr/include/x86_64-linux-gnu` is on the include path so `openssl/opensslconf.h` resolves. The shared library is the system `libcrypto.so.3`.

whisper.cpp v1.9.6 is extracted at `.deps/src/whisper.cpp`. When that `CMakeLists.txt` is present, configure adds it as a static CPU library and defines `IC_HAVE_WHISPER`. GPU backends stay off. The build prints a harmless `fatal: ambiguous argument 'HEAD'` because the extracted tree is not a git checkout. Model files are not part of the build. Confirm a download in the app before a `ggml-*.bin` file is fetched. `ggml-base.en.bin` was 147964211 bytes on 2026-12-08.

Release layout, AppImage, and a Debian package are not produced yet. End users are not expected to install this compiler toolchain; packaging is still milestone 10.
