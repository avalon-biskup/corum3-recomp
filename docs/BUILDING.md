# Building and inner workings

Back to the [README](../README.md). Commands run from the top folder of the project.

`tools/analyze.py` finds the code in Corum3.exe, `tools/recomp.py` turns it into C in `generated/`,
and `runtime/` supplies guest memory, dispatch and Windows API replacements.

    make translate   # regenerate C from ../CORUM3/Corum3.exe (needs the Python capstone package)
    make -j10        # build build/corum3
    make app         # builds $GAMES/RECOMP/Corum III/Corum III.app (icon from assets/icon.png)
    make run         # RC_VERBOSE=1 logs files, 2 logs every API call
    make launcher-test  # import, saves and settings of the Mac launcher
    make test        # compare translated instructions with x86 (needs Rosetta)

- After a fresh clone, put the game folder at `../CORUM3` and run `make translate` first: `generated/` is not in git.
- Finished builds go under `$GAMES` (default `build/out`); set `GAMES = /some/folder` in `local.mk`.
- `generated/` is derived from the game's code: do not share it. `tools/` and `runtime/` contain none.
- The game folder is only read. Files the game writes go to ../userdata (or $CORUM_USER).
- "missed code target X": add X to extra.txt, then `make translate`.

The app runs on macOS 11 or later (Apple Silicon) with nothing to install: SDL2 2.32.10 and a trimmed FFmpeg 9.1
(only the AVI/OGG formats the game uses) built for macOS 11 are in `mac/` and are copied into the app. Alt+Enter toggles full screen.

Runtime files: `main.c` memory and dispatch, `win32.c` files/memory/INI, `user.c` window, keyboard and messages,
`pad.c` controllers, `ddraw.c` graphics, `movie.c` movie playback. `sound.c` mixes DirectSound effects
and the CD music (read from `CORUM3/Music/trackNN.ogg` through an emulated CD drive). Saves and settings go to `../userdata`.

Default keys (the game's own): arrows move, X attacks, Escape opens the menu, Return confirms; Z, C, S, V are other actions.

Controllers press the game's keys (the table is in `runtime/pad.c`). The `controller` setting is 0 for any, -1 for none, or the maker and model as one
number. The `pad_` settings give each action its button: SDL's button number, or 30 and 31 for the triggers. `corum3 --controllers` prints the connected ones, now and after each change, for the Mac and Windows launchers; the Linux launcher asks SDL itself.
After a `+` on its input it also prints the buttons pressed, for the Buttons window (`RC_PAD_PRESS=a` presses one of the made-up controller's).
`RC_PAD=NAME,VENDOR,PRODUCT` (hex) plugs in a made-up controller, pressed with `pad a 200` or `pad leftx+ 500` lines in the `RC_CTL` file.
`CORUM_LAUNCHER_PAD=NAME` does the same for the Linux launcher's list. `CORUM_LAUNCHER_BUTTONS` opens the Buttons window by itself on Windows and Linux; on Linux its value
is the button to press (SDL3's number).

Test aids (environment): `RC_SHOTS=dir` with `RC_SHOT_MS=n` saves frames, `RC_KEYS="3000:Escape,6000:Return"` presses keys,
`RC_QUIT_MS` / `RC_CLOSE_MS` end the run, `SDL_VIDEODRIVER=dummy` hides the window, `SDL_AUDIODRIVER=dummy` mutes it,
`RC_WAV=file` records the mixed sound (raw 44.1 kHz 16-bit stereo), `RC_AUDIO_STATS=1` prints levels at exit, and
`RC_CTL=file` runs commands appended to that file while the game plays (see `control` in `runtime/user.c`).

Launcher (`launcher/mac` SwiftUI, `launcher/win` Win32, `launcher/linux` SDL3 + Dear ImGui): a separate program that asks for the game files on
the first launch, copies them, edits the settings and starts the game. It accepts only the Corum3.exe the code was translated from (SHA-1 in each launcher).
Game copy, saves and log: `~/Library/Application Support/Corum III` (`$CORUM_DATA` overrides), `~/.local/share/Corum III`, or the program's folder on Windows.
Settings are `key=number` lines in `userdata/settings.txt`, read by `read_settings` in `runtime/user.c`: `width` (640, 768, 848), `window` (height),
`fullscreen`, `stretch`, `smooth`, `whole`, `vsync`, `controller`. `RC_WIDE=640|768|848` overrides the width. `CORUM_LAUNCHER_IMPORT=folder` (Windows, Linux) imports at start, for tests.
RecompLauncher: `recomplauncher.json` describes the game to it (setup, settings, saves), and each package holds a copy. It starts the launcher with
`--play --game=folder`, which checks the game and starts it without the window, or stops with exit code 20 (no game files) or 21 (another version).
When `RECOMPLAUNCHER_DATA` is set, everything the game writes goes there. `make release` puts the three downloads in `build/release`.
`patches.txt` lists the changes made to the game while translating, `runtime/wide.c` handles the camera, black bars and HUD.

Windows: `make windows` cross-compiles and writes `$GAMES/RECOMP_WINDOWS/Corum III for Windows.zip` (needs Homebrew `mingw-w64`; Windows SDL2 and FFmpeg files are in `win/`).
`win/ffmpeg` is FFmpeg 9.1 with only the game's formats (4 MB instead of 124 MB), built with mingw-w64 from the official source:
`configure --prefix=/ffmpeg --enable-cross-compile --cross-prefix=x86_64-w64-mingw32- --arch=x86_64 --target-os=mingw32 --disable-x86asm
--enable-shared --disable-static --disable-programs --disable-doc --disable-network --disable-autodetect --disable-everything --disable-avdevice
--disable-avfilter --enable-demuxer=avi,ogg --enable-decoder=indeo5,msrle,msvideo1,pcm_s16le,pcm_u8,vorbis --enable-protocol=file --enable-swscale
--enable-swresample --extra-ldflags=-static-libgcc --extra-libs="-Wl,-Bstatic -lwinpthread -Wl,-Bdynamic"` (the last option avoids needing libwinpthread-1.dll).
There the program logs to `corum3.log` next to itself. Windows-only code: `#ifdef _WIN32` in `main.c`, `win32.c`, `user.c`, and `start_win.c`.

Linux: `make linux-image` (once), then `make linux`, builds `$GAMES/RECOMP_LINUX/Corum_III-x86_64.AppImage` in a Docker container (`linux/`).
It is built on Ubuntu 22.04 and made for Ubuntu 26.04; SDL2 and the trimmed FFmpeg are inside, and SDL finds the desktop's own display and sound
libraries at run time. The launcher is the AppImage's `AppRun`; with `--play` the game starts at once. The Docker machine must be able to write to
this folder and run x86-64 programs, for example: `colima start corum --vm-type vz --vz-rosetta --mount-type virtiofs --mount "$PWD":w`.
Linux-only code: `start_linux.c` and the `__linux__` parts of `main.c` and `user.c`.
