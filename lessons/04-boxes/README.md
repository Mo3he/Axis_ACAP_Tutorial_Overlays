---
title: Draw what the detector sees
summary: Run an object detector on the AI accelerator and draw a box around everything it finds, on the live video, with the Bounding Box API.
time: 30 to 60 minutes
needs: Lesson 3, and lesson 3 of the computer vision track
code: yes
---

# Lesson 4: Draw what the detector sees

## What you'll learn

- How the **Bounding Box API** draws boxes on the live video, in step with it
- How to give the detector the **whole** picture, so its boxes line up with the video
- Why boxes belong in `bbox`, and text and graphics in Axoverlay 2

## The idea

The [computer vision track](https://axis.mohome.net/Axis_ACAP_Tutorial_CV/03-detect/) built a detector that logs what it finds. This app runs the same detector and draws a box around each object, on the video, many times a second. On ARTPEC-8 and ARTPEC-9 cameras the detector runs on the AI accelerator; on others, such as ARTPEC-7 or Ambarella CV25 and CV75 cameras, it runs on the main processor, much more slowly, so the boxes update less often.

![A yellow box drawn around a potted plant in the live video of an office](images/boxes.webp "The detector's box around the plant, drawn by the camera on the live video")

You could draw boxes with Axoverlay 2, like lessons 1 to 3. But the camera has a simpler API made for exactly this: **bbox**. You give it rectangles in fractions of the picture, and the camera draws them in every stream, at every resolution, with no Cairo and no overlay per stream. bbox also works on more cameras: besides ARTPEC-7, -8 and -9, it runs on Ambarella CV25 and CV75 chips, which have no Axoverlay.

![Inside the camera: 1, VDO gives the app, ov_boxes, a wide 512x288 frame. 2, the app hands it to larod, which squeezes it into the model's 300x300 square and runs the SSD MobileNet v2 detector on the AI accelerator, or on the main processor when the camera has none. 3, the detector returns boxes, in fractions of the whole picture; the app keeps those above MinConfidence. 4, the app gives them to the Bounding Box API with bbox_clear, bbox_rectangle and bbox_commit. 5, the camera draws the boxes in every stream.](images/how-it-works.webp)

| | Axoverlay 2 (lessons 1 to 3) | bbox (this lesson) |
| --- | --- | --- |
| Draws | Anything: text, shapes, graphs | Rectangles, lines and simple shapes |
| How | Per stream: get a buffer, draw with Cairo, submit | A list of shapes you commit |
| Coordinates | Pixels in your overlay | Fractions of the picture, 0.0 to 1.0 |
| Best for | Labels, panels, dashboards | Boxes that follow moving objects |

### The whole picture

In the computer vision track, the detector asked for square 300x300 frames, so the camera cropped the middle of its wide view and the model never saw the edges. Boxes from that model are fractions of the square, not of the video.

This app asks for small **wide** frames instead, 512x288, the same 16:9 shape as the video. larod then squeezes each frame into the model's 300x300 square. Objects look a little narrower to the model, but it sees everything, and its box coordinates are fractions of the whole picture: exactly what bbox wants.

## Build, install and run

If you opened a new terminal, load `camera.env` first. Then move to this lesson's folder, and build, install and start the app:

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap/Axis_ACAP_Tutorial_Overlays/lessons/04-boxes
./build.sh
cam.sh install build/Overlay_4_Boxes_1_0_2_aarch64.eap
cam.sh start ov_boxes
cam.sh follow ov_boxes
```

### curl

```sh
cd ~/acap/Axis_ACAP_Tutorial_Overlays/lessons/04-boxes
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/Overlay_4_Boxes_1_0_2_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=ov_boxes"
# cam.sh follow repeats this every 2 seconds and prints only new lines
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i ov_boxes
```
<!-- /tabs -->

The build downloads the detector model, as in the computer vision track.

## What you should see

```text
ov_boxes[558385]: Using larod device axis-a8-dlpu-tflite
ov_boxes[558385]: Loading model (the first load on a camera can take a minute)
ov_boxes[558385]: Model loaded in 3202 ms
ov_boxes[558385]: Model input 300x300 RGB
ov_boxes[558385]: Frames: 512x288 NV12, row pitch 512
ov_boxes[558385]: [110.9 ms] 1 object: potted plant 72% at x 0.27-0.47 y 0.14-0.90
```

Open the live view: every object above `MinConfidence` has a box, people in green and everything else in yellow. Walk through the picture and your box follows you. The log line shows the same objects once a second.

`MinConfidence` (default `50`, from 1 to 99) is how sure the detector must be, in percent, before the app draws a box. Change it with `cam.sh set ov_boxes MinConfidence 70` or in the app's settings.

## How the code works

Open [`app/main.c`](app/main.c). The detector is the computer vision track's, so only the new parts are marked `NEW`.

### 1. Permission

```json
"resources": { "linux": { "user": { "groups": ["video"] } } }
```

bbox, like VDO, needs the app to be in the `video` group. It needs no D-Bus permissions or `overlay` resource.

### 2. Set up once

```c
bbox_t* boxes = bbox_view_new(1);          // video channel 1
bbox_coordinates_frame_normalized(boxes);  // (0, 0) top-left, (1, 1) bottom-right
bbox_style_outline(boxes);
bbox_thickness_medium(boxes);
const bbox_color_t green  = bbox_color_from_rgb(0x4a, 0xde, 0x80);
const bbox_color_t yellow = bbox_color_from_rgb(0xfa, 0xcc, 0x15);
```

Making a color is slow, so the app makes its two colors once. Switching between them later, with `bbox_color()`, is fast.

### 3. Draw every frame

```c
bbox_clear(boxes);                                        // forget the last frame's boxes
for (...) {
    bbox_color(boxes, cls == 0 ? green : yellow);         // class 0 is "person"
    bbox_rectangle(boxes, box[1], box[0], box[3], box[2]); // x1, y1, x2, y2
}
bbox_commit(boxes, 0);                                    // show them, all at once
```

The detector returns boxes as top, left, bottom, right; bbox wants left, top, right, bottom, hence the shuffled indexes. Nothing shows until `bbox_commit()`, so the boxes for one frame always appear together.

### 4. Frames in the video's shape

```c
VdoPair32u resolution = {.w = 512, .h = 288};
...
larodModel* pp = create_preprocessing(conn, frame_w, frame_h, frame_pitch, model_w, model_h, ...);
```

The preprocessing is the computer vision track's, but its input and output sizes now differ, so larod scales as well as converting the colors.

### 5. Clean up

```c
bbox_clear(boxes);
bbox_commit(boxes, 0);
bbox_destroy(boxes);
```

When the app stops, it removes its boxes, so none are left frozen on the video.

## A legacy version, for AXIS OS 11

On AXIS OS 11.11 the camera has bbox, but apps can't use it: the app stops with `Could not start the Bounding Box API: Resource temporarily unavailable`. The [`legacy/`](legacy/) folder has this lesson's app written for those cameras. It runs the same detector and draws the same boxes, with the older **axoverlay** API and Cairo, like the legacy versions of lessons 1 to 3. It needs an ARTPEC-7, -8 or -9 chip. We tested it on an ARTPEC-8 camera with AXIS OS 11.11, and with AXIS OS 12.11.

Build it in the `legacy` folder, then install and start it:

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap/Axis_ACAP_Tutorial_Overlays/lessons/04-boxes/legacy
./build.sh
cam.sh install build/Overlay_4_Boxes_legacy_1_0_3_aarch64.eap
cam.sh start ov_boxes
```

### curl

```sh
cd ~/acap/Axis_ACAP_Tutorial_Overlays/lessons/04-boxes/legacy
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/Overlay_4_Boxes_legacy_1_0_3_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=ov_boxes"
```
<!-- /tabs -->

It has the same `appName`, so it replaces the bbox version on the camera. What changes in the code:

- **One overlay over the whole picture.** The app creates it once with `axoverlay_create_overlay()`, sized for the camera's largest picture. The camera scales it to every stream.
- **Drawing is a callback.** After each frame the app stores the boxes and calls `axoverlay_redraw()`. The camera then calls the app's render function, which draws an outline for each box with Cairo.
- **Draw in the overlay's size.** axoverlay has already scaled the Cairo context to the stream, so the render function multiplies the box fractions by the overlay's own width and height, not the stream's.
- **GLib also drives the drawing.** Both versions run `g_main_context_iteration()` after each frame, for the `MinConfidence` callback. axoverlay works through GLib too, so here the same call also lets it run the render function. The frame loop is the one from [computer vision lesson 4](https://axis.mohome.net/Axis_ACAP_Tutorial_CV/04-act/).
- **The manifest** asks for D-Bus access to `com.axis.Graphics2.*` and `com.axis.Overlay2.*`, as in the other legacy lessons.

## Try it yourself

1. **Labels.** Add an Axoverlay 2 overlay per stream, as in lesson 1, that writes each object's name next to its box. bbox uses fractions of the picture; multiply by the overlay's width and height to get pixels. A full-picture overlay at 4K is about 33 MB per buffer, so keep it small: for example, a strip along the top with the names.
2. **Only people.** Draw boxes only for `person`, and use `bbox_style_corners()` for a different look.
3. **Thicker when sure.** Draw objects above 80% with `bbox_thickness_thick()`.
4. **Your own model.** Swap in the YOLOv5 model and output parsing from [computer vision lesson 5](https://axis.mohome.net/Axis_ACAP_Tutorial_CV/05-train/).

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
Explain how lessons/04-boxes/app/main.c turns detections into bbox rectangles. Which coordinates does bbox expect, and when is the drawing actually shown?
```

**Change it.** This is exercise 2 from *Try it yourself*. In **Agent** mode:

```text
In lessons/04-boxes, draw boxes only for people, with the corners style from bbox. Check the bbox functions in .sdk/aarch64/include/bbox.h before you use them. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- The style and color are set before `bbox_rectangle()`. They apply to the boxes added after them.
- The app still logs every object it finds. Filtering what you draw doesn't need to change what you log.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
No boxes appear on the video, but the log shows people:
<paste the log lines>
```

> [!NOTE]
> **What we saw.** Copilot checked `bbox.h` as asked and added error checks to every bbox call. Our test camera only saw a plant, so it rightly drew nothing.

## If something goes wrong

<details>
<summary><code>Could not start the Bounding Box API</code></summary>

Check that the manifest puts the app in the `video` group. If the message ends with `Resource temporarily unavailable` and the camera has AXIS OS 11, use the [legacy version](#a-legacy-version-for-axis-os-11).

</details>

<details>
<summary>The boxes are shifted or too narrow</summary>

The frames and the video have different shapes. If your camera's video is 4:3, ask VDO for 4:3 frames, such as 512x384, so the model sees the same picture as the video.

</details>

<details>
<summary>The boxes lag behind moving objects</summary>

Each frame takes as long as the detector, about 110 ms on ARTPEC-8 and less on ARTPEC-9. Boxes are drawn when a result is ready, so they trail fast movement a little. A smaller model, or stopping other AI apps that share the accelerator, helps.

</details>

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`bounding-box`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/bounding-box): drawing boxes with bbox.
- [`object-detection`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/object-detection): the SSD MobileNet detector the boxes come from.

## Next

That's the Overlays track. The [IoT track](https://axis.mohome.net/Axis_ACAP_Tutorial_IoT/) sends what your apps see and measure to other systems, such as MQTT and Home Assistant, and the [computer vision track](https://axis.mohome.net/Axis_ACAP_Tutorial_CV/) goes deeper into the detector behind this lesson.
