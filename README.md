# Cider Terminal Lyrics v2.4

## v2.4 larger inactive lyrics + vertical scale morph

- Gray previous/upcoming lyrics are easier to read by default: they can be bold and use configurable extra letter spacing without changing terminal font settings.
- `slide_up` and `slide_down` now morph from the small inactive gray lyric into the large white focus lyric instead of moving an already-full-size block.
- The vertical morph uses fractional-cell interpolation and the existing motion-blur path, so the text grows and slides at the same time.
- All new settings are live-reloadable.

Recommended defaults:

```ini
# (true,false; makes inactive gray lyrics heavier/easier to read)
context_bold=true

# (0-3 terminal cells; 1 makes inactive lyrics slightly larger/wider)
context_letter_spacing=1

# (true,false; only slide_up/slide_down)
vertical_slide_morph=true

# (0.15-0.95)
vertical_slide_start_scale=0.38

# (0.05-1.0)
vertical_slide_source_alpha=0.82

# (0-8 rows)
vertical_slide_source_gap=1
```

For the new effect, try:

```ini
line_transition_style=slide_up
line_transition_seconds=0.42
line_transition_easing=ease_in_out_cubic
transition_motion_blur=true
vertical_slide_morph=true
```

Cross-platform C++17 terminal lyrics for Cider on Windows, macOS and Linux.

## Transition and sync options

### More line-switch animations

`line_transition_style` now changes the actual incoming focus lyric, not only decoration around it.

```ini
# (none,burst,wave,grow,swipe_left,swipe_right,slide_left,slide_right,slide_up,slide_down,dissolve,ripple,curtain)
line_transition_style=grow

# (0.08-1.5 seconds)
line_transition_seconds=0.34

# (linear,smoothstep,smootherstep,ease_out_cubic,ease_in_out_cubic,ease_out_quint)
line_transition_easing=ease_in_out_cubic

# (0.0-12.0 terminal cells; 0 = hard edge)
transition_soft_edge_cells=2.5

# (true,false)
transition_motion_blur=true
```

Available styles:

- `grow` — expands the new lyric outward from its center.
- `swipe_left` — reveals it from left to right.
- `swipe_right` — reveals it from right to left.
- `slide_left` — slides the whole lyric in from the right.
- `slide_right` — slides the whole lyric in from the left.
- `slide_up` — slides it upward into the fixed center position.
- `slide_down` — slides it downward into the fixed center position.
- `dissolve` — stable randomized cells appear progressively.
- `ripple` — expands outward radially from the center.
- `curtain` — opens from the middle toward both sides.
- `burst` — the existing radial particle burst.
- `wave` — the existing particle wave.
- `none` — no line-change effect.

The large active lyric remains vertically anchored in the center after the transition finishes. The reveal styles also work with the normal-size active vocal renderer.

### Pause/resume and long-run sync

Playback timing is now anchored directly to Cider's newest playback observation instead of averaging historical phase samples. This is especially important around pause/resume: a paused/stopped state is treated as an exact frozen media-time anchor, and resume/seek/track changes re-anchor immediately instead of inheriting the old running clock.

Recommended settings:

```ini
# (30-1000 milliseconds; 50 recommended for pause/resume accuracy)
sync_poll_ms=50

# (0-80 milliseconds)
sync_deadzone_ms=2

# (0.10-1.0)
sync_correction=1.0

# (response,midpoint; response is recommended for Cider)
sync_sample_point=response

# (true,false)
sync_resync_on_state_change=true

# (-3000..3000 milliseconds; positive = lyrics earlier)
sync_offset_ms=0
```

If you previously experimented with `sync_offset_ms`, set it back to `0` first when testing v2.2. A non-zero offset is intentionally preserved during config upgrades.

The renderer still extrapolates between 50 ms observations for smooth 60 FPS motion, but that extrapolation stops immediately once Cider reports `paused` or `stopped`, so time cannot continue running underneath a paused song.

### Live configuration

The config file is still live-reloaded. Change an animation, color, timing value, context layout, transparency option, or other setting and save the file; the running program picks it up automatically.

Every generated option includes an accepted-value/range comment, for example:

```ini
# (true,false)
bold_text=true

# (packed,spread)
context_layout=packed

# (none,burst,wave,grow,swipe_left,swipe_right,slide_left,slide_right,slide_up,slide_down,dissolve,ripple,curtain)
line_transition_style=grow
```

## Existing features

- 60 FPS framebuffer diff renderer.
- Large centered 3x5 active lyric.
- Word-timed character animation with line-timed fallback.
- Multiple simultaneous duet/background vocals with stable lanes.
- Active lyric locked to the vertical center.
- Automatic previous/future context based on terminal height.
- Packed context lines by default.
- Bouncing waiting dots and instrumental-gap explosion.
- Live terminal resize handling.
- Live `config.ini` reload.
- Separate RGB colors for focus, context, concurrent vocals, background vocals, waiting animation, transitions and status text.
- Terminal default-background passthrough for Windows Terminal acrylic/transparency and other terminal transparency effects.
- Oversized punctuation filtering for the block-font focus lyric.

## Build on Windows

Run:

```bat
build.bat
```

The executable is normally in one of these locations:

```text
build\Release\cider-lyrics.exe
build\cider-lyrics.exe
```

## Build on Linux / macOS

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

## Config location

```text
cider-lyrics --config
```

Typical locations:

- Windows: `%APPDATA%\CiderTerminalLyrics\config.ini`
- macOS: `~/Library/Application Support/CiderTerminalLyrics/config.ini`
- Linux: `$XDG_CONFIG_HOME/cider-terminal-lyrics/config.ini` or `~/.config/cider-terminal-lyrics/config.ini`

The program rewrites recognized settings into the fully documented current format when it starts.

## Suggested animation presets

Smooth center growth:

```ini
line_transition_style=grow
line_transition_seconds=0.30
```

Fast swipe:

```ini
line_transition_style=swipe_left
line_transition_seconds=0.22
```

Soft slide:

```ini
line_transition_style=slide_left
line_transition_seconds=0.32
line_transition_columns=20
```

Cinematic dissolve:

```ini
line_transition_style=dissolve
line_transition_seconds=0.42
```

## Token

The Cider token needs `playback` and `lyrics` scopes:

```ini
apptoken=YOUR_TOKEN_HERE
auto_authorize=false
```

Or leave `apptoken` blank and use `auto_authorize=true`.

## Diagnostics

```text
cider-lyrics --probe
cider-lyrics --terminal-size
cider-lyrics --self-test
```
