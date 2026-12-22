# Zoom audio and answer checks on Linux

## Before using Zoom

Use only where live assistance and sending speech transcripts to the selected provider are permitted. Use synthetic material for a rehearsal.

1. Start the native Zoom desktop client. Join the meeting audio using the usual headphones. A Zoom meeting in a Firefox tab has a Firefox audio stream.
2. Open the CUDA build of Superday. In the session page's **Audio output** menu, select **Zoom only** before starting capture. Select it again when reopening Superday. Choosing a **PC output** records the mix on that device, including music.
3. With **Automatic** compute, a selected local model such as small.en, and the downloaded large-v3-turbo file alongside it, look for **CUDA** and **turbo number check** in the model status. Test ChatGPT inference before the rehearsal.
4. Leave **Settings → Transcription → Save transcripts** on and check the destination and microphone. Confirm permission when prompted and choose **Start**. Verify **Mute mic** works independently of Zoom. For an unsaved rehearsal, disable saving in Settings and check that the save icon and mic picker disappear.
   **Waiting for Zoom** means Superday has no unique active matching stream. Confirm the audio meter reacts to remote speech. Pause the remote speaker while music continues and check for silence in the transcript.
5. Rehearse a short question, a mid-sentence pause, a correction, and a fresh question. Check the transcript, numbers, and assumptions. Stop if Zoom is not detected or the transcript contains other desktop audio.
6. Stop the session. If saving, wait for processing to finish and select **Open transcript**. Verify incoming speech on the left, **You** on the right, correct ordering and marked gaps. A silent session should warn that no speech was saved. If saving was disabled, verify it stays off for the next call, then restore the setting.

Zoom-only capture selects a PulseAudio playback stream by its process binary or application ID. PipeWire supplies audio for that stream. The implementation does not move playback or change the default device. It waits when the initial match is ambiguous, keeps an attached stream while it remains active, and checks for a replacement every 300 ms after loss. A device change may still lose speech. The start of a newly created stream can be missed. A disconnected audio server may require restarting the app.

The filter separates applications. It cannot separate voices, shared music or echo already mixed inside Zoom. The simulated tests use Zoom-tagged PulseAudio streams on a private sink, not the installed Zoom client.

## What the checks mean

- Local Whisper checks live pauses after 220 ms. A clear saved question can finish after 350 ms, an explicit unsaved question after 700–950 ms and a complete numerical question after 1,150 ms. These are minimum silence thresholds. Decoding and provider time are additional. Unfinished and uncertain requests keep the normal two-second endpoint. Rehearse both continuous silent packets and a suspended loopback device.
- When ChatGPT is already selected and connected, a strong unsaved question can start one speculative request during a short pause. It can consume quota even if discarded. Resume speaking before confirmation and check that the prediction never appears or becomes a separate history entry. A confirmed text answer can stream into the overlay. Quantitative questions wait for the completed response.
- The live ChatGPT path compares aligned amounts, rates and multiples between previews and later decodes of the same window. Supported CUDA sessions can also use a second Whisper decoder. A **Check audio** warning shows alternative readings. The primary transcript remains intact. Different token counts, spelled-out numbers, bare amounts and shared mistakes can evade comparison.
- On the live ChatGPT route the model can return numerical claims and expressions alongside the spoken answer. A bounded local parser independently calculates supported expressions. **Check math** means a displayed number and the supplied formula disagree beyond printed rounding. Verify the inputs and formula before using either. A missing warning is not proof of accuracy.
- The grammar accepts numeric literals, parentheses, unary minus, addition, subtraction, multiplication, division, powers, two-argument min and max, and annual irr for a single initial investment followed by nonnegative receipts. IRR returns percentage points. Unsupported expressions, uncertain mappings, irregular dates and ambiguous IRRs are left unchecked. Plain-text retry, handwritten answers, and non-ChatGPT routes are outside this check.
- Additional checks accept `ev(EBITDA, multiple)`, `equity(EV, net debt)`, `debt(opening, draws, principal repaid)`, `moic(distributions, invested)`, `fee(base, rate)`, `carry(eligible profit, rate)` and `change(old, new)`. Rates and percentage changes use percentage points. Check eligibility, waterfall terms, timing and whether the model used the correct inputs separately.

## Replaying regression prompts

Use a new session per group in `tests/qa/finance_cases.py`. Send only prompt text, never the key. For a numeric answer wait for **Answer ready** or record an explicit timeout. For other decisions wait for checking to end and distinguish an unfinished request from a stored statement. Each JSONL row should contain `id` (one-based group and turn such as `1.1`), `prompt`, `outcome` and `state.answer`. Use `answer`, `wait`, `context` or `timeout`.

```bash
python3 -B tests/qa/grade_finance.py results.jsonl
python3 -B tests/qa/grade_finance.py --precision precision.jsonl
```

The screening script tests decisions and numeric presence. Review each result's sign, units, meaning, assumptions and context separately. The nine prompts in `precision_cases.py` have a separate two-decimal key. Check them using the precision specified in each prompt.

## Recorded follow-up checks

With the starter bank loaded, try this check once with built-in matching and once with Ollama matching after indexing finishes. Say “Would you prefer to make an investment”, pause for about three seconds, then continue “that yielded a 30% IRR or a 40% IRR?” Expect a single adapted answer without using Recover. The source question compares 20% and 30%. The answer should prefer 40% all else equal, then compare 30% over three years with 40% over two. Repeat with an unrelated second question such as “Which industry would you avoid?” and check that the opening fragment is discarded.

The replay screen expects one JSON object per line. Use one-based `scenario` and `turn`, `outcome` such as `ready` or `timeout`, and `ready.answer` for the final overlay answer. Leave `ready` null on timeout. Run the carry check on its own with the folder filter.

```bash
python3 -B tests/qa/grade_wav.py results.jsonl
python3 -B tests/qa/grade_wav.py --folder 5 carry-only.jsonl
python3 -B tests/qa/test_grade.py
```

The second GP question must retain the amount of carry and the GP's own investment proceeds. A correct total alone previously hid an error. Verify that the committed opener keeps the limitation to outside LP profits. Check that the answer states any funding assumption when the audio is ambiguous.
