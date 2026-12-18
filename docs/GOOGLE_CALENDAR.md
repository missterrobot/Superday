# Superday accounts, sync, backups, Calendar and Gmail

## Sign in to Superday

Open **Settings → Account → Sign in with Google**. Choose your account in the browser and allow access to Superday’s private [Drive application data folder](https://developers.google.com/workspace/drive/api/guides/appdata). Keep Superday open until the browser returns you to the local sign-in page. The account page shows your email and sync status. New workspaces need no passphrase or setup.

If you already see your email and **Sync with Google Drive**, your older login needs a sync key. Choose that button and confirm the same account in your browser once. Superday then syncs automatically. If Google access expires or is revoked, choose **Reconnect Google Drive**.

Each Google identity has a separate workspace. On first sign-in, Superday checks Drive before copying any local work. If both the cloud workspace and the local account workspace are empty, your local profiles, opportunities, résumés and personal questions are copied automatically. If Drive already has a workspace, a fresh installation opens it and leaves your local work separate. Local work is reserved for the first account on the device. **Sign out** stops sync on this device and returns to your original local workspace. Local and cloud copies stay intact.

## Keep devices in sync

1. Wait for **Synced at** before closing Superday or switching devices. Sign in to the same account on each computer. Superday checks for saved changes about every ten seconds and remote changes about once a minute while open. It defers incoming updates during live sessions and active edits.
2. If two computers change the workspace independently, sync pauses. Save a manual backup of each version you need before choosing which whole workspace to keep. Superday does not merge individual changes.
3. Older passphrase-protected workspaces still use the original passphrase. If it is unavailable on this device, choose **Unlock older workspace** and enter it. Superday cannot recover old passphrases. If interview storage has its own passphrase, unlock it in **Privacy**.

Superday encrypts new workspaces using a key tied to your verified Google account. The app keeps that key with your login in the system credential store where available. Anyone who can sign in to the account can open your synced data. Control of the sign-in service could also allow access. Stay signed out to keep work local.

Sync includes profiles, résumé files, opportunities, interview plans and notes, approved debriefs, Talk Track, saved questions and answers. Audio, raw transcripts, debrief drafts, login credentials and device settings stay local. The app encrypts each snapshot on the device before sending it directly to Drive. Each installation updates its own file. Automatic sync allows 8 MiB per encrypted file and 64 MiB of attempted workspace transfers per local day per device and account. Metadata checks and manual backups are separate. Remote updates open a fresh local copy, leaving older workspace directories on disk. See the [privacy notice](https://superday-login-539452296319.us-central1.run.app/privacy) for deletion instructions.

### Question banks and downloads

Download or import question banks separately on each device. Superday keeps the entire imported library, including JSON imports, on that device. Changing banks alone does not trigger an upload. Automatic sync and new manual backups still include personal interview questions, answers and Talk Track. Restoring a workspace keeps the current device's bank. Models, downloaded example audio and other cached downloads also stay local. Existing cloud snapshots are unchanged until replaced.

## Back up and restore

Open **Settings → Account → Backups** to list up to 30 recent snapshots. Choose **Back up now** to save a separate encrypted copy of the current workspace, up to 64 MiB. New backups use the same protection as your synced workspace.

To restore, sign in to the same account, choose a backup by date and select **Restore…**. Confirm **Restore copy**. For an older passphrase-protected backup, enter the original passphrase when prompted. You may need this passphrase in **Privacy** to unlock older private notes. Superday verifies the backup and opens a fresh local copy. Your previous workspace remains on disk. If Drive has different changes, you can choose which version to keep.

## Link and switch Calendar accounts

Google asks for read-only Calendar access during Superday sign-in. Grant it to use **Import from Google** above the month. Superday uses the primary calendar of the signed-in account by default. Profiles that already use a different calendar keep their selection. If you signed in on an older version or skipped Calendar access, choose **Allow Calendar** above the month and confirm the permission once. You can still sync with Drive if you decline Calendar access.

Open **Settings → Account → Calendar & Gmail** to manage the current profile. **Turn off** disables the Superday calendar for that profile on this device without signing out or stopping sync. **Use my calendar** restores it.

1. For a separate calendar, select a profile, then **Add account**. If you use Superday locally, choose **Connect Calendar**. Sign in with the desired Google account in your browser.
2. Review the permissions. The first connection allows read-only access to Calendar. Event creation and Gmail sending require separate approval. Declining or canceling sign-in leaves the previous selection in place.
3. Choose **Use account** to switch. Only the active account supplies the primary calendar and Gmail sender. To open or refresh an existing Google event, select the account that linked it. Switching clears the event picker and requires a new email review.
4. **Reconnect** renews the selected identity. **Disconnect locally** removes one saved connection. **Revoke and disconnect** can also affect other Google permissions for the same app and account, including Drive access and connections on other devices.

## Add an event

- **Interview** lets you select a saved application or type a new firm name. A new firm becomes a tracked opportunity when you save. The role title is optional. Use **Prepare → Add details** to fill in the job description later. A past interview records its end time and skips thank-you reminders.
- **Networking** accepts a title and an optional opportunity. **Personal** and **Reminder** require no firm. The event title and private notes for these three types are encrypted locally. Use the event card to edit, mark done, reopen or remove it.
- Use local time, such as `2 pm`, `2:30 PM` or `14:30`. Choose **Superday only** to keep an item local. **Reminder** alerts run while Superday is open, with overdue items shown when you return. Notifications wait until live sessions end.

## Add a private event to Google

1. Check the active calendar under **Settings → Account → Calendar & Gmail**.
2. Choose **Also add to Google Calendar → Enable Google creation**. Review the permission in your browser. Google grants the ability to read, create, change and delete events on calendars you own. Superday only reads and creates events on the primary calendar. You can decline and continue saving locally.
3. Review the account, title and times in Superday. **Save + add to Google** saves locally first and sends a [private timed event](https://developers.google.com/workspace/calendar/api/v3/reference/events/insert). Interviews use the firm and round as the title. Other entries use the title you typed. Only include information you want on Google in that title. No guests are invited. Contact lists, private notes, transcripts and job descriptions stay out of the request.
4. A reminder reserves 15 minutes marked free, with a Google popup at its start. Other items use your calendar's default notifications. Superday links created interviews for the existing Google time and cancellation checks. Other events are one-time copies. Local edits, completions and deletions never update Google. Make any changes to your Google copy there.
5. If confirmation fails, keep the local item. Check Google, then reopen the item (**Edit details** for interviews) and choose **Retry Google Calendar** with the same account and unchanged details. Superday reuses the event ID and checks a duplicate response. Avoid creating another local event for the same retry.

## Configuration for developers and distributors

The default build includes Superday's public [Desktop OAuth client ID](https://developers.google.com/identity/protocols/oauth2/native-app). To build for another project, override `SUPERDAY_GOOGLE_CLIENT_ID` at CMake configuration time or in the app process.

The official account sign-in always exchanges a PKCE authorization code through Superday’s Cloud Run `/account-token` endpoint. The service checks the granted Drive scope and verifies the Google subject and email using Google UserInfo. It derives an account key from a dedicated Secret Manager root and the client and subject identifiers. The desktop verifies the subject again with Google before storing the credential. The existing `/token` endpoint handles refreshes, Calendar sign-in and older clients without issuing a sync key. Drive, Calendar and Gmail data travel directly between Google and the desktop.

Custom client IDs contact Google directly and do not receive the official service’s sync keys. For development only, provision a matching JSON object with `client_id` and `client_secret` under `superday.google.client` in the system credential store or supply `SUPERDAY_GOOGLE_CLIENT_SECRET` in process memory. Never put a secret in the build, Git or application preferences.

Maintainers can run `node --test services/google-login/test.mjs`. The Windows deployment helper `scripts/windows/deploy-google-login.ps1` targets the existing Superday project only. Use an isolated authenticated gcloud profile. `-Action Prepare` enables services, configures a monthly Cloud Run spend cap and sets up separate build and runtime identities. Allow time for new accounts to propagate and retry if IAM has not found them yet. Provision the matching application credential in Secret Manager under `superday-desktop-oauth` using secure input. `-Action Publish` builds only the three allowlisted service files and pins the latest enabled OAuth credential. Account sync requires version 1 of `superday-account-sync-v1` with secret-level access for the login runtime. Preserve this version and the key derivation inputs. Replacing them would prevent new devices from unlocking existing workspaces. A rotation requires a migration plan. `-Action Status` lists the service URL. Revoke the temporary CLI session afterwards.

Cloud Run is configured for zero idle instances, a maximum of one instance, four concurrent requests, 256 MiB of memory and a 15-second timeout. Each server process allows at most 60 upstream exchanges per minute with 8 KiB request bodies. The [Cloud Run spend cap](https://docs.cloud.google.com/billing/docs/how-to/budget-api-spend-cap) is set to USD 5 per month before credits. Usage reporting can lag. This does not limit the whole bill or cover separate services such as builds, image storage or Secret Manager.

Configure [Google Auth Platform](https://console.cloud.google.com/auth/overview) for the project that owns the client. The desktop requests `openid`, email, `drive.appdata` and `calendar.events.owned.readonly` at sign-in. Enable the Drive and Calendar APIs. Event creation and Gmail sending request additional [Calendar permissions](https://developers.google.com/workspace/calendar/api/auth) and the [Gmail send scope](https://developers.google.com/workspace/gmail/api/auth/scopes). For external projects in Testing, manage authorized accounts under **Audience → Test users**. Review [Google’s audience requirements](https://support.google.com/cloud/answer/15549945?hl=en) before distribution.

## Sign in and try an event

1. In **Workspace → Overview → Applications**, open **Privacy** to unlock interview storage with the system keyring or a recovery passphrase. **↑ Calendar** takes you back to the month.
2. If **Allow Calendar** appears above the month, choose it and verify the app name, account and permissions in your browser.
3. Check the account displayed in Superday. Choose **Browse events** or **Import from Google** above the month. The picker shows the previous 7 and next 30 days in local time. Under **Review**, choose an application or type a new firm name, check the time and round, select any interviewers and confirm. If the interview is already on the calendar, click that round and choose **Link calendar event** to prevent a duplicate.
4. Use **Check for changes** on the interview card. Superday also checks linked scheduled interviews after launch when storage is unlocked. Review any change before using **Use Google time** or **Confirm cancellation**. If Google is unavailable, the local interview stays in place. **Keep local and unlink** removes only the connection to that event.

## Navigate the calendar

**Workspace → Overview** shows the current profile's saved interviews and other calendar entries. Other Google events stay out of the month view. Click a round to open it, an empty date to add an event, or **+ more** on a busy day to see all its rounds. To add another event on an occupied date, hover over the date and use **+**.

The agenda puts the next event and the most recently completed event first. Use **Prepare** or **Set up live** for the upcoming round, **Review call** for a completed interview, and **Follow-ups** or **Reminders** to review pending tasks. On narrow windows the agenda sits below the grid.

## Open the event or invitation

- Click **Google Calendar ↗** on a linked agenda entry or **Open in Google Calendar ↗** in its details. Superday checks the saved event against the connected account, including the date of a recurring occurrence. This works for earlier imports and for independent events added to Google. Unlock storage and connect the same account to look up a link.
- **Open original email ↗** opens a Gmail message in your browser. [Google Calendar event details](https://developers.google.com/workspace/calendar/api/v3/reference/events) can include a source URL, but only the event creator can see the source field. An invitation can show the organizer without providing the email link.
- When a direct link is missing, **Search Gmail ↗** opens a [subject search](https://support.google.com/mail/answer/7190) using the Google event title. Results can include updates and unrelated messages. If the subject differs, try the organizer's address in Gmail. Superday receives no inbox access or search results.
- To keep a specific email, open it in Gmail, copy its browser address and choose **Link email** on the interview or **Link original email** in the event editor. Paste the address and save. This also works for local events. A saved link takes precedence over Google's source. Use **Clear link → Save** in the editor to remove it. Check the signed-in account in your browser if you use multiple Google accounts.

## Review a call and write a thank-you

1. Select a completed interview or **Review call**. The review brings together notes, your saved takeaway, transcript links when available, **Debrief**, accepted next steps and the next round for this opportunity.
2. Ending a linked interview schedules a local reminder per interviewer three hours after the call. For a past entry, choose **Set follow-up time** and confirm the actual end to start reminders. The app checks reminders while open and shows overdue items when you return. You can snooze for an hour, skip or mark a message **Sent elsewhere**.
3. Choose **Review thank-you**. Edit the address, subject and message for this interviewer. An address change here only affects this draft. **Personalize** lets you type one detail or choose a phrase found locally in the takeaway, notes or transcript. Check the wording and remove anything private. Suggestions can miss topics. **Save draft** keeps the message encrypted locally. **Save and copy body** also places the text on the system clipboard.

## Enable optional Gmail sending

1. Connect Calendar for the profile and select the sending account. Superday cannot read your mail or access your Gmail drafts.
2. Select **Settings → Account → Calendar & Gmail → Enable Gmail sending** for the active account. You can also enable it from a thank-you. Review your account, Calendar permissions and the added send permission in the browser. Connecting the account never sends a message.
3. For a first test, use a fictional completed interview and your own address. Select **Review email**. Check the sending account, sole recipient, subject and full text. Only **Send via Gmail** submits the [plain-text message](https://developers.google.com/workspace/gmail/api/guides/sending). Each recipient requires a separate review. Going back to edit or waiting ten minutes requires a fresh review.
4. **Sent via Gmail** records that Gmail accepted the message, or that you found it in Sent. Delivery and reads are not tracked. A clear rejection leaves the draft available to edit. An interrupted or unconfirmed send shows **Check Gmail** and blocks another attempt. Check the displayed account’s Sent folder yourself and allow time for it to sync. Confirm you found the email, or reopen the draft only if you are sure it was never sent.

## If Google says it hasn't verified the app

The official Superday client has an external production audience. Branding verification and review of sensitive scopes are separate steps. Google can show an [unverified app warning](https://support.google.com/cloud/answer/7454865) for optional Calendar or Gmail permissions and limits the number of users who can grant unapproved sensitive scopes. Check the project, developer, account and permissions before deciding whether to consent. Stop if you see unexpected permissions, including Gmail or Calendar edits you did not request. Keep codes and callback URLs private.

## If Google shows a 500 error in the browser

Close the failed tab and choose **Retry sign-in** or **Retry connection** under **Settings → Account**. This opens a fresh request with the same choices. Only the newest tab can finish sign-in. If the five-minute window has expired, start the connection again. You can leave Superday open.

For a separate Calendar connection, cancel the pending attempt and choose **Connect Calendar** or **Reconnect**. Keep the full browser address and any codes private.

## What stays private

- Google's [read-only permission](https://developers.google.com/workspace/calendar/api/auth) covers events on all calendars you own. Superday queries only the primary calendar. It requests your email to identify the account. Event creation and Gmail sending each require additional consent. Superday does not send invitations, edit events or RSVP.
- Event titles stay in memory while browsing. Superday fetches contacts when you review an import. Opening a linked entry requests its Calendar link, source, organizer and title. Only selected contacts, event references and Gmail links you save enter encrypted interview storage. Pasted Gmail links stay out of Google event creation, thank-you drafts and AI prompts. Interview round, time and status remain ordinary local scheduling fields.
- Sign-in uses the [desktop browser flow](https://developers.google.com/identity/protocols/oauth2/native-app) with a temporary loopback listener. Superday uses the system credential store for the refresh token and account sync key. A warning tells you if the connection will last only for this session.
- For an external app in [Testing](https://developers.google.com/identity/protocols/oauth2#expiration), Google can expire refresh tokens after seven days when permissions extend beyond basic identity. Use **Reconnect Google Drive** for Superday or **Reconnect** under **Calendar & Gmail** to renew the affected connection.
- Starting a live session cancels pending Google work. Cancellation cannot recall an email already submitted. Closing Superday ends the app. There is no tray process.
