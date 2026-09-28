# Cider Terminal Lyrics 3.7.0

Cider lyrics with synchronized letter reveals, configurable large fonts, layered vocal animations, whole-window song transitions, and pause indication.

## Build and run

On Windows, install CMake and a C++17 compiler, then run `build.bat`. Launch the executable printed by the script, normally `build\Release\cider-lyrics.exe`.

On Linux/macOS:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 2
./build/cider-lyrics
```

The build compiles `main.cpp`, `backend.cpp`, and `frontend.cpp` separately. Backend exposes a guarded declarations-only section consumed by frontend; its implementation is linked once. This preserves the requested three-CPP layout without shipping headers. Main handles fatal errors after frontend/worker cleanup.

The included build workflow configures GCC, Clang, and MSVC warning checks when this project is placed in a GitHub repository. That workflow was not executed during this update.

## Connect

Run Cider locally. New authorization requests ask for playback and lyrics scopes and verify both before saving a token. Plain HTTP is now restricted to `localhost`, numeric `127.x.x.x`, and `::1`. Remote Cider requires a secure tunnel exposed on a local loopback port; arbitrary remote plaintext endpoints are refused before token transmission. No DNS resolver is used.

`--probe` checks reachability, playback access, and lyrics access, returning nonzero on failure. Cold lyric requests allow up to 60 seconds and remain cancellable. Network/server failures use bounded retry backoff. Stable playback uses adaptive polling while the local clock keeps moving; song changes temporarily use faster polling. Authentication and protocol errors are reported separately.

## Configuration

Use `--config` to find the per-user config and `--init-config` to create it explicitly. `config.example.ini` documents defaults and allowed options. No credential file is silently placed in the current directory if a per-user path cannot be determined.

Existing files are never normalized on startup. Comments, unknown future keys, and formatting survive token updates. Token writes use a cross-process lock, compare the previous token, write an exclusive temporary file, and atomically replace the original. POSIX files are created with mode 0600 and synchronized before/after replacement. Conflicting or failed saves are reported.

Invalid known settings reject startup or the live-reload snapshot, with path, line, key and reason. Token values are redacted in diagnostics. Unknown keys are preserved for forward compatibility. Save by atomic replacement where possible; otherwise finish the complete file with a newline. Reload checks both size and modification time, waits for stability, and validates the entire snapshot. A syntactically valid partial file cannot be distinguished reliably from an intentional small edit: atomic replacement remains the recommended workflow.

`lock_focus_center=false` positions focus after the available history. `max_active_layers=0` means up to physical screen capacity when auto-fit is disabled. `resize_poll_ms` controls viewport sampling. Viewports are bounded to 512 columns by 256 rows.

`terminal_mode=auto` uses conservative color support detection. Choose `truecolor` for a known modern terminal, `basic` for ANSI 16-color without alternate-screen or synchronized-output sequences, or `plain` to disable ANSI. Changing this setting requires restart. Existing alternate-screen and synchronized-output preferences remain available in truecolor mode.