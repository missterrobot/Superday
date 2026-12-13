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
