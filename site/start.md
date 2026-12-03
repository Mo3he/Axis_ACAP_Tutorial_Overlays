---
title: Overlays
---

## What you'll build

Four small apps that draw on the camera's video:

1. **A clock.** Your own text in a corner of the video, kept up to date, with Axoverlay 2 and Cairo.
2. **Live values.** A styled panel of readings from the camera, with its corner and colors as settings.
3. **Graphics.** A live graph, a gauge and an icon, drawn with Cairo paths.
4. **Detection boxes.** An object detector on the AI accelerator, with a box around everything it finds.

What you draw is part of the video itself: it shows up in the live view, in recordings and in every stream, at every resolution.

## Before you start

Do [Foundations lessons](https://axis.mohome.net/Axis_ACAP_Tutorials/) 0 to 3 first (lesson 5, debugging, and lesson 6, coding with an AI assistant, are recommended too). This track uses the same computer setup, `build.sh`, `cam.sh` and `camera.env`, and builds on settings. Lesson 4 reuses the detector from [lesson 3 of the computer vision track](https://axis.mohome.net/Axis_ACAP_Tutorial_CV/03-detect/); it helps to have read it.

## Which camera?

> [!IMPORTANT]
> Check your camera's chip first: run `cam.sh info` and look at `Soc`. Lessons 1 to 3 need ARTPEC-7, ARTPEC-8 or ARTPEC-9.

Lessons 1 to 3 work on Axis cameras with an ARTPEC-7, ARTPEC-8 or ARTPEC-9 chip and AXIS OS 12.10 up to 13: Axis's overlay APIs only exist on those chips (`cam.sh info` shows yours as `Soc`). On AXIS OS 11.11, install the **legacy** version of each lesson: its page shows how. Lesson 4 also works on Ambarella CV25 and CV75 cameras. It runs its detector on the AI accelerator of ARTPEC-8 and ARTPEC-9 cameras, and falls back to the much slower main processor on others.

## Two ways to draw

| API | Lessons | What it's for |
| --- | --- | --- |
| **Axoverlay 2** | 1 to 3 | Anything you can draw with Cairo: text, shapes, graphs, panels |
| **bbox** | 4 | Boxes and lines that follow objects, without any drawing code |

Axoverlay 2 replaces the older **axoverlay** API, which Axis marks as deprecated from AXIS OS 12.11. You will still meet the older API in examples, and AXIS OS 11 needs it, so every lesson also includes a version written with it, in a `legacy` folder.
