# Subtitles and translated dialogue

The engine can replace the text of the conversations and add subtitles to the spoken lines of the midgames, from a
plain text file per language that it reads at run time. No game text and no translation ships with the engine: the
catalogue is made from the player's own copy of the game and stays on the player's computer.

## What is covered

| Where | Original game | With a catalogue |
|---|---|---|
| Conversations (CONV.PAK, Tactical Operations: CONV2.PAK) | English text under the picture, voice on the CD version | text of the catalogue, same place; the English voice keeps playing |
| Choice labels (accept / reject mission, select wingman) | English, from the engine | `ui.*` entries |
| Midgame text lines (MIDGAMES.IFF) | English | `mid.*` entries |
| Spoken lines of the midgames | voice only, no text | subtitle in the black band under the picture while the clip plays (`voc.*` entries) |

Not covered yet: radio messages in flight, menus and screens drawn as pictures (those belong to the HD picture
replacement), the mission briefings and the newspaper texts.

## Settings (`assets/config.ini`)

```ini
[Language]
subtitles = de              ; loads ./assets/lang/de.txt; empty = original text
lang_dir = ./assets/lang
midgame_subtitles = true    ; subtitles for the spoken midgame lines
```

The config tool (`config`) has the same settings under "Language / Subtitles"; it lists every `*.txt` in
`assets/lang` except `template.txt`.

## Catalogue format

UTF-8 text, one entry per line, `#` or `;` starts a comment:

```text
conv.12.345 = Willkommen bei den Wildcats, $C.
voc.MID2VOC.3 = Erste Zeile\nzweite Zeile
ui.accept_mission = Auftrag annehmen
```

* `\n` starts a new line, `\\` is a backslash. An empty value keeps the original text.
* The codes of the conversation texts stay as they are: `$S` surname, `$N` first name, `$C` call sign, `$W` wingman.
* The fonts of the game have only ASCII: umlauts are drawn as ae/oe/ue/ss, typographic quotes and dashes as plain ones.
* Lines of a conversation are wrapped at 30 characters like in the original; more than three lines move closer
  together so that they stay on the screen. Keep translations short.
* Keys: `conv.<conversation>.<byte offset of the line in the script>`, `conv2.*` for Tactical Operations' CONV2.PAK,
  `mid.<key>.<index>` for MIDGAMES.IFF, `voc.<voice archive>.<clip>` for midgame voices; Tactical Operations' keys
  start with `to.`.
* Test mode: `*placeholder = [DE]` puts that mark before every text without a translation and shows
  `[DE] <key>` for every spoken midgame line. `resources/lang/test.txt` is such a catalogue.

## Making a catalogue: `neosc_textdump`

Run it in the game folder (next to `SC.DAT` and `assets/`):

```text
neosc_textdump                               writes assets/lang/template.txt
neosc_textdump --wav assets/lang/voices      also writes every midgame voice clip as a WAV file named like its key
neosc_textdump --no-to                       Strike Commander only, without Tactical Operations
```

The template lists every key with the original English text and a comment (speaker, voice file, clip length).
Copy it to `de.txt` (or another language code) and translate the values. The midgame voices have no text in the game
data; their entries are empty in the template and are written from listening to the clips (the "spoken" texts of
MIDGAMES.IFF in the template help).

The template and every catalogue made from it hold text of the game (copyright Electronic Arts): keep them local,
do not share or commit them. `.gitignore` keeps everything in `resources/lang` but `test.txt` out of the repository.
