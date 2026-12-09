# Database migration

Schema version 2 separates people, resume versions, job opportunities, and preparation packages. Opening the database applies it. Existing files are copied to `interview-copilot.sqlite.bak-before-v2` beside the database before the migration runs. The copy is skipped if that backup already exists.

## What changes

- `candidate_profiles.active_resume_id` points at the selected resume.
- `resume_documents` gains `stored_path`, `version_label`, `parse_status`, and `checksum`.
- `candidate_facts.origin` is `resume` or `supplementary`.
- `job_profiles` is rebuilt without `profile_id`. Saved job text is copied into the new table. Jobs are not deleted when a profile is deleted.
- `interview_preparations` gains `resume_id`, `resume_checksum`, and `job_revision`. Older rows stay, and they do not count as compatible with a newly selected resume.

A profile is renamed to `Recovered profile <id>` only when its name is longer than 80 characters, contains a newline, or is a long prefix of the stored summary. The previous text is kept in `summary`. Ordinary short names are left alone.

Resumes imported before version 2 have no stored original and no checksum. Page preview asks for a fresh upload. The extracted text remains in the database.

## Tests

`workspaceSeparatesProfilesResumesAndJobs` creates one profile, two resumes, two jobs, and one preparation, then reopens the file. It checks that the second resume does not see the first resume's facts and that preparation for resume A is not treated as compatible with resume B.
