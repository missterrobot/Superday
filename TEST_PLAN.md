# Test plan

Automated tests live in `tests/test_main.cpp` and run as `superday_tests`. They do not call OpenAI, open a microphone, or start a window.

## Covered by the current suite

- DOCX zip round trip, simple PDF text, empty files, invalid files, and a scanned-PDF limitation
- URL policy for local and private targets
- HTML job-text extraction
- Retrieval of a close question versus an unrelated one, approval preference, and match hysteresis
- Transcript delta, completion, and duplicate completion
- A follow-up cue ("What about the downside?")
- Refinement rejection for invented numbers, a stale question id, and an unknown fact id
- S16LE stereo resample, float32 stereo downmix, silence buffer bounds
- API-key redaction, default-off transcript retention, and profile deletion including facts
- The ten example questions, including Q06–Q08 paraphrases stored and reloaded from SQLite, and rejection of `investment`, `yeah okay`, and `Thanks.`
- Loading the example interview twice keeps a single profile and a single job
- Ollama loopback detection for `127.0.0.1` and `localhost`, and rejection of a private LAN host
- Interview material isolation, per-call autosave and reload, history deletion, and independence from transcript retention and question retrieval
- Guest session storage with no preparation, owner or transcript, including unassigned notes
- Resource downloads with a simulated server, including a bad checksum, truncation, excess data, cancellation, changed files, network errors and preservation of existing files

## Fresh install and offline use

1. Use an empty app data directory and launch outside the source tree without `QA.json` or `Example Questions.wav`. Open Live session from the dashboard. With no candidate, resume, opportunity, bank, model or signed-in provider, start and stop a session. Verify the overlay opens, transcription setup is offered and a test note appears under unassigned calls.
2. In Settings → Question bank, download the three banks in display order. Verify 207, 305 and 358 unique questions respectively. Repeat with the bundled starter to check that revised answers win. Check that manually selected files stay in their original relative order.
3. Download the WAV, then restart offline. Remove and add a bank again without a network request. Check the example plays and pauses from Live session. Use a test audio output and an approved test recording.
4. Repeat launch with a profile but no resume. For a tracked opportunity, test with the link cleared and with interview storage unlocked. Saving speech must still require a linked interview, Zoom capture and permission.

## Notes overlay walkthrough

1. In Workspace → Preparation, save an intro and outro. Use Wordsmith and dismiss a suggestion to confirm the existing text stays intact. Select two of five suggested questions, edit one, and verify the searchable question count stays unchanged.
2. Start a live session with transcript retention off. Confirm both windows appear, Notes opens on Intro, and the two windows can be moved, resized, and kept above other windows independently.
3. Check off a question, type notes, hide Notes and reopen it from the question overlay. Confirm the check and typed text remain. Stop immediately after the last character.
4. Review the saved text in Preparation → Call notes. Start another call and verify the pad starts blank and all questions are unchecked. Switch the workspace during a call and confirm the notes remain under the original candidate and role.

## Still required before calling a feature verified

- A completed ChatGPT browser sign-in and one streamed Responses call that ends in `response.completed`
- An Ollama model the user chose to install, then one `/api/chat` reply and one `/api/embed` vector
- A confirmed Whisper model download, then a blind replay of `Example Questions.wav` with no expected transcript supplied to the test
- Pulse device enumeration and a permitted capture on this PipeWire session

- Live OpenAI Responses, embeddings, and Realtime transcription, using a key that is never committed
- Overlay behavior on KDE Plasma Wayland and, separately, X11
- Windows compile plus the manual checklist in `BUILD_WINDOWS.md`
- Retrieval latency on a synthetic library of a few hundred questions. No timing number is recorded until that run exists
- Packaging on a clean machine

Hardware and network tests stay separate from the unit suite. A mocked provider test is not evidence that OpenAI accepted the session.
