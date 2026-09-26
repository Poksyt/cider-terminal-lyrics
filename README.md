# Cider Terminal Lyrics 3.0

Terminal lyrics for Cider with word timing, overlapping vocal layers, configurable big fonts, and live configuration.

## Build and run

Windows: run `build.bat` with CMake and a C++17 compiler installed. Then run `build\Release\cider-lyrics.exe` (or `build\cider-lyrics.exe` for a single-configuration generator).

Linux/macOS:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
./build/cider-lyrics
```

Without CMake on Linux:

```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -pthread src/main.cpp -o cider-lyrics
./cider-lyrics
```

Start Cider before launching. `main.cpp` includes the backend and frontend implementation fragments. Keep all three files together in `src`. CMake compiles `main.cpp`; no headers or test files are needed or included.

- `src/main.cpp`: executable entry and implementation assembly.
- `src/backend.cpp`: Cider API, configuration, lyric parsing, playback clock and workers.
- `src/frontend.cpp`: terminal handling, fonts, animations and rendering.

## Configuration

Run `cider-lyrics --config` to find your active settings. The bundled `config.example.ini` is a reference, not the automatically loaded file. Change your active config and save; settings reload while the program runs. Existing values are preserved. Use `--init-config` to create default settings, `--probe` to check Cider connectivity, or `--terminal-size` to inspect the viewport.

Leave `apptoken` blank to request authorization in Cider, or supply a token with `playback` and `lyrics` scopes. No pause, play or seek commands are sent to repair synchronization.

## Fractional font scaling

The default font is a distinct 5-by-7 alphabet and digits. The classic 3-by-5 font is still selectable. For a smaller font:

```ini
big_font=true
big_font_style=5x7
big_font_scale=0.6
big_font_auto_fit=true
big_font_width_scale=0
big_font_height_scale=0
big_font_letter_spacing=1
big_font_line_gap=1
```

| Setting | Values and behavior |
| --- | --- |
| `big_font_style` | `5x7` or `3x5` |
| `big_font_scale` | Decimal scale from `0.1` to `3.0` |
| `big_font_auto_fit` | `true` adjusts the focus to the current viewport; `false` keeps the selected scale |
| `big_font_width_scale` | `0` inherits the main scale; otherwise `0.1–3.0` |
| `big_font_height_scale` | `0` inherits the main scale; otherwise `0.1–3.0` |
| `big_font_letter_spacing` | `0–4` cells before horizontal scaling |
| `big_font_line_gap` | `0–4` terminal rows |

If you previously set width and height to `1`, set them back to `0` for changes to `big_font_scale` to affect both dimensions. You can also set dimensions independently, for example width `0.7` and height `0.5`.

Integral sizes use solid blocks. Fractional sizes use Unicode Braille dot patterns with area sampling to preserve more glyph detail inside terminal cells. Glyph rasters are cached and rebuilt when the font or scales change. The terminal font must support Braille characters. Exact appearance depends on its dot spacing and cell proportions.

Terminal cells impose a minimum readable size. If a glyph would occupy fewer than two columns or two rows, or cannot fit the viewport, the focus switches to normal-size text. Values such as `0.1` are accepted but cannot produce readable letters smaller than a terminal character. Adjacent scale values may occupy the same number of cells while changing their dot pattern.

The layout and renderer share glyph dimensions, wrapping and height calculations. Hard wraps retain each character. With `big_font_auto_fit=true`, the active lyric reduces its scale whenever the terminal changes size, including live resize. If the whole lyric cannot fit as readable blocks, it switches to wrapped normal text and pages through long lines. Set `big_font_auto_fit=false` to keep the exact configured block scale.

## Song changes and sync

The backend reads track/state information from `GET /api/v2/playback` and obtains the clock position from `GET /api/v2/playback/time`, as documented in the supplied Cider API reference. If the time endpoint is unavailable or returns an invalid payload, the combined response is used as a fallback.

During the configurable track-change settling window, fresh clock observations replace the previous anchor directly. Lyric payload IDs are no longer compared to playback IDs: Cider can expose a library ID for playback and a catalog ID for the same lyric. Repeated identical running timestamps no longer reset the render clock every poll. Metadata-only track identity excludes duration, so a changing duration does not repeatedly reset the song. Playback pauses and stops still freeze the clock immediately when observed. The lyric worker uses the latest duration when normalizing a fetched lyric payload.

```ini
sync_poll_ms=50
sync_sample_point=response
sync_correction=1.0
sync_offset_ms=0
track_change_sync_seconds=1.6
```

The renderer advances between samples and accepts slow responses. `sync_max_rtt_ms` remains a legacy compatibility setting; it does not reject clock observations. `sync_resync_on_state_change` is retained for compatibility; state changes always re-anchor. A known constant lyric-provider offset can be adjusted with `sync_offset_ms`; positive values display lyrics earlier.

If both Cider endpoints report stale time or an incorrect state, or the lyric provider supplies inaccurate timestamps, exact audio alignment cannot be inferred by the client. The program does not control playback to work around that condition.

## Song transitions

When the track changes, the entire previous viewport animates out. The display stays quiet while new lyrics load; the new viewport animates in after lyrics arrive. The transition uses wall-clock time, so delayed lyric fetching does not consume the entrance animation. A second skip during an unfinished transition starts again from the currently displayed frame. The animation also adapts if the terminal is resized.

```ini
song_transition_style=match
song_transition_seconds=0.70
```

`match` (the default) uses `line_transition_style` for the whole window. With the default `line_transition_style=burst`, it becomes an explosion across the viewport. You can instead choose `none`, `fade`, `explode`, `grow`, `swipe_left`, `swipe_right`, `slide_left`, `slide_right`, `slide_up`, `slide_down`, `dissolve`, `ripple`, or `curtain`. The duration covers both exit and entrance; each takes half. The active lyrics continue to use their own existing animation. Live config reload applies to the next transition.

## Whole-window song transitions

On a confirmed skip or automatic song change, a cover effect hides the old viewport completely. At the end of a track, it starts covering during the last half of the configured transition duration. If Cider resets the playback clock before the cover finishes, the old frame is hidden immediately so its first lyric line cannot flash at the top. The display stays covered while new lyrics load, showing an animated “Loading lyrics” message with moving dots, then uncovers the new frame. The two song frames are never drawn together. A temporary old lyric response from Cider's warm cache is held for up to two seconds while fresh lyrics arrive. A brief fetch error on the same track keeps the lyrics already shown. If loading returns a persistent error, the message appears after a short delay.

```ini
song_transition_style=match
song_transition_seconds=0.70
```

`match` uses `line_transition_style` across the entire window. The default line `burst` becomes a window explosion. You can select `none`, `fade`, `explode`, `grow`, `swipe_left`, `swipe_right`, `slide_left`, `slide_right`, `slide_up`, `slide_down`, `dissolve`, `ripple`, or `curtain` independently. The time setting covers cover and uncover together. `fade` dims to a clear screen and brightens the new lyrics; directional styles cover cells in a sweep, and `explode` uses a radial mask. Lyric glyphs stay in their cells during the cover, avoiding scattered remnants. If lyric loading is slow, uncover waits and still plays at full length when the new content is ready. One transient empty track response or a single inconsistent new metadata observation does not trigger an animation. Repeated skips and terminal resize during a transition are supported. Animations require an ANSI capable terminal.

## Layer animation

```ini
multilayer_lyrics=true
layer_transition_style=explode
layer_transition_seconds=0.42
layer_explode_columns=12
layer_explode_rows=2
layer_fade_seconds=0.16
```

Layer styles: `none`, `explode`, `grow`, `dissolve`, `slide_left`, `slide_right`, `slide_up`, `slide_down`, `wave`, `burst`, `swipe_left`, `swipe_right`, `ripple`, `curtain`. The main lyric uses the independent `line_transition_style` setting. Both follow the playback clock.
