# Changelog

## 1.1.0

- Lessons 1 to 3 now use **Axoverlay 2**, which replaces the axoverlay API Axis deprecated in AXIS OS 12.11. Each app makes one overlay per video stream; lesson 2 moves overlays with `axo_adjust_overlay()`. The apps are version 1.1.0.
- The axoverlay versions stay in each lesson's `legacy` folder, as version 1.0.0 with "legacy" in their names, and lesson 1 compares the two APIs.
- Lessons 1 to 3 need an ARTPEC-7, -8 or -9 camera, the chips with an overlay API, on any AXIS OS version. The lessons said "any camera" before; they now say so. Lesson 4 also runs on Ambarella CV25 and CV75 cameras, and was tested on AXIS OS 13.0.
- Lessons 2 and 3 ask you to stop the earlier lessons' apps first, so the overlays don't stack.
- Review fixes: clearer setup steps, real logs from the cameras, and line endings fixed for Windows clones.

## 1.0.0

- Overlays lessons 1 to 4: a live clock with axoverlay and Cairo, a styled panel of live readings with its position and colors as settings, graphics drawn with Cairo paths (graph, gauge, icon), and object detection boxes drawn with the Bounding Box API.
- Every `cam.sh` command in the lessons has its `curl` request next to it.
- `tools/screenshots.mjs` captures the lesson images from the live video, straight to WebP; `tools/devtest.sh` checks every lesson on real cameras before a release.
