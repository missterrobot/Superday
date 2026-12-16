# Use Superday with Google Calendar

In **Workspace → Overview**, click a date or **+ Event**. Superday can keep events on this device, import an interview from your primary Google Calendar or create a private event there. You can use the local calendar with just a candidate profile.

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
2. Choose **Connect Google → Select JSON and sign in**. Pick the downloaded file in the system file picker. Your browser will open Google's consent screen. Verify the app name, account and permissions. Decline unexpected permissions. Keep Superday open until your browser returns you to the local sign-in page.
3. Check the account displayed in Superday. Choose **Browse events** or **Import from Google** above the month. The picker shows the previous 7 and next 30 days in local time. Under **Review**, choose an application or type a new firm name, check the time and round, select any interviewers and confirm. If the interview is already on the calendar, click that round and choose **Link calendar event** to prevent a duplicate.
4. Use **Check for changes** on the interview card. Superday also checks linked scheduled interviews after launch when storage is unlocked. Review any change before using **Use Google time** or **Confirm cancellation**. If Google is unavailable, the local interview stays in place. **Keep local and unlink** removes only the connection to that event.

## Navigate the calendar

**Workspace → Overview** shows the current profile's saved interviews and other calendar entries. Other Google events stay out of the month view. Click a round to open it, an empty date to add an event, or **+ more** on a busy day to see all its rounds. To add another event on an occupied date, hover over the date and use **+**.

The agenda puts the next event and the most recently completed event first. Use **Prepare** or **Set up live** for the upcoming round, **Debrief** or **Edit notes** for a completed call, and **Follow-ups** or **Reminders** to review pending tasks. On narrow windows the agenda sits below the grid.

## If Google says it hasn't verified the app

Google can show an [unverified app warning](https://support.google.com/cloud/answer/7454865) for an External test project requesting Calendar access. Being on the test-user list allows you to try the app. It does not mean Google has reviewed it. Check the project, developer, account and permissions before deciding whether to consent. Stop if you see unexpected permissions, including Gmail or Calendar edits you did not request. Keep codes and callback URLs private.

The sign-in window lasts five minutes. Once it expires, close the old browser tab and start a fresh attempt from the settings link below the calendar. Choose the same JSON file for a first connection or **Reconnect** for a saved account. An expired attempt does not require a new client.

## What stays private

- Google's [read-only permission](https://developers.google.com/workspace/calendar/api/auth) covers events on all calendars you own. Superday queries only the primary calendar. It requests your email to identify the account. The optional creation permission is requested separately. Superday does not send invitations, edit events, RSVP or access Gmail.
- Event titles stay in memory while browsing. Superday fetches contacts when you open an event. Only selected contacts and the link details enter encrypted interview storage. Interview round, time and status remain ordinary local scheduling fields. Calendar data is excluded from AI prompts.
- Sign-in uses the [desktop browser flow](https://developers.google.com/identity/protocols/oauth2/native-app) with a temporary loopback listener. Superday uses the system credential store for the desktop client and refresh token. A warning tells you if the connection will last only for this session.
- With this [Testing configuration](https://developers.google.com/identity/protocols/oauth2#expiration), Google expires the refresh token after seven days. Use **Google Calendar → Reconnect** for reading or **Enable Google event creation** for writing. To change accounts, use **Disconnect account** first. **Disconnect locally** keeps your interviews. **Revoke and disconnect** also withdraws Google access for that app and account, which can affect other devices.
- Starting a live session cancels pending Calendar work. Closing Superday ends the app. There is no Calendar process running in the tray.
