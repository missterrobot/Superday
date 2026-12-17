# Known limitations

Updated 2026-12-08.

- No passwordless sudo. The compiler and Qt headers are a user-space bootstrap, not the distribution toolchain.
- The app has been started with the offscreen platform. The revised profile, resume, and job screens have not been clicked through on the Plasma desktop.
- PDF preview depends on `pdftocairo` from poppler-utils. It is not linked into the binary. If the tool is missing, the page view says the original file cannot be rendered and the user can still open the file with the system viewer.
- Qt PDF was not added. That module is GPL-3 or a commercial Qt license, not LGPL.
- ChatGPT sign-in is compiled and has not been completed in a browser. Until that happens, plan inference is unavailable. A missing grant does not switch the task to the billed API key.
- Ollama 0.40.15 answered on `127.0.0.1:11434` on 2026-12-08 and listed no models. Generation, embeddings, and model download are unimplemented until a model exists. The app does not install Ollama.
- whisper.cpp 1.9.6 is linked with GPU disabled. `nvidia-smi` sees a GeForce RTX 5090, and Ollama's own runner can use that GPU, but `nvcc` is not installed so this build cannot enable CUDA. No `ggml-*.bin` file is in the repository. `~/Downloads/ggml-tiny.bin` is present and is not imported until the system file dialog selects it. The example WAV is 19642184 bytes and has not been transcribed.
- Default transcription is local Whisper. OpenAI Realtime runs only when transcription is set to the OpenAI API and a key is stored.
- Hash retrieval scores are overlap plus a feature hash. They are not probabilities and they are not `text-embedding-3-small`.
- Resumes imported before schema v2 have no copied original file. Upload them again to preview pages. A database backup is written to `interview-copilot.sqlite.bak-before-v2` on the first v2 open.
- The overlay uses `Qt.Tool`, frameless, and stay-on-top hints. Layer-shell attachment is not implemented. Those hints do not guarantee stacking, position, or focus on Wayland. The window is not claimed to be invisible to screen capture.
- Pulse capture asks the server for 48 kHz mono S16LE and also converts float32le if that is what the stream delivers. Enumeration and a real capture have not been run in this session. Other sample formats report an error.
- The Windows path (WASAPI microphone, output loopback, Zoom process loopback, Credential Manager, the system file dialog, overlay stacking, and reminder balloons) is compiled only when `WIN32` is set. A MinGW cross link produced `superday.exe`, and that executable has not been run. Zoom-only capture does not fall back to the mixed output. Global shortcuts are still not registered.
- Global shortcuts are not registered. Session controls are in the window.
- PDF extraction reads literal text from content streams. Scanned pages are reported as a limitation. There is no OCR. Complex multi-column layout is best-effort.
- Question search uses the in-memory hybrid index. The FTS5 table is created and unused.
- Local hash embeddings are a fallback when OpenAI embeddings are absent. They are not `text-embedding-3-small`.
- Preparation and refinement clients are implemented and have not been called with a live key. The refinement client does not stream `response.output_text.delta` yet.
- Transcription keywords sent from the app are fact categories, not a domain vocabulary list. The model does not return word timestamps, speaker labels, or confidence.
- No latency figures have been measured. No AppImage, Debian package, or Windows zip has been built.
- Qt is dynamically linked. A packaged build must ship the Qt shared libraries and QML plugins and must follow the license notes in `THIRD_PARTY_LICENSES.md`.
