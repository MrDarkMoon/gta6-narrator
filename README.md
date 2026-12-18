# GTA 6 Narrator

Makes GTA 6's own **Screen Narration** read the phone, for the Xbox build running under
[VODKA](https://github.com/skuza-oss/vodka). An accessibility mod for people who can't easily read the text.

| | Without the mod | With it |
|---|---|---|
| Phone messages | highlighting a bubble reads nothing | sender, then the message |
| Social media | posts and comments are silent | username, caption, location; comments; button labels |
| Voice on Linux | VODKA gives the game silence | menus, phone and posts are spoken with Piper |

You need your own copy of the game. No game files are in this repository.

**Tested on one PC only:** Linux (Bazzite), VODKA 0.7.7, NVIDIA, Series S profile, game build 1.0.2.1, English.
Not tested on Windows. Keep a backup of your saves.

## Install

1. Make a mods folder and put `gta6-narrator.asi` in it.
2. Start VODKA with the environment variable `LARP_MODS_DIR` set to that folder.
3. Turn on **Screen Narration** in the game's audio settings.

That gives you the menus and message bubbles. The two steps below add the voice and social media.

### Voice (Linux)

```
pip install piper-tts
python3 -m piper.download_voices en_US-ryan-medium
python3 linux/speak.py <mods folder>/speech.txt en_US-ryan-medium.onnx
```

Leave it running while you play. It needs `aplay` (alsa-utils).

If your VODKA build can already speak, such as one with
[#3744](https://github.com/skuza-oss/vodka/pull/3744) on Windows, put an empty file called `no-speech` in the mods
folder. The mod then only fixes the message bubbles. (Not tested with that build.)

### Social media

This builds a changed copy of `data.rpf` (about 480 MB) from your own game. The game folder is only read.

1. Get [vicerpf](https://github.com/0x000NULL/vicerpf) and put `vicerpf_mods.dll` from
   [vicerpf-modloader](https://github.com/0x000NULL/vicerpf-modloader) in the mods folder.
2. Run `python3 tools/make_layouts.py <vicerpf> <game folder> <mods folder>`

The mod loader turns off the game's archive signature check in memory, because the archive is rebuilt.

## Turn it off

Take the files out of the mods folder, or put one of these empty files in it:

- `no-bubble-fix`: leaves the message bubbles alone
- `no-speech`: leaves VODKA's own voice alone

`debug.txt` in the mods folder says whether each part was installed. On an unknown game or VODKA version the mod
changes nothing.

## How it works

- **Bubbles:** the game's layout says to read `STACK_MessageContentHost_Kid0`, but the game's lookup never finds that
  name. It falls back to the whole bubble, which has no text. The mod hooks the function that picks what to read and
  finds the text box itself. It checks the game's code first.
- **Social media:** posts, comments and buttons have no narration in the layouts. `make_layouts.py` adds the same
  "read this when focused" block the game uses elsewhere.
- **Voice:** the game hands its text to the Xbox speech engine, and VODKA 0.7.7 answers with silence. The mod writes
  that text to `speech.txt`, and `speak.py` reads it out. Button hints such as "B, Back" are skipped, because they cut
  off the real text.

## Build

```
x86_64-w64-mingw32-gcc -O2 -Wall -Wextra -shared -s -static-libgcc -o gta6-narrator.asi src/narrator.c -lpsapi
```

`tools/selftest.c` checks the mod against stand-in code under Wine. `tools/find_table.py <vodka.exe>` checks whether a
VODKA build is supported.

## Credits

- [VODKA](https://github.com/skuza-oss/vodka) and LarpCity: the runtime and its mod loading
- [vicerpf and vicerpf-modloader](https://github.com/0x000NULL) by 0x000NULL: reading and loading game archives
- OpenVI-CE: the names database vicerpf uses
- [Piper](https://github.com/OHF-Voice/piper1-gpl): the voice

Written with Claude Code (AI). MIT licence. Not connected to Rockstar Games or Take-Two.
