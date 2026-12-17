# Windows build and verification

The shared application and tests cross-linked on Linux with MinGW x64 and Qt 6.10.2. The application included CPU Whisper. This check did not run either executable on Windows, produce a distributable package, or verify MSVC or Windows CUDA.

## Native build

Use an x64 developer command prompt with MSVC, Ninja, CMake and a matching Qt 6 kit. Include Core, Gui, Qml, Quick, QuickControls2, Sql, Network, WebSockets, Concurrent and Test. Provide x64 zlib and OpenSSL 3 development files for the same toolchain. Set `CMAKE_PREFIX_PATH`, `ZLIB_ROOT` and `OPENSSL_ROOT_DIR` if the packages are outside the search path.

For local transcription, make sure the whisper.cpp source tree includes `.deps/src/whisper.cpp/CMakeLists.txt` **before** configuring. The build can succeed without Whisper when the directory is missing. The Linux CUDA preset uses Linux compiler paths.

```bat
cmake -S . -B builds\windows-x64 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build builds\windows-x64 --parallel
ctest --test-dir builds\windows-x64 --output-on-failure
where /r builds\windows-x64 superday.exe
```

These native commands still need a Windows run. Run `windeployqt --qmldir qml` with the full executable path returned above. Check the SQL driver, OpenSSL, zlib and compiler runtime dependencies on a clean machine. PDF preview searches beside Superday for `pdftocairo.exe`, then uses the program search path.

## Audio boundaries

**Zoom only** requires Windows build 20348 or later and a single active Zoom desktop process. Superday requests [process loopback](https://learn.microsoft.com/en-us/samples/microsoft/windows-classic-samples/applicationloopbackaudio-sample/) for that process and its children. No matching process or multiple active candidates should produce a waiting state. Unsupported systems, activation errors and timeouts should report an error without opening a playback device. Audio already mixed inside the Zoom process cannot be separated.

**PC output** explicitly captures the selected playback device mix. Microphone capture is a separate input used for a two-sided transcript. The Windows adapter converts 16-bit PCM and 32-bit floating-point device formats.

## Native acceptance checks

Use a permissioned test call, synthetic speech and a disposable profile.

1. With an unrelated player already active, select **Zoom only**. Confirm an idle meter and waiting state before Zoom joins. Play different sentences through Zoom and the player. Only the Zoom sentences should reach live transcription. Stop Zoom first and verify the app returns to waiting.
2. Repeat while changing audio devices, leaving and rejoining the meeting, and stopping immediately after starting. Verify a failed activation leaves capture off. Test **PC output** separately.
3. Save a two-sided transcript. Confirm the microphone appears on the correct side and never triggers live answers. Check mute, pause, immediate stop and playback of a practice recording.
4. Verify the native file picker, PDF preview, overlay placement, focus, opacity, keep-above behavior, DPI and monitor changes. Check reminder icon cleanup and full process exit.
5. Test a session-only key and an explicitly saved test key across restarts. Verify ChatGPT reconnect, Credential Manager, vault unlock and sign-out using only test accounts. Keep credentials and private transcripts out of logs.
6. Record the Windows build, compiler, devices, test results and any omissions in `PROJECT_STATUS.md`. Run the same checks with CUDA if shipping a GPU build.
