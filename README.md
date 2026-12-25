<p align="center">
  <img src="https://kirzo.dev/content/images/plugins/KzDialogue_banner.jpg" alt="KzDialogue Banner" width="512">
</p>

<h1 align="center">KzDialogue</h1>

<p align="center">
  <em>A data-driven dialogue and subtitles system for Unreal Engine: voiced lines with notify timelines, branching dialogue graphs, channels and barks, named tokens with gender agreement, Sequencer and screenplay import, and a complete localization toolchain.</em>
</p>

<p align="center">
  <img src="https://img.shields.io/badge/Unreal%20Engine-5.9-blue?logo=unrealengine" alt="Unreal Engine 5.9" />
  <img src="https://img.shields.io/badge/language-C%2B%2B20-00599C?logo=c%2B%2B" alt="C++20" />
  <img src="https://img.shields.io/badge/Blueprint-ready-orange" alt="Blueprint ready" />
  <img src="https://img.shields.io/badge/license-MIT-green.svg" alt="MIT License" />
  <img src="https://img.shields.io/github/stars/kirzo/KzDialogue?style=social" alt="GitHub stars" />
</p>

---

## Table of Contents

- [Overview](#overview)
- [Plugins & Modules](#plugins--modules)
- [Feature Tour](#feature-tour)
  - [Dialogue Assets & Lines](#dialogue-assets--lines)
  - [Channels & Players](#channels--players)
  - [Speakers & Named Tokens](#speakers--named-tokens)
  - [Subtitles](#subtitles)
  - [Notify Timelines](#notify-timelines)
  - [Barks](#barks)
  - [Dialogue Graphs & Choices](#dialogue-graphs--choices)
  - [Memory & Saves](#memory--saves)
  - [Networking](#networking)
  - [Sequencer](#sequencer)
  - [Fountain Script Import](#fountain-script-import)
  - [Localization](#localization)
  - [Validation](#validation)
  - [Debugging](#debugging)
  - [Editor Tooling](#editor-tooling)
  - [Extension Points](#extension-points)
  - [Scriptable Framework Integration](#scriptable-framework-integration)
- [Requirements](#requirements)
- [Installation](#installation)
- [Getting Started](#getting-started)
  - [1. Check the Channels](#1-check-the-channels)
  - [2. Create a Speaker](#2-create-a-speaker)
  - [3. Create a Dialogue](#3-create-a-dialogue)
  - [4. Create the Subtitle Widget](#4-create-the-subtitle-widget)
  - [5. Play It](#5-play-it)
  - [6. Give the Speaker a Body](#6-give-the-speaker-a-body)
- [Notes and Caveats](#notes-and-caveats)
- [Repository Layout](#repository-layout)
- [Related Projects](#related-projects)
- [Contributing](#contributing)
- [License](#license)
- [Author](#author)

---

## Overview

**KzDialogue** is an open-source dialogue and subtitles system for **Unreal Engine 5.9**. Lines, audio, subtitles, cinematics and gameplay events all come from the same authored asset, and the runtime keeps data, playback and presentation apart: any number of views (subtitles, a history log, world-space bubbles, a choice box) can follow the same player.

Two ideas run through all of it:

- **Stable ids everywhere.** Every line, alias, graph node and option keeps its id across reorders, renames and edits, so Blueprint nodes, Sequencer sections, save data and translations keep pointing at the right thing.
- **Playback waits for its views.** A player only drives timing, audio and events; widgets claim the phases they animate and answer when they finish, so presentation never fights with playback.

It ships no content: the subtitle and choice widgets are base classes you style yourself.

---

## Plugins & Modules

The repository holds **two plugins**. The integration sits next to the core plugin, in its own `.uplugin` and disabled by default, so KzDialogue never depends on it.

| Plugin | Modules | Enabled by default | Purpose |
| :--- | :--- | :---: | :--- |
| **`KzDialogue`** | `KzDialogue` (Runtime), `KzDialogueUncooked` (UncookedOnly), `KzDialogueEditor` (Editor) | Yes | The dialogue system. Needs KzLib. |
| **`KzDialogueScriptable`** (*KzDialogue - Scriptable Framework Integration*) | `KzDialogueScriptable` (Runtime) | No | Dialogue tasks for ScriptableFramework. Needs [ScriptableFramework](https://github.com/kirzo/ScriptableFramework). |

Inside the core plugin:

- **`KzDialogue`** (Runtime): assets, players, channels, subtitles, notifies, barks, dialogue graphs, memory, named tokens, networking, the Sequencer track and the debug tools.
- **`KzDialogueUncooked`** (UncookedOnly): the Blueprint nodes with inline line pickers (*Play Dialogue Line*, *Make Dialogue Line Ref*, *Make Dialogue Line List*) and the async dialogue nodes.
- **`KzDialogueEditor`** (Editor): asset editors and factories, details customizations, the notify timeline editor, the Dialogue Dashboard, the localization tools, the Fountain importer, validators and the Sequencer track editor. Never enters cooked builds.

---

## Feature Tour

### Dialogue Assets & Lines

- **`UKzDialogueAsset`** (*Dialogue* asset): an ordered list of lines and aliases, with the asset's channel, priority, interruptibility, tags and advance mode.
- **`FKzDialogueLine`**: a speaker and a localizable text (tokens allowed); audio with a start delay and an optional in/out range inside the wave; a *Line Start Delay*; *Duration* and *Duration Mode* (`Auto`, `Override`, `ExtendAudio`); spatialization (*2D* or *Attached To Speaker*) and what its audio does when the next line comes; an optional channel; tags merged with the asset's (`LineHasTag`); translator notes, a character limit and a notify timeline.
- **Timing**: in `Auto` a line lasts its Duration, else its audio, else the time reading it takes at the culture's *Reading Speed* (characters per second, per culture, never under *Min Reading Duration*). The player's own reading speed option scales it (*Set Dialogue Reading Speed Scale*).
- **Aliases** (`FKzDialogueAlias`): named groups of interchangeable lines of one speaker. Each play picks one by *Selection Mode* (`Random`, `RandomNoRepeat`, `ShuffleBag`, `Sequential`) and honours its *Cooldown*. Anything that plays a line can play an alias.
- **Line refs** (`FKzDialogueLineRef`: an asset plus a line or alias) and **line lists** (`FKzDialogueLineList`: an asset plus several ids) are the Blueprint-friendly way to point at content. *Make Dialogue Line Ref* and *Make Dialogue Line List* have pickers on the node.
- **Advance Mode**: lines advance on their own by default; `Manual`, on the asset or the play call, holds each line until `Next`, as in an RPG.

### Channels & Players

- **`UKzDialogueSubsystem`** (world subsystem) owns the players (`UKzDialoguePlayer`) and arbitrates requests by priority: the call's, then the asset's, then the channel's. A request with an equal or higher priority takes the channel, unless the channel or the playing dialogue refuses interruption.
- **Channels** are gameplay tags under `Dialogue.Channel`, declared in **Project Settings → Plugins → KzDialogue** (`FKzDialogueChannelDefinition`). A child tag such as `Dialogue.Channel.Bark.Guard` uses its nearest declared parent's definition.
- **Scope**: `Global` (one player for the world), `PerSpeaker` (one per speaking actor, so NPCs bark without cutting each other) or `PerListener` (one per local player, so each player has their own conversation), with a *Max Concurrent* limit of owners.
- **Busy policy**: what a refused request does, `Reject`, `Queue` (with a maximum length and a timeout) or `Replace` (only the newest waits). `GetLastPlayResult` says why a request did not play.
- **Channel resolution**: the call's channel, then the line's, then a **Sound Class Channels** mapping in the settings, then the asset's, then the project default. When an asset's lines land on different channels, a `UKzDialogueAssetSession` plays them as consecutive runs and reports one finish for the whole asset.
- **Player states**: `Idle`, `Entering`, `LineEntering`, `LinePlaying`, `LineExiting`, `Waiting`, `Exiting` and `Paused`.
- **Commands**: `Pause`, `Resume`, `Next`, `Stop` (graceful, with exit animations), `Interrupt` (at once, short audio fade) and `Abort` (at once, no fades). On the subsystem, `StopChannel`, `InterruptChannel` and `EndChannel` do it to every channel under a tag and drop what waits for them; `EndChannel` takes a *Max Priority*, so it only ends what plays at that priority or lower.
- **Events**: `OnDialogueStarted`, `OnDialogueFinished` (with the finish reason), `OnLineStarted`, `OnLineFinished`, `OnPaused` and `OnResumed`, plus `BindOnSpecificLineStarted` / `BindOnSpecificLineFinished` for one line or alias.
- **Blueprint**: *Play Dialogue Asset*, *Play Dialogue Line* (a line picked on the node), *Play Dialogue Line Ref*, *Play Dialogue Line List* and *Play Dialogue Line Refs*, with async versions that fire *Finished* or *Cancelled*.
- **Dialogue content** (`FKzDialogueContent`): a line, an asset, a graph or a sequence, picked in one property. *Play Dialogue Content* (`UKzAsyncPlayDialogueContent`) plays any of them and fires *Ended* once: completed, cut or rejected, with the Exit a graph left through.

### Speakers & Named Tokens

- **`UKzSpeakerAsset`** (*Dialogue Speaker*): a character's localized name, either a plain *Display Name* or structured parts (given, family, second family, honorific, qualifier, nickname) composed by a per-culture format (`{Family} {Given}{Honorific}` for Japanese), plus a gender, an optional subtitle color and *Script Names* for the script importer. The default name leaves the family name out: "Dr. Kirzo", with `{Kirzo:fullname}` for "Dr. Kirzo van Dijk".
- **`UKzWordAsset`** (*Word*): shared vocabulary with gender forms, such as honorifics or titles.
- **Named tokens**: any text can name a speaker or word by its *Token*. `{Kirzo}` renders the default name, `{Kirzo:given}` or `{Kirzo:nick}` a specific part. A name that starts a sentence gets a capital letter (*Capitalize Arguments At Sentence Start*).
- **Runtime overrides** live in **`UKzNamedTokenSubsystem`** (game instance, survives level travel): *Set Named Token Part* and *Set Named Token Gender* for a player-chosen name, with a snapshot for save games.
- **Other arguments**: *Register Text Argument Resolver* fills `{PlayerName}`-style arguments for every line, and *Set Line Text Argument* / *Set Line Number Argument* fill them for one play.
- **`FKzTokenText`** gives the same token editor to any text outside dialogue, such as UI or item names. Resolve it with *Resolve Token Text*.

**Gender agreement.** A player-chosen character's gender is unknown when the text is translated, so the translation carries every form and the token picks one:

- Source: `{player} is exhausted.`
- Spanish: `{player} está {player:gender}|gender(agotado, agotada, agotade).`

`{player:gender}` prints nothing: it feeds the speaker's gender, or its runtime override, to the ICU `|gender(masculine, feminine, neuter)` syntax. English needs none of it: it lives only in translations.

### Subtitles

- **`UKzSubtitleWidget`** renders any number of channels from one widget. *Get View For Channel* returns the texts and animations for a channel and owner (`FKzSubtitleChannelView`); a channel without a view can instead get a row per talking player (`UKzSubtitleRow`) in a *Stack Panel*, so several characters talking at once all show.
- **Mute Rules** hide some channels while another plays, such as barks while the main conversation runs. **Set Owner Filter** keeps a widget to one actor's players, for a bubble above an NPC.
- **Speaker Formatting Rules** add affixes such as `Kirzo:`, per culture if needed. **Can Show Line** filters lines; by default it hides lines without text.
- **Subtitle profile** (*Set Subtitle Profile* / *Get Subtitle Profile*): the player's options, subtitles and closed captions on or off, speaker names, text scale and background opacity. Every subtitle widget applies it live, and it is saved in GameUserSettings' ini. Its defaults are *Default Subtitle Profile* in the project settings; only the options the player changes are saved, so a new default reaches the rest.
- **Closed captions**: a channel flagged *Closed Captions* follows the profile's captions option instead of the subtitles one.
- Right-to-left cultures mirror the layout automatically.

### Notify Timelines

Each line can carry a timeline of notifies (`UKzDialogueTimeline`), edited in the line's details with audio preview and the waveform. Events are timed in seconds, as a fraction of the line (*Relative*), or anchored to a cue point in the wave (*Audio Marker*), so they follow each language's recording.

- **Point notifies** (`UKzDialogueNotify`) fire once; **state notifies** (`UKzDialogueNotifyState`) pair a begin and an end even when the line is cut short.
- **Built-in**: *Play Montage*, *Play Animation*, *Play Sound*, *Camera Shake*, *Force Feedback* and *Set Tag*, with state versions of the montage, the animation and the tag.
- **Your own**: Blueprint or C++ children of `UKzDialogueNotify` (`Notify`) or `UKzDialogueNotifyState` (`NotifyBegin`, `NotifyTick`, `NotifyEnd`).

### Barks

- **`UKzBarkComponent`** (*Kz Bark*): points its *Bark* at a line or, better, an alias, and barks every *Min Interval* to *Max Interval* seconds on its channel. It keeps going after a bark is interrupted; `StartBarking`, `StopBarking`, `PauseBarking`, `ResumeBarking` and `BarkNow` control it.
- **Rules** skip a bark that would not make sense now: *Probability*, *Max Listener Distance*, *Require Recently Rendered* and *Skip While Speaker Talking*.
- On a `PerSpeaker` channel each barker plays on its own actor's player.

### Dialogue Graphs & Choices

- **`UKzDialogueGraph`** (*Dialogue Graph*, on KzLib's graph framework): a play walks nodes from an entry. **Nodes**: *Entry*, *Line*, *Dialogue Asset*, *Choice*, *Branch*, *Random*, *Event*, *Action*, *Wait*, *Sequence*, *Sub Graph* and *Exit*, plus KzLib's *Go To* and *Label*. Every step has an *Only If* condition. New Line nodes write their lines to the graph's *Lines* asset, so audio, timelines and localization work as everywhere else.
- **Playing**: *Play Dialogue Graph* (async), *Start Dialogue Graph*, or *Create Dialogue Graph* to bind events before `Start`. A play (`UKzDialogueGraphInstance`) ends through the Exit it reached, whose name gameplay receives; *Event* nodes fire `OnEvent` and the subsystem's `OnDialogueGraphEvent`.
- **Conditions**: *Fact*, *Line Seen*, *Visited*, *Instigator Tags*, *Chance*, *Group* and *Blueprint*. **Actions**: *Add Fact*, *Set Fact*, *Remove Fact* and *Blueprint*.
- **Choice**: options with a condition (shown disabled or hidden when it fails), a *Default* and *Tags* saying what kind of option each is, an optional *Time Limit* with a *Timeout* output, and an *Idle Line* said while the options wait. An option leading back to the Choice makes a menu of topics.
- **Dialogue Asset** presents every line of an asset in order, as Line nodes one after another would. Dropping a dialogue asset on the graph makes one; dropping another graph makes a Sub Graph.
- **Sequence** plays a Level Sequence with the bindings it has in its level: in *Wait* mode the conversation goes on when it ends, in *Background* mode at once, looping if asked. It starts at its beginning, at a marker or where it was left (*Resume*), can end at a marker, comes in and goes out with a cut, a camera blend or a fade (*Enter*, *Exit*), and *Over Shown* plays a sequence over the one shown without replacing it.
- **Random** picks by weight; with *No Repeat* it never takes the output it took last time in the play.
- **Skip** jumps to the next Choice, the next Sequence in Wait mode or the end, behind a fade of *Skip Fade Time*. Lines go by unshown but count as seen, and Events and Actions still run, with *Is Skipping* for listeners; *On Skipped* fires as a Skip starts.
- **`UKzDialogueChoiceListener`**: the options of a player's conversations for any widget or actor, without a widget of its own: *Create Dialogue Choice Listener* or *Listen To Dialogue Graph*, then *On Show Options*, *Choose Option*, *Next*, *Skip* and *Get Time Left*.
- **`UKzChoiceWidget`**: shows the options of its channels, a row (`UKzChoiceOption`) each, navigated with *Previous Option*, *Next Option*, *Navigate Option* (the nearest row on screen in a direction) and *Accept*. Rows go in *Options Panel*, or wherever *Get Panel For Option* says, and know whether their option was chosen before in this play or ever, to style it.

### Memory & Saves

- **`UKzDialogueMemorySubsystem`** (game instance): which lines were presented and how often (*Has Seen Dialogue Line*, *Get Dialogue Line Seen Count*), what each alias remembers between picks, and which nodes and options each graph's plays went through. It joins the save by itself as a KzLib save participant; *Get Dialogue Memory* and *Apply Dialogue Memory* handle it by hand.
- **Facts** live in KzLib's `UKzFactSubsystem`; the graph's fact conditions and actions read and write them there.
- **A graph play saved halfway**: `GetState` returns an `FKzDialogueGraphState` for the save game, and *Resume Dialogue Graph* picks it up at the same node after *Apply Dialogue Memory*.

### Networking

- Works in listen and dedicated server games with the same nodes: the server decides (which requests play, which alias line, timing, graph branches), and every machine shows the line in its own language with its own localized audio. A play started on a client stays on that client.
- **`AKzDialogueNetActor`**, spawned by the subsystem on a server, carries the global and per speaker channels to every client. **`UKzDialogueNetComponent`**, added to every player controller on a server, carries that player's per listener channels to them only, and sends their *Next*, chosen options and finished view phases to the server.
- Notifies choose where they run (`WhereShown`, `Everywhere` or `ServerOnly`), and bark components whether the server barks for everyone (`Shared`) or each machine on its own (`PerMachine`).

### Sequencer

1. In a Level Sequence, **+ Track → Dialogue Track**, and set the track's **Dialogue Asset** and **Channel** in the details panel.
2. **+ Section** picks a line from a searchable list; right-click the track, **Add All Lines**, to lay out the lines not on it yet one after another from the playhead.
3. The section's length is the line's time on screen. **Suppress Audio** leaves the audio to the sequence's own tracks.

### Fountain Script Import

Write the conversations as a [Fountain](https://fountain.io) screenplay and import it: right-click a content folder, **Import Fountain Script...**, or **Import Fountain Folder...** for a whole folder of scripts.

- Each `##` section with dialogue becomes a dialogue asset named `DLG_` plus its title, in a folder named after its `#` section; `[[asset: DLG_Name]]` pins another name.
- A character name is a speaker's *Token* in uppercase, or one of its *Script Names*; extensions such as `(CONT.)` or `(V.O.)` are ignored. When no speaker matches, a dialog creates one, uses an existing one, imports the lines as narration or skips them.
- Parentheticals and `[[notes]]` go to the line's translator notes. Scene headings, action, transitions, the title page and `/* boneyard */` are ignored.
- A preview lists every change before anything is applied. **Reimport Script** and **Reimport Fountain Folder** update the dialogues from the same file or folder: an edited line keeps its id, audio and timing and its voice-over shows as outdated, removed lines go only after the preview lists them, and a dialogue whose section moved moves with it. The script only owns each line's speaker, text and notes; everything else is edited in Unreal and survives reimports.

### Localization

Every text gets a stable key derived from its asset and line, so translations survive reordering, renaming and duplication. The tools work from the asset editor's **Localization** tab, the project-wide **Dialogue Dashboard** (**Tools** menu) and the dialogue assets' context menu:

- **Coverage** per culture: text, localized audio and pending words, with each line's state.
- **Round-trips**: CSV and PO export and import with translator context (speaker, notes, character limit, audio); rows whose source changed after the export are skipped; corrections to the source text made in a CSV come back as **Source fixes**.
- **Inline editing** of translations, **Merge Identical Texts** into one translation or make them non-localizable, and **pseudo-localization** for overflow and font testing.
- **Voice-over tracking**: a line whose text changed after its take was recorded is flagged until the take is re-recorded or accepted.
- **Localized audio** uses the engine's `L10N/<culture>` folders; *Localize Audio* opts a line out.

### Validation

The validators run on save, through **Validate Assets** and in CI:

- **Lines**: empty lines, broken audio, audio ranges outside the wave, duplicate ids, and takes recorded against an older text.
- **Aliases**: empty, with missing lines, with mismatched speakers, or with duplicate names.
- **Timelines**: events without a notify or a time, point notifies past the line's end, and notifies missing their montage, sound or other setting.
- **Localization**: texts off their stable key, stale translations, character limits, placeholder mismatches, and unknown tokens or parts.
- **Named assets**: tokens claimed twice, and asset ids shared by files copied outside the editor.
- **References**: line refs, line lists and Sequencer sections anywhere that name a line, alias or asset that is gone.
- **Graphs**: a missing Entry, duplicate entry names, a Sub Graph of itself, and a cinematic whose Dialogue Track shares the graph's channel.

### Debugging

- `Kz.Dialogue.Debug 1` shows an overlay with every channel and speaker; `2` shows the history of requests, queue events and endings, so "why didn't this line play" has an answer.
- **Console commands**: `Kz.Dialogue.Play <AssetPath> [Channel]`, `Kz.Dialogue.Stop`, `Kz.Dialogue.Next`, `Kz.Dialogue.Pause`, `Kz.Dialogue.Resume`, `Kz.Dialogue.Abort`, `Kz.Dialogue.Interrupt`, `Kz.Dialogue.SetSpeed`, `Kz.Dialogue.ListChannels`, `Kz.Dialogue.ListSpeakers`, `Kz.Dialogue.Status`, `Kz.Dialogue.History`, `Kz.Dialogue.ResetAliasState` and `Kz.Dialogue.ResetAliasStates`.
- `Kz.Dialogue.MarkMissingTranslations` (on by default, not in shipping builds) prefixes texts with no translation for the active culture with `[!]`.

### Editor Tooling

- **Content Browser**, under **KzLib → Dialogues**: *Dialogue*, *Dialogue Graph*, *Dialogue Speaker* and *Word*.
- **Dialogue editor**: KzLib's array asset editor with **Lines**, **Aliases** and **Localization** tabs, line audition and the notify timeline.
- **Graph editor**: nodes show their lines, options and conditions in their body; double-clicking a node opens its line, dialogue asset, sub graph or sequence.
- **Token text editor** with a token picker, for line texts and every `FKzTokenText`.

### Extension Points

- **Views**: subclass `UKzSubtitleWidget`, or bind any object to a player's `OnRequest*` events, call `ClaimViewResponse()` when you need time, and answer with the matching `Notify*Finished()`. A view that shows a whole text at once, such as a letter that scrolls as it is read, takes its lines from **Get Line Asset**, knows how long each lasts from **Get Line Duration** and follows the voice with **Get Line Progress**. With **Whole Line** the progress counts the line's silences too, as its duration does.
- **Providers**: subclass `UKzDialogueProvider` (`HasNext`, `Advance`) to feed lines from your own source, and play it with the subsystem's `Play`.
- **Notifies**: Blueprint or C++ children of `UKzDialogueNotify` and `UKzDialogueNotifyState`.
- **Graph logic**: `UKzDialogueBlueprintCondition` (`IsMet`) and `UKzDialogueBlueprintAction` (`Execute`), used through the graph's *Blueprint* condition and action.
- **Text arguments**: resolvers registered on `UKzNamedTokenSubsystem`.

### Scriptable Framework Integration

`KzDialogueScriptable` adds dialogue tasks to [ScriptableFramework](https://github.com/kirzo/ScriptableFramework):

- **Play Dialogue Line**, **Play Dialogue Asset** and **Play Dialogue Graph** finish when what they play ends and stop it when the task is stopped: what an interactable says or plays, as a bubble on a per speaker channel or a conversation. The first two take a *Priority*, for what should play below the asset's own.
- **Stop Dialogue** ends a channel from outside (`Stop`, `Interrupt` or `Abort`), optionally only what plays at a *Max Priority* or lower: ambient lines cut when a combat starts, while the story plays on.

---

## Requirements

- **Unreal Engine 5.9** with a C++-enabled project. The `5.7` branch keeps the version for 5.7.
- **KzDialogue** needs **[KzLib](https://github.com/kirzo/KzLib)**.
- **KzDialogueScriptable** (optional) needs **KzDialogue** and **[ScriptableFramework](https://github.com/kirzo/ScriptableFramework)**.

---

## Installation

```bash
cd <YourProject>/Plugins
git clone https://github.com/kirzo/KzLib.git
git clone https://github.com/kirzo/KzDialogue.git

# Only for the Scriptable Framework integration
git clone https://github.com/kirzo/ScriptableFramework.git
```

1. Right-click your `.uproject` → **Generate Visual Studio project files**.
2. Build and launch. KzDialogue is enabled by default; enable **KzDialogue - Scriptable Framework Integration** in **Edit → Plugins** if you need it.
3. To use the C++ types from your game module, add `"KzDialogue"` to your `*.Build.cs` dependencies (and `"GameplayTags"` if you use channel tags in code). Pure Blueprint usage needs no module changes.

---

## Getting Started

From an empty project to a subtitled line on screen, all in Blueprint.

### 1. Check the Channels

**Project Settings → Plugins → KzDialogue** already declares three channels, all `Global`:

| Channel | Default priority | Interruptible |
|---|---|---|
| `Dialogue.Channel.Main` | 100 | Yes |
| `Dialogue.Channel.Bark` | 10 | Yes |
| `Dialogue.Channel.System` | 500 | No |

`Dialogue.Channel.Main` is the default channel. Each channel has its own player, so a bark and a conversation can run at the same time. Set a channel's **Scope** to `PerSpeaker` or `PerListener` when several NPCs or local players should each have their own.

### 2. Create a Speaker

In the Content Browser: **Add → KzLib → Dialogues → Dialogue Speaker**. Fill in **Display Name**, or the structured **Given Name**, **Family Name** and **Honorific** parts. Set a **Token** such as `Kirzo` if lines should be able to name this character as `{Kirzo}`.

### 3. Create a Dialogue

**Add → KzLib → Dialogues → Dialogue**. Open it and add lines in the **Lines** tab: pick the **Speaker**, write the **Text**, and set an **Audio** asset if the line is voiced. A line without audio or Duration stays up as long as reading it takes.

### 4. Create the Subtitle Widget

1. Create a Widget Blueprint with **Kz Subtitle Widget** as its parent class.
2. Add two **Text Block**s, one for the speaker name and one for the text. Animations are optional: one for the dialogue entering, one for it leaving, and one in and one out for each line.
3. Override **Get View For Channel**. Return a **Kz Subtitle Channel View** holding your text blocks and animations for the channels this widget shows, and an empty one for the rest.
4. In **Class Defaults**, set **Listened Channels** to `Dialogue.Channel` (every channel) or to the ones this widget shows.
5. Create the widget and **Add to Viewport**, for example from your HUD or player controller's **BeginPlay**.

A view without animations makes the player skip those phases; with animations, the player waits for them.

### 5. Play It

Call **Play Dialogue Asset** from any Blueprint with your asset. Leave the channel empty to use the asset's own, then the project default.

- **Play Dialogue Asset (Async)** waits for the dialogue and fires **Finished** or **Cancelled**.
- **Play Dialogue Line** plays a single line, picked from a dropdown on the node.

From C++:

```cpp
#include "KzDialogueFunctionLibrary.h"

UKzDialogueFunctionLibrary::PlayDialogueAsset(this, DialogueAsset, FGameplayTag());
```

### 6. Give the Speaker a Body

Add a **Kz Dialogue Speaker** component to the character and set its **Speaker** to the same speaker asset. Line audio then plays attached to that actor (at its **Audio Attach Point**, such as a head socket), the default spatialization. The component exposes a speaking level (`GetSpeakingLevel`, `OnSpeakingLevelChanged`) to drive mouth animation, and carries the `Dialogue.Speaking` tag while its line's audio plays.

---

## Notes and Caveats

- **Never hide a subtitle widget with Collapsed mid-dialogue**: a collapsed widget never finishes its animations and the player waits for them. Use **Set View Enabled** instead, and the subtitle profile for the player's "subtitles off" option.
- **Speaker and word assets always cook.** The plugin's `Config/Game.ini` adds Asset Manager rules for them, because tokens name them in text without any package reference.
- **Dialogue assets cook when something references them**, such as a Blueprint, a level or a sequence. If you only play them by path, add a `PrimaryAssetTypesToScan` rule for the `KzDialogue` type.
- **Facts moved to KzLib**: the dialogue memory's own fact functions are deprecated; use the Kz Fact Subsystem.

---

## Repository Layout

```
KzDialogue/                              # Repo root
├── KzDialogue/                          # Core plugin
│   ├── KzDialogue.uplugin
│   ├── Config/                          # Asset Manager rules for speaker and word assets
│   ├── Resources/                       # Plugin icon, class and node icons
│   └── Source/
│       ├── KzDialogue/                  # Runtime module
│       │   ├── Public/
│       │   │   ├── KzDialogueAsset.h            # Dialogue asset
│       │   │   ├── KzDialogueTypes.h            # Lines, aliases, line refs, channels, states
│       │   │   ├── KzDialogueSubsystem.h        # Players, channels, priorities, queues
│       │   │   ├── KzDialoguePlayer.h           # Playback state machine
│       │   │   ├── KzDialogueAssetSession.h / KzDialogueProvider.h
│       │   │   ├── KzDialogueFunctionLibrary.h / KzDialogueAsyncActions.h
│       │   │   ├── KzDialogueContent.h / KzAsyncPlayDialogueContent.h
│       │   │   ├── KzSpeakerAsset.h / KzWordAsset.h / KzNamedAsset.h / KzTokenText.h
│       │   │   ├── KzNamedTokenSubsystem.h      # Token overrides and text argument resolvers
│       │   │   ├── KzDialogueMemorySubsystem.h  # Seen lines, alias picks, graph visits
│       │   │   ├── KzSubtitleWidget.h           # Subtitle views, rows and profile
│       │   │   ├── KzDialogueTimeline.h / KzDialogueNotify.h / KzDialogueBuiltinNotifies.h
│       │   │   ├── KzBarkComponent.h / KzDialogueSpeakerComponent.h
│       │   │   ├── Graph/                       # Dialogue graph, nodes, conditions, plays, choices
│       │   │   ├── Net/                         # Net actor, net component, replicated types
│       │   │   ├── Sequencer/                   # Dialogue track and section
│       │   │   ├── Settings/                    # Project settings
│       │   │   └── Debug/                       # Overlay and console commands
│       │   └── Private/
│       ├── KzDialogueUncooked/          # Blueprint nodes with line pickers, async nodes
│       └── KzDialogueEditor/            # Asset editors, dashboard, localization, Fountain import, validators
├── KzDialogueScriptable/                # Scriptable Framework integration plugin
│   ├── KzDialogueScriptable.uplugin
│   ├── Resources/                       # Plugin and task icons
│   └── Source/KzDialogueScriptable/     # Play Dialogue Line / Asset / Graph and Stop Dialogue tasks
├── LICENSE                              # MIT
└── README.md
```

---

## Related Projects

- **[KzLib](https://github.com/kirzo/KzLib)**: the utility library KzDialogue builds on: asset editors, the graph framework, validation, facts and saves.
- **[ScriptableFramework](https://github.com/kirzo/ScriptableFramework)**: the data-driven actions and conditions the Scriptable Framework integration adds dialogue tasks to.
- **[KzUI](https://github.com/kirzo/KzUI)**: UMG framework from the same family; its navigation can drive the choice widget's rows.
- **[KzGameplay](https://github.com/kirzo/KzGameplay)**: gameplay framework from the same family; its save subsystem keeps the dialogue memory, a KzLib save participant, with the rest of the game.

---

## Contributing

Contributions are welcome! If you'd like to help:

1. Fork the repository.
2. Create a feature branch: `git checkout -b feature/my-feature`.
3. Commit with clear messages and follow the existing code style (Unreal/Epic C++ conventions).
4. Open a Pull Request describing **what** changed and **why**.

For larger changes please open an issue first so we can align on direction before you invest time in the implementation.

---

## License

KzDialogue is released under the **MIT License**. See [LICENSE](LICENSE) for the full text.

You are free to use it in commercial and non-commercial projects.

---

## Author

Built and maintained by **[Kirzo](https://kirzo.dev/)**.

- 🌐 Website: [kirzo.dev](https://kirzo.dev/)
- 🐙 GitHub: [@kirzo](https://github.com/kirzo)

If KzDialogue helps your project, consider giving the repository a ⭐. It really helps visibility.