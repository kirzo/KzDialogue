<p align="center">
  <img src="https://kirzo.dev/content/images/plugins/KzDialogue_banner.jpg" alt="KzDialogue Banner" width="512">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Unreal%20Engine-5.7-blue?logo=unrealengine" alt="Unreal Engine 5.7" />
  <img src="https://img.shields.io/badge/language-C%2B%2B20-00599C?logo=c%2B%2B" alt="C++20" />
  <img src="https://img.shields.io/badge/Blueprint-ready-orange" alt="Blueprint ready" />
  <img src="https://img.shields.io/badge/license-MIT-green.svg" alt="MIT License" />
  <img src="https://img.shields.io/github/stars/kirzo/KzDialogue?style=social" alt="GitHub stars" />
</p>

**KzDialogue** is a data-driven dialogue and subtitles system for **Unreal Engine 5.7**. Lines, audio, subtitles, cinematics and gameplay events all come from the same authored asset, and the runtime keeps data, playback and presentation apart: any number of views (subtitles, a history log, world-space bubbles) can follow the same player.

It comes with a dialogue asset editor with a notify timeline per line, a Sequencer track, Blueprint nodes with inline line pickers, named tokens with gender agreement, a complete localization toolchain (stable keys, CSV and PO round-trips, coverage, a project dashboard, validators) and console commands for debugging. It ships no content: the subtitle widget is a base class you style yourself.

---

## ⚠️ Requirements

* **Unreal Engine 5.7.**
* **[KzLib](https://github.com/kirzo/KzLib)**: shared utilities, editor widgets and the asset validation base.

## 📦 Installation

1. Create a `Plugins` folder in your project root if there is none.
2. Clone or download this repository and KzLib into it:

   ```
   YourProject/
   └── Plugins/
       ├── KzDialogue/
       └── KzLib/
   ```
3. Regenerate the project files and build, or open the `.uproject` and let the editor build the modules.
4. Check that both plugins are enabled in **Edit > Plugins**.
5. C++ projects only: add `"KzDialogue"` (and `"GameplayTags"` if you use channel tags in code) to your module's `PublicDependencyModuleNames`.

### Optional Integrations

Integrations with other plugins live in this repository next to KzDialogue, each as its own plugin and disabled by default, so KzDialogue never depends on them. Enable the ones you need in **Edit > Plugins**:

* **KzDialogue - Scriptable Framework Integration** (`KzDialogueScriptable`): requires **[ScriptableFramework](https://github.com/kirzo/ScriptableFramework)**. Adds the *Play Dialogue Line*, *Play Dialogue Asset* and *Play Dialogue Graph* tasks, which finish when what they play ends and stop it when the task is stopped: what an interactable says or plays, as a bubble on a per speaker channel or a conversation. The *Stop Dialogue* task ends a channel from outside (Stop, Interrupt or Abort), optionally only what plays at a *Max Priority* or lower: ambient lines cut when a combat starts, while the story plays on.

---

## 🚀 Quick Start

From an empty project to a subtitled line on screen, all in Blueprint.

### 1. Check the channels

**Project Settings > Plugins > KzDialogue** already declares three channels:

| Channel | Default priority | Interruptible |
|---|---|---|
| `Dialogue.Channel.Main` | 100 | Yes |
| `Dialogue.Channel.Bark` | 10 | Yes |
| `Dialogue.Channel.System` | 500 | No |

`Dialogue.Channel.Main` is the default channel. Each channel has its own player, so a bark and a conversation can run at the same time. A child tag such as `Dialogue.Channel.Bark.Guard` is a channel of its own that uses its parent's definition.

### 2. Create a speaker

In the Content Browser: **Add > KzLib > Dialogues > Dialogue Speaker**. Fill in **Display Name**, or the structured **Given Name**, **Family Name** and **Honorific** parts. Set a **Token** such as `Kirzo` if lines should be able to name this character as `{Kirzo}`.

### 3. Create a dialogue

**Add > KzLib > Dialogues > Dialogue**. Open it and add lines in the **Lines** tab: pick the **Speaker**, write the **Text**, and set an **Audio** asset if the line is voiced. A line without audio lasts its **Duration**, or 2.5 seconds by default.

### 4. Create the subtitle widget

1. Create a Widget Blueprint with **Kz Subtitle Widget** as its parent class.
2. Add two **Text Block**s, one for the speaker name and one for the text. Animations are optional: one for the dialogue entering, one for it leaving, and one in and one out for each line.
3. Override **Get View For Channel**. Return a **Kz Subtitle Channel View** holding your text blocks and animations for the channels this widget shows, and an empty one for the rest.
4. In **Class Defaults**, set **Listened Channels** to `Dialogue.Channel` (every channel) or to the ones this widget shows.
5. Create the widget and **Add to Viewport**, for example from your HUD or player controller's **BeginPlay**.

A view without animations makes the player skip those phases. When a view has animations, the player waits for them, so never hide the widget with **Collapsed** visibility mid-dialogue; use **Set View Enabled** instead. For the player's "subtitles off" option, use the subtitle profile (see Subtitles below).

### 5. Play it

Call **Play Dialogue Asset** from any Blueprint with your asset. Leave the channel empty to use the asset's own, then the project default.

* **Play Dialogue Asset (Async)** waits for the dialogue and fires **Finished** or **Cancelled**.
* **Play Dialogue Line** plays a single line, picked from a dropdown on the node.

From C++:

```cpp
#include "KzDialogueFunctionLibrary.h"

UKzDialogueFunctionLibrary::PlayDialogueAsset(this, DialogueAsset, FGameplayTag());
```

### 6. Give the speaker a body (optional)

Add a **Kz Dialogue Speaker** component to the character and set its **Speaker** to the same speaker asset. Line audio then plays attached to that actor, the default spatialization, and the component exposes a speaking level (`GetSpeakingLevel`, `OnSpeakingLevelChanged`) to drive mouth animation.

---

## 🌟 Core Concepts

### 🗂️ Dialogue assets and lines

`UKzDialogueAsset` holds an ordered list of lines. Every line has a stable `LineId`, kept across reorders and edits, so Sequencer sections, Blueprint nodes and save data keep pointing at it. A line carries:

* **Speaker** and **Text**. The text is a localizable `FText` and may use tokens (see below).
* **Audio**, with a start delay and an optional in/out range inside the wave.
* **Duration** and **Duration Mode**: follow the audio (`Auto`), a fixed time (`Override`), or the audio plus extra time (`ExtendAudio`).
* **Tags**, merged with the asset's own tags, which views can filter on (`LineHasTag`).
* An optional per-line channel, translator notes, a character limit and a notify timeline.

**Aliases** are named groups of interchangeable lines. Each play picks one by the alias's **Selection Mode** (`Random`, `RandomNoRepeat`, `ShuffleBag`, `Sequential`) and honours its **Cooldown**. Anything that plays a line can play an alias.

**Line refs** (`FKzDialogueLineRef`: an asset plus a line or alias) and **line lists** (`FKzDialogueLineList`: an asset plus several ids) are the Blueprint-friendly way to point at content. **Make Dialogue Line Ref** and **Make Dialogue Line List** have pickers on the node.

A dialogue advances on its own by default. Set **Advance Mode** to `Manual` on the asset or the play call to hold each line until `Next()` is called on the player, as in an RPG.

### 🎚️ Channels, players and sessions

`UKzDialogueSubsystem` (a world subsystem) owns one `UKzDialoguePlayer` per channel and arbitrates requests by priority. A request with an equal or higher priority takes the channel, unless the channel or the playing dialogue refuses interruption. The priority comes from the call, then the asset, then the channel definition.

A line may pick its own channel, explicitly or through a **Sound Class Channels** mapping in the project settings. When an asset's lines land on different channels, a `UKzDialogueAssetSession` plays them as consecutive runs and reports one finish for the whole asset.

The player is a state machine (`Idle`, `Entering`, `LineEntering`, `LinePlaying`, `LineExiting`, `Exiting`, `Paused`):

* **Commands**: `Pause`, `Resume`, `Next`, `Stop` (graceful, with exit animations), `Interrupt` (immediate, short audio fade) and `Abort` (immediate, no fades). On the subsystem, `StopChannel`, `InterruptChannel` and `EndChannel` do it to every channel under a tag and drop what waits for them; `EndChannel` takes the command and a *Max Priority*, so it only ends what plays at that priority or lower.
* **Events**: `OnDialogueStarted`, `OnDialogueFinished` (with the finish reason), `OnLineStarted`, `OnLineFinished`, `OnPaused` and `OnResumed`, plus `BindOnSpecificLineStarted` / `BindOnSpecificLineFinished` for one line or alias.

### 🗣️ Speakers, words and named tokens

* **Speaker assets** (`UKzSpeakerAsset`) hold a character's localized name: a plain display name, or structured parts composed by a per-culture format (`{Family} {Given}{Honorific}` for Japanese, for example), plus a gender. The default name, shown above subtitles, leaves the family name out: "Dr. Kirzo", with `{Kirzo:fullname}` for "Dr. Kirzo van Dijk". A speaker component can wear extra personas, for a character whose name is not known yet.
* **Word assets** (`UKzWordAsset`) are shared vocabulary with gender forms, such as honorifics or titles.
* **Named tokens** let any text name them: `{Kirzo}` renders the default name, `{Kirzo:given}` or `{Kirzo:nick}` a specific part. In a translation, `{Kirzo:gender}` feeds the ICU `|gender(...)` syntax so the sentence agrees with the character. A name that starts a sentence gets a capital letter: with `{Kirzo:family}` rendering "van Dijk", `{Kirzo:family} said it.` shows "Van Dijk said it." (**Capitalize Arguments At Sentence Start** in the project settings; an ellipsis does not end a sentence).
* **Runtime overrides** live in `UKzNamedTokenSubsystem` (game instance, survives level travel): **Set Named Token Part** and **Set Named Token Gender** for a player-chosen name, with a snapshot for save games.
* **Other arguments**: **Register Text Argument Resolver** fills `{PlayerName}`-style arguments for every line, and **Set Line Text Argument** / **Set Line Number Argument** fill them for one play.
* **`FKzTokenText`** gives the same token editor to any text outside dialogue, such as UI or item names. Resolve it with **Resolve Token Text**.

#### Gender agreement

A player-chosen character's gender is unknown when the text is translated, so the translation carries every form and the token picks one:

* Source: `{player} is exhausted.`
* Spanish: `{player} está {player:gender}|gender(agotado, agotada, agotade).`

`{player}` prints the name. `{player:gender}` prints nothing: it is the speaker asset's gender, or its runtime override. `|gender(masculine, feminine, neuter)` prints the form that agrees; the third one covers Unspecified and works for articles and pronouns too. English needs none of it: it lives only in translations.

### 💬 Subtitles

`UKzSubtitleWidget` renders any number of channels from one widget, each with its own view.

* **Mute Rules** hide some channels while another plays, for example barks while the main conversation runs.
* **Speaker Formatting Rules** add affixes such as `Kirzo:`, per culture if needed.
* **Can Show Line** filters lines. By default it hides lines without text; override it to filter by tag, for example.
* The player's options go in the **subtitle profile** (**Set Subtitle Profile** / **Get Subtitle Profile**): subtitles and closed captions on or off, speaker names, text scale and background opacity. Every subtitle widget applies it live, and it is saved in GameUserSettings' ini, so the next session starts with it. Its defaults are **Default Subtitle Profile** in the KzDialogue project settings; only the options the player changes are saved, so a new default reaches the rest.
* Right-to-left cultures mirror the layout automatically.

To build a view from scratch, bind to the player's `OnRequest*` events, call `ClaimViewResponse()` when you need time, and answer with the matching `Notify*Finished()`.

### ⏱️ Notify timelines

Each line can carry a timeline of notifies, edited in the line's details with audio preview and the waveform. Events are timed in seconds, as a fraction of the line, or anchored to a cue point in the wave, so they follow each language's recording.

* **Point notifies** fire once.
* **State notifies** pair a begin and an end even when the line is cut short.
* **Built-in notifies**: Play Montage, Play Animation, Play Sound, Camera Shake, Force Feedback and Set Tag, with state versions of the montage and the animation.
* **Your own**: make a Blueprint child of **Kz Dialogue Notify** (`Notify`) or **Kz Dialogue Notify State** (`NotifyBegin`, `NotifyTick`, `NotifyEnd`).

### 📢 Barks

Add a **Kz Bark** component to an actor and point its **Bark** at a line or, better, an alias. It barks every **Min Interval** to **Max Interval** seconds on its channel, and keeps going after a bark is interrupted. Control it with `StartBarking`, `StopBarking`, `PauseBarking`, `ResumeBarking` and `BarkNow`.

### 🔀 Dialogue graphs and choices

A **Dialogue Graph** walks nodes from an entry: **Line**, **Dialogue Asset**, **Choice**, **Branch**, **Random**, **Event**, **Action**, **Wait**, **Sequence**, **Sub Graph** and **Exit**. Start it with **Start Dialogue Graph**; it ends through the Exit it reached, whose name gameplay receives.

* A **Dialogue Asset** presents every line of an asset in order, each with its own timing (**Line Start Delay**, **Duration**, **Audio Start Delay**), as Line nodes one after another would, and goes on after the last. Dropping a dialogue asset on the graph makes one; double-clicking it opens the asset.
* A **Sequence** plays a Level Sequence, such as a cinematic, with the bindings it has in its level. In **Wait** mode the conversation goes on when it ends; in **Background** mode it goes on at once, with the sequence behind it, **Loop**ing if asked. It starts at its beginning, at a **Start Marker**, or where this play left it (**Resume**), and an **End Marker** ends it early. One plays at a time: the next replaces it, the end of the conversation stops it, and one that ends holds its last frame until then. **Fade In** and **Fade Out** go through black; zero cuts. Lines inside a cinematic go on its Dialogue Track, on a channel of their own so they don't clash with the conversation's; a validator warns when the track is on the graph's channel.
  * **Over Shown** plays a sequence over the one shown instead of replacing it, the shown one going on under it: a sequence without a camera that only times lines or animations, such as a topic over a looping shot. It stops when it ends or when another Sequence node plays, and has no fades. A validator warns when it has Camera Cuts of its own.
  * A **Resume** of the sequence shown while it still plays lets it go on, so a **Go To** back to a loop neither restarts it nor fades it in again.
* A **Random** with **No Repeat** never takes the output it took last time in the play, for variations such as several cinematics of one loop.

* A **Choice** offers options, each with its condition, a **Default** to mark first and **Tags** saying what kind of option it is (one that moves the story on, one that leaves), and goes on through the one chosen. An option leading back to the Choice makes a menu of topics. Its **Idle Line**, a line or an alias, is said while the options wait (after **Idle Delay**, then every **Idle Interval**); the options stay, choosing cuts it short, and unlike the line before the Choice it leaves the screen when it ends.
* `KzChoiceWidget` shows the options of its channels, a row (`KzChoiceOption`) each, navigated with **Previous Option**, **Next Option** and **Accept**, or with **Navigate Option**, which moves to the nearest row on screen in a direction. The rows go in **OptionsPanel**; override **Get Panel For Option** to lay them out apart, such as a cross with one panel per place. Each row gets its option with its Tags and whether it was chosen before, in this play (`bVisited`) or ever (`bEverVisited`), to style it. A row's **Chosen Animation** plays when it is chosen, and the conversation goes on when it ends.
* **Skip** jumps to the next Choice, the next Sequence in Wait mode, or the end, behind a fade to black of **Skip Fade Time** (project settings; zero cuts). The sequence playing stops: the one over the shown sequence when there is one, which keeps the shown one going. Lines go by unshown but count as seen, Waits do not wait, Sequences in Background mode still start, and Events and Actions still run, with **Is Skipping** for listeners to cut short what they start. **On Skipped** (on the play, and **On Dialogue Graph Skipped** on the subsystem) fires as a Skip starts, to cut what is already running, such as a cinematic an Event started.

### 🎞️ Sequencer

1. In a Level Sequence, **+ Track > Dialogue Track**.
2. Set the track's **Dialogue Asset** and **Channel** in the details panel.
3. Use **+ Section** on the track to pick a line from a searchable list, or right-click the track, **Add All Lines**, to lay out the lines not on it yet one after another from the playhead.
4. The section's length is the line's time on screen. **Suppress Audio** leaves the audio to the sequence's own tracks.

### 📝 Importing scripts

Write the conversations as a [Fountain](https://fountain.io) screenplay and import it: right-click a content folder, **Import Fountain Script...** The same entry on the empty space of a folder, or under **Add**, imports it into a new folder there named after the script. A whole folder of scripts goes in at once with **Import Fountain Folder...**: each script lands in a folder named after its file, and one preview lists them all.

* Each `##` section with dialogue becomes a dialogue asset named `DLG_` plus its title in PascalCase, in a folder named after the `#` section it is in, as written (`# 02_Village` and `## MEETING - THE KING'S ROAD` give `02_Village/DLG_MeetingTheKingsRoad`). `###` and deeper headings are free for notes: their dialogue stays in the `##` above. Dialogue right under a `#`, before its first `##`, becomes an asset named after the `#`, and the preview warns about it. Dialogue before the first section goes to an asset named after the file. `[[asset: DLG_Name]]` inside the section pins another name. A heading that is a scene heading (`##EXT. FOREST - DAY`) is not a section.
* A character name is a speaker's **Token** in uppercase. Spaces and extensions such as `(CONT.)` or `(V.O.)` are ignored, so `OLD GUARD` finds `OldGuard`. A speaker's **Script Names** add other character names for it, such as a title or a nickname (`THE STRANGER` for `Kirzo`). Names spoken inside a line are tokens too: `{Kirzo}`, `{Kirzo:given}`. A character name glued to the dialogue before it, without the blank line, still starts a new block when a parenthetical follows it or the script already used it.
* When no speaker matches a character, a dialog creates its speaker (name parts, gender, folder), uses an existing one (the character name joins its Script Names, so the next import finds it), imports its lines as narration or skips them.
* Parentheticals, also inside a line (`It was HIM. (emphatic) HIM.`), and `[[notes]]` go to the line's **Translator Notes**. Single brackets inside dialogue are text and show as written (`[Laughing.]`); an insert shot goes after a blank line, or as a `[[note]]` inside the dialogue. A block with directions only becomes a line without text: subtitles skip it, and it can still hold audio or a pause.
* Scene headings, action, transitions, the title page and `/* boneyard */` are ignored.

A preview lists every change before anything is applied. **Reimport Script** (right-click the dialogues) updates them from the same file, or from the same folder for a folder import; **Reimport Fountain Folder** on any of its folders does the same. Unchanged lines stay as they are; an edited line keeps its id, audio and timing, and its voice-over shows as outdated; removed lines go only after the preview lists them. A section that left the script is reported, never deleted. The script only owns each line's speaker, text and notes: everything else is edited in Unreal and survives reimports. A folder holds one import: importing another file or folder into it, such as a cut version of the script, updates the dialogues already there by section, then by name. A dialogue whose section moved to another `#` or file moves with it, as a content browser move does: it is saved in its new place, its references are fixed up and the folders it leaves empty are deleted. Renaming a `##` title makes a new dialogue unless its asset is renamed first. When the file or folder is not where it was, the editor asks for it.

### 🌍 Localization

Every text gets a stable key derived from its asset and line, so translations survive reordering, renaming and duplication. Setup:

1. In the **Localization Dashboard**, create a target named `Game` (or set **Localization Target Name** in the plugin settings) with **Gather from Packages** over your content and the cultures you need.
2. Run **Gather Text**.

The tools then work from the asset editor's **Localization** tab, the project-wide **Dialogue Dashboard** (in the **Tools** menu) and the dialogue assets' Content Browser context menu:

* **Coverage** per culture: text, localized audio and pending words, with each line's state.
* **Round-trips**:
  * CSV and PO export and import, with translator context (speaker, notes, character limit, audio).
  * Drift detection: rows whose source changed after the export are skipped.
  * Source fixes: corrections to the original text made in the spreadsheet are imported back.
* **Inline editing**: translations written in place.
* **Identical texts**: merge them into one translation, or mark them non-localizable.
* **Pseudo-localization**, for overflow and font testing.
* **Voice-over tracking**: a line whose text changed after its take was recorded is flagged.
* **Localized audio** uses the engine's `L10N/<culture>` folders. **Localize Audio** opts a line out.

### ✅ Validation

The plugin's validators run when you save, through **Validate Assets** and in CI. They check:

* Lines: empty lines, broken audio, audio ranges outside the wave, duplicate ids, and takes recorded against an older text.
* Aliases: empty, with missing lines, with mismatched speakers, or with duplicate names.
* Timelines: events without a notify or a time, point notifies past the line's end, and notifies missing their montage, sound or other setting.
* Localization: texts off their stable key, stale translations, character limits, placeholder mismatches, and unknown tokens or parts.
* Named assets: tokens claimed twice, and asset ids shared by files copied outside the editor.

### 🐞 Debugging

* `Kz.Dialogue.Debug 1` shows an overlay with every channel's state.
* Console commands: `Kz.Dialogue.Play <AssetPath> [Channel]`, `Kz.Dialogue.Stop`, `Kz.Dialogue.Next`, `Kz.Dialogue.Pause`, `Kz.Dialogue.Resume`, `Kz.Dialogue.Abort`, `Kz.Dialogue.Interrupt`, `Kz.Dialogue.SetSpeed`, `Kz.Dialogue.ListChannels`, `Kz.Dialogue.ListSpeakers`, `Kz.Dialogue.Status` and `Kz.Dialogue.ResetAliasStates`.

---

## 🧩 Extension Points

* **Views**: subclass `UKzSubtitleWidget`, or write any object that binds to a player's events (see Subtitles).
* **Providers**: subclass `UKzDialogueProvider` (`HasNext`, `Advance`) to feed lines from a branching graph or generated content, and play it with the subsystem's `Play`.
* **Notifies**: Blueprint or C++ children of `UKzDialogueNotify` and `UKzDialogueNotifyState`.
* **Text arguments**: resolvers registered on `UKzNamedTokenSubsystem`.

## 📦 Cooking

* **Speaker and word assets always cook.** The plugin's `Config/Game.ini` adds an Asset Manager rule for them, because tokens name them in text without any package reference.
* **Dialogue assets cook when something references them**, such as a Blueprint, a level or a sequence. If you only play them by path, add a `PrimaryAssetTypesToScan` rule for the `KzDialogue` type.

---

## License

Released under the [MIT License](LICENSE).