# Superday

Superday is a Windows and Linux desktop app for preparing for interviews and answering live questions.

Use **Settings → Account → Sign in with Google** to open and automatically sync your Superday workspace. Google also asks for read-only Calendar access during sign-in. If the cloud workspace is empty on first sign-in, Superday copies your local work and leaves the original in place. Stay signed out to work locally. Event creation and Gmail sending require separate approval. See [accounts and sync](docs/GOOGLE_CALENDAR.md) and the [privacy notice](https://superday-login-539452296319.us-central1.run.app/privacy).

Open **Live session → Start session** to start without an account, profile, resume, opportunity or prepared answers. Choose a transcription model to recognize speech. For questions outside the bank, select a live answer provider in **Settings → Model selection**.

In **Settings → Question bank → Downloads**, choose from three sets of questions covering investment banking, private equity or both. Superday combines duplicate questions and keeps the files available offline. Download the example WAV there and play it from Live session. You can also import your own JSON files. Download or import banks on each device. Banks, model files and example audio stay local. Personal interview questions and Talk Track sync with your workspace.

To use moved test recordings, open **Settings → Development → Follow-up recordings → Choose folder**. Select the folder containing `Question 1` through `Question 5`. Superday remembers the location for this workspace on this device. Use the refresh button after adding more clips.

Superday supports local Whisper transcription, word matching, Ollama and ChatGPT. See the [Windows](BUILD_WINDOWS.md) and [Linux](BUILD_LINUX.md) build guides.
