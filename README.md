# Cider Terminal Lyrics

A lightweight terminal lyrics viewer for [Cider](https://cider.sh/) with smooth, synchronized animations.

## Features

- Synchronized letter-by-letter lyrics
- Large `3x5` and `5x7` terminal fonts
- Big-font punctuation and distinct Ä, Ö, and Å glyphs
- Layered duet and background vocals
- Customizable lyric and song-transition animations
- Automatic scaling when the terminal is resized
- Pause indicator and smooth track switching
- Live configuration reload
- Windows, Linux, and macOS support

## Requirements

- Cider running on the same computer
- CMake 3.16 or newer
- A C++17 compiler

## Build

### Windows

Run:

```bat
build.bat
```

Then launch:

```bat
build\Release\cider-lyrics.exe
```

Depending on your CMake generator, the executable may instead be located at `build\cider-lyrics.exe`.

### Linux and macOS

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
./build/cider-lyrics
```

## Setup

1. Start Cider.
2. Launch Cider Terminal Lyrics.
3. Approve the playback and lyrics permission request in Cider.
4. Play a song with lyrics.

The application communicates with Cider through its local API. Plain HTTP connections are restricted to loopback addresses for token safety.

## Configuration

Create the default configuration:

```sh
cider-lyrics --init-config
```

Print its location:

```sh
cider-lyrics --config
```

Settings reload while the program is running. See [`config.example.ini`](config.example.ini) for every option, including fonts, colors, animations, scaling, timing offsets, and terminal compatibility.

Useful settings:

```ini
letter_by_letter=true
big_font=true
big_font_style=5x7
big_font_scale=1
big_font_auto_fit=true
layer_transition_style=explode
song_transition_style=match
sync_offset_ms=0
terminal_mode=auto
```

If lyrics consistently appear early or late, adjust `sync_offset_ms`. Positive values display lyrics earlier; negative values display them later.

## Commands

| Command | Description |
|---|---|
| `--help` | Show command-line help |
| `--config` | Print the active config path |
| `--init-config` | Create the default config |
| `--probe` | Check Cider connectivity and permissions |
| `--terminal-size` | Print the detected terminal size |

