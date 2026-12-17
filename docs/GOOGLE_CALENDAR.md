# Use Superday with Google Calendar and Gmail

In **Workspace → Overview**, click a date or **+ Event**. Superday can keep events on this device, import an interview from your primary Google Calendar or create a private event there. You can use the local calendar with just a candidate profile.

## Link and switch Google accounts

Open **Settings → Google** or choose **Google settings** in the Calendar dialog. Each candidate profile has its own linked accounts. An existing sign-in stays active after the upgrade.

1. If the Google Cloud project is **External** and in **Testing**, use **Test users ↗**. Select the project that owns the desktop client. Under **Audience → Test users**, add each address you want to connect and save. See [Google’s audience requirements](https://support.google.com/cloud/answer/15549945?hl=en).
2. Choose **Add Google account** and select the address in your browser. Superday reuses the saved desktop client. For a first connection, [register a desktop client](#register-your-copy-of-superday) and choose **Select JSON and sign in**. **Use another client JSON** lets you add an account through a different Google Cloud project.
3. Review the Google permissions. On success the new account becomes active with read-only Calendar access. Enable **event creation** or **Gmail sending** separately for each account. Declining or canceling sign-in leaves the previous selection in place.
4. Choose **Use account** to switch. Only the active account supplies the primary calendar and Gmail sender. To open or refresh an existing Google event, select the account that linked it. Local interviews stay in the profile. Switching clears the event picker and requires a new email review.
5. **Reconnect** renews the selected identity. **Disconnect locally** removes one saved connection. Removing the active account leaves the sender unset until you choose another one. **Revoke and disconnect** also withdraws the active account’s access for this app on Google, which can affect other devices.

## Add an event

- **Interview** lets you select a saved application or type a new firm name. A new firm becomes a tracked opportunity when you save. The role title is optional. Use **Prepare → Add details** to fill in the job description later. A past interview records its end time and skips thank-you reminders.
- **Networking** accepts a title and an optional opportunity. **Personal** and **Reminder** require no firm. The event title and private notes for these three types are encrypted locally. Use the event card to edit, mark done, reopen or remove it.
- Use local time, such as `2 pm`, `2:30 PM` or `14:30`. Choose **Superday only** to keep an item local. **Reminder** alerts run while Superday is open, with overdue items shown when you return. Notifications wait until live sessions end.

## Add a private event to Google

1. If you already connected for imports, keep your existing project, client file and account. For event creation, include `https://www.googleapis.com/auth/calendar.events.owned` in the project's **Google Auth Platform → Data Access** alongside the read-only scope. See [Google’s Calendar scope descriptions](https://developers.google.com/workspace/calendar/api/auth).
2. Choose **Also add to Google Calendar → Enable Google creation**. Review the permission in your browser. Google grants the ability to read, create, change and delete events on calendars you own. Superday only reads and creates events on the primary calendar. You can decline and continue saving locally.
3. Review the account, title and times in Superday. **Save + add to Google** saves locally first and sends a [private timed event](https://developers.google.com/workspace/calendar/api/v3/reference/events/insert). Interviews use the firm and round as the title. Other entries use the title you typed. Only include information you want on Google in that title. No guests are invited. Contact lists, private notes, transcripts and job descriptions stay out of the request.
4. A reminder reserves 15 minutes marked free, with a Google popup at its start. Other items use your calendar's default notifications. Superday links created interviews for the existing Google time and cancellation checks. Other events are one-time copies. Local edits, completions and deletions never update Google. Make any changes to your Google copy there.
5. If confirmation fails, keep the local item. Check Google, then reopen the item (**Edit details** for interviews) and choose **Retry Google Calendar** with the same account and unchanged details. Superday reuses the event ID and checks a duplicate response. Avoid creating another local event for the same retry.

## Register your copy of Superday

A Google Cloud project gives Google a name and identity to show when you sign in to the app. Use your personal Gmail account for all the steps below. Keep the same project selected in the top bar of each Google page.

1. [Create a Google Cloud project](https://console.cloud.google.com/projectcreate) named **Superday**. Leave the generated project ID alone. Select the project once it is ready.
2. Open the [Google Calendar API](https://console.cloud.google.com/apis/library/calendar-json.googleapis.com) and choose **Enable**. Skip any free trial or billing offer. If Google requires billing to proceed, pause here.
3. Open [Google Auth Platform](https://console.cloud.google.com/auth/overview) and choose **Get started**. Name the app **Superday** and use your email for support and contact information. Choose **External** for a personal account. Review Google's terms yourself.
4. Under **Audience**, keep the app in **Testing**. Under **Test users**, add your Gmail address and save. Under **Data Access**, select the identity scopes `openid` and `userinfo.email` and the Calendar scope `https://www.googleapis.com/auth/calendar.events.owned.readonly`. See [Google's consent setup](https://developers.google.com/workspace/guides/configure-oauth-consent).
5. Under [Clients](https://console.cloud.google.com/auth/clients), choose **Create client → Desktop app**. Name it **Superday Desktop**. Download the JSON when Google shows it and keep it in a private folder outside the repository. See [Google's desktop client instructions](https://developers.google.com/workspace/guides/create-credentials). Keep the file, passwords and sign-in codes out of chat and Git.

## Sign in and try an event

1. In **Workspace → Overview → Applications**, open **Privacy** to unlock interview storage with the system keyring or a recovery passphrase. **↑ Calendar** takes you back to the month.
2. Choose **Settings → Google → Select JSON and sign in**. Pick the downloaded file in the system file picker. Your browser will open Google's consent screen. Verify the app name, account and permissions. Decline unexpected permissions. Keep Superday open until your browser returns you to the local sign-in page.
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

1. In the same Google Cloud project you use for Calendar, enable the [Gmail API](https://console.cloud.google.com/apis/library/gmail.googleapis.com). In [Google Auth Platform → Data Access](https://console.cloud.google.com/auth/scopes), add `https://www.googleapis.com/auth/gmail.send` alongside the existing scopes. Keep your desktop client and test user. This [Gmail permission](https://developers.google.com/workspace/gmail/api/auth/scopes) allows sending only. Superday cannot read your mail or access your Gmail drafts.
2. Select **Settings → Google → Enable Gmail sending** for the active account. You can also enable it from a thank-you. Review your account, Calendar permissions and the added send permission in the browser. Connecting the account never sends a message.
3. For a first test, use a fictional completed interview and your own address. Select **Review email**. Check the sending account, sole recipient, subject and full text. Only **Send via Gmail** submits the [plain-text message](https://developers.google.com/workspace/gmail/api/guides/sending). Each recipient requires a separate review. Going back to edit or waiting ten minutes requires a fresh review.
4. **Sent via Gmail** records that Gmail accepted the message, or that you found it in Sent. Delivery and reads are not tracked. A clear rejection leaves the draft available to edit. An interrupted or unconfirmed send shows **Check Gmail** and blocks another attempt. Check the displayed account’s Sent folder yourself and allow time for it to sync. Confirm you found the email, or reopen the draft only if you are sure it was never sent.

## If Google says it hasn't verified the app

Google can show an [unverified app warning](https://support.google.com/cloud/answer/7454865) for an External test project requesting Calendar access. Being on the test-user list allows you to try the app. It does not mean Google has reviewed it. Check the project, developer, account and permissions before deciding whether to consent. Stop if you see unexpected permissions, including Gmail or Calendar edits you did not request. Keep codes and callback URLs private.

The sign-in window lasts five minutes. Once it expires, close the old browser tab and start a fresh attempt from the settings link below the calendar. Choose the same JSON file for a first connection or **Reconnect** for a saved account. An expired attempt does not require a new client.

## What stays private

- Google's [read-only permission](https://developers.google.com/workspace/calendar/api/auth) covers events on all calendars you own. Superday queries only the primary calendar. It requests your email to identify the account. Event creation and Gmail sending each require additional consent. Superday does not send invitations, edit events or RSVP.
- Event titles stay in memory while browsing. Superday fetches contacts when you review an import. Opening a linked entry requests its Calendar link, source, organizer and title. Only selected contacts, event references and Gmail links you save enter encrypted interview storage. Pasted Gmail links stay out of Google event creation, thank-you drafts and AI prompts. Interview round, time and status remain ordinary local scheduling fields.
- Sign-in uses the [desktop browser flow](https://developers.google.com/identity/protocols/oauth2/native-app) with a temporary loopback listener. Superday uses the system credential store for the desktop client and refresh token. A warning tells you if the connection will last only for this session.
- With this [Testing configuration](https://developers.google.com/identity/protocols/oauth2#expiration), Google expires the refresh token after seven days. Use **Settings → Google → Reconnect** with the same account to renew access.
- Starting a live session cancels pending Google work. Cancellation cannot recall an email already submitted. Closing Superday ends the app. There is no tray process.
