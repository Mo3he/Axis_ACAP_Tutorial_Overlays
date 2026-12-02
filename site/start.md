---
title: Overlays
---

## What you'll build

Four small apps that draw on the camera's video:

1. **A clock.** Your own text in a corner of the video, kept up to date, with axoverlay and Cairo.
2. **Live values.** A styled panel of readings from the camera, with its corner and colors as settings.
3. **Graphics.** A live graph, a gauge and an icon, drawn with Cairo paths.
4. **Detection boxes.** An object detector on the AI accelerator, with a box around everything it finds.

What you draw is part of the video itself: it shows up in the live view, in recordings and in every stream, at every resolution.

## Before you start

Do the [Foundations lessons](https://axis.mohome.net/Axis_ACAP_Tutorials/) first. This track uses the same computer setup, `build.sh`, `cam.sh` and `camera.env`, and builds on settings. Lesson 4 reuses the detector from [lesson 3 of the computer vision track](https://axis.mohome.net/Axis_ACAP_Tutorial_CV/03-detect/); it helps to have read it.

## Which camera?

Lessons 1 to 3 work on any Axis camera with AXIS OS 12.10 or newer. Lesson 4 runs its detector on the AI accelerator of ARTPEC-8 and ARTPEC-9 cameras, and falls back to the much slower main processor on others.

## Two ways to draw

| API | Lessons | What it's for |
| --- | --- | --- |
| **axoverlay** | 1 to 3 | Anything you can draw with Cairo: text, shapes, graphs, panels |
| **bbox** | 4 | Boxes and lines that follow objects, without any drawing code |
