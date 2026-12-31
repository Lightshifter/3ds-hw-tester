# 3DS HW Tester - Lightshifter

[![QR code for FBI Remote Install](qr/fbi-cia.png)](https://github.com/Lightshifter/3ds-hw-tester/releases/download/v1.0/Lightshifter-3DS-HW-Tester-v1.0.cia)

**Install on your 3DS:** in FBI choose *Remote Install*, then *Scan QR Code*, and scan the code above. Or download [Lightshifter-3DS-HW-Tester-v1.0.cia](https://github.com/Lightshifter/3ds-hw-tester/releases/download/v1.0/Lightshifter-3DS-HW-Tester-v1.0.cia) from the [v1.0 release](https://github.com/Lightshifter/3ds-hw-tester/releases/tag/v1.0) and install it with FBI.

Hardware diagnostics for the New Nintendo 3DS: buttons, Circle Pad, C-Stick, touchscreen, motion sensors, screen colours and audio.

- **Version:** 1.0
- **Title ID:** `000400000F3B7700`
- **Console:** New Nintendo 3DS only. Confirmed working on a New Nintendo 3DS XL.
- **Author:** Lightshifter
- **License:** MIT

## Setup

No setup is needed. The audio check needs sdmc:/3ds/dspfirm.cdc (dumped with DSP1); if it is missing, the app tells you.

## Screenshots

![3DS HW Tester](screenshots/screenshot.png)

Screenshots are rendered from the app with sample data.

---

Standalone hardware diagnostics for the New Nintendo 3DS.

- Install `3DS-HW-Tester.cia` with FBI, or launch `3DS-HW-Tester.3dsx` from the Homebrew Launcher.
- Title ID: `000400000F3B7700`
- Product code: `CTR-P-HWT3`

## Build and verify

```sh
make clean
make
python3 verify_cia.py
make screenshots-host
```

`make screenshots-host` renders the screens on a computer with simulated readings.

## Controls

Switch checks using the tabs at the bottom of the touchscreen.

- **Buttons:** Press buttons and move both sticks. Buttons you have pressed remain marked until you tap RESET.
- **Touch:** Draw across the entire bottom screen. Y clears the drawing; B returns to the menu.
- **Sensors:** Tilt the console. SET LEVEL uses the current orientation as the reference; RESET LEVEL restores the default.
- **Screen:** Tap START FULL-SCREEN CHECK or press A. A advances through red, green, blue, white, black, and gradient. B returns to the menu.
- **Audio:** Tap LEFT, RIGHT, or BOTH. Audio requires `sdmc:/3ds/dspfirm.cdc`; if it is missing, the app shows instructions and a retry button.
- **Exit:** Hold SELECT + START for one second, or tap EXIT in the menu bar.

## Third-party notices

The app code is MIT licensed (see LICENSE). It is built with devkitARM and libctru (zlib license). The bitmap fonts are rasterised from Barlow (and, where used, Rajdhani or Marcellus), which are licensed under the SIL Open Font License 1.1; see licenses/OFL-1.1.txt.

## Disclaimer

Unofficial homebrew, use at your own risk. Not affiliated with Nintendo.
