# Connect your personal Google Calendar

Superday can link an interview to a timed event on your primary calendar. You choose the event and the people to save. You can also schedule interviews manually and skip Google setup entirely.

## Register your copy of Superday

A Google Cloud project gives Google a name and identity to show when you sign in to the app. Use your personal Gmail account for all the steps below. Keep the same project selected in the top bar of each Google page.

1. [Create a Google Cloud project](https://console.cloud.google.com/projectcreate) named **Superday**. Leave the generated project ID alone. Select the project once it is ready.
2. Open the [Google Calendar API](https://console.cloud.google.com/apis/library/calendar-json.googleapis.com) and choose **Enable**. Skip any free trial or billing offer. If Google requires billing to proceed, pause here.
3. Open [Google Auth Platform](https://console.cloud.google.com/auth/overview) and choose **Get started**. Name the app **Superday** and use your email for support and contact information. Choose **External** for a personal account. Review Google's terms yourself.
4. Under **Audience**, keep the app in **Testing**. Under **Test users**, add your Gmail address and save. Under **Data Access**, select the identity scopes `openid` and `userinfo.email` and the Calendar scope `https://www.googleapis.com/auth/calendar.events.owned.readonly`. See [Google's consent setup](https://developers.google.com/workspace/guides/configure-oauth-consent).
5. Under [Clients](https://console.cloud.google.com/auth/clients), choose **Create client → Desktop app**. Name it **Superday Desktop**. Download the JSON when Google shows it and keep it in a private folder outside the repository. See [Google's desktop client instructions](https://developers.google.com/workspace/guides/create-credentials). Keep the file, passwords and sign-in codes out of chat and Git.

## Sign in and try an event

1. In **Workspace → Overview**, use **Applications** to check that you're tracking the role. Open **Privacy** to unlock interview storage with the system keyring or a recovery passphrase. **↑ Calendar** takes you back to the month.
2. Choose **Connect Google → Select JSON and sign in**. Pick the downloaded file in the system file picker. Your browser will open Google's consent screen. Verify the app name, account and permissions. Decline unexpected permissions. Keep Superday open until your browser returns you to the local sign-in page.
3. Check the account displayed in Superday. Choose **Browse events** or **Import from Google** above the month. The picker shows the previous 7 and next 30 days in local time. Under **Review**, choose the application, check the time and round, select any interviewers and confirm. If the interview is already on the calendar, click that round and choose **Link calendar event** to prevent a duplicate.
4. Use **Check for changes** on the interview card. Superday also checks linked scheduled interviews after launch when storage is unlocked. Review any change before using **Use Google time** or **Confirm cancellation**. If Google is unavailable, the local interview stays in place. **Keep local and unlink** removes only the connection to that event.

## Use the interview calendar

**Workspace → Overview** shows the current profile's saved interviews across applications. Other Google events stay out of the month view. Click a round to open it, an empty date to add an interview, or **+ more** on a busy day to see all its rounds. To add another interview on an occupied date, hover over the date and use **+**.

The agenda puts the next interview and the latest completed call first. Use **Prepare** or **Set up live** for the upcoming round, **Debrief** or **Edit notes** for a completed call, and **Follow-ups** to review pending tasks. On narrow windows the agenda sits below the grid.

## If Google says it hasn't verified the app

Google can show an [unverified app warning](https://support.google.com/cloud/answer/7454865) for an External test project requesting Calendar access. Being on the test-user list allows you to try the app. It does not mean Google has reviewed it. Check the project, developer, account and permissions before deciding whether to consent. Stop if you see unexpected permissions, including Gmail or Calendar edits. Keep codes and callback URLs private.

The sign-in window lasts five minutes. Once it expires, close the old browser tab and start a fresh attempt from the settings link below the calendar. Choose the same JSON file for a first connection or **Reconnect** for a saved account. An expired attempt does not require a new client.

## What stays private

- Google's [read-only permission](https://developers.google.com/workspace/calendar/api/auth) covers events on all calendars you own. Superday queries only the primary calendar. It requests your email to identify the account. It cannot send invitations, edit events, RSVP or access Gmail through this connection.
- Event titles stay in memory while browsing. Superday fetches contacts when you open an event. Only selected contacts and the link details enter encrypted interview storage. Interview round, time and status remain ordinary local scheduling fields. Calendar data is excluded from AI prompts.
- Sign-in uses the [desktop browser flow](https://developers.google.com/identity/protocols/oauth2/native-app) with a temporary loopback listener. Superday uses the system credential store for the desktop client and refresh token. A warning tells you if the connection will last only for this session.
- With this [Testing configuration](https://developers.google.com/identity/protocols/oauth2#expiration), Google expires the refresh token after seven days. Use **Calendar → Reconnect**. To change accounts, use **Disconnect account** first. **Disconnect locally** keeps your interviews. **Revoke and disconnect** also withdraws Google access for that app and account, which can affect other devices.
- Starting a live session cancels pending Calendar work. Closing Superday ends the app. There is no Calendar process running in the tray.
