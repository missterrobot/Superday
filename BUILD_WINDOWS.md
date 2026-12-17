# Windows build

Superday is one C++20 / Qt 6 tree. On Windows the executable uses WASAPI, Credential Manager, the system file dialog, and normal Win32 window stacking. The Linux build continues to use PulseAudio, Secret Service, and KWin. This repository has not been compiled or launched on a Windows machine. A Linux build does not verify the Windows path.

## What the Windows build includes

- Microphone capture and playback-device loopback through WASAPI. Mix formats are 16-bit PCM or 32-bit float, including `WAVE_FORMAT_EXTENSIBLE`. Other formats report an error instead of dropping audio.
- **Zoom only** uses per-process loopback (`ActivateAudioInterfaceAsync` on `VAD\Process_Loopback`) for one `Zoom.exe`. It waits when Zoom is missing or ambiguous, and it does not fall back to the mixed device. That API needs Windows 10 version 2004 or newer.
- A second WASAPI client captures the selected microphone when a transcript asks for Zoom plus a microphone.
- Device arrival, removal, and default-device changes refresh the list. Losing the open device stops that capture.
- OpenAI keys and named secrets go to Credential Manager under `Superday/credential/<account>`. Interview vault keys use `Superday/<id>`. A rejected write stays in process memory for the session, matching the Linux fallback.
- Open and save dialogs use `GetOpenFileNameW` / `GetSaveFileNameW`.
- Overlay placement uses Qt window geometry. **Keep above** sets `WS_EX_TOPMOST`. Blur stays off. Reminders use a notification-area balloon.
- No global keyboard hook and no screen-capture exclusion.

## Requirements

Use Windows 10 or 11 x64 with the MSVC toolchain (the x64 developer environment), CMake 3.21 or newer, and Ninja. Install a matching Qt 6 kit with Core, Gui, Qml, Quick, QuickControls2, Sql, Network, WebSockets, Concurrent, and Test. ChatGPT sign-in and the interview vault need OpenSSL 3 (`libcrypto`). whisper.cpp is optional: when `.deps/src/whisper.cpp` is present it is built as a static CPU library, the same layout as Linux. CUDA is not part of this preset.

Point CMake at Qt and OpenSSL if they are not on the default search path:

```bat
set CMAKE_PREFIX_PATH=C:\Qt\6.10.2\msvc2022_64
set OPENSSL_ROOT_DIR=C:\Program Files\OpenSSL-Win64
```

`OPENSSL_ROOT_DIR` should contain `include\openssl` and `lib\libcrypto.lib` (the import library). Copy `libcrypto-3-x64.dll` next to `superday.exe` after deployment if OpenSSL is not already on `PATH`.

## Configure, build, test

From the repository root, in the MSVC x64 environment:

```bat
cmake --preset windows-msvc
cmake --build --preset windows-msvc --parallel
ctest --preset windows-msvc
windeployqt --qmldir qml builds\windows-x64\src\superday.exe
```

The preset writes `builds\windows-x64`. `qt_add_executable` marks the app as a GUI subsystem binary. `windeployqt` copies the Qt libraries, QML plugins, and the SQLite driver. Check that `plugins\sqldrivers\qsqlite.dll` is beside the executable's plugin folder. A single-file executable is not required.

Page preview still shells out to `pdftocairo` when that program is on `PATH`. Qt PDF is not linked.

These commands are the intended native layout. They have not been run on Windows.

A MinGW cross link on Linux, using Qt 6.10.2 `win64_mingw`, produced `superday.exe` and `superday_tests.exe`. That is a link check, not a Windows execution. The `windows-msvc` preset remains the build to use on a Windows machine.

## Manual verification still required

- Microphone capture, device loopback, and Zoom-only process loopback
- Device removal and default-device changes
- Playback of a prepared WAV
- Overlay always-on-top, opacity, DPI, and monitor placement
- Credential Manager readback after a restart
- Notification-area reminders
- The system file dialog for import and export

Record results in `PROJECT_STATUS.md` only after a Windows process actually runs.
