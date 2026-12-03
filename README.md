# ACAP Tutorials: Overlays

[![Build](https://github.com/Mo3he/Axis_ACAP_Tutorial_Overlays/actions/workflows/build.yml/badge.svg)](https://github.com/Mo3he/Axis_ACAP_Tutorial_Overlays/actions/workflows/build.yml)
[![License](https://img.shields.io/github/license/Mo3he/Axis_ACAP_Tutorial_Overlays?style=flat)](LICENSE)
[![Super-Linter](https://github.com/Mo3he/Axis_ACAP_Tutorial_Overlays/actions/workflows/super-linter.yml/badge.svg)](https://github.com/Mo3he/Axis_ACAP_Tutorial_Overlays/actions/workflows/super-linter.yml)
[![Sponsor](https://img.shields.io/badge/Sponsor%20My%20Work-EA4AAA?style=flat&logo=github&logoColor=white)](https://github.com/sponsors/Mo3he)
[![Buy Me A Coffee](https://img.shields.io/badge/Buy%20Me%20A%20Coffee-FFDD00?style=flat&logo=buy-me-a-coffee&logoColor=black)](https://www.buymeacoffee.com/mo3he)

Hands-on tutorials for drawing on the live video of Axis cameras with [ACAP](https://developer.axis.com/acap/): text, live readings, graphics and the boxes of an object detector. Every lesson is a small app in C.

**[Read the tutorials](https://axis.mohome.net/Axis_ACAP_Tutorial_Overlays/)**

-----
> **Disclaimer:** Independent, community-developed tutorials. Not an official
> Axis product and not affiliated with, endorsed by, or supported by Axis
> Communications AB. Use at your own risk.

## Overview

This is the Overlays track of the [ACAP tutorials](https://github.com/Mo3he/Axis_ACAP_Tutorials). Do the Foundations lessons there first: this track uses the same setup, `build.sh`, `cam.sh` and `camera.env`.

| Lesson | You learn to |
| --- | --- |
| [1. A clock on the video](lessons/01-clock/README.md) | Create an overlay with Axoverlay 2, draw text with Cairo, redraw it every second |
| [2. Live values, your style](lessons/02-values/README.md) | Lay out a panel of live readings; make its corner and colors settings; move an overlay |
| [3. Graphics on the video](lessons/03-graphics/README.md) | Draw a graph, a gauge and an icon with Cairo paths |
| [4. Draw what the detector sees](lessons/04-boxes/README.md) | Run a detector on the AI accelerator and draw its boxes with the Bounding Box API |

## Compatibility

| | |
| --- | --- |
| AXIS OS | 12.10 up to 13. AXIS OS 13 needs [Developer Mode](https://axis.mohome.net/Axis_ACAP_Tutorials/00-setup/) for apps you build yourself. On AXIS OS 11.11, use the legacy version of each lesson. |
| Cameras | Lessons 1 to 3: ARTPEC-7, ARTPEC-8 and ARTPEC-9 cameras, the chips with an overlay API. Lesson 4 uses the Bounding Box API, which also works on Ambarella CV25 and CV75 cameras. It runs its detector on the ARTPEC-8 and ARTPEC-9 DLPU, and falls back to the CPU elsewhere, including CV25 and CV75 cameras: their accelerators need a model built for them. |
| Architectures | `aarch64` (default) and `armv7hf` (`ARCH=armv7hf ./build.sh`). Every release includes `armv7hf` packages, but every camera in "Tested on" is `aarch64`. |
| Tested on | AXIS P3288-LV (ARTPEC-9) with AXIS OS 12.11, and AXIS P3265-LVE (ARTPEC-8) with AXIS OS 12.11 for version 1.0.0 of the apps. Lesson 4 also on AXIS M3098-LV (Ambarella CV75) with AXIS OS 13.0, HTTPS only and Developer Mode. The legacy versions also on AXIS P1467-LE (ARTPEC-8) with AXIS OS 11.11. |
| Your computer | Windows 10/11 (WSL 2), Linux, macOS (Intel and Apple silicon), with Docker or Podman |

## Installation

Set up your computer and camera with [Foundations lesson 0](https://axis.mohome.net/Axis_ACAP_Tutorials/00-setup/), then build any lesson:

```sh
cd ~/acap
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_Overlays.git
cd Axis_ACAP_Tutorial_Overlays/lessons/01-clock
./build.sh
cam.sh install build/Overlay_1_Clock_1_1_1_aarch64.eap
cam.sh start ov_clock
```

Signed, ready-to-install packages of every lesson are published on the [releases page](https://github.com/Mo3he/Axis_ACAP_Tutorial_Overlays/releases).

### With an AI assistant

The repository is set up for VS Code and AI coding assistants such as GitHub Copilot: [`AGENTS.md`](AGENTS.md) tells an assistant how the lessons build and run, `tools/sdk-headers.sh` copies the SDK's header files into `.sdk/` for code completion, and `.vscode/` has tasks to build, install and read the log. Every lesson ends with a *Build it with AI* section. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) explains it all; run `tools/sdk-headers.sh` once in this repository too.

## Configuration

Each lesson app is configured through its settings in the camera's web interface (**Apps -> (app) -> Settings**) or with `cam.sh set`. The lesson pages describe every setting. The tools read the same environment variables as in the [Foundations repository](https://github.com/Mo3he/Axis_ACAP_Tutorials#configuration).

## Ports & security

The lesson apps open **no network ports**. They draw through the camera's overlay service (Axoverlay 2, which the manifest asks for as an `overlay` resource) or the Bounding Box API. The older apps in the `legacy` folders use D-Bus, with only the `com.axis.Graphics2` and `com.axis.Overlay2` methods their manifests list. All apps run as the camera's unprivileged app user, never as root.

## How it works

```text
Axis_ACAP_Tutorial_Overlays/
├── build-all.sh          maintainers: build every lesson into ./out (releases, CI)
├── lessons/NN-name/      one self-contained app per lesson
│   ├── README.md         the lesson text (also rendered on the website)
│   ├── build.sh          builds this lesson into ./build (identical in every lesson)
│   ├── Dockerfile        builds the app (lesson 4 also downloads its model, checked with SHA-256)
│   ├── app/              manifest.json, LICENSE, Makefile, C code
│   └── images/           SVG diagrams and WebP images used by the lesson
├── tools/
│   ├── cam.sh            install, start, stop, logs and settings over VAPIX
│   ├── devtest.sh        installs every lesson on real cameras and checks it works
│   ├── build-site.mjs    builds the website in docs/ from the lesson READMEs
│   ├── frame.mjs         grabs a frame from the live video (overlays included)
│   └── screenshots.mjs   runs each lesson app and captures its overlay, straight to WebP
├── site/                 website config, start page and styles
└── docs/                 the generated website (served at axis.mohome.net)
```

## Build from source

```sh
lessons/02-values/build.sh                   # one lesson, into lessons/02-values/build
./build-all.sh                               # every lesson, both architectures, into ./out
RUNTIME=podman ./build-all.sh                # force Podman
```

### Website

```sh
npm ci
npm run site
```

Commit the regenerated `docs/` together with the change.

### Releases

```sh
VENDOR='<maintainer vendor>' VENDOR_ID=<maintainer vendorId> ./build-all.sh
tools/devtest.sh out 'user:password@camera1' 'https://user:password@camera2'
```

The packages and `out/device-tests.json` go on a draft GitHub release, which the maintainer's signing tools sign and publish. See [CONTRIBUTING.md](CONTRIBUTING.md) to add a lesson.

## Links

- Tutorials website: <https://axis.mohome.net/Axis_ACAP_Tutorial_Overlays/>
- Foundations: <https://axis.mohome.net/Axis_ACAP_Tutorials/>
- ACAP documentation: <https://developer.axis.com/acap/>
- ACAP Native SDK examples: <https://github.com/AxisCommunications/acap-native-sdk-examples>
- More Axis projects: <https://axis.mohome.net/>
- Axis Communications: <https://www.axis.com/>

## License

The code and text in this repository are licensed under BSD 3-Clause (see [LICENSE](LICENSE)). Lesson 4's model, downloaded at build time, is Apache-2.0. See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
