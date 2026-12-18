const shell = (title, content) => `<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
${title === 'Your interview workspace' ? '<meta name="google-site-verification" content="O6924ZVTUyRsA4cbmFGJ_vLaYUyJwyOdpWZ0VPx4Hlg" />' : ''}
<title>${title} · Superday</title>
<style>
:root{color-scheme:dark;font:17px/1.6 system-ui,sans-serif;background:#171618;color:#f1ede6}
body{max-width:42rem;margin:auto;padding:5vh 6vw}header,footer{border-bottom:1px solid #484243;padding:1rem 0;display:flex;justify-content:space-between}
footer{border-top:1px solid #484243;border-bottom:0;margin-top:3rem;font-size:.86rem}header a:first-child{font-weight:bold;text-decoration:none}
a{color:#efbd81;text-underline-offset:.24em}p,li{color:#d2ccc6}h1{font-size:clamp(2rem,6vw,3.3rem);line-height:1.12;letter-spacing:-.04em;margin-top:3rem}h2{font-size:1.32rem;margin:2rem 0 .5rem}p{margin:.6rem 0}
</style></head><body>
<header><a href="/">Superday</a><a href="/privacy">Privacy</a></header>
<main><h1>${title}</h1>${content}</main>
<footer><a href="/">Superday for Windows and Linux</a><a href="/privacy">Privacy notice</a></footer>
</body></html>`

export const home = shell('Your interview workspace',`
<p>Superday is a desktop app for preparing for interviews, organizing job opportunities and taking notes during conversations.</p>
<h2>Prepare for each role</h2>
<p>Keep your résumé, job descriptions, interview schedule, saved questions and talking points together. Practice your answers and review your notes after the call.</p>
<h2>Pick up on another device</h2>
<p>Sign in with Google in the desktop app to open your personal workspace. Sign-in includes automatic sync through Superday’s private folder in your Google Drive. If you start with an empty cloud workspace, Superday copies your local work into it. Stay signed out to work locally.</p>
<h2>Connect your calendar when you need it</h2>
<p>Optionally link interview events to your primary Google Calendar and send individual, reviewed thank-you emails through Gmail.</p>
<p><a href="/privacy">Read how Superday handles your data</a></p>`)

export const privacy = shell('Privacy notice',`
<p>This notice describes Superday’s desktop app and Google sign-in service.</p>
<h2>Google sign-in</h2>
<p>Superday uses your Google account identifier to separate workspaces and your verified email to show which account is active. The sign-in service exchanges a temporary code or refresh token with Google over HTTPS and returns the result to your device. It processes these values in memory. The service does not save token contents or log request bodies. Google Cloud can record request metadata such as IP address, timing and status for security and operations.</p>
<p>The app saves your login credentials and sync key in your system credential store when available. Your profiles and workspace database are stored locally under your operating system account.</p>
<h2>Google Drive sync</h2>
<p>Superday asks for access to its private app data folder in your Google Drive. New versions sync automatically when you sign in and grant Drive access. If there is no synced workspace yet, Superday copies your local work into the first account workspace on this device. Your original local files stay on this device. Your device encrypts workspace files before sending them directly to Drive. They may contain résumé files, profile information, opportunities, interview schedules, calendar references, notes, saved questions and answers, talking points, follow-up drafts and approved debriefs.</p>
<p>For new workspaces, the sign-in service checks your identity with Google and uses a dedicated secret in Google Secret Manager to derive a key for your Google account. It returns the key over HTTPS and does not store individual keys. Anyone who can sign in to your Google account can access your synced work. Control of the sign-in service could also allow access. The service does not receive workspace files.</p>
<p>Older passphrase-protected workspaces and backups still need their original passphrase on new devices. Superday cannot recover those passphrases.</p>
<p>Automatic sync limits each encrypted file to 8 MiB and counts up to 64 MiB of workspace transfers per day per device. Manual backups are separate. Downloaded models, imported question banks, audio, raw transcripts, login credentials, provider keys and machine settings are excluded from Drive copies.</p>
<h2>Calendar and email</h2>
<p>With separate permission the app reads primary calendar events for browsing, importing and checking scheduled interviews. You can allow it to create private events. The Google permission also permits changes and deletions on calendars you own. Superday uses it for reading and creating events. Selected event details and contacts can be saved with interviews. Gmail send access is used only for messages you review and approve. Superday does not read your inbox.</p>
<h2>Speech and AI</h2>
<p>Local transcription and local models run on your device. If you select an online provider, the app may send audio for transcription or relevant interview material, questions and speech text for answers to that provider. Review your mode and recording permissions before starting a session. Google account credentials are excluded from AI prompts.</p>
<h2>Your controls</h2>
<p>Sign out in Settings → Account on each device to stop sync. Signing out keeps local copies and Drive data. Disconnect Calendar connections separately. To withdraw Google permissions, visit <a href="https://myaccount.google.com/connections">Google Account connections</a>. To remove cloud copies, sign out on every device and delete the app’s hidden data in Google Drive settings under Manage apps. Removing cloud data does not erase local files. Remove local profiles and old workspace copies separately.</p>
<p>Google user data is used to provide the features you select. Superday does not sell this data or use it for advertising. For help with data or deletion requests, contact the support address shown on Google’s consent screen.</p>`)
