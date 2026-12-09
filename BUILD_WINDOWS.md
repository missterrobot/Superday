# Windows build

The Windows adapters are source-only on this Linux host. They have not been compiled or executed. Do not treat a Linux build as Windows verification.

## Sources

Compiled only when `WIN32` is set:

- `src/platform/windows/WasapiAudioCapture.cpp` — WASAPI capture and loopback behind the shared `AudioCaptureService` interface. Non-PCM16 formats are not converted on this path yet.
- `src/platform/windows/WindowsCredentialStore.cpp` — `CredWriteW`. The shared `CredentialStore` does not call it yet.

No Win32 headers are required to build the Linux executable.

## Intended native build

Use a Windows 10 or 11 x64 machine, or a Windows CI runner, with MSVC and a matching Qt 6 kit (Core, Gui, Qml, Quick, QuickControls2, Sql, Network, WebSockets, Concurrent). ChatGPT sign-in also needs OpenSSL libcrypto. whisper.cpp can be built from `.deps/src/whisper.cpp` the same way as on Linux; that subdirectory has not been configured with MSVC.

```bat
cmake -S . -B builds\windows-x64 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build builds\windows-x64 --parallel
ctest --test-dir builds\windows-x64
windeployqt --qmldir qml builds\windows-x64\src\interview-copilot.exe
```

Those commands are the planned layout. They have not been run. Cross-compilation from Linux is not assumed to work for the Qt Quick and WASAPI dependencies.

Place portable output under `builds/windows-x64/`. A single-file executable is not required.

## Manual verification still required

- Microphone capture and authorized output capture
- Device removal and default-device changes
- Overlay always-on-top, opacity, DPI, and monitor placement
- Credential Manager storage
- Global shortcuts, with in-window controls as the fallback

Record results in `PROJECT_STATUS.md` only after a Windows process actually runs.
