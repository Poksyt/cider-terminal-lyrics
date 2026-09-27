# Cider Terminal Lyrics 3.4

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

Run `cider-lyrics --config` to find your active settings. The bundled `config.example.ini` is a reference, not the automatically loaded file. Change your active config and save; settings reload while the program runs. Existing values are preserved. RGB values use one shared 0–255 range note instead of a comment before every channel; the active config is rewritten with that cleanup on startup. Use `--init-config` to create default settings, `--probe` to check Cider connectivity, or `--terminal-size` to inspect the viewport.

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

New tracks, seeks, and pause/resume events re-anchor the clock. Small timing corrections decay smoothly between observations without stepping animations backward. Repeated running timestamps do not reset the render clock every poll, and the original sample time is retained if the dedicated time request fails. The track-change window controls fast polling. Lyric payload IDs are never compared to playback IDs: Cider can expose library and catalog IDs for the same song. Metadata-only identity excludes duration.

The backend holds the prior transport clock when a playback reset arrives before Cider updates the track ID. It confirms changed metadata before replacing the song. This covers skips from anywhere in a song as well as natural track endings. A clock reset at the end of the track is held while metadata catches up; a confirmed repeat reuses the existing lyrics. An unchanged response for the immediately previous song stays rejected instead of becoming acceptable after a timeout. Reused lyric IDs do not block different lyric content, and entries from earlier tracks are not a permanent rejection list. Confirmed metadata identifying the same recording can retain its lyrics across changing playback IDs. Empty successful lyric responses show “No lyrics available” instead of an endless loading message. Requests for a skipped track are cancelled while waiting for a response, and responses that arrive before their track metadata trigger fast retries. The last eight loaded tracks are cached so revisiting them can use their existing lyrics immediately.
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

The previous viewport transitions into a centered “Loading lyrics…” message with three smoothly pulsing dots. Its label and dots share one centered layout, including narrow windows, and stay fixed as the dots animate. Once valid lyrics are ready, the same selected effect reveals the new viewport and removes the loading message. Old and new song frames are never mixed. During slow loading, the indicator continues using wall-clock time.

```ini
song_transition_style=match
song_transition_seconds=0.70
```

`match` uses `line_transition_style` for the whole window. The default line `burst` becomes a radial window explosion. Other choices are `none`, `fade`, `explode`, `grow`, `swipe_left`, `swipe_right`, `slide_left`, `slide_right`, `slide_up`, `slide_down`, `dissolve`, `ripple`, and `curtain`. The duration covers entrance to loading and reveal of the next song, with half for each. `none` switches immediately when valid content is ready.

At a natural song ending, cover starts during the final half of the transition duration, adjusted for playback rate. It uses the transport clock independently of the lyric sync offset. A seek away from the end cancels the wait for another track. Manual skips use the same cover, loading, and reveal sequence as automatic song changes. A skip while paused keeps the lyrics covered until the new track is confirmed and its lyrics arrive. Paused playback shows “⏸ Paused” at the upper right, keeps the lyric clock and line animations still, and redraws the saved lyric at the correct position if pausing or seeking cancels an end-of-track cover. A skip that resets playback time before its song ID changes holds the last visible lyric until Cider confirms the new track. The old frame then animates into the loading message, and the new lyrics reveal only after they are ready; the old song cannot jump to its first line during this handoff. An unconfirmed metadata change briefly holds the last frame; a single inconsistent response cannot start a window animation. Repeated skips while already covered keep the existing cover instead of restarting it. Held frames and outgoing lyrics reflow from their saved lyric data when resized instead of cropping a saved screen. Windows viewport detection queries the output console handle first and opens a fresh fallback handle if necessary. Resizing is supported throughout, and style or duration changes apply to the next transition. Whole-window transitions and the loading indicator retain the configured frame rate while playback is paused. A confirmed track-ID change starts the outgoing animation on the first observation while the backend confirms the switch; same-track clock resets are treated as seeks and do not start song transitions.

Main-line and layered animations follow the playback clock. Short lines limit entrance duration so the effect finishes while the line is still active. Layer entrances and exits use the same bounded fade duration. Particle movement follows the selected easing, and overlapping wide Unicode characters clear their old continuation cells. Opaque-background fades blend toward the configured background color. Animations require an ANSI-capable terminal.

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