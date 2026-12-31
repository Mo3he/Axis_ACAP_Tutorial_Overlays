# Changelog

## Unreleased

- Lesson 2 (Values 1.1.3) and its legacy version (1.0.3): changing settings shortly after each other could make the app, and the request that changed them, stand still for 20 seconds or more. The app asked the camera for its settings while the camera was sending it the next change. It now keeps the values the camera sends.
- Lessons 1 to 3 say to use the legacy version before AXIS OS 12.10, not only on AXIS OS 11: AXIS OS 12.3 lacks `axo_get_aligned_size` too. The legacy versions were tested on AXIS OS 12.3.
- Lesson 2 says what to do when a setting changed right after a start doesn't reach the app: restart it.
- Lesson 1 has a fill-in-the-TODO exercise (*Build it yourself*): the lesson's app with six pieces taken out, each with a hint, and `check.sh`, which shows where your files differ from the lesson's. Made by `tools/exercises.mjs`, as in the Foundations track.

## 1.1.5

- Lesson apps in this release: Boxes 1.0.2, legacy Boxes 1.0.3. Clock 1.1.1, Values 1.1.2, Graphics 1.1.1 and legacy Clock, Values and Graphics 1.0.2 are unchanged.
- Lesson 4 and its legacy version: a `MinConfidence` change shows within a second. The app no longer asks the camera for it once a second: right after several settings were saved at once, `ax_parameter_get` took a whole minute to answer, and the app drew no boxes meanwhile. Now the camera calls the app when it changes, as in lesson 2.

## 1.1.4

- Lesson apps in this release: Values 1.1.2; legacy Clock, Values, Graphics and Boxes 1.0.2. Clock 1.1.1, Graphics 1.1.1 and Boxes 1.0.1 are unchanged.
- The legacy apps (for AXIS OS 11) declare AXIS OS 11.11 as their minimum (`compatibleOsVersions`); they declared 12.10.68, the Axoverlay 2 apps' minimum.
- Lesson 2: a note that the first settings change after the app starts can take up to a minute to show.
- Lesson 2 and its legacy version: a setting change no longer takes 20 seconds or more to answer. The app read its settings while the camera was still reporting the changes, which blocked both until a timeout; it now waits 300 ms first, as in [Foundations lesson 2](https://axis.mohome.net/Axis_ACAP_Tutorials/02-parameters/). Found by the device tests.

## 1.1.3

- Lesson 4 and its legacy version (1.0.1): the package's `LICENSE`, which the camera shows, now also says where the model comes from and has its Apache-2.0 license.

## 1.1.2

- New: a legacy version of lesson 4 (1.0.0), which draws the detector's boxes with the older axoverlay API and Cairo. On AXIS OS 11.11 apps can't use bbox, so every lesson now has a version that works there; tested on an AXIS P1467-LE (ARTPEC-8) with AXIS OS 11.11, and with AXIS OS 12.11.
- The legacy versions of lessons 1 to 3 (1.0.1) draw at the right size in every stream. axoverlay already scales its Cairo context to each stream, and the apps scaled again, so in streams smaller than the camera's largest picture the clock, panel and graph came out too small.
- The lessons say which version to use on AXIS OS 11, and their troubleshooting explains `undefined symbol: axo_get_aligned_size` and `Could not start the Bounding Box API`.

## AI assistants, December 2026

- Every lesson ends with a new *Build it with AI* section: prompts to understand the app, change it (one of the *Try it yourself* exercises) and debug it, and what to check. Each *change* prompt was run with GitHub Copilot, built, and tested on a camera; the sections say what we saw, including the assistant's mistakes.
- New `AGENTS.md` tells AI assistants how the lessons build and run, where the real APIs are, and to keep changes small. `tools/sdk-headers.sh` copies the SDK's header files into `.sdk/` for code completion, and `.vscode/` has tasks to build, install, start and read the log. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) explains them.

## Documentation updates, December 2026

- Lesson 4 says on its own page that cameras without the DLPU run the detector on the CPU; lesson 1's troubleshooting no longer mentions AXIS OS 11; long file names no longer widen pages on phones.

## 1.1.1

- Lessons 1 to 3 (1.1.1) check each overlay buffer before drawing into it, stop cleanly if VDO's stream events fail, and lesson 2 makes an overlay again when it can't be moved.
- Lesson 4 describes Axoverlay 2, not the old API, and explains why it also runs on Ambarella CV25 and CV75 cameras.
- The chip requirement (ARTPEC-7, -8 or -9 for lessons 1 to 3) is in every "what you need" list, and on AXIS OS 11 the lessons point to the legacy versions, which were tested on ARTPEC-7 with AXIS OS 11.11.
- The legacy sections say how to install and start the legacy apps; lesson 3 explains that the graph shows the one-minute load average.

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
