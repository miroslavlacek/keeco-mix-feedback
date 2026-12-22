# MixSight – guide

MixSight is a plugin for the master channel of your DAW (VST3, Windows). While the track plays it measures
loudness, dynamics, stereo and spectrum, points out problems with bar numbers, and lets you ask Gemini
questions in the **AI chat** – it sees the measurements and can listen to the bars that have just played.

## Installation

1. Run `MixSight-Setup-<version>.exe` and pick a language (English or Slovak) – the plugin uses it too.
   Windows may show a blue window “Windows protected your PC” because the installer is not digitally signed.
   Click **More info → Run anyway**.
2. Leave **Set up the AI chat** ticked (downloads Google's Antigravity CLI and connects it to the plugin).
3. On the page **Sign in to Gemini** click **Sign in with Google**: the Antigravity window opens –
   choose **Login with Google** and sign in in the browser. The window closes by itself afterwards.
   (If you are already signed in, the installer just confirms it.)
4. In FL Studio go to **Options → Manage plugins → Find plugins** (or restart FL Studio; in other DAWs rescan
   your VST3 plugins) and put **MixSight** on the master.

The plugin is installed to `C:\Program Files\Common Files\VST3\MixSight\`. The same folder holds the helper
programs (`MixSightBridge.exe` for the AI, `MixSightHelper.exe`), the AI instructions `GEMINI.md`
and the recorded bars in `captures`.

## Using it

- Press play – measuring always starts from where playback starts.
- **Move the mouse** over any value – the bottom left corner explains what it means.
- **Reference:** drag a WAV or MP3 of a finished track you like into the window. The plugin learns it in a few seconds
  and compares your mix with it. (Or play it through the master and use **Learn reference**.)
- **Overview:** the whole track per 8 bars. **Save version** remembers the mix; after your changes play it again, pick
  the version and see the difference over the same bars. Versions are stored in the DAW project, so save the project.
- **Genre:** sets the limits of the alerts, and the AI judges by it too.
- **Premaster / Master:** depending on whether the mix still goes to mastering.
- **EN / SK** in the header switches the language of the plugin and of the AI's answers.
- **AI chat:** type the genre you are working on and ask, e.g. “How is the mix doing?”,
  “Listen to bars 33–48, does the drop hit hard enough?”.

## Privacy

The plugin itself sends nothing; it only asks GitHub whether there is a new version. With every question the **AI chat**
sends Google (Gemini) your question, the genre, measurements and insights and, if the AI wants to listen, a recording of
selected bars. Recordings also stay in the `captures` folder. Google may use the data to improve its services if
telemetry is on in Antigravity – for unreleased music turn it off first. Terms: https://antigravity.google/terms

## Updates

When a new version is on GitHub, **New version X** appears in the plugin header. Click it to see what is new;
once you confirm, the update is downloaded and installed. Then **restart your DAW**.

You can also run `MixSight-Update-<version>.exe` yourself. It only replaces the plugin files; settings, references
and your sign-in stay. It works only where MixSight is already installed – use `MixSight-Setup` the first time.

## If something does not work

| What you see | What to do |
|---|---|
| **Install Antigravity** button in the AI chat | Click it, wait until the installation ends, then click **Connect AI to the plugin**. |
| **Connect AI to the plugin** button | Click it. |
| **Sign in with Google** / sign-in error | Click it, choose Login with Google and sign in – the window closes by itself. |
| You want another Google account | **Google account** → type `/logout` in the window, sign in again, `/quit`. |
| The AI takes long to answer | The first answer takes 10–60 s, listening takes longer. A free account has a daily quota. |
| Something else does not work | Insights → **Report a problem**. |
| The DAW does not see the plugin | Rescan plugins (FL Studio: Options → Manage plugins → Find plugins). |

To uninstall: Windows Settings → Apps → MixSight → Uninstall.
