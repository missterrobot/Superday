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
./builds/linux-userspace/src/superday
```

An offscreen check uses `QT_QPA_PLATFORM=offscreen`. That does not verify Wayland overlay behavior.

## One installer with optional hardware acceleration

The provider logos need the Qt SVG image plugin at runtime. Check that the system Qt image formats include SVG before testing the packaged app.

Build the main application with `linux-userspace` above and `-DGGML_NATIVE=OFF -DGGML_CUDA=OFF -DGGML_VULKAN=OFF` for packaging. Build the Vulkan helper separately using the same Qt and compiler. It needs the Vulkan development files and glslc. The packaging script requires Bash, file, binutils, tar and gzip.

```bash
cmake -S src/acceleration -B builds/linux-accelerator -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$PWD/cmake/UserSpaceLinux.cmake" -DCMAKE_BUILD_TYPE=Release
cmake --build builds/linux-accelerator --target superday-accelerator --parallel 3
bash scripts/linux/package.sh
./builds/Superday-Linux-x86_64.run
```

This user-local x86-64 installer puts both binaries in `~/.local/opt/superday`, links `~/.local/bin/superday` and adds a desktop entry. Pass `--cpu-only` to omit or remove the helper. The target system needs compatible Qt, QML and system runtime libraries. The helper also needs a Vulkan loader and compatible discrete GPU driver. No models are bundled. The script was checked with a test payload on Windows. Building and running this package on Linux remains to be verified.

## Developer CUDA build on the RTX 5090

The `linux-userspace-cuda` preset builds a separate executable for the RTX 5090 (`sm_120a`). It requires a CUDA Toolkit with support for that architecture (12.8 or newer), an NVIDIA driver compatible with that toolkit, and a host compiler supported by the toolkit. The user-space preset selects the repository's GCC. If your toolkit requires a different GCC, configure with `-DCMAKE_CUDA_HOST_COMPILER=/path/to/compatible/g++` in a fresh build directory. See [NVIDIA's host compiler compatibility table](https://docs.nvidia.com/cuda/cuda-installation-guide-linux/#host-compiler-support-policy).

With the same `PATH` and `LD_LIBRARY_PATH` exports as above, run:

```bash
cmake --preset linux-userspace-cuda \
  -DCUDAToolkit_ROOT=/usr/local/cuda-13.1 \
  -DCMAKE_CUDA_COMPILER=/usr/local/cuda-13.1/bin/nvcc \
  -DCMAKE_CUDA_HOST_COMPILER=/usr/bin/g++-15
cmake --build --preset linux-userspace-cuda --parallel 4
ctest --preset linux-userspace-cuda
./builds/linux-userspace-cuda/src/superday
```

These paths are for Ubuntu's CUDA 13.1 and GCC 15 packages. Adjust them for a different installation. When `nvcc` is on `PATH`, you can omit `CUDAToolkit_ROOT` and `CMAKE_CUDA_COMPILER`. Use `-DCMAKE_CUDA_ARCHITECTURES` to target a different NVIDIA GPU. The CUDA executable needs the toolkit's CUDA runtime and cuBLAS libraries at launch. If needed, add the directory containing those libraries to `LD_LIBRARY_PATH`. The regular `linux-userspace` preset has no CUDA dependencies.

In **Settings → Transcription**, enable **Hardware acceleration** and select a Whisper model. Run **Play example WAV** in **Live session** and check the active engine. The developer CUDA build uses CUDA directly. The packaged application uses the optional Vulkan helper and can retry a failed decode on CPU. Disable the switch to compare CPU performance. Changes take effect on the next model load.

## What is linked

Qt 6.10 Core, Gui, Qml, Quick, QuickControls2 (Basic), Sql, Network, WebSockets, Concurrent, and Test. zlib. libcrypto (`libcrypto.so.3`) for ChatGPT ID-token checks. libpulse and libsecret when their extracted headers exist (`IC_HAVE_PULSE`, `IC_HAVE_LIBSECRET`). Include `secret.h` before Qt headers and undefine Qt's `signals` macro; GLib uses that identifier.

OpenSSL headers are not in `/usr/include` on this machine. `libssl-dev` was extracted into `.deps/root`, and the multiarch directory `.deps/root/usr/include/x86_64-linux-gnu` is on the include path so `openssl/opensslconf.h` resolves. The shared library is the system `libcrypto.so.3`.

whisper.cpp v1.9.6 is extracted at `.deps/src/whisper.cpp`. When that `CMakeLists.txt` is present, configure adds it as a static library and defines `IC_HAVE_WHISPER`. CUDA is opt-in through `GGML_CUDA`. The build prints a harmless `fatal: ambiguous argument 'HEAD'` because the extracted tree is not a git checkout. Model files are not part of the build. Confirm a download in the app before a `ggml-*.bin` file is fetched. `ggml-base.en.bin` was 147964211 bytes on 2026-12-08.

AppImage and Debian packages are outside the current user-local installer workflow.
