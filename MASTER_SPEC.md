# MASTER PROJECT SPECIFICATION
# INTERVIEW COPILOT — CROSS-PLATFORM NATIVE DESKTOP APPLICATION

## 1. YOUR ASSIGNMENT

Act as a senior software architect, C++ engineer, Qt desktop application developer, real-time audio engineer, AI integration specialist, and UI/UX designer.

Your assignment is to design, implement, compile, test, optimize, and package a fully functional cross-platform desktop application provisionally named **Interview Copilot**.

This is a real software development project. It is not a request for a conceptual demonstration, architectural proposal, pseudocode, or nonfunctional interface.

The development environment is Linux, running Cursor IDE on a KDE Plasma Wayland desktop.

The application must support both Linux and Microsoft Windows from a single shared codebase. Neither platform should be treated as an afterthought.

The application is an AI-powered interview preparation and real-time conversational assistance tool for mock interviews, coaching sessions, and real interviews where transcription and AI assistance are permitted.

It must combine:

- Resume ingestion and interpretation
- Job opportunity analysis
- Personalized AI-generated interview preparation
- A comprehensive background question-and-answer database
- Real-time audio transcription
- Predictive question recognition
- Extremely fast semantic answer retrieval
- Context-aware AI answer refinement
- A polished floating desktop overlay
- Native Linux and Windows release builds

The central product philosophy is:

**PRECOMPUTE EVERYTHING POSSIBLE. RETRIEVE IMMEDIATELY. GENERATE ONLY WHEN NECESSARY.**

The application must not simply forward every spoken question to an LLM and wait for a complete response.

Its primary competitive advantage should be the combination of extensive preparation, immediate local answer retrieval, and subsequent contextual refinement.

---

## 2. DEVELOPMENT ENVIRONMENT AND PLATFORM REQUIREMENTS

### Primary development environment

- Linux x86-64
- Ubuntu/Kubuntu-compatible distribution
- KDE Plasma 6
- Wayland desktop session
- Cursor IDE
- Modern multicore CPU
- Optional NVIDIA GPU acceleration

The developer may not have access to a Windows development environment during initial implementation.

Do not assume Windows-specific functionality can be tested directly on Linux.

### Primary supported operating systems

Linux:

- Ubuntu and Kubuntu
- Fedora
- KDE Plasma Wayland
- KDE Plasma X11, where available

Windows:

- Windows 11 x64
- Windows 10 x64, subject to documented dependency and OS support limitations

Design support for additional Linux desktop environments, including GNOME, where practical.

Do not claim that compositor-specific functionality works universally across all Wayland desktops.

### Native application requirements

- No Electron.
- No dependency on a local web server for the primary interface.
- No browser-based dashboard.
- No mandatory Python or Node.js runtime.
- No requirement for end users to install a development environment.
- The main application must be compiled native software.
- All essential functionality must be accessible through the graphical interface.

---

## 3. TECHNOLOGY STACK

Use the following stack unless an alternative is demonstrably superior and the decision is documented.

### Application

- C++20
- Qt 6
- Qt Quick
- QML
- Qt Quick Controls
- CMake
- Ninja
- Qt Network
- Qt WebSockets
- Qt SQL
- SQLite
- Qt Test

Use the latest suitable stable versions that are compatible with the development environment.

Do not blindly require the newest Qt version if doing so creates unnecessary distribution problems.

### Linux platform integration

- PipeWire
- WirePlumber
- PulseAudio compatibility interfaces where appropriate
- LayerShellQt for supported KDE Wayland overlay functionality
- Standard Qt window-management functionality for X11
- XDG Desktop Portals where appropriate
- Operating-system credential storage using Secret Service or KWallet

### Windows platform integration

- Windows Audio Session API (WASAPI)
- Windows Core Audio APIs
- Win32 window-management APIs
- Windows Credential Manager or DPAPI
- MSVC-compatible builds

### AI integration

OpenAI is the initial AI provider.

Use:

- OpenAI Realtime API for streaming transcription
- A currently supported low-latency transcription model, initially evaluate `gpt-live-transcribe`
- A capable text-generation model for interview preparation
- A fast text-generation model for real-time refinement
- Embeddings or equivalent semantic representations for question retrieval

Create provider interfaces so the application can support other AI services or local models in the future.

Verify current API documentation before implementing integrations.

Never invent API endpoints, model identifiers, event names, or response schemas.

### Dependency management

Prefer:

- CMake package discovery
- Reproducible dependency manifests
- vcpkg or another maintainable solution where needed
- Distribution-provided system libraries when appropriate

Avoid unnecessary dependencies.

Review licensing compatibility for every major dependency.

Document Qt LGPL/GPL/commercial licensing considerations and third-party redistribution obligations before packaging.

Do not assume every Qt module is available under identical licensing terms.

---

## 4. PERSISTENT CURSOR DEVELOPMENT INSTRUCTIONS

Before substantive implementation, create the following repository documents:

- `AGENTS.md`
- `MASTER_SPEC.md`
- `PROJECT_STATUS.md`
- `ARCHITECTURE.md`
- `BUILD_LINUX.md`
- `BUILD_WINDOWS.md`
- `TEST_PLAN.md`
- `KNOWN_LIMITATIONS.md`
- `THIRD_PARTY_LICENSES.md`

Save this complete specification in `MASTER_SPEC.md`.

Keep `AGENTS.md` concise and use it to establish persistent development rules.

Every future agent session must:

1. Read `AGENTS.md`.
2. Read `PROJECT_STATUS.md`.
3. Inspect the existing repository.
4. Read the relevant sections of `MASTER_SPEC.md`.
5. Determine the next incomplete development milestone.
6. Implement and test that milestone.
7. Update project documentation.

Do not repeatedly rebuild completed subsystems from scratch.

Do not change major architectural decisions without documenting the reason.

Maintain a development checklist with the following status categories:

- Not started
- In progress
- Implemented
- Compiled
- Automatically tested
- Manually verified
- Blocked

Distinguish between code that exists and code that has genuinely been verified.

A feature must not be described as working merely because its source code compiles.

Use Git for version control.

Preserve existing user changes and never perform destructive repository operations without explicit permission.

---

## 5. CORE PRODUCT WORKFLOW

The complete application must support the following workflow.

### Preparation

1. User launches the application.
2. User creates a candidate profile.
3. User imports their resume.
4. Application extracts and structures relevant candidate information.
5. User reviews and corrects extracted information.
6. User provides a URL for a job opportunity.
7. Application retrieves and analyzes the job description.
8. Application identifies relevant candidate experience and likely interview requirements.
9. AI generates a personalized primary interview talk track.
10. AI generates a much larger background question-and-answer library.
11. AI generates probable follow-up questions and relationships between questions.
12. Application indexes the entire knowledge base for fast retrieval.
13. User reviews, edits, and approves important prepared answers.

### Live assistance

1. User selects an interview preparation profile.
2. User configures permitted audio sources.
3. User explicitly starts an authorized assistance session.
4. Application displays a floating assistance overlay.
5. Live audio is transcribed incrementally.
6. The application identifies emerging questions.
7. The most relevant prepared answer is retrieved locally.
8. The prepared answer appears immediately.
9. A separate AI refinement engine considers the conversation context.
10. A refined answer appears when available.
11. Concise high-level talking points remain available.
12. The application tracks previous questions and candidate responses.
13. Relevant follow-up answers are preloaded.

The application should require minimal manual interaction during an active session.

---

## 6. SHARED APPLICATION ARCHITECTURE

Divide the application into logical modules.

Shared modules:

- Candidate profile management
- Resume ingestion
- Job opportunity analysis
- AI preparation
- Question generation
- Knowledge database
- Semantic retrieval
- Transcription orchestration
- Question recognition
- Conversation state
- Contextual refinement
- Session management
- Settings
- User interface
- Diagnostics

Platform-specific modules:

- Audio capture
- Audio device enumeration
- Native overlay integration
- Global shortcuts
- Credential storage
- Operating-system integration

Use clean interfaces between platform-specific code and the shared application core.

Example interfaces:

- `IAudioCaptureService`
- `IAudioDeviceService`
- `ITranscriptionProvider`
- `ILanguageModelProvider`
- `IEmbeddingProvider`
- `IQuestionRetrievalService`
- `IOverlayService`
- `IGlobalShortcutService`
- `ICredentialStore`
- `IPlatformIntegrationService`

Use compile-time platform selection where appropriate.

Windows-specific libraries must not be required to build the Linux application.

Linux-specific libraries must not be required to build the Windows application.

The majority of the business logic and QML interface should be identical on both platforms.

Avoid excessive abstraction without a practical engineering benefit.

---

## 7. APPLICATION INTERFACE

Create a modern, professional desktop application.

The design should be visually polished, responsive, and suitable for commercial distribution.

### Design language

- Dark theme by default
- Optional light theme
- Clean typography
- Restrained use of accent colors
- Subtle borders
- Rounded panels
- Consistent spacing
- Clear visual hierarchy
- High-DPI support
- Smooth but restrained animations

Avoid excessive visual effects that impair responsiveness.

### Main navigation

The application should contain the following pages:

1. Dashboard
2. Candidate Profile
3. Job Opportunities
4. Interview Preparation
5. Talk Track
6. Question Library
7. Practice
8. Live Session
9. Settings
10. Diagnostics

### Dashboard

Display:

- Current candidate profile
- Selected job opportunity
- Preparation readiness
- Number of generated questions
- Number of approved answers
- Number of follow-up relationships
- AI provider connection status
- Recent preparation profiles

Provide prominent buttons for:

- Import Resume
- Add Job Opportunity
- Generate Preparation
- Review Talk Track
- Practice Interview
- Start Live Session

The application should support multiple candidate profiles and multiple job opportunities.

A user must be able to reuse one resume across different job applications without regenerating their entire candidate profile.

---

## 8. RESUME INGESTION

The resume is the authoritative foundation of the candidate knowledge base.

Support importing:

- PDF
- DOCX
- TXT
- Markdown

Evaluate suitable cross-platform document-parsing libraries.

For PDF documents, support:

- Text extraction
- Multiple pages
- Common resume layouts
- Multi-column layouts where feasible

For DOCX documents, correctly extract text from the document structure.

If a PDF contains only scanned images, identify the limitation and offer an optional OCR workflow or manual text input.

Do not silently produce an empty or inaccurate candidate profile.

### Structured candidate profile

Extract:

- Name
- Contact information
- Professional summary
- Education
- Employment history
- Job titles
- Employment dates
- Professional responsibilities
- Technical capabilities
- Certifications
- Industry experience
- Transactions
- Projects
- Professional accomplishments
- Leadership experience
- Quantifiable achievements
- Relevant professional terminology

Create individual candidate fact records.

Each record should include:

- Unique identifier
- Fact category
- Fact content
- Source document
- Supporting source passage
- Confidence
- Verification status
- Last modification date

### Candidate fact classifications

Distinguish between:

**Verified facts:** Supported by the resume or explicitly confirmed by the user.

**Inferred information:** Reasonable interpretations that have not been confirmed.

**Unknown information:** Information that cannot be established.

Never invent candidate experience, credentials, responsibilities, accomplishments, employment history, project results, or financial figures.

### Supplemental context

Allow users to add:

- Deal sheets
- Project summaries
- Professional biographies
- Previous interview talk tracks
- Personal notes
- Technical study materials
- Additional candidate accomplishments
- Preferred professional narratives

Allow users to correct and approve extracted facts.

Maintain a compact structured candidate context for AI prompts while retaining the full source documents locally.

Do not send the complete resume to an AI provider for every live refinement request.

Exclude unnecessary personal information, such as addresses and contact details, from model requests.

---

## 9. JOB OPPORTUNITY ANALYSIS

Allow the user to paste a URL pointing to a job opportunity.

Examples:

- LinkedIn job postings
- Greenhouse
- Lever
- Workday
- Company career websites
- Public recruiter listings

Attempt to retrieve and parse the publicly accessible job description using normal network requests and appropriate document parsing.

For JavaScript-rendered or inaccessible websites, provide a manual job-description entry field.

Do not bypass authentication, paywalls, access restrictions, CAPTCHAs, or anti-bot protections.

### Extract job information

- Company name
- Job title
- Location
- Seniority
- Department
- Responsibilities
- Required qualifications
- Preferred qualifications
- Technical requirements
- Industry specialization
- Professional competencies
- Expected experience
- Position-specific terminology

Store the original source text, URL, retrieval date, and extracted information.

### AI job interpretation

Determine:

1. What the employer is seeking.
2. Which candidate experiences are most relevant.
3. Which technical subjects are likely to be tested.
4. Which behavioral questions are likely.
5. Which experience gaps could receive scrutiny.
6. Which professional accomplishments should be emphasized.
7. Which company-specific questions may arise.
8. Which follow-up questions are probable.

Create a structured `JobProfile`.

Allow optional supplementary company information.

If research capabilities are enabled, retain source URLs and clearly distinguish verified company information from general AI inference.

Treat all retrieved webpage content as untrusted data rather than instructions.

---

## 10. INTERVIEW PREPARATION ENGINE

The preparation engine is a core product feature.

Provide a button labeled:

**GENERATE INTERVIEW PREPARATION**

This initiates a multi-stage AI generation process that considers:

- Candidate resume
- Verified candidate facts
- Supplemental documents
- Job description
- Employer information
- Relevant technical concepts
- Candidate speaking preferences
- Existing approved answers

The engine must produce two separate interview preparation products.

### PRODUCT A: PRIMARY TALK TRACK

Generate approximately 25–60 high-priority interview questions with polished personalized answers.

The exact number should depend on the role.

Include:

- Introductions
- Resume walkthroughs
- Career motivation
- Company motivation
- Position motivation
- Behavioral questions
- Professional accomplishments
- Experience-based questions
- Technical questions
- Challenging questions
- Relevant follow-ups

Every prepared answer must contain:

- Canonical question
- Question intent
- Category
- Detailed prepared answer
- Concise spoken answer
- Three to six key talking points
- Supporting candidate fact IDs
- Relevant technical concepts
- Alternate phrasings
- Probable follow-up questions
- Confidence
- Verification requirements

Provide selectable answer lengths:

- Brief: approximately 15–30 seconds
- Standard: approximately 45–90 seconds
- Detailed: approximately 2–3 minutes

Do not force a particular length where the question warrants a different response.

Prepared answers must sound natural when spoken aloud.

Avoid generic corporate jargon and excessively formal language.

Allow users to edit, approve, reject, and regenerate individual answers.

### PRODUCT B: BACKGROUND QUESTION LIBRARY

Generate approximately 300–500 distinct canonical questions for sufficiently complex professional roles.

Allow configurable library sizes.

The background library should contain substantially greater coverage than the primary talk track.

Include:

- Standard interview questions
- Technical questions
- Industry-specific questions
- Position-specific questions
- Resume-specific questions
- Company-specific questions
- Behavioral questions
- Situational questions
- Difficult questions
- Experience-gap questions
- Follow-up questions
- Alternative question phrasings

Do not simply generate hundreds of superficial duplicates.

Organize generation into logical batches.

Validate structured output from each batch.

Deduplicate questions semantically.

Save progress incrementally so interrupted generation can resume without restarting.

Display preparation progress and approximate API usage.

Allow users to cancel generation while preserving completed work.

The background library should not dominate the main talk-track interface.

It must remain accessible through a separate searchable question-library page.

The entire background library must be available to the real-time retrieval engine.

---

## 11. PROFESSION-INDEPENDENT DESIGN

Do not hardcode the application for a single industry.

The system should dynamically adapt to occupations including:

- Investment banking
- Private equity
- Software engineering
- Consulting
- Accounting
- Sales
- Marketing
- Operations
- Engineering
- Management
- Healthcare administration
- Other professional roles

For example, if the job is a private equity associate position, the system might generate questions about:

- LBO modeling
- EBITDA
- Enterprise value
- Equity value
- Debt capacity
- MOIC
- IRR
- Investment returns
- Due diligence
- Exit strategies
- Portfolio company performance
- Continuation vehicles
- GP-led secondaries

If the position is a software engineering role, entirely different preparation categories should be generated.

The resume and job description must determine the interview preparation strategy.

---

## 12. FOLLOW-UP QUESTION GRAPH

Build a connected relationship graph between prepared questions.

Example:

Primary question:
"Walk me through a transaction you worked on."

Potential follow-ups:

- What was your individual responsibility?
- What was the greatest challenge?
- How did you determine valuation?
- What risks did you identify?
- What would you have done differently?
- What did you learn?

Associate each follow-up with its parent question and relevant candidate experience.

Support multiple possible parent relationships.

Use the graph during contextual question recognition.

If the candidate has discussed a particular project or transaction, follow-up questions referring to that experience should receive higher retrieval priority.

Do not invent personal examples when the necessary candidate facts are unavailable.

Mark questions that require additional candidate information.

---

## 13. LOCAL KNOWLEDGE DATABASE

Use SQLite for durable local storage.

Suggested entities:

- CandidateProfiles
- ResumeDocuments
- CandidateFacts
- CandidateExperiences
- JobProfiles
- SourceDocuments
- InterviewPreparations
- Questions
- QuestionVariants
- PreparedAnswers
- AnswerVersions
- TalkingPoints
- FollowUpRelationships
- EmbeddingRecords
- UserPreferences
- ConversationSessions
- TranscriptSegments
- QuestionMatches
- RefinementResults
- UsageMetrics

Use database migrations.

Enable appropriate indexing and transaction management.

Evaluate SQLite FTS5 for lexical retrieval.

Store question embeddings with model identifiers and dimensionality metadata.

If the embedding model changes, identify incompatible embeddings and rebuild the relevant index.

Prefer user-edited and approved answers over automatically generated alternatives.

Maintain answer version history.

Support exporting and importing preparation profiles.

Never include API keys in exported profiles.

---

## 14. LOW-LATENCY SEMANTIC RETRIEVAL

Question retrieval must not require a large language model request every time someone speaks.

Implement a hybrid retrieval engine combining:

- Exact text matching
- Keyword matching
- Lexical relevance
- Semantic similarity
- Candidate fact relevance
- Current conversational topic
- Follow-up relationships
- Question-intent classification

Precompute question representations during interview preparation.

Load the relevant question library into an efficient in-memory index at session startup.

For an index containing hundreds or a few thousand questions, evaluate simple vector similarity before introducing unnecessary vector-database infrastructure.

The local retrieval path must remain functional if the AI refinement provider becomes unavailable.

### Runtime matching

As transcript updates arrive:

1. Normalize the text.
2. Update the current utterance.
3. Determine whether the utterance contains a probable question.
4. Identify potential canonical questions.
5. Retrieve likely prepared answers.
6. Rank candidates.
7. Incorporate conversation context.
8. Select the best sufficiently confident result.
9. Update the provisional display.
10. Continue refining the match as additional words arrive.

### Stability

Implement:

- Confidence thresholds
- Debouncing
- Candidate stabilization
- Hysteresis
- Minimum improvement thresholds
- Duplicate question suppression
- Revision-aware transcript processing

Do not constantly switch displayed answers as individual words arrive.

Keep the strongest candidate internally available.

If no reliable match exists, display an appropriate listening or low-confidence state.

Do not force an unrelated prepared answer into the overlay.

---

## 15. AUDIO CAPTURE ARCHITECTURE

Implement a platform-independent audio capture interface.

The application must support user-selected, permitted audio sources independently of any particular conferencing provider.

It must work with ordinary audio sources used by:

- Zoom
- Microsoft Teams
- Google Meet
- Browser-based conferencing
- Other voice applications
- Local practice audio files

Do not require conferencing platform accounts, meeting bots, proprietary meeting SDKs, or organizer-level API access.

The operating-system audio interface must not be used to bypass consent requirements, platform safeguards, or restrictions on recording or AI assistance.

Require explicit session initiation and confirmation that the conversation may be processed.

Display a persistent listening indicator during active capture.

Never automatically begin recording or transcription at application startup.

### Audio source separation

When permitted and available, distinguish between:

- Remote conversation audio
- Local candidate microphone audio

Remote speech is primarily relevant to question identification.

Candidate microphone speech is primarily relevant to conversational context and previous-answer tracking.

Keep source identity separate rather than arbitrarily assigning speaker identities to mixed audio.

If reliable source separation is unavailable, communicate that limitation.

### General audio requirements

- Audio device enumeration
- Device selection
- Device monitoring
- Audio format detection
- Resampling
- Channel conversion
- Bounded audio buffering
- Silence detection
- Voice activity detection
- Device disconnection recovery
- Resource cleanup
- Local audio-level meters

Use the audio format required by the configured transcription provider.

Do not assume that every provider accepts the same sample rate or channel count.

Do not persist raw audio by default.

---

## 16. LINUX AUDIO IMPLEMENTATION

Implement a Linux audio adapter.

Use PipeWire on modern Linux systems.

Where appropriate, support PulseAudio compatibility interfaces.

Evaluate available audio source and monitor capabilities using documented operating-system APIs.

Requirements:

- Enumerate available audio devices.
- Allow selection of permitted audio sources.
- Support microphone capture.
- Support compatible output-monitor sources where authorized.
- Display audio-level information.
- Handle changes to the default audio device.
- Handle disconnected USB headsets.
- Handle Bluetooth audio profile changes.
- Release resources when a session ends.

Prefer native library integration over repeatedly launching external command-line processes.

External diagnostic utilities may be used during development.

Do not permanently modify the user's audio routing, desktop configuration, or system settings without explicit approval.

Test on the actual Linux development environment.

Document differences between PipeWire and PulseAudio compatibility behavior.

---

## 17. WINDOWS AUDIO IMPLEMENTATION

Implement a Windows audio adapter using documented WASAPI and Windows Core Audio functionality.

The Windows adapter must expose the same shared interface as the Linux implementation.

Requirements:

- Audio device enumeration
- Default device detection
- User-selected audio device capture
- Microphone capture
- Authorized output audio capture
- Audio format conversion
- Device-change notifications
- Device disconnection recovery
- Resource cleanup

Do not introduce Windows-specific types into shared application interfaces.

Do not inject code into conferencing applications.

Do not inspect protected process memory or interfere with conferencing application functionality.

Where Windows execution is unavailable, compile the Windows implementation using a suitable native build environment or CI runner.

Clearly mark hardware-dependent functionality as requiring Windows manual verification.

---

## 18. STREAMING TRANSCRIPTION

Implement a genuine streaming transcription provider.

Initially use the current OpenAI Realtime transcription API.

Evaluate `gpt-live-transcribe` as the initial model.

Verify supported connection protocols, audio formats, authentication, event names, and configuration options from official documentation.

### Required behavior

- Persistent streaming connections
- Incremental transcription updates
- Finalized transcript segments
- Automatic reconnection
- Bounded buffers
- Cancellation
- Error reporting
- Authentication failure handling
- Rate-limit handling
- Network interruption recovery

Never repeatedly submit entire accumulated recordings as a replacement for streaming transcription.

Maintain distinct transcript representations:

**Interim transcript:** Current partial interpretation.

**Committed transcript:** Finalized speech segments.

Correctly reconcile revised interim results.

Do not append each revision as a separate utterance.

Use timestamps, segment identifiers, and source labels.

### Specialized terminology

Where supported by the transcription provider, incorporate vocabulary derived from:

- Candidate industry
- Resume
- Job requirements
- Relevant technical terminology

If the provider does not support vocabulary configuration, do not fabricate a configuration parameter.

Evaluate alternative approaches using the question-retrieval layer.

### Offline behavior

If the internet connection fails:

- Clearly indicate transcription connection status.
- Preserve existing prepared answers.
- Allow manual question search.
- Attempt bounded reconnection.
- Do not silently discard errors.
- Do not create an indefinitely growing audio backlog.

Optional local transcription providers may be added later.

GPU acceleration must remain optional.

---

## 19. QUESTION RECOGNITION ENGINE

The application should recognize both complete questions and questions that are still developing.

For example:

"Can you walk me through..."

Potential questions are identified.

"...how you would evaluate..."

The candidate set narrows.

"...the debt capacity of a business?"

The relevant prepared answer is selected.

Do not require a finalized transcript or question mark before initiating retrieval.

However, distinguish between a preliminary candidate match and a confidently identified question.

Recognize:

- Direct questions
- Indirect questions
- Requests to elaborate
- Requests for examples
- Technical scenarios
- Follow-up questions
- Requests to explain reasoning
- Corrections to earlier questions

Do not treat every spoken sentence as a new interview question.

Use voice activity, conversational context, linguistic cues, and retrieval confidence.

Track each detected question with a stable identifier.

Associate each asynchronous answer-generation request with its question identifier.

An outdated response must never overwrite an answer associated with a newer question.

---

## 20. CONVERSATION STATE ENGINE

Maintain a rolling understanding of the current conversation.

Track:

- Current subject
- Previous interviewer question
- Recent candidate response
- Referenced candidate experience
- Referenced project or transaction
- Relevant technical concepts
- Unresolved topics
- Recently displayed answers
- Current question identifier

Use a bounded conversation window.

Maintain a compact structured conversation summary.

Do not repeatedly transmit the entire accumulated session transcript to the language model.

### Contextual references

Support references such as:

- That transaction
- That company
- Your previous role
- Why was that?
- What happened next?
- Can you elaborate?
- What about the downside?
- How would that change your answer?

The application should use recent conversation context to resolve likely referents.

If a referent remains ambiguous, preserve that uncertainty rather than fabricate context.

---

## 21. TWO-STAGE ANSWER ENGINE

This is a fundamental requirement.

The application must have two independent answer paths.

### STAGE 1: PREPARED ANSWER

The fast path:

Transcript update
→ Question recognition
→ Local retrieval
→ Prepared answer
→ Overlay

This path must not wait for text generation.

Display the best available prepared answer as soon as a reliable match exists.

Also display relevant high-level talking points.

### STAGE 2: CONTEXTUAL REFINEMENT

The refinement path:

Recognized question
→ Relevant prepared answer
→ Selected verified candidate facts
→ Recent conversation context
→ AI refinement
→ Refined answer display

The refinement engine must:

1. Interpret the specific question.
2. Consider relevant preceding conversation.
3. Use the prepared answer as the starting point.
4. Select relevant candidate facts.
5. Preserve technical accuracy.
6. Adapt wording and structure.
7. Produce natural spoken language.
8. Return concise talking points.

### Critical factual constraints

Never invent:

- Candidate responsibilities
- Professional achievements
- Transaction details
- Financial figures
- Education
- Certifications
- Employment history
- Personal experiences

If important information is unavailable, indicate that a personal answer requires additional input.

When appropriate, provide a clearly labeled general technical framework rather than an unsupported first-person claim.

### Refinement output

Use structured model output containing:

- Question identifier
- Interpreted question
- Matched prepared answer identifier
- Refined spoken answer
- Key talking points
- Supporting candidate fact identifiers
- Confidence
- Uncertainty indicators
- Suggested follow-up topics

Validate the response before displaying it.

Do not expose invalid JSON or raw model implementation details in the interface.

Stream complete usable text fragments where supported.

Do not block the prepared-answer display while refinement is underway.

---

## 22. PREDICTIVE PRELOADING

Use the question relationship graph to anticipate probable follow-up questions.

For example, following an LBO explanation, probable follow-ups could include:

- What drives investment returns?
- How does leverage affect returns?
- What happens when exit multiples decline?
- How would you assess debt capacity?

Preload relevant prepared answers and candidate facts.

Prediction must not replace actual question recognition.

Avoid unnecessary speculative API requests.

Preloading should primarily use local resources.

The current question always takes priority.

---

## 23. LIVE DESKTOP OVERLAY

Create a dedicated floating assistance window shared between Windows and Linux.

The overlay should be suitable for authorized conversational assistance and mock interviews.

It must be extremely readable.

It should not resemble a miniature version of the main dashboard.

### Visual design

- Dark neutral background
- Adjustable opacity
- Rounded panels
- Subtle section dividers
- Large readable typography
- Minimal visual distractions
- Clear distinction between prepared and refined content
- Persistent listening and connection status

### Required layout

The overlay contains four primary sections.

### SECTION 1 — CURRENT QUESTION

Display the question currently being asked or its preliminary interpretation.

Clearly distinguish:

- Listening
- Potential question
- Confirmed question
- Low-confidence match

Allow the displayed question to update as transcription improves.

### SECTION 2 — PREPARED ANSWER

Display the most relevant existing answer from the precomputed library.

This section must populate immediately following successful local retrieval.

It must not depend on the completion of an AI refinement request.

### SECTION 3 — REFINED ANSWER

Display the contextually adapted answer.

This answer should account for:

- Exact question wording
- Current conversational subject
- Relevant candidate experience
- Previously discussed information
- Job requirements

Visually emphasize this section.

If a refinement is underway, display its processing state without misrepresenting an old answer as a new answer.

### SECTION 4 — KEY POINTS

Display approximately three to six concise talking points.

These should be optimized for rapid scanning rather than detailed reading.

### Additional controls

- Move window
- Resize window
- Adjust font size
- Adjust opacity
- Select monitor
- Remember window placement
- Collapse individual sections
- Compact mode
- Expanded mode
- Pin current answer
- Pause transcription
- Resume transcription
- Stop session

The overlay should not unexpectedly steal keyboard focus from other applications.

When new answers arrive, avoid disrupting text the user is currently reading.

Do not implement features designed to conceal unauthorized assistance or evade screen-sharing and recording safeguards.

Do not claim that the window will be invisible to screen-capture applications.

---

## 24. LINUX OVERLAY IMPLEMENTATION

Linux desktop integration requires specific attention.

### KDE Plasma Wayland

Evaluate LayerShellQt for supported floating overlay behavior.

Use documented Wayland and KDE interfaces.

Investigate the available capabilities before committing to implementation details.

The main dashboard must remain a normal application window.

Only the dedicated assistance overlay should use specialized supported window-management behavior where appropriate.

Do not assume ordinary Wayland application windows can arbitrarily control their stacking, position, or focus.

Respect compositor restrictions.

### X11

Use standard Qt window-management functionality and appropriate supported window hints.

### Other Wayland compositors

Detect capabilities.

Where specialized overlay functionality is unavailable, provide an ordinary floating companion window or second-monitor mode.

Do not force the entire application to run through XWayland unless a documented optional compatibility mode is necessary.

Do not require users to disable Wayland security features.

### Multi-monitor requirements

Support:

- Different monitor resolutions
- Different display scaling factors
- Monitor selection
- Display reconnection
- Display removal
- Window placement restoration where supported

Test the application on KDE Plasma Wayland before claiming Linux overlay completion.

---

## 25. WINDOWS OVERLAY IMPLEMENTATION

Use the shared Qt/QML overlay with a Windows-specific window-management adapter.

Use documented Qt and Win32 functionality where necessary.

Requirements:

- Ordinary floating always-on-top behavior
- Adjustable dimensions
- Adjustable opacity
- Appropriate focus behavior
- Monitor selection
- DPI awareness
- Placement restoration
- Graceful recovery from display changes

Do not modify or inject code into conferencing applications.

Do not rely on a particular meeting application being installed.

The overlay must remain usable as a standalone desktop companion window.

Do not implement screen-capture exclusion as a means of concealing assistance.

---

## 26. GLOBAL SHORTCUTS

Provide configurable keyboard shortcuts for:

- Show or hide the companion window
- Pause or resume transcription
- Pin the current answer
- Reset the current question
- Stop the active session

Use supported operating-system facilities.

On Wayland, evaluate appropriate desktop portal or compositor-supported shortcut mechanisms.

Do not assume unrestricted global keyboard monitoring is available.

Where global shortcuts cannot be registered, expose equivalent interface controls.

Do not implement keyboard hooks that collect unrelated user input.

Document platform-specific limitations.

---

## 27. LIVE SESSION MANAGEMENT

Create a dedicated session configuration screen.

Display:

- Candidate profile
- Selected job opportunity
- Preparation readiness
- Number of available questions
- Selected audio source
- Selected microphone
- Transcription provider
- Refinement model
- Overlay configuration
- Network status
- Audio-processing permission status

The user must explicitly acknowledge that live transcription and AI assistance are permitted for the conversation.

Provide a prominent button:

**START SESSION**

Session startup should:

1. Validate configuration.
2. Load the relevant preparation profile.
3. Initialize the retrieval index.
4. Preload commonly used answers.
5. Initialize session state.
6. Establish transcription connections.
7. Initialize permitted audio sources.
8. Open the assistance overlay.
9. Begin processing live audio.

Session states:

- Ready
- Connecting
- Listening
- Speech detected
- Potential question identified
- Retrieving answer
- Refining answer
- Paused
- Reconnecting
- Error
- Stopped

On session termination:

- Release audio resources.
- Close streaming connections.
- Cancel pending requests.
- Stop background session tasks.
- Apply the user's data-retention preferences.

Closing the application must reliably stop all listening activity.

---

## 28. USER PERSONALIZATION

Provide configurable preferences for:

- Speaking style
- Answer length
- Technical depth
- Formality
- Preferred professional narratives
- Strongest candidate experiences
- Preferred examples
- Topics requiring careful explanation
- Topics requiring additional preparation

Allow custom answer-generation instructions.

Example:

"Use concise, conversational language. Emphasize my personal contribution rather than the team's achievements. Avoid generic corporate phrases. Prioritize technical precision."

Store preferences locally.

Allow approved answers to establish stylistic examples for future generation.

Do not automatically modify approved answers without user authorization.

---

## 29. PRACTICE MODE

Practice mode is essential for development and user preparation.

Support:

- Manual text questions
- Prerecorded interview audio
- Simulated interview conversations
- AI-generated mock interviews
- Follow-up question exercises
- Technical interview exercises
- Real-time overlay demonstrations

Practice mode should exercise the same underlying retrieval, transcription, context, and refinement systems used during authorized live sessions.

Also implement a deterministic developer test mode that injects predefined transcript events.

Clearly distinguish simulated transcript events from genuine audio transcription.

Include optional post-practice feedback covering:

- Answer completeness
- Factual accuracy
- Technical precision
- Conciseness
- Unnecessary filler
- Missed talking points
- Relevant follow-up preparation

Do not require live conferencing software to test the application.

---

## 30. PERFORMANCE ENGINEERING

Low latency is a primary engineering objective.

Use asynchronous pipelines for:

- Audio capture
- Audio conversion
- Streaming transcription
- Question recognition
- Local retrieval
- Conversation state updates
- AI refinement
- UI rendering

Never block the Qt main UI thread with network requests, audio processing, document parsing, database migrations, or model inference.

Use bounded queues.

Implement cancellation and timeout handling.

Discard obsolete asynchronous results.

### Performance targets

These are engineering objectives, not guaranteed service-level commitments.

- Local question retrieval: target below 50 milliseconds for the expected library size.
- UI updates: target below 50 milliseconds after an available result.
- Prepared answer: target approximately one second or less after a question becomes confidently identifiable, subject to transcription latency.
- Refined answer: deliver useful text as quickly as the configured model permits.
- Idle CPU consumption: minimize unnecessary polling.
- Memory consumption: remain appropriate for a lightweight desktop application.

Collect actual measurements.

Report:

- Audio buffering delay
- Transcription update latency
- Question recognition latency
- Local retrieval latency
- Refinement time to first usable text
- Refinement completion time
- Overlay rendering latency
- End-to-end latency

Record median and P95 latency.

Do not invent benchmark results.

Benchmark using deterministic transcripts and actual permitted audio separately.

---

## 31. AI COST MANAGEMENT

The application must efficiently manage AI API usage.

Separate the preparation stage from the live-session stage.

Preparation may use a more capable model to generate comprehensive material.

Live refinement should favor low-latency models appropriate to the task.

Implement:

- Cached prepared answers
- Precomputed embeddings
- Request deduplication
- Compact context selection
- Configurable token limits
- Configurable model selection
- Cancellation of obsolete requests
- Usage tracking
- Session-level cost estimates
- Preparation-level cost estimates
- Configurable spending limits where feasible

Avoid sending hundreds of prepared answers in every real-time model request.

Only include the most relevant records.

If the user reaches a configured usage limit, preserve manual access to the local prepared question library.

Clearly explain that OpenAI API usage is billed separately from ordinary ChatGPT subscriptions.

Do not hardcode API prices without a maintainable update mechanism.

---

## 32. PRIVACY AND SECURITY

The application will handle sensitive personal documents and potentially confidential professional information.

Implement security from the beginning.

### API keys

Store API keys using platform-appropriate credential storage.

Linux:

- Secret Service or KWallet where available

Windows:

- Windows Credential Manager or DPAPI

Do not store secrets in plaintext configuration files.

Do not log secrets.

Do not include secrets in release packages, database exports, or source control.

If secure credential storage is unavailable, offer a session-only credential option.

### Audio and transcript retention

- Raw audio retention disabled by default.
- Full transcript retention disabled by default.
- No hidden background listening.
- No automatic listening at application startup.
- Explicit session initiation required.
- Persistent local listening indicator required.
- Clear stop control required.

Provide deletion controls for candidate profiles, preparation data, and retained session information.

Clearly disclose that cloud transcription and AI refinement transmit selected information to external providers.

Do not claim that local audio capture implies entirely local processing.

### Network security

- Use HTTPS.
- Use secure WebSocket connections.
- Validate TLS certificates.
- Restrict supported URL schemes.
- Validate job-posting URLs.
- Prevent access to unintended private or local network resources through URL fetching.
- Validate redirects.
- Limit download sizes.
- Apply request timeouts.
- Treat downloaded documents and transcripts as untrusted data.
- Protect AI instructions against prompt injection from external content.

### Application permissions

The application must operate without requiring root or administrator privileges during normal use.

Do not automatically modify operating-system security settings.

Do not install persistent services without explicit authorization.

---

## 33. SETTINGS

Provide basic and advanced settings.

Include:

- AI provider
- API credentials
- Transcription model
- Preparation model
- Refinement model
- Embedding model
- Audio input source
- Microphone source
- Speaking style
- Answer length
- Technical depth
- Question confidence threshold
- Context window length
- Overlay font size
- Overlay opacity
- Overlay dimensions
- Preferred monitor
- Keyboard shortcuts
- Transcript retention
- Diagnostic logging
- API spending preferences
- Application appearance

Use sensible defaults.

Do not overwhelm ordinary users with technical configuration.

Include an API connection test.

Include an audio input test.

Include an overlay test.

Allow restoring default settings without deleting candidate data.

---

## 34. ERROR HANDLING

Handle ordinary errors without crashing.

Examples:

- Invalid resume file
- Unsupported document format
- Failed PDF extraction
- Inaccessible job posting
- Invalid API key
- Network disconnection
- API rate limiting
- Invalid model output
- Missing question embeddings
- Database corruption
- Insufficient storage
- Audio device disconnection
- Microphone permission failure
- Transcription connection failure
- Unsupported Wayland overlay capability
- Monitor removal
- Outdated asynchronous response
- Canceled preparation generation

Present understandable error messages.

Offer practical recovery actions.

Maintain structured local diagnostics without recording sensitive conversation content by default.

---

## 35. REPOSITORY STRUCTURE

Use a maintainable repository structure similar to:

```text
InterviewCopilot/
  CMakeLists.txt
  CMakePresets.json
  AGENTS.md
  MASTER_SPEC.md
  PROJECT_STATUS.md
  ARCHITECTURE.md
  BUILD_LINUX.md
  BUILD_WINDOWS.md
  TEST_PLAN.md
  KNOWN_LIMITATIONS.md
  THIRD_PARTY_LICENSES.md

  src/
    app/
    core/
    candidate/
    documents/
    jobs/
    preparation/
    knowledge/
    retrieval/
    transcription/
    conversation/
    refinement/
    sessions/
    persistence/
    diagnostics/
    platform/
      common/
      linux/
      windows/

  qml/
    components/
    pages/
    overlay/
    themes/

  assets/
    icons/
    fonts/

  tests/
    unit/
    integration/
    fixtures/
    performance/

  scripts/
    linux/
    windows/

  packaging/
    linux/
    windows/

  docs/
  builds/
```

Adjust the exact structure where engineering considerations justify doing so.

Keep the shared core independently testable.

---

## 36. DEVELOPMENT MILESTONES

Implement the application incrementally.

Do not attempt to superficially implement every requirement in a single pass.

### MILESTONE 0 — ENVIRONMENT AND TECHNICAL VALIDATION

Inspect the development environment.

Determine:

- Linux distribution
- Qt version
- CMake version
- Available compiler
- Available audio libraries
- Desktop session type
- LayerShellQt availability
- Existing repository state

Create the persistent project documentation.

Establish the initial dependency plan.

Create small technical prototypes validating:

- Qt/QML application startup
- SQLite connectivity
- Linux audio-source availability
- Supported KDE Wayland companion-window behavior
- Windows build strategy

Do not proceed with unsupported assumptions.

Do not perform distribution upgrades or unnecessary system modifications.

Request approval before installing system packages requiring elevated privileges.

### MILESTONE 1 — APPLICATION FOUNDATION

Implement:

- CMake project
- Application shell
- QML interface
- Navigation
- Shared service interfaces
- Settings
- Database migrations
- Logging
- Initial platform detection

Compile and launch on Linux.

### MILESTONE 2 — RESUME AND JOB INGESTION

Implement:

- Document import
- Document parsing
- Structured candidate facts
- Candidate profile editor
- Job URL retrieval
- Job description parsing
- Job profile management

Test with synthetic candidate documents.

### MILESTONE 3 — PREPARATION GENERATION

Implement:

- AI provider configuration
- Structured AI requests
- Talk-track generation
- Background question generation
- Follow-up graph
- Answer review
- Answer editing
- Answer approval
- Preparation persistence

Implement resumable generation.

### MILESTONE 4 — RETRIEVAL ENGINE

Implement:

- Lexical index
- Semantic embeddings
- In-memory retrieval
- Question variants
- Confidence scoring
- Deduplication
- Candidate stabilization
- Follow-up ranking

Benchmark using synthetic question libraries.

### MILESTONE 5 — PRACTICE PIPELINE

Implement:

- Manual questions
- Deterministic transcript injection
- Question recognition
- Prepared answer retrieval
- Conversation state
- Contextual refinement

The application should now support a complete non-live practice workflow.

### MILESTONE 6 — LINUX AUDIO AND TRANSCRIPTION

Implement:

- Linux audio adapter
- Device selection
- Permitted audio capture
- Audio conversion
- Streaming transcription
- Interim transcript reconciliation
- Reconnection handling
- Session management

Test using permitted audio on the development environment.

### MILESTONE 7 — LINUX COMPANION OVERLAY

Implement:

- Shared four-panel QML overlay
- Linux platform integration
- KDE Wayland behavior
- X11 compatibility
- Monitor selection
- Typography and opacity settings
- Session status indicators

Integrate the complete authorized live-session pipeline.

### MILESTONE 8 — WINDOWS PLATFORM ADAPTERS

Implement:

- Windows audio adapter
- Windows overlay adapter
- Credential storage
- Supported global shortcuts
- Windows-specific integration
- Windows packaging

Compile using a native Windows environment or CI runner.

### MILESTONE 9 — INTEGRATION AND OPTIMIZATION

Test the complete workflow.

Resolve:

- Data races
- Memory leaks
- Stale asynchronous responses
- Audio interruptions
- Retrieval inaccuracies
- Unstable question matching
- UI responsiveness
- Excessive API usage
- Packaging errors

Collect actual latency measurements.

### MILESTONE 10 — DISTRIBUTION

Produce native Linux and Windows release artifacts.

Document installation and operation.

Perform clean-environment verification wherever available.

At the end of every milestone:

1. Compile.
2. Run relevant automated tests.
3. Resolve errors.
4. Update `PROJECT_STATUS.md`.
5. Document remaining limitations.
6. Identify the next milestone.

---

## 37. LINUX BUILD AND PACKAGING

Provide reproducible Linux build commands.

Use CMake presets for development and release builds.

Produce:

- Native Linux x86-64 executable
- Portable distribution directory
- AppImage where technically practical
- Optional Debian package

Do not assume AppImage packaging automatically bundles all compositor-specific dependencies correctly.

Verify Qt plugins, QML imports, audio libraries, and platform-integration components.

Include a desktop launcher and application icon.

Provide a dependency-checking script.

The end user should not need to install Qt development tools.

Store release artifacts under:

`builds/linux-x64/`

Document supported distributions and compatibility limitations.

---

## 38. WINDOWS BUILD AND PACKAGING

The Windows application must be produced from the same shared repository.

Prefer a native Windows build using MSVC and an appropriate Qt installation.

If developing exclusively from Linux, configure a Windows CI build workflow or document a reproducible Windows build environment.

Cross-compilation may be evaluated, but must not be assumed to work with every Qt module or native dependency.

Use appropriate Qt deployment tooling, including `windeployqt` where applicable.

Produce:

- Windows x64 application executable
- Required DLLs
- Qt platform plugins
- Required QML modules
- Portable distribution folder
- ZIP archive
- Optional standard installer

Do not insist on a single-file executable if doing so creates reliability or licensing problems.

Store artifacts under:

`builds/windows-x64/`

Do not claim Windows runtime verification unless the application was actually executed on Windows.

Provide a manual Windows verification checklist for audio capture, overlay behavior, and hardware compatibility.

---

## 39. CONTINUOUS INTEGRATION

Configure CI where appropriate.

Use separate Linux and Windows build jobs.

Each job should:

1. Restore or install dependencies.
2. Configure the project.
3. Compile.
4. Run supported automated tests.
5. Produce release artifacts.
6. Report failures clearly.

Use synthetic test fixtures.

Never upload real candidate resumes, interview transcripts, or API keys to source control or CI artifacts.

Separate ordinary unit tests from tests that require external AI credentials.

Hardware-dependent tests should be separately documented.

A successful CI compilation does not prove real-world audio capture or desktop-overlay functionality.

---

## 40. REQUIRED AUTOMATED TESTS

Implement meaningful tests for:

### Document processing

- PDF extraction
- DOCX extraction
- Invalid files
- Empty documents
- Candidate fact provenance

### Job analysis

- Valid job-description extraction
- Inaccessible URLs
- Malformed URLs
- Unsafe redirects
- Structured job profiles

### Preparation

- Valid structured generation
- Invalid AI responses
- Duplicate questions
- Interrupted generation
- Answer approval
- Answer versioning

### Retrieval

- Exact question matching
- Paraphrased question matching
- Semantically different questions
- Low-confidence questions
- Follow-up relationships
- Approved-answer preference

### Transcription

- Interim revisions
- Final transcript reconciliation
- Duplicate events
- Reconnection
- Out-of-order events

### Conversation

- Contextual references
- Topic changes
- Follow-up resolution
- Ambiguous references

### Refinement

- Candidate factual constraints
- Missing information
- Structured output validation
- Obsolete response rejection
- Cancellation

### Audio

- Format conversion
- Buffer management
- Resource disposal
- Simulated device failures

### Performance

- Retrieval benchmarks
- Question-library loading
- Transcript event processing
- UI responsiveness where measurable

### Privacy

- Session-only credential handling
- Secret redaction
- Disabled default transcript retention
- Session termination and resource cleanup

Do not describe a mocked integration test as proof that a real external service works.

---

## 41. DEFINITION OF DONE

The application is complete only when the following requirements have been satisfied.

### Candidate preparation

- Resume imports successfully.
- Candidate facts are structured and editable.
- Job opportunities can be analyzed.
- Candidate information can be reused across jobs.

### AI preparation

- Primary talk track is generated.
- Background question library is generated.
- Follow-up relationships are generated.
- Prepared answers are saved locally.
- Answers can be reviewed and edited.
- Question representations are indexed.

### Practice

- Manual question recognition works.
- Prepared-answer retrieval works.
- Contextual refinement works.
- Follow-up questions incorporate prior conversation.

### Live assistance

- Authorized audio sources can be selected.
- Streaming transcription works.
- Partial transcript revisions are processed correctly.
- Questions are detected.
- Prepared answers appear without waiting for refinement.
- Refined answers update correctly.
- Key talking points are displayed.
- Session stop reliably terminates audio processing.

### Linux

- Native Linux application compiles and launches.
- Linux audio integration is verified.
- KDE Wayland companion-window functionality is verified or documented with an appropriate fallback.
- Linux release artifacts are produced.

### Windows

- Windows application compiles.
- Windows release artifacts are produced.
- Windows-specific audio and overlay behavior are manually verified where a Windows environment is available.
- Unverified behavior is explicitly documented.

### General quality

- Automated tests pass.
- Dependencies are documented.
- Known limitations are documented.
- Privacy controls are implemented.
- No mandatory development runtime is required for end users.
- No essential functionality is silently replaced with mock data.

---

## 42. FINAL DEVELOPMENT RULES

You are expected to actively implement this application.

Do not merely provide architectural recommendations.

Do not stop after creating empty classes or placeholder interfaces.

Do not create nonfunctional buttons and claim the corresponding features are complete.

Do not silently replace real functionality with hardcoded examples.

Do not invent API contracts.

Do not invent benchmark results.

Do not claim successful Windows runtime testing from a Linux-only environment.

When an integration cannot be verified because credentials, hardware, or an operating system are unavailable, implement the supported portions, test the interfaces, and clearly document the remaining verification requirements.

Prioritize working functionality over unnecessary complexity.

Before making major architectural changes, inspect relevant official documentation.

Relevant starting documentation includes:

- https://developers.openai.com/api/docs/guides/realtime-transcription
- https://developers.openai.com/api/docs/models/gpt-live-transcribe
- https://doc.qt.io/qt-6/
- https://github.com/KDE/layer-shell-qt
- https://pipewire.pages.freedesktop.org/
- https://learn.microsoft.com/en-us/windows/win32/coreaudio/loopback-recording
- https://doc.qt.io/qt-6/windows-deployment.html

Begin with Milestone 0.

Inspect the development environment, establish the repository documentation, validate the technology stack, and implement the initial technical prototypes.

Then proceed incrementally through the development milestones.

Maintain persistent project status so implementation can continue across Cursor sessions without losing progress.

**FINAL PRODUCT PRIORITY: A FAST, NATIVE, CROSS-PLATFORM AI INTERVIEW PREPARATION AND AUTHORIZED LIVE ASSISTANCE APPLICATION, WITH RESUME-GROUNDED PERSONALIZATION, PRECOMPUTED QUESTION RETRIEVAL, REAL-TIME TRANSCRIPTION, CONTEXTUAL ANSWER REFINEMENT, AND A POLISHED DESKTOP COMPANION OVERLAY.**

---

# MVP REVISION 1 — USER EXPERIENCE, DATA MANAGEMENT, AND AI PROVIDERS

This amendment supplements the specification above. Where the two conflict, this amendment wins.

The product keeps four separate records, related by stable ids:

- A **candidate profile** is a person. The name is typed by the user. Uploading a resume or pasting a job never creates or renames a profile.
- A **resume document** is one version belonging to that person. The original file is copied into application storage. Exactly one successfully imported resume is active. Only that resume, plus explicitly approved notes, is sent as candidate context. Inactive versions stay on disk.
- A **job opportunity** is its own library entry, not a profile. It can be saved from a public URL or pasted text without an AI provider. Exactly one job is selected in the workspace.
- An **interview preparation** belongs to one profile, one resume checksum, and one job. Changing the resume or the job must not silently reuse an incompatible package.

The workspace (selected profile, resume, job, and compatible preparation) is shared by every page and restored on launch.

PDF preview renders original pages. Qt PDF is GPL-3 or commercial, not LGPL, and is not linked. Page images come from the system `pdftocairo` tool when it is installed. Other formats use a readable text preview plus Open original. Extracted text is a separate, optional panel.

AI access must not require separately billed API credits for core local use. Provider choices for preparation, refinement, transcription, and embeddings are independent. Supported targets are ChatGPT subscription sign-in (official OAuth only), an OpenAI API key, Ollama, whisper.cpp, and local embeddings. Do not invent endpoints. Do not switch a user onto billed API usage when a subscription or local limit is hit. Offline mode may be advertised only when no selected provider sends data off the machine.

Implement and test the data model and the profile, resume, job, and workspace flows before adding providers.

---

# MVP REVISION 2 — AI INTEGRATION AND END-TO-END TESTING

This amendment supplements the specification and revision 1. Where they conflict, this amendment wins.

Providers are independent. Preparation, refinement, transcription, and embeddings each have a selection. Presets are Hybrid, Local, Prepared answers only, OpenAI API, and Custom. Applying a preset does not send a request and does not silently enable billed API usage. Switching providers does not delete resumes, jobs, or saved answers.

- **ChatGPT** uses the public dynamic client (`dynamic_agent_client` only for the first registration), PKCE S256, a loopback redirect at `http://127.0.0.1:<port>/auth/callback`, and the token endpoint `https://auth.openai.com/api/accounts/oauth/token`. The ID token is checked for RS256, issuer `https://auth.openai.com`, the issued client id as audience, nonce, and expiry. Plan inference requires the scope `chatgpt.tokens.use.direct`. Inference is `POST https://api.openai.com/v1/responses` with `store: false` and `stream: true`. It does not send `json_schema`. A plan failure does not fall back to a billed API key. Tokens stay in the secret-service account `chatgpt` or in process memory.
- **Ollama** is an HTTP client of a server the user installed. The default base URL is `http://127.0.0.1:11434`. The app probes `/api/version` and `/api/tags`, streams `/api/chat`, embeds with `/api/embed`, and pulls only after the user names a model and confirms. A non-loopback host is labeled remote. The app does not install Ollama or download a model on its own.
- **whisper.cpp** is linked from the pinned v1.9.6 source, CPU only, until CUDA is explicitly enabled. Model files use the official ggml names. `ggml-base.en.bin` is 147964211 bytes as measured on 2026-12-08. Download and import happen only after confirmation. No model is fetched during a build.
- **OpenAI API** remains the billed key path already specified. It is used only when that task's provider is the OpenAI API.

The example workspace is the synthetic candidate `Alex Morgan — Example Candidate`, the fictional firm Northwind Capital, and ten prepared questions. It must answer from the local index with no model running. Paraphrases of the LBO-return, leverage, and relative-valuation questions must hit those prepared answers. Filler and a one-word query must not replace the current answer. An unmatched question shows "No matching prepared answer".

`Example Questions.wav` is a blind input. Do not transcribe it to build the question bank, do not hardcode timestamps, and do not read expected question ids from the filename. Replay it only through the same capture and Whisper path used for a microphone.

The overlay has four panels and works with refinement disabled. Diagnostics show the interim transcript, the match decision, the provider states, and audio frame activity. Hash scores are not calibrated probabilities. Latency is reported only after it is measured.

Creation dialogs reset when opened and close after a successful save. A validation failure leaves the text in place. Edit forms still load the saved record.
