# Virtual Revival Boy

A low-latency Virtual Boy emulator for Android, made mainly for **Nintendo's official Virtual Boy viewers for Nintendo Switch 2 / Nintendo Switch** (the standard one and the Cardboard Model), with a phone in place of the console.

You can move, resize and correct each eye's picture with the controller while the game is running. No Cardboard profile or QR code needed.

![The two pictures, one per eye, as the phone shows them](docs/game.png)

> **This is a derivative work.** The emulation comes from [Beetle VB](https://github.com/libretro/beetle-vb-libretro), the libretro version of [Mednafen](https://mednafen.github.io/)'s Virtual Boy module. The Android app, the stereo renderer, the in-viewer menus and the latency work are new. See [Based on](#based-on).

**Status:** early version. The engine has been tested on a PC with homebrew games. Reports from real phones and viewers are welcome.

## Features

- **Made for the official viewers.** Picture positions are in real millimetres, so the same setup carries over to another phone with little change. Other phone viewers can be adjusted the same way.
- **Live adjustment** of position, size and lens correction, with four profiles to compare.
- **Low latency:** run-ahead, instant response to button presses, direct controller input, low-latency audio and the fastest refresh rate the screen offers.
- **Everything in the viewer:** change game, save and load states, and change settings with the controller.
- **Nintendo Switch Pro and Xbox controllers**, with button remapping.
- **English and Spanish**, following the phone's language.

## Install

You need a 64-bit phone with Android 8 or later and a controller.

1. Open **Releases** on the phone, download the `.apk` and open it.
2. Set the screen to its highest refresh rate (on Samsung: Settings > Display > Motion smoothness) and turn off power saving.
3. Pair the controller over Bluetooth. Its name appears at the top of the app.
4. Tap **Choose folder** and pick the folder with your games (`.vb` or `.zip`). No games are included.
5. Tap **Adjust viewer** and put the phone in the viewer.

## Adjusting the picture

Press **both sticks together** at any time. The game keeps running behind the panel.

![Adjustment mode over a running game](docs/adjust.png)

*Captured on a PC without a graphics card. The times on a phone will be different.*

| Control | Action |
|---|---|
| Left / right stick | Move that eye's picture. Tilt further to go faster |
| X | Mirror: one stick moves both pictures apart or together |
| ZL / ZR | Size |
| D-pad up / down | Lens correction |
| D-pad left / right | Run-ahead |
| L / R | Profile |
| + | Test pattern or game |
| – | Pause or resume |
| Y | Factory values |
| A / B | Save / cancel |

To start, use the test pattern with mirror on. Close one eye, then the other, and place each cross in the centre of its lens. With both eyes open you should see a single cross without straining.

## Controls

| Nintendo controller | Virtual Boy |
|---|---|
| D-pad or left stick | Left D-pad |
| Right stick | Right D-pad |
| A, B | A, B |
| L or ZL, R or ZR | L, R |
| + / – | Start / Select |
| **– and + together** | Open the menu |

If a button is wrong or does nothing, change it in **Buttons**.

![In-viewer menu](docs/menu.png)

## Latency

- **Run-ahead** computes frames in advance and shows the result early. Each step removes about 20 ms of the game's own delay. The default is 1. If animations skip, lower it. If everything looks right, try 2.
- **Instant response** redoes the current frame when you press a button halfway through it, instead of waiting for the next one. It needs a screen of about 100 Hz or more.
- **Pad→image**, in the adjustment panel, is the time from Android receiving a press to the picture being sent to the screen. It leaves out the delay of the controller and of the screen itself.
- Bluetooth headphones add a lot of audio delay. Use wired ones or the speaker.
- If the controller stutters, try turning off 2.4 GHz Wi-Fi, which shares its band with Bluetooth.

## Build

Every push to `main` builds an APK on GitHub Actions and publishes it under **Releases**. To build it yourself, open the project in Android Studio or run `sh gradlew assembleRelease`.

Saves, states and settings are in `Android/data/io.github.virtualrevivalboy/files` on the phone. Uninstalling the app deletes them.

`app/virtualrevivalboy.keystore` is a public test key, so that each build installs over the last one. Use your own private key if you distribute the app.

## Based on

| Project | Used for |
|---|---|
| [Beetle VB](https://github.com/libretro/beetle-vb-libretro) (libretro), commit `3d8052c` | The whole emulation core, in `app/src/main/cpp/beetle-vb` |
| [Mednafen](https://mednafen.github.io/) | The emulator Beetle VB derives from |
| Reality Boy, by David Tucker | V810 processor emulation |
| Blip_Buffer, by Shay Green | Sound synthesis |
| SoftFloat, by John R. Hauser | Floating-point arithmetic |
| DejaVu Sans Mono | In-viewer text |

The core has one change, at the end of `libretro.cpp`: it can also save the state of the sound output, so that run-ahead does not alter the audio.

The screenshots show the homebrew games *VUEngine Platformer Demo* by KR155E and *Elevated Speed* by PizzaRollsRoyce. They are not included.

## License

GPL 2.0 or later, like the core it is based on. See [COPYING](COPYING). Some parts of the core carry their own license, stated in each file.

This project is not affiliated with or endorsed by Nintendo. Virtual Boy and Nintendo Switch are trademarks of Nintendo. Do not upload commercial games to this repository.
