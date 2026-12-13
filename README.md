# Boom-y for the M-VAVE FM1

Boom-y turns the FM1 into a cat-sound instrument for people who have never used a synth. It is the hardware version of [Boom-y on the web](https://amyjko.com/boomy/). Every key plays one of eight cat recordings. PLAY, REC and knobs K1–K4 make and shape a loop. The screen always says what to press next, and GLO opens three pages of help.

**Install it** from [amyjko.com/boomy/fm1](https://amyjko.com/boomy/fm1/) in Chrome or Edge on a computer. That page can also put the original firmware back.

Boom-y is a fork of [M-VAVE's FM1 Open V14](https://github.com/m-vave/fm1_open). Almost everything the FM1 Open firmware does still works: press HOME for the full synth, and hold HOME there to come back to the cats.

**The one thing removed:** M-VAVE's V14 image leaves only 345 bytes of flash free, and Boom-y needs about 6 KB. So the expert DX7 editor is compiled out (`FM1_DEEP_FM_EDITOR` in `app/screen.c`): the one-operator-at-a-time pages, the DX7 patch LFO page and patch renaming. Quick Edit, the DX7 envelope page, every other instrument's editors and every sound stay. On a DX7 track, SCL and a long EDIT open Quick Edit. Building with `-DFM1_DEEP_FM_EDITOR=1` brings the editor back, but then Boom-y no longer fits.

## What's different from FM1 Open

- **Boom-y page** (`app/boomy_screen.inc`, included by `app/screen.c`). It appears at startup and looks like the web app: paper and ink, each cat in its web crayon, outlined boxes and sentence case (the font gains lowercase letters):
  - Keys: bottom keys 1–8 play the cats, then repeat. Each top key plays the cat on the bottom key just left of it.
  - Knobs: K1 Pitch (±12 semitones, on every cat), K2 Speed (60–180 BPM), K3 Bars (a 1-, 2- or 4-bar loop) and K4 Volume.
  - REC records, with a one-bar count-in. Recording again adds layers. Hold REC to undo the last take.
  - PLAY starts and stops. Hold PLAY to erase the loop.
  - SAVE keeps the song in slot 16, and it comes back at the next startup.
- **Cat song** (`groove_boomy_build` in `app/presets.c`): a project named BOOM-Y with the sampler on track 8 and every other track muted. At startup, Boom-y keeps the last project if it is a cat song. Otherwise it reopens slot 16 or starts a new song. Your other saved projects are never overwritten.
- **Cat sample bank** (`assets/boomy-cats.bank`), made by `tools/make-cat-bank.mjs` from `assets/cats/`. The cats are begging, hungry, wishful, irritated, protesting, scared, comforted and purr (about 9.5 of the 19.5 seconds the sampler holds). To swap cats, edit `tools/cats.mjs` and rebuild the bank.
- **Startup logo** and the version `BOOMY_VERSION` in `app/version.h`.
- **Colors on every page**: the full synth's pages also use the web app's paper and ink, with deeper crayons for track colors.
- **Build flags** (`sdk/Build.ps1`): `app/screen.c` never inlines and `app/board/panel.c` is compiled for size, to make room.

## Building and testing

- **Firmware** (`.fwsc`): GitHub Actions builds it on Windows with JieLi's toolchain 2.5.3 (`.github/workflows/build.yml`). Tagging `v*` publishes a release with the firmware, the cat bank and SHA-256 sums. To build locally on Windows, follow "Build" below.
- **Simulator and tests** (macOS or Linux): install [WASI SDK 27](https://github.com/WebAssembly/wasi-sdk/releases/tag/wasi-sdk-27) under `build/tools/` (or set `FM1_WASI_SDK`), then run:
  ```sh
  tools/build-simulator.sh
  node tools/boomy-test.mjs   # drives the Boom-y page and saves screenshots to build/shots/
  ```
- **Cat bank** (macOS, which has `afconvert`): `node tools/make-cat-bank.mjs`.

Boom-y has been tested in the simulator, which runs the same panel code as the device on M-VAVE's open web engine. Test on real hardware before relying on it; keep a backup, and keep the device powered during writes.

The upstream README follows.

---

# FM1 Open V14

English · [简体中文](README.zh-CN.md)

8 tracks, 8 sample slots, 16 FX demos; binary SDK included.

[Workbench and development kit](https://open.m-vave.com/fm1-workbench) · [Official forum](https://forum.m-vave.com)

Use the workbench to update firmware, preview the instrument and manage projects, samples and DX7 voices. Select "Source + SDK" to download the development kit matching the online release. Back up projects, voices and samples before updating, and keep the device powered during writes.

## V14 features

- **DX7 library:** 128 voices in four groups of 32, with the M-VAVE FM1 original V15 factory voices and order. Saved user banks take priority. DX7 single-voice and 32-voice bank SysEx import/export is supported; extension parameters are not handled. Changing the library does not change patches already saved in projects.
- **Track roles:** on SEQ **8/8 TRACK ROLE**, K1 selects NORMAL, PLAY or OFF; K2 selects input MIDI channel 1–16. PLAY retains the track's timbre and held notes across project changes. MUTE/SOLO use the existing controls, with independent NORMAL and PLAY solo groups. PLAY timbre edits are not saved with projects: export a timbre file, or save DX7 voices to the independent library.
- **Step recording:** with the track set to NORMAL, press REC while stopped and play notes. Releasing all played keys advances to the next step, including DRUM 808 and SAMPLER. Overlapping notes share a step; during playback, REC records in time. PLAY tracks are for live performance and do not record notes.
- **Tempo and delay:** internal tempo is 30–300 BPM. Tap Tempo is available on the workbench, with SEQ on the FX DELAY page, or with HOME held while tapping SEQ elsewhere. Delay supports tempo synchronization and fixed times of about 30–2040 ms.

## MIDI

FM1 accepts DIN, USB and BLE MIDI input, with USB/BLE output. Default input channels 1–7 address tracks 1–7; channel 10 addresses track 8. Change each input channel on TRACK ROLE.

- **5/8 SYNC / LOOP:** select internal or external clock, tempo, loop length and clock input.
- **6/8 MIDI TRACK:** select SEQ/ARP LOCAL, BOTH or MIDI output, output channel, output ports and physical KEY OUT.
- **7/8 MIDI ROUTING:** configure LOCAL, CLK OUT and MIDI Thru. For DAW monitoring with Local Off, enable KEY OUT and select the output ports.

MIDI preferences are saved independently of projects. The browser simulator previews these settings without sending performance MIDI to external ports; configure the instrument on its panel. MIDI Clock, Start, Continue, Stop and Song Position Pointer input are supported. Clock loss stops synchronized playback.

## Updates and compatibility

V13 can update to V14. The workbench supports returning to original V15 and migrating from compatible third-party firmware. The standard FM1 update protocol remains available. Compatibility has been checked with selected firmware versions; it is not a guarantee for every third-party release.

Firmware switching does not make project and sample formats interchangeable. Keep exported backups for rollback. Older firmware may not support V14 track preferences, the independent voice library or synchronized/extended delay settings.

To back up the independent voice library, read and export groups A–D separately. Project files do not contain sample audio. Restore custom samples from their sample bank backup; writing the built-in sample bank replaces the current samples.

The eight sample slots share about 19.55 seconds of new sample storage. Existing larger banks remain readable; they may need to be backed up and reduced before writing the independent DX7 library.

## Build

Requires Windows x64, PowerShell, `curl.exe` and `tar.exe`. Firmware builds require **JieLi Windows toolchain 2.5.3**, which includes PI32v2 clang 4.0.1. [Download the 2.5.3 installer from JieLi](https://jl-update.oss-cn-shenzhen.aliyuncs.com/2.5.3.exe) and follow the [installation guide](https://doc.zh-jieli.com/Tools/zh-cn/dev_tools/dev_env/jl_toolchain.html). Set `FM1_PI32_TOOLCHAIN` to its `pi32` folder containing `bin/clang.exe` (normally `C:\JL\pi32`). FM1 continues to use the `r3` CPU target.

The build checks all 22 toolchain files against `sdk/manifest.json`. Older V14 kits were pinned to 2.5.2 and reject 2.5.3; update the complete source + SDK kit together, keeping the manifest checks enabled. For this revision, the expected SHA-256 of `pi32/bin/clang.exe` is `d4bc97cf421c1ccc373dd8924ce88720ff7457b3f1478d15df4aeda6ae923bce`.

For a local web preview:

~~~powershell
.\tools\Build-Web.ps1 -LocalPreview
~~~

For distribution builds, first set `FM1_SOURCE_URL` to the HTTPS URL of the matching source archive, including your changes, licenses and build/install scripts. Then run:

~~~powershell
.\build.bat --web
$env:FM1_PI32_TOOLCHAIN = 'C:\JL\pi32'
.\build.bat --package
~~~

For a local firmware build without a distribution source URL, run `./sdk/Build.ps1 -FirmwareOnly -Toolchain 'C:\JL\pi32'`. A moving GitHub `tree/main` page is not a matching source archive for distribution.

The web version builds from the included C sources. Its first build downloads WASI SDK 27; set `FM1_WASI_SDK` to reuse an installation. Outputs are `build/preview/index.html`, `build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc` and `build/official-web/FM1-Official-Open-Source.html`.

The [per-track tuning API](app/instrument.h) supports custom tuning; a dedicated tuning editor is not included.

## License

APP: [GPLv3 with the FM1 SDK linking exception](LICENSE.md). The device engine is supplied as a binary SDK with separate terms. Retain the applicable [SDK terms, third-party licenses and contributor notices](THIRD_PARTY.md) when distributing builds.
