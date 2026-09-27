# Cider Terminal Lyrics 3.6.0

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

Run `cider-lyrics --config` to find your active settings. The bundled `config.example.ini` is a reference, not the automatically loaded file. Change your active config and save; settings reload after the file has remained unchanged for 200 ms and the next config check runs. Existing values are preserved. RGB values use one shared 0–255 range note instead of a comment before every channel; the active config is rewritten with that cleanup on startup using a checked temporary file and atomic replacement. An interrupted write leaves the prior config intact. During live reload, temporarily empty files are ignored and omitted keys retain their current values. Use `--init-config` to create default settings, `--probe` to check Cider connectivity, or `--terminal-size` to inspect the viewport.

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

The layout and renderer share glyph dimensions, wrapping and height calculations. Auto-fit searches readable intermediate sizes before falling back to normal text. Supported ASCII punctuation has block patterns; other characters, including accented or non-Latin text, use normal text without deleting letters. Combining accents, emoji modifiers, flags and common emoji joiner sequences remain together. Hard wraps retain each character. With `big_font_auto_fit=true`, the active lyric reduces its scale whenever the terminal changes size, including live resize. If the whole lyric cannot fit as readable blocks, it switches to wrapped normal text and pages through long lines. Set `big_font_auto_fit=false` to keep the exact configured block scale.

## Song changes and sync

The backend reads track/state information from `GET /api/v2/playback` and the current position from `GET /api/v2/playback/time`. A missing or invalid time response falls back to the combined response. When the two responses describe different durations, the clock and duration from the combined response stay together instead of combining two different songs.

Two consecutive matching track observations commit a song change. A single inconsistent ID cannot start a transition. Metadata identifying the same recording at a continuous position can absorb library/catalog ID aliases. A reset to the beginning of the same track is a seek; it does not increment the song generation. Brief clock/metadata disagreements protect the old position while track identity catches up.

Small clock corrections decay smoothly. Pauses and seeks re-anchor the clock. The local clock advances continuously during playing, including while a playback request is in flight. A failed request freezes at the predicted position without rewinding. Explicit pause freezes immediately; transient non-paused states can coast for at most 350 ms after the last playing observation when the same track still has time remaining. Connection loss shows a reconnecting indicator and the workers continue retrying.

Lyrics are bound to a track generation and a request epoch. A response started before a skip or a temporary identity change cannot become valid again when the pending flag clears. Payloads explicitly identifying a recently observed different track, or matching lyrics cached for another track, stay rejected. A payload whose ID matches the current playback ID can load immediately. Opaque library/catalog IDs are supported by requiring two consistent content observations. The last eight loaded tracks are cached for revisits. Timing improvements to the current lyric text update its word schedule without starting a song transition.

Empty results and errors are held through the initial settling period before showing a stable message. Stale content does not become acceptable merely because a timer expires. If Cider never supplies current lyrics, the app shows a waiting or error message and keeps retrying.

```ini
sync_poll_ms=50
sync_sample_point=response
sync_correction=1.0
sync_offset_ms=0
track_change_sync_seconds=1.6
```

Positive `sync_offset_ms` displays lyrics earlier. `sync_max_rtt_ms`, `sync_resync_on_state_change` and `playback_poll_ms` remain compatibility settings; observations are not rejected simply for exceeding the legacy RTT setting. The dedicated clock retains its own observation time. Each worker keeps one endpoint snapshot for its request sequence, and changing connection settings invalidates outstanding work and cached content.

The API requests are separate observations, not an atomic audio/metadata event stream. The app cannot know about a skip before Cider reports it, distinguish every seek from a delayed ID change, or prove the identity of an opaque, previously unseen lyric payload. Incorrect Cider state or provider timing can still limit synchronization. The app sends no playback commands to repair alignment.

## Song transitions

The previous viewport transitions into a centered “Loading lyrics…” message with three smoothly pulsing dots. Its label and dots share one centered layout, including narrow windows, and stay fixed as the dots animate. Once valid lyrics are ready, the same selected effect reveals the new viewport and removes the loading message. Old and new song frames are never mixed. During slow loading, the indicator continues using wall-clock time.

```ini
song_transition_style=match
song_transition_seconds=0.70
```

`match` uses `line_transition_style` for the whole window. The default line `burst` becomes a radial window explosion. Other choices are `none`, `fade`, `explode`, `grow`, `swipe_left`, `swipe_right`, `slide_left`, `slide_right`, `slide_up`, `slide_down`, `dissolve`, `ripple`, and `curtain`. The duration covers entrance to loading and reveal of the next song, with half for each. `none` switches immediately when valid content is ready.

The transition lifecycle is visible lyrics → outgoing cover → loading → incoming reveal → visible lyrics. At a natural ending, a fresh, advancing clock sample with a stable duration can start the cover in the final half-transition interval. This trigger is latched so small clock corrections cannot repeatedly start and cancel it. The lyric sync offset does not control song-ending detection.

A confirmed skip starts the cover on the next render frame. Confirmation does not pause the render loop, and covers use wall-clock time with a prompt ease-out start. Additional song changes during cover/loading retarget the destination without restarting the outgoing animation. A skip during reveal covers the currently displayed composite. Incoming lyrics cannot appear before the outgoing cover finishes.

The outgoing scene saves its lyric data, time, layer placement, effect and reveal progress. It reflows at the current window size, including a shrink followed by a grow. It is not rebuilt using the new track's clock. A genuine seek away from a pre-covered ending or a pause restores the old song smoothly; a stopped player remains covered with a stopped status rather than showing the first line again. Repeating the same track can reveal its cached lyrics after its clock restarts.

Paused playback displays “⏸ Paused” at the upper right. The lyric clock and lyric animations stay still, while the loading indicator and any already-running whole-window transition continue. Terminal autowrap is disabled during rendering to prevent bottom-right writes from scrolling the screen; it is restored on exit.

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
