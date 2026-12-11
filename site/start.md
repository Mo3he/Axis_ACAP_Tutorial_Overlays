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
> You need an Axis device with video and an ARTPEC-7, -8 or -9 chip. Cameras with an Ambarella CV25 or CV75 chip only work with lesson 4. Run `cam.sh info` and look at `Soc` to see your chip.

On AXIS OS 11, install the **legacy** version of each lesson: its page shows how.

## Two ways to draw

| API | Lessons | What it's for |
| --- | --- | --- |
| **Axoverlay 2** | 1 to 3 | Anything you can draw with Cairo: text, shapes, graphs, panels |
| **bbox** | 4 | Boxes and lines that follow objects, without any drawing code |

Axoverlay 2 replaces the older **axoverlay** API, which Axis marks as deprecated from AXIS OS 12.11. You will still meet the older API in examples, and AXIS OS 11 needs it, so every lesson also includes a version written with it, in a `legacy` folder.
