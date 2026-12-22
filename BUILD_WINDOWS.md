# Windows build and verification

The native CPU build has been compiled and tested with MinGW x64 on Windows. MSVC, Windows CUDA, physical capture and clean-machine distribution still need separate verification.

## Window rendering

Superday uses Qt Quick for the UI. On Windows with Direct3D 11, if the laptop panel and external monitor use different adapters, the main window selects the adapter driving the external monitor at startup. This can keep the discrete GPU in use while the app is open. Restart Superday after connecting or disconnecting a monitor to repeat selection. Single-adapter, ambiguous, remote and software setups keep Qt's default. The selection is independent of Whisper acceleration.

To check this on a hybrid laptop, launch with `QSG_INFO=1` and `QT_FORCE_STDERR_LOGGING=1` set in the test process and inspect Qt's adapter log. Compare Overview on each display at its native scale. Sweep across the app header and native title bar, then drag the window within and between screens. Repeat after opening Live session and Settings. An explicit `QT_D3D_ADAPTER_INDEX` takes precedence for comparison.

## CPU transcription

Use an optimized build when timing speech. The `windows-cpu` preset uses Ninja and Release with CUDA disabled. It needs an x64 C++20 toolchain, Qt, OpenSSL and zlib from the same kit. The tested MSYS2 UCRT64 kit uses GCC 16.2, Qt 6.12.1, OpenSSL 4.1.1 and zlib. Put the kit's bin directory first on PATH and point CMAKE_PREFIX_PATH at its root. Place whisper.cpp v1.9.6 at `.deps/src/whisper.cpp` before configuring.

```bat
cmake --preset windows-cpu
cmake --build --preset windows-cpu --parallel 4
ctest --preset windows-cpu
```

For internal rehearsals, configure a separate build directory with `cmake --preset windows-cpu -B builds/windows-internal -DSUPERDAY_INTERNAL_TESTING=ON` and build it with `cmake --build builds/windows-internal --target superday`. This produces `superday-internal.exe`, which skips the per-call transcript confirmation. **Settings → Transcription → Save transcripts** defaults to on. Leave this option off for distribution.

Confirm the configure output reports whisper.cpp and the CPU backend. With MinGW, deploy Qt and the matching compiler runtimes before launching outside the development shell.

Windows PDF preview uses the system PDF renderer through a small local helper. CMake builds `superday-pdf.exe` with the Windows .NET Framework 4 compiler and WinRT metadata. Keep it beside `superday.exe` when copying a build. The installer includes it in every installation. The `windowsPdfPreview` test checks two generated pages and their colors. Preview falls back to extracted text on rendering failure or for PDFs over 32 pages.

In **Settings → Transcription**, choose **base.en** for a single, faster CPU model. With **small.en** selected and **base.en** installed through Superday, the status shows `base.en live previews` after loading. CPU previews and early pause checks shorten unused encoder padding. The selected model handles pause checks, full windows, final captions and question recovery. A second model uses extra memory. No model is downloaded automatically.

To check the pipeline, replay **Example Questions.wav** from the question bank. Time the first visible caption separately from the final correction. Check the transition from debt capacity to the valuation multiples question, including the word EBITDA. Repeat with the selected model alone. The narrated example uses its own 800 ms pause rule. Test a physical loopback source separately because WAV replay bypasses device capture. Try a complete saved question, pause halfway through a second question, then correct a number in a third. Check for a single answer to each complete request. See [pause thresholds and checks](docs/ZOOM_QA.md#what-the-checks-mean).

## One installer with optional hardware acceleration

Install the matching Qt SVG image plugin (`mingw-w64-ucrt-x86_64-qt6-svg` in MSYS2). The deployed application needs `Qt6Svg.dll` and `imageformats/qsvg.dll` for the provider logos.

Use the same Release application for every Windows machine. The installer includes a separate Vulkan transcription helper by default. The helper needs a compatible discrete GPU and driver. The application can start and transcribe on CPU without the helper. Model files are acquired separately in the app.

With the UCRT64 kit above, install Vulkan headers, the Vulkan loader, shaderc, SPIR-V headers, glslang and NSIS in the same kit. From PowerShell in the repository root, after building the CPU preset, run

```powershell
$kit = "$env:LOCALAPPDATA\msys64\ucrt64"
$env:Path = "$kit\bin;$env:Path"
cmake -S src/acceleration -B builds/windows-accelerator -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_PREFIX_PATH=$kit"
cmake --build builds/windows-accelerator --target superday-accelerator --parallel 3
.\scripts\windows\package.ps1 -Build "$PWD\builds\windows-cpu" -GpuBuild "$PWD\builds\windows-accelerator" -Kit $kit
```

The unsigned local installer is written to `%LOCALAPPDATA%\SuperdayDev\windows-release\Superday-Setup.exe`. Its default destination is `%LOCALAPPDATA%\Programs\Superday`. Clear the optional component at install time for CPU-only use. Re-run the installer to add it later. For isolated tests use `/S /PORTABLE` with an optional `/CPUONLY` and a final `/D=absolute-path`. Portable mode skips Start menu and uninstall registration.

In **Settings → Transcription**, **Hardware acceleration** takes effect on the next model load. The status shows the active device or CPU fallback. If the helper fails during a decode, the app retries that audio on CPU and keeps using CPU for the loaded model. The switch has no effect on Ollama or Qt rendering.

To exercise real speech in `superday_tests.exe whisperEngineRouting`, set `SUPERDAY_TEST_MODEL` to a local English model and `SUPERDAY_TEST_WAV` to the absolute path of `.deps/src/whisper.cpp/samples/jfk.wav`. Set `SUPERDAY_EXPECT_GPU=1` when testing with a compatible GPU and the helper and loader next to the test executable. Use `0` for the CPU-only install. Both tests also check explicit CPU selection.

## MSVC build

Use an x64 developer command prompt with MSVC, Ninja, CMake and a matching Qt 6 kit. Include Core, Gui, Qml, Quick, QuickControls2, Sql, Network, WebSockets, Concurrent and Test. Provide x64 zlib and OpenSSL 3 development files for the same toolchain. Set `CMAKE_PREFIX_PATH`, `ZLIB_ROOT` and `OPENSSL_ROOT_DIR` if the packages are outside the search path.

For local transcription, make sure the whisper.cpp source tree includes `.deps/src/whisper.cpp/CMakeLists.txt` **before** configuring. The build can succeed without Whisper when the directory is missing. The Linux CUDA preset uses Linux compiler paths.

```bat
cmake -S . -B builds\windows-x64 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build builds\windows-x64 --parallel
ctest --test-dir builds\windows-x64 --output-on-failure
where /r builds\windows-x64 superday.exe
```

Run `windeployqt --qmldir qml` with the full executable path returned above. Check the SQL driver, OpenSSL, zlib, compiler runtimes and PDF preview on a clean machine.

## Audio boundaries

**Zoom only** requires Windows build 20348 or later and a single active Zoom desktop process. Superday requests [process loopback](https://learn.microsoft.com/en-us/samples/microsoft/windows-classic-samples/applicationloopbackaudio-sample/) for that process and its children. No matching process or multiple active candidates should produce a waiting state. Unsupported systems, activation errors and timeouts should report an error without opening a playback device. Audio already mixed inside the Zoom process cannot be separated.

**PC output** explicitly captures the selected playback device mix. Microphone capture is a separate input used for a two-sided transcript. The Windows adapter converts 16-bit PCM and 32-bit floating-point device formats.

With local transcription, **Play example** uses the WAV directly for the meter, transcription and question recovery. While the file plays, the app ignores device packets, including its own delayed speaker output. Pausing the example or reaching the end returns a running session to its selected device. A live OpenAI API session continues to use the selected device.

### Example replay regression check

1. Choose local Whisper and **Prepared only**. Play the downloaded example from Live session before starting a session. Listen for the question about specific responsibility on a transaction and the most challenging part of the speaker's involvement.
2. Select **PC output** for the same speakers, start a notes-only session and replay the example. The same question should appear once with the same wording. For an instrumented run, count 1,781,600 samples at 16 kHz over the 111.35-second file. Count only samples received during playback.
3. Pause the example, play a separate spoken test clip and check that the meter and transcript follow the selected device. Resume the example and verify the device no longer contributes words. Repeat after the example ends to check that live input returns.

## Native acceptance checks

Use a permissioned test call, synthetic speech and a disposable profile.

1. With an unrelated player already active, select **Zoom only**. Confirm an idle meter and waiting state before Zoom joins. Play different sentences through Zoom and the player. Only the Zoom sentences should reach live transcription. Stop Zoom first and verify the app returns to waiting.
2. Repeat while changing audio devices, leaving and rejoining the meeting, and stopping immediately after starting. Verify a failed activation leaves capture off. Test **PC output** separately.
3. Save a two-sided transcript. Confirm the microphone appears on the correct side and never triggers live answers. Check mute, pause, immediate stop and playback of a practice recording.
4. Verify the native file picker, PDF preview, overlay placement, focus, opacity, keep-above behavior, DPI and monitor changes. Check reminder icon cleanup and full process exit.
   - Place the answer and Notes windows over a high-contrast striped background with their right edges aligned. Turn on **Frosted background**. Check the desktop image at the join between the two windows. The stripes should remain sharp outside both curves while the answer panel blurs its interior on supported systems.
   - Repeat after resizing, collapsing the answer panel and toggling blur. Check at 100%, 125% and 150% scaling. The native window region and Qt's own image both miss blur drawn later by the Windows compositor.
5. Test a session-only key and an explicitly saved test key across restarts. Verify ChatGPT reconnect, Credential Manager, vault unlock and sign-out using only test accounts. Keep credentials and private transcripts out of logs.
6. Start a session, type a note, then put the laptop to sleep. After wake, check **Paused after sleep** on Live session and verify that navigation and **Stop session** work. Choose **Resume** and verify the original source, both overlays and the pending note. Repeat with the selected output unplugged. Superday must wait for the original device and keep capture off. Check a second session after stopping.
7. Open Live session with a cold model and play the example. Switch tabs during startup and check the opening sentence. Verify a second play reuses the model. Test both automatic acceleration and forced CPU with the same installer.
8. Record the Windows build, compiler, devices, test results and any omissions in `PROJECT_STATUS.md`.
