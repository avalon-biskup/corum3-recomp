<div align="center">

<img src="docs/banner.jpg" alt="Corum III: Chaotic Magic" width="100%">

# Corum III Recomp

**The 1999 action RPG, in English and in widescreen, as a native program.**<br>
Play *Corum III: Chaotic Magic* on a modern Mac, Windows or Linux PC. No emulator, no Windows 98, no CD in the drive.

![macOS 11+](https://img.shields.io/badge/macOS-11%2B%20·%20Apple%20silicon-1f6feb?style=flat-square&logo=apple)
![Windows](https://img.shields.io/badge/Windows-10%20and%2011%20·%2064--bit-0078d4?style=flat-square)
![Linux](https://img.shields.io/badge/Linux-Ubuntu%2026.04%20·%20x86--64-e95420?style=flat-square&logo=ubuntu&logoColor=white)
![Widescreen](https://img.shields.io/badge/widescreen-16%3A9%20and%2016%3A10-2ea043?style=flat-square)
![English](https://img.shields.io/badge/text-English-8957e5?style=flat-square)
[![GPL v3](https://img.shields.io/badge/licence-GPL%20v3-bd0000?style=flat-square)](LICENSE)

<a href="https://recomplauncher.com/game/corum3-recomp"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

[**Download**](../../releases/latest) · [Before and after](#-before-and-after) · [In English](#-in-english) · [The launcher](#%EF%B8%8F-the-launcher) · [Get started](#-get-started) · [How it works](#-how-it-works) · [Build it](#-build-it-yourself) · [Credits](#-built-on-the-work-of-others)

</div>

<br>

<p align="center">
  <img src="docs/town.jpg" alt="The town of Ray'radon, in widescreen" width="80%">
</p>

## ✨ At a glance

| | |
|---|---|
| 🖥️ **Real widescreen** | 16:9 and 16:10 show more of the world, with nothing stretched. The original 4:3 is one click away |
| 🇬🇧 **English text** | Made for the English version of the game: story, menus and items |
| ⚡ **A native program** | The game's own code, translated to C and compiled for your computer |
| 🎵 **Music without the CD** | The 36 tracks of the music disc play from files |
| 🎮 **Controllers** | Play with an Xbox, PlayStation, Switch or similar controller, plugged in at any time |
| 🗂️ **A simple launcher** | Asks for your game files once, checks them, then remembers your settings |
| 🍎🪟🐧 **macOS, Windows and Linux** | Nothing else to install |

## 🎨 Before and after

The same places in both: the original 4:3 view on the left, 16:9 on the right. The game draws more of its map, so you
see further on the sides. Characters and scenery keep their size and shape.

**The forest:** more trees and flowers around the scene

<p align="center">
  <img src="docs/forest-before.jpg" alt="Forest, before: 4:3" width="42%">
  <img src="docs/forest-after.jpg" alt="Forest, after: 16:9" width="56%">
</p>

**A street in Ray'radon:** the whole cart, the path and the next house come into view

<p align="center">
  <img src="docs/street-before.jpg" alt="Street, before: 4:3" width="42%">
  <img src="docs/street-after.jpg" alt="Street, after: 16:9" width="56%">
</p>

<p align="center"><sub>Movies and single-screen scenes stay in 4:3, between black bars.</sub></p>

## 🇬🇧 In English

Corum III came out in Korea in 1999. This project runs the **English version**, so the story, the menus and the items can be
read from the first scene.

<p align="center">
  <img src="docs/story-1.jpg" alt="The Dark Lords speak, in English" width="49%">
  <img src="docs/story-2.jpg" alt="Balos, in English" width="49%">
</p>

> [!IMPORTANT]
> The translation is part of the game files, not of this project. You need the release named
> **"Full-rip With an English Translation"**. The launcher checks the version and refuses any other.

## 🗂️ The launcher

<p align="center"><img src="docs/launcher.png" alt="The Linux launcher, on the first start" width="70%"></p>

| Setting | Choices |
|---|---|
| **Aspect ratio** | 4:3, 16:10 or 16:9 |
| **Mode** | Window or full screen (Alt+Enter switches while you play) |
| **Window size** | From 480 to 1440 lines |
| **Other screen shapes** | Black bars, or stretch the picture to fill the screen |
| **Pixels** | Sharp or smooth |
| **Whole-number scaling** | Every pixel the same size |
| **VSync** | Keeps the picture from tearing |
| **Controller** | Automatic (any controller), off, or one of those connected |
| **Buttons…** | Changes what each controller button does |

## 🚀 Get started

1. **Get the game.** Find "Full-rip With an English Translation" and extract the archive. This project contains no game files.
2. **[Download Corum III Recomp](../../releases/latest)** for your system, and open it.
   - **macOS:** extract the zip and open `Corum III.app`. If the Mac blocks it, allow it in System Settings > Privacy & Security.
   - **Windows:** extract the zip and open `Corum III.exe`. If Windows warns you, choose *More info*, then *Run anyway*.
   - **Linux:** make the AppImage executable, then open it.
3. **Import the game.** Click **Import game files…** and choose the game's folder, the one with `Corum3.exe`, `Data` and `Music`.
   It is copied once, and the original is never changed.
4. **Click Play.**

| Keyboard | Controller | Action |
|---|---|---|
| Arrows | Left stick or D-pad | Move |
| X | A | Attack, talk, confirm |
| Z | B | Go back in menus |
| Escape | Start | Menu |
| C, S | X, Y | Other actions |
| 1 to 5 | LB, RB, LT, RT, right stick click | Use a quick item |
| D | Back | Show or hide the status display |

To change the controller buttons, choose **Buttons…** in the launcher, click an action and press its new button. The stick and the D-pad always move.

Buttons are named as on an Xbox controller. On PlayStation, A, B, X and Y are Cross, Circle, Square and Triangle.

<details>
<summary><b>Where are my saves?</b></summary>
<br>

In the `userdata` folder, next to the imported game and the `corum3.log` file:

| System | Folder |
|---|---|
| macOS | `~/Library/Application Support/Corum III` |
| Windows | the program's own folder |
| Linux | `~/.local/share/Corum III` |

The English release comes with a saved game in the first slot. It isn't yours: you can save over it.

</details>

## 🔧 How it works

This is a **static recompilation**. A tool reads the 1999 Windows program once and turns its x86 instructions into C, which is
then compiled for each system. Around it, a small runtime stands in for Windows 98:

- **Graphics:** the game's DirectDraw calls end up on your screen through SDL.
- **Sound and music:** DirectSound effects are mixed here, and an emulated CD drive plays the music files.
- **Movies:** the original videos are decoded by FFmpeg.
- **Widescreen:** the camera, map, effects and interface are adjusted as the code is translated. The changes are listed in
  [patches.txt](patches.txt).

## 🛠️ Build it yourself

You need the game folder at `../CORUM3`, next to this one, and Python with `capstone`.

```sh
make translate    # turn the game's code into C
make app          # macOS
make windows      # Windows, from a Mac with mingw-w64
make linux-image && make linux    # Linux, in a Docker container
```

The details, tests and inner workings are in [docs/BUILDING.md](docs/BUILDING.md).

> [!NOTE]
> The translated code comes from the game itself. It is made on your computer, is not in this repository, and must not be shared.

## 🧱 Built on the work of others

| Project | What it does here |
|---|---|
| [SDL](https://libsdl.org) | Window, sound and keyboard, and the Linux launcher |
| [FFmpeg](https://ffmpeg.org) | Movies and music |
| [Capstone](https://www.capstone-engine.org) | Reads the game's instructions during translation |
| [Dear ImGui](https://github.com/ocornut/imgui), [stb_image](https://github.com/nothings/stb) and [Roboto](https://fonts.google.com/specimen/Roboto) | The Linux launcher |
| [AppImage runtime](https://github.com/AppImage/type2-runtime) | Makes the Linux version a single file |

The English translation is the work of others too, and comes with the game files.

**Made for this project:** the translator, the runtime, widescreen, the launchers and the packaging for the three systems.

## 📄 Licence

The code made for this project is under the [GNU General Public License, version 3](LICENSE): you may use, change and share it,
as long as what you share stays under the same licence, with its source.

It doesn't cover what belongs to others: the game, its translated code and its artwork, including the header picture and the icon,
and the libraries above, which keep their own licences.

---

<div align="center">
<sub>A fan project, not made or approved by Hicom Entertainment. Corum III and its artwork, including the pictures here, are © 1999 Hicom Entertainment.</sub>
</div>
