# Architecture

Superday is one C++20 / Qt 6 codebase. Shared logic lives in `superday_core`. The executable adds the QML shell and one platform audio adapter. Windows sources are compiled only on `WIN32`.

## Modules

| Area | Location | Role |
| --- | --- | --- |
| Shell | `src/app`, `qml/` | `QGuiApplication`, `Backend` context object, ten pages, four-section overlay |
| Persistence | `src/persistence` | SQLite migrations, profiles, facts, jobs, questions, answers, sessions |
| Documents | `src/documents` | In-tree ZIP, DOCX XML, and PDF text extraction. No Poppler |
| Jobs | `src/jobs` | Public `http`/`https` fetch policy and HTML field extraction |
| Retrieval | `src/retrieval` | Token overlap, local hash vectors, approval boost, match hysteresis |
| Conversation | `src/conversation` | Follow-up cues, compact summary, refinement JSON checks |
| Transcription | `src/transcription` | Interim delta and completed-segment reconciliation by `item_id` |
| Audio | `src/audio`, `src/platform` | Format conversion, Pulse capture on Linux or WASAPI on Windows, and whisper.cpp transcription |
| AI | `src/ai` | OpenAI Realtime and Responses, ChatGPT OAuth, Ollama HTTP |
| Example | `src/example` | Synthetic ten-question interview loaded without a model |
| Security | `src/security`, `src/platform` | Secret Service on Linux and Credential Manager on Windows, session-only fallback, log redaction |

## Records

Profiles, resumes, jobs, and preparations are separate rows. The workspace selection is stored in `user_preferences` (`workspace.profileId`, `workspace.resumeId`, `workspace.jobId`, `workspace.preparationId`). Preparation lookup requires the same profile, resume id, resume checksum, and job id. AI context is facts whose `source_document_id` is the active resume, plus facts with `origin=supplementary`.

PDF pages are rendered by invoking `pdftocairo` when it is on `PATH`. The application does not link Poppler or Qt PDF. Qt PDF is GPL-3 or commercial and is not an LGPL module.

## Data flow

Preparation writes questions, answers, and embeddings into SQLite. A live or practice session loads that library into memory.

1. Audio becomes 24 kHz mono PCM16, or practice injects a transcript event.
2. The reconciler keeps one interim line per transcription item and commits finalized text once.
3. Question recognition searches the in-memory index. The stabilizer keeps the current match until a later candidate is clearly better.
4. The overlay shows that prepared answer immediately.
5. Refinement runs only when its provider is ChatGPT, Ollama, or the OpenAI API and that provider is ready. Prepared-answer-only leaves the panel disabled. A response for an older question id is discarded. Filler that is not a question does not replace the answer on screen.

## Provider contracts in use

Verified from OpenAI documentation on 2026-12-08. Do not add fields that are not in those documents.

- Transcription: `wss://api.openai.com/v1/realtime?intent=transcription`, then `session.update` with `session.type=transcription`, PCM `audio/pcm` at 24000 Hz, `transcription.model=gpt-live-transcribe`, and `turn_detection` null. Audio is `input_audio_buffer.append` plus client `input_audio_buffer.commit`. Deltas and completions are matched by `item_id`.
- Text: `POST https://api.openai.com/v1/responses` with `store: false` and `text.format.type=json_schema`. Preparation defaults to `gpt-5.4`. Refinement defaults to `gpt-5.4-mini`.
- Embeddings: `POST https://api.openai.com/v1/embeddings`, model `text-embedding-3-small`. The local fallback is a 256-dimension feature hash named in code, not a neural model.

Prices are read from `assets/model_pricing.json` (dated 2026-12-08) and must stay replaceable. API use is billed separately from ChatGPT.

ChatGPT sign-in, Ollama, and whisper.cpp follow the contracts recorded on 2026-12-08:

- Authorization starts at `https://auth.openai.com/api/accounts/authorize` with the issued client id after the first registration. The first registration may send `dynamic_agent_client`. The redirect is loopback only, path `/auth/callback`. Model listing reads `models[]` entries whose `visibility` is `list` and uses `slug`, not the billed `data[].id` catalog.
- Ollama generation posts `{model, messages, stream: true}` to `/api/chat`. Embeddings post `{model, input}` to `/api/embed`. Installed models come from `/api/tags`. No model name is hardcoded as installed.
- whisper.cpp is the static library built from `.deps/src/whisper.cpp` (`IC_HAVE_WHISPER`). `whisper_context_default_params().use_gpu` is set false. Audio for Whisper is 16 kHz mono float. The microphone path still normalizes Pulse audio to 24 kHz PCM16 first. CUDA is not enabled.

## Boundaries

- Listening starts only after an explicit session acknowledgement. Stopping the session disconnects the stream and releases the Pulse or WASAPI client.
- Full transcript retention is off unless the user turns it on. Ending a session deletes segments when retention is off.
- Job page text is untrusted data. URL fetches allow only public `http` and `https` targets and re-check redirects.
- The overlay is a visible companion window. It does not request screen-capture exclusion.
- Candidate facts extracted from a resume start unconfirmed. Generation must not invent experience, figures, or credentials.
