# Project status

Updated 2026-12-14.

## Environment

- Ubuntu 26.04, KDE Plasma, Wayland (`WAYLAND_DISPLAY=wayland-0`). PipeWire 1.6.2 with a PulseAudio compatibility socket. Default source observed earlier: Razer Seiren V2 X, float32le stereo 48 kHz.
- No system compiler, CMake, or Qt development packages, and no passwordless sudo.
- User-space GCC 16.2, CMake 4.5, and Ninja are in `.deps/env`. Qt 6.10.2 headers extracted from Ubuntu packages are in `.deps/root`. Runtime Qt libraries and QML plugins are the system copies under `/usr/lib/x86_64-linux-gnu`.
- The conda compiler only links Qt when `--sysroot=/` and `-Wl,-rpath-link,/usr/lib/x86_64-linux-gnu` are set (`cmake/UserSpaceLinux.cmake`).
- LayerShellQt runtime `liblayershellqtinterface6` 6.6.4 is installed. The overlay does not yet attach a layer-shell surface.

## Milestone checklist

| Milestone | Status | Notes |
| --- | --- | --- |
| 0 Environment | Compiled | User-space toolchain configures, compiles, and runs tests. Not a packaged system install. |
| 1 Application foundation | Compiled | Native Qt Quick shell links. Offscreen launch stays up. Theme singleton is present in the generated `qmldir`. Not manually verified on the Plasma desktop. |
| 2 Resume and job ingestion | Automatically tested | TXT, Markdown, DOCX, simple PDF text, empty files, URL blocking, and HTML stripping have unit tests. Scanned PDFs are reported, not OCR'd. |
| 3 Preparation generation | Implemented | OpenAI Responses, ChatGPT subscription streaming, and Ollama chat are coded. None has been executed against a live model. |
| 4 Retrieval | Automatically tested | Lexical plus local hash embeddings, variant matching, short-query rejection, approval boost, and hysteresis. OpenAI and Ollama embeddings are coded and unverified. FTS5 is created and not yet queried. |
| 5 Practice pipeline | Implemented | Manual questions and deterministic transcript injection use the same retrieval path. The example interview loads without an AI call. Refinement validation is tested. Live model refinement is not. |
| 6 Linux audio and transcription | Compiled | Pulse capture converts S16LE and float32le to 24 kHz mono PCM16. whisper.cpp 1.9.6 is linked CPU-only. No ggml model is on disk, so transcription has not run. Device enumeration and live capture are not manually verified. |
| 7 Linux overlay | Implemented | Compact floating window: live transcript, projected question, match score, stable prepared answer, and a separate refined answer. Ordinary Qt window flags. KDE layer-shell is not attached. Not click-tested on Plasma in this pass. |
| 8 Windows adapters | Implemented | WASAPI and Credential Manager sources are in the tree and have not been compiled or run. |
| 9 Integration | Partial | Example retrieval is automatic. Live ChatGPT, Ollama generation, Whisper, and the example WAV have not been run. No latency measurements. |
| 10 Distribution | Not started | No release artifacts. |

## MVP revision 1

| Area | Status | Notes |
| --- | --- | --- |
| Profile, resume, job, and preparation split | Automatically tested | Schema v2. Backup before migration. Profile name is user-entered. |
| Resume versions and active resume | Automatically tested | Checksum duplicate detection, per-resume facts, restart reload. |
| PDF page preview | Implemented | Uses `pdftocairo` when installed. Not clicked through on Plasma. Qt PDF is not linked. |
| Job library | Automatically tested | URL or pasted text, no AI key required to save. |
| Shared workspace | Implemented | One selection for every page, restored from preferences. |
| ChatGPT subscription, Ollama, whisper.cpp | Compiled | See revision 2. Local hash retrieval still works without a key. |

## MVP revision 2

| Area | Status | Notes |
| --- | --- | --- |
| Provider presets and per-task routing | Compiled | Hybrid, local, prepared-answer-only, OpenAI API, and custom. A preset does not send a request. Prepared-answer-only leaves refinement off and does not select the billed API for generation. |
| ChatGPT sign-in | Compiled, needs a person | Official dynamic client, PKCE, loopback `/auth/callback`, ID-token checks, and Responses streaming are implemented. No browser sign-in has been completed. Tokens go to the secret-service account `chatgpt`. |
| Ollama | Reachable, no models | `GET /api/version` on 2026-12-08 returned `0.40.15`. `GET /api/tags` returned an empty model list. Generation, embeddings, and pull were not run. |
| whisper.cpp | Compiled, no model | Source v1.9.6 under `.deps/src/whisper.cpp`, CPU only, `use_gpu` forced off. `ggml-base.en.bin` was not downloaded. Its Content-Length on 2026-12-08 was 147964211 bytes. |
| Example interview | Automatically tested | Ten synthetic questions. Q06–Q08 paraphrases match after the questions are stored. One- and two-word queries do not. Loading twice keeps one profile and one job. |
| Example WAV | Present, not transcribed | `Example Questions.wav` is 19642184 bytes at the repository root and is gitignored. Replay is implemented. It was not run because no Whisper model is installed. |
| Audio test | Compiled | Frame counter and speech flag exist. A live microphone pass was not done. |
| Overlay without an LLM | Compiled | A session can start from a saved preparation with refinement disabled. Offscreen launch does not show the overlay. |

## Next

On the Plasma desktop, load the example interview and practice a paraphrase with no provider signed in. Sign in to ChatGPT in the browser when you want plan inference. Install an Ollama model only if you want local generation. Confirm a Whisper download before expecting the example WAV to be transcribed.

## Verification log

- The RTX 5090 preset builds and links with Ubuntu's CUDA 13.1.115 and GCC 15.2. The executable launched offscreen, and the CUDA build's tests reported 26 passed and one loopback skip. Automatic mode fell back to CPU in the sandbox. A desktop check using Superday's Whisper engine and `small.en` confirmed CUDA on the RTX 5090. The same cash-tax recording decoded in 149 ms on CUDA and 838 ms on CPU, with identical transcripts. Model load took 321 ms on CUDA and 167 ms on CPU. These are single-recording measurements from the decode check. Live question-to-answer latency was outside this test.

- `superday_tests`: 18 passed, 0 failed (Qt 6.10.2). Includes workspace separation, example paraphrase retrieval, and idempotent example loading.
- `superday` with `QT_QPA_PLATFORM=offscreen` stays running (timeout exit 124) and writes no QML errors after the revision-2 screens.
- Ollama at `http://127.0.0.1:11434` answered version `0.40.15` with zero models. That probe used the network outside the sandbox. It is not a generation test.
- KDE Plasma click-through, microphone capture, ChatGPT sign-in, Whisper transcription, latency, and Windows execution are not done.
- On 2026-12-09 the overlay was rebuilt around live speech, a library projection, and a stable prepared answer. Question-prefix projection and partial refined-answer extraction are covered by `superday_tests`. No transcription or refinement latency was measured, and the example WAV was not played in this pass.
- On 2026-12-09 a candidate's preparation was stored with status `error` and zero questions. A direct `qwen2.5:3b` request with `format: json` returned an object that did not use the question schema. The same prompt with Ollama's JSON schema returned 8 items containing `canonical` and `spoken`. That call was not made through the app, and the questions were not saved.
- The on-screen answer stays on a bank answer when the heard question does not change its figures. A later full question is matched on its own, and a question that is not in the bank gets one short answer. Whisper is prompted with EBITDA and common mishearings of that word are corrected before matching. That path was not timed against a live model in this pass.
- Long questions are matched from more than the last few seconds of audio. A pause of about 2 seconds closes the utterance; the next speech starts a fresh transcript so a later question is not glued onto the revolver text. The answer already on screen stays until that new question matches. A spoken sequence of questions was not run in this pass.
- On 2026-12-08, `ollama ps` showed `qwen2.5:3b` at 100% GPU after one chat that returned `pong`. Model load was about 1.5 seconds; the two output tokens took about 5 milliseconds. `nomic-embed-text` is installed and is an embedding model, not a chat model. The app now selects `qwen2.5:3b` for answers when no chat model was chosen.
- whisper.cpp stays on the CPU. `nvidia-smi` sees a GeForce RTX 5090 (driver 595.112.07, compute capability 12.0). `nvcc` is not installed, so CUDA was not enabled and the drivers were not changed.
- `ggml-tiny.bin` is in `~/Downloads` (not imported until the system file dialog selects it). The in-app Hugging Face download previously failed without reporting the HTTP error; it now follows redirects and writes the Qt error into the status line.
- On 2026-12-09 the Linux app and tests rebuilt with the user-space preset. Core tests reported 19 passed. With refinement enabled, settled bank matches and new questions can use active resume facts, the selected role, and a relevant approved talk track. Live Ollama output quality and time to a usable answer remain unmeasured.
- An offscreen Qt Quick check loaded the overlay with synthetic long text at 500×620 and 340×260. The transcript followed its tail, the question and answer scrolled independently, and both reading positions reset on a new answer key. Mouse interaction under Plasma and live microphone use remain unverified.
- On 2026-12-09 the live pipeline began separating decoder revisions from confirmed interview turns. Recent confirmed questions and speech are bounded in memory and available to live answer prompts. A Linux rebuild and 20 core tests passed. In an isolated example workspace, partial transcript injections preserved the previous answer and the completed deal/thesis question matched the example bank. A synthetic WAV through the CPU tiny Whisper model produced “Tell me about a deal you worked on, what was the investment thesis.” as one locked question. The sandbox denied a PulseAudio wake-up during probe shutdown. Live Zoom capture, desktop playback, and model-generated follow-up quality were not verified.
- Offscreen Qt Quick checks at 340×260 and 500×620 exercised long text, scrolling, Writing/Ready status changes, and stable answer position during transcript revisions. No Plasma interaction or Windows execution in this pass.
- On 2026-12-13 the app added an opt-in CUDA build for local Whisper, with automatic CUDA device selection and a CPU override in Transcription settings. The regular Linux build, offscreen launch, and a real CPU decode of an excerpt from the example recording passed. The CUDA selection code was also compiled against a CPU-only ggml registry to exercise the missing-device fallback. `superday_tests` reported 23 passed and one skipped because the sandbox denied a loopback listener. The CUDA preset stopped at toolkit detection because `nvcc` was unavailable. A CUDA build and GPU decode still need verification on the desktop.
- On 2026-12-13 the overlay added **Recover** for local re-transcription of up to 15 seconds of in-memory audio. Offscreen replays of the example WAV using `small.en` recovered two questions, displayed the expected prepared answer for the newest one, and switched to the earlier one using the picker. A second replay preserved a newer live question while recovery completed. Unmatched questions reached the configured provider with saved-answer refinement disabled. The provider test stopped at configuration validation. `superday_tests` reported 24 passed and one loopback skip.
- On 2026-12-13 offscreen checks verified the compact Question Bank heading, the overlay's right-click menu and saved stacking preference, and model download progress through mocked Whisper and Ollama HTTP replies. A Whisper fixture loaded after saving, and a failed replacement preserved the installed model. The mock also verified Wordsmith's cleanup prompt and zero live answer requests during idle capture and partial speech, followed by one request for a committed unmatched question. Actual network downloads and compositor stacking were outside this test.
- On 2026-12-13 the overlay switched to a native title bar so the window manager owns the window menu and stacking. The app menu and its header-wide mouse area were removed. Offscreen pointer tests passed for pause, resume, settings, collapse, and expand. A native close event ended the live session. The workspace was denied access to the KWin Wayland socket, so the desktop menu and stacking still need a desktop check.
- On 2026-12-13 the overlay returned to its frameless layout with a Keep above switch under **Aa**. The Linux build and offscreen clicks passed for the header controls and both switch states. On Plasma Wayland the switch requests the current overlay's stacking state through KWin. A mocked workspace verified window matching and readback, but the sandbox denied access to the KWin session bus so live stacking is unverified.
- On 2026-12-13 the app added the Notes overlay and Preparation sections for an intro, questions to ask, an outro and past calls. Schema v3 stores prepared materials by candidate and opportunity and typed notes by session. Neither enters retrieval or live prompts. Offscreen Qt tests with simulated capture and a mock provider exercised drafting, Wordsmith, choosing two of five suggestions, editing questions, the menu and checklist at 310×232, keyboard input, hide/reopen, immediate stop, a workspace change mid-call, and two separate calls. The mock observed no text requests from note-taking. Linux core tests reported 25 passed and one skipped due to a blocked loopback listener. Live provider output, desktop placement and stacking on Plasma, and Windows remain unverified for this feature.

### Desktop readiness follow-up
- Native CUDA core tests passed 29/29. Live ChatGPT with small.en and Automatic compute on the RTX 5090 returned 13/13 correct answers including conditional answers for conflicting contributions. Median estimated speech end to ready was 6.52 seconds. No dropped setups or timeouts occurred on this replay. Twelve supplementary injected transcript checks passed.
- A local mock of the inference and refresh endpoints verified a single retry after HTTP 401, repeated rejection, cancellation during renewal and no retry on HTTP 403. Real sign-in and inference worked. Server expiry was simulated.
- Both small.en and medium.en heard $19M on the carry opener where the intended setup implies $90M. Keep the original transcript and state conditional assumptions. Isolated PipeWire playback excluded Firefox. Actual meeting audio routing remains unverified.

### 2026-12-14 · Zoom routing and finance reliability

- The Linux audio picker includes **Zoom only**. It targets a native Zoom playback stream and waits if no unambiguous target is available. Other PC output choices still include all playback on the selected device. See [Zoom QA](docs/ZOOM_QA.md).
- A simulated Zoom replay initially lost the restriction to outside LP profit around a 12-second transcription cut. That caused incorrect carry and an incorrect breakdown of total GP proceeds. The updated window rolls at 24 seconds with room to finish an existing pause. Repetition cleanup now handles a looping token after a partial clause. The silence threshold remains two seconds.
- On the ChatGPT CUDA path, installed large-v3-turbo can compare numeric windows alongside small.en. The primary transcript is retained. A local evaluator checks supported calculations supplied with the answer. A formula using a wrong assumption can still match.
- On KDE Wayland, separate private PipeWire servers with simulated Zoom playback kept browser audio and the real Zoom client outside the test. The full replay matched the answer key on 13/13 WAVs with no timeouts and median estimated end of speech to ready of 7.73 seconds. All nine GP answers across three sessions passed, including one session at 1.08× speed. The opener consistently flagged the $19M/$90M discrepancy. Correct answers depended on the stated $90M assumption.
- The earlier text-only candidate passed 54/54 decision and numeric screens plus nine precision questions. Those bypassed Whisper. Linux CUDA and CPU test suites each passed 32/32 and the Python grading tests passed 3/3. Real Zoom meeting audio and Windows remain unverified.

### 2026-12-14 · First-round Talk Track preparation

- The user subsequently reported a successful real Zoom interview. The following changes concern preparation.
- **Talk Track → Load template questions** adds up to nine editable first-round questions to the current preparation. The introduction has its own section in Preparation. Blue cards have topic labels and writing cues. Loading again preserves saved edits and skips recognized question variants.
- **Draft with ChatGPT** includes the current answer box, even before Save. It requests a draft and then a review against the same candidate and opportunity material. Both use high reasoning effort on supported models. The review adds one request during preparation. A failed review leaves a labeled first draft. Blank templates and answers containing `[fill in` cues stay out of live matching.
- Both Linux builds passed 34/34 core tests. An offscreen Qt run with a synthetic candidate and live ChatGPT exercised repeated loading, search, both drafting steps, **Use draft**, and **Save**. Without a failure story, the saved outline had fill-in cues and zero searchable answers. With notes on a currency error, the saved story was the only searchable answer. No personal talk tracks were edited. Windows and manual desktop interaction were untested for this feature.

### 2026-12-14 · Development tests

- **Settings → Development** builds a short Zoom script from completed Talk Track and Question Bank entries and two outside questions when available. It labels shared entries and checks variants. **Copy questions** copies only the numbered prompts. The Linux test uses **Zoom only** and restores the prior source when it closes its own session.
- Zoom tests require the complete question or a saved variant, the expected source, the correct saved entry and the expected overlay response. Numeric checks use the local key. Approximate wording can flag a possible mishearing but cannot earn a pass. Expand any row to inspect the transcript, matched question, source, answer, reference and warnings.
- The player reads the 13 individual WAVs under Documents/Questions/Follow-ups, plays them through the output device and passes their PCM directly to Whisper. **Play clip** starts fresh. **Run through** includes earlier clips from the same folder. **Run all 13** resets the setup between folders. A 35-second deadline after playback prevents a missed question from stalling the run. Test results stay in memory. Normal session retention settings still apply to Zoom.
- The initial 6/6 synthetic Zoom result measured answer content. It missed cases where a generated answer displaced the saved entry or the transcript changed the question. The stricter checks below supersede that score.
- CUDA small.en and ChatGPT returned 13 answers from the original WAVs with no timeouts. All 13 saved outputs passed the final local checks. The GP opener preserved the $19M versus $90M audio warning and gave the correct $9M carry conditional on $90M. An arithmetic warning still requires review.
- A separate run paired the actual GP opener with a temporary silent WAV. The opener passed with the audio warning visible. The silent clip timed out after 35 seconds with no answer copied from the opener.

### 2026-12-14 · Zoom question completion and saved answers

- A simulated Zoom stream ending with only half a second of silence left a correctly transcribed credit secondaries question uncommitted. The next prompt was joined to it. Local Zoom transcription now also finishes the window after 2.1 seconds without further speech when silent audio frames stop arriving. The sample-based silence threshold remains two seconds.
- Complete saved questions and unambiguous variants take the saved answer directly, with Talk Track priority. Matching tolerates fillers, repeated words and short restarts. New questions and changed figures still go through the ordinary decision path. The Zoom grader reports **Misheard**, **Wrong source** and **Recovered** separately. It no longer asks ChatGPT to approve a substitute for a saved response.
- Both Linux builds passed 38/38 core tests. An isolated CUDA test used the 358 question titles and variants with synthetic answers, a simulated Zoom stream and competing Firefox-labeled speech. The stuttered credit secondaries question returned its Talk Track without Recover. Injecting “Order the three statements” produced **Misheard**. The complete financial statements and deferred tax questions used their saved bank entries without a model check. A separate manual recovery produced **Recovered**. The source session had no retained transcript, so the exact events on that call remain unverified. No real Zoom call or Windows test was run for this change.

### 2026-12-14 · Opportunity tracking, phases 0 and 1

- **Workspace → Overview → Saved roles → Track application** keeps the existing Talk Track for the first application. A new cycle gets independent preparation and history. Stage, round, archive, readiness and direct Talk Track links are on the dashboard. The workspace is pinned while a session is open.
- **Suggest questions with AI** uses the preparation provider on request. Users can include their active resume or a topic from a prior call. Suggestions, reasons and dismissals are local to the application and round. Compare likely matches, edit the wording and add the desired questions. A newly suggested answer becomes searchable after approval. Editing it clears approval. Starting a live session cancels the pending local Ollama suggestion request. Late provider results are discarded.
- **Interviews** supports scheduled meetings, manual history, linked sessions, reconnects, contacts, private takeaways and consolidated typed notes. A completed linked call schedules local thank-yous three hours after the actual end. Historical entries create no reminders until an end time is explicitly confirmed. Follow-ups support editing, copying, snoozing, skipping and marking sent elsewhere. Reminder checks run in the app only. Closing exits.
- **Privacy** protects new interview contacts, takeaways, linked session notes and draft text with authenticated field encryption. The system keyring can hold the key. Set a recovery passphrase before relying on a database backup on another machine. Choosing a passphrase first requires manual unlock at launch. Existing workspaces, Talk Track content, AI suggestions, older or unlinked notes and scheduling metadata retain their ordinary SQLite storage. Full transcript capture, debriefs, Calendar and Gmail remain separate phases.
- **Migration rehearsal** used a disposable copy of a private SQLite backup. Opening twice upgraded schema 3 to 4 and preserved the original data across 26 tables. Integrity and foreign key checks passed. No applications or tasks were inferred. Back up current data and the recovery mechanism again before any rollback. The pre-upgrade snapshot cannot restore interviews created later.
- **Executed checks** included 41/41 core tests on each Linux preset, three Python QA tests, passphrase recovery and tamper rejection. Offscreen Qt checks with fictional candidates covered 100%, 125% and 150% scaling, switching roles during generation, answer approval and reopening the exact entry, pinned live selection, two sessions with one follow-up, encrypted notes and drafts, grouped overdue notification after restart and a clean exit. A loopback server observed the pending suggestion request disconnect when the call started. Local Ollama qwen2.5:3b produced distinct recruiter and technical lists for three sample jobs. Some suggestions still overlap in intent.
- **Performance scope** was one recording decoded locally with CUDA small.en on an RTX 5090. Five warm decodes had a median of 79 ms before the changes and 76 ms after workspace locking. The transcript matched throughout. This measures Whisper only. There was no full Zoom call, end-to-end 13-clip comparison, desktop keyring write, Plasma notification check, cloud suggestion request or Windows run for this milestone.
