# Interview Copilot agent guide

Read this file, then `PROJECT_STATUS.md`, before changing the repository.

- Implement the next incomplete milestone in `PROJECT_STATUS.md`. Do not rebuild finished subsystems.
- Distinguish code that compiles from behavior that has been executed. Do not invent API fields, benchmark numbers, or Windows test results.
- Linux and Windows share one C++20 / Qt 6 codebase. Platform code stays behind `src/platform`.
- Do not add stealth, screen-capture exclusion, or keyboard hooks that collect unrelated input.
- Secrets stay in the Secret Service, Credential Manager, or process memory. Never commit API keys or real resumes.
- This machine has no root access. The user-space compiler and extracted Qt headers live in `.deps/` (gitignored). Configure with the `linux-userspace` CMake preset and link using the host sysroot (`cmake/UserSpaceLinux.cmake`).
- Run `interviewcopilot_tests` after core changes. A green compile is not a completed feature.
