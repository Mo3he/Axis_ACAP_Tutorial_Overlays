---
title: A clock on the video
summary: Draw your own text on the live video with Axoverlay 2 and Cairo, and keep it up to date. The basis of every overlay app.
time: 30 to 60 minutes
needs: Foundations lessons 0 to 3
code: yes
---

# Lesson 1: A clock on the video

## What you'll learn

- What an **overlay** is, and how the camera blends it into every stream
- How **Axoverlay 2** gives your app an overlay for each video stream, and **Cairo** does the drawing
- How to size and place an overlay so it looks right in any stream
- How to redraw it when something changes
- How the older, deprecated **axoverlay** API differs, if you meet it in existing code

## The idea

An **overlay** is a small, mostly transparent picture that the camera blends into the video. It appears in the live view, in recordings and in every stream, at every resolution. The camera already uses overlays for its own date and time text.

Your app never touches the video itself. It works with two services on the Axis device:

- **VDO**, the video system, tells the app whenever a video stream starts or stops: someone opens the live view, a recording starts, another app asks for video.
- The **overlay service** gives the app an overlay for each of those streams. Whenever the app wants to change the picture, it asks for a free buffer, draws into it and hands it back.

![Inside the camera: VDO tells your app when a stream starts; the app creates an overlay for it, and every second draws a new picture and submits it; the overlay service blends it into the stream](images/how-it-works.webp)

**Cairo** is a 2D drawing library: you set a color, describe a shape (a rectangle, an arc, some text) and fill it. The app draws with Cairo, then copies the result into the overlay's buffer.

![A see-through dark rounded box with the time 17:47:58 in white](images/clock.webp "The clock on the live video")

## Build, install and run

This track builds on the [ACAP Foundations](https://axis.mohome.net/Axis_ACAP_Tutorials/): do lessons 0 to 3 there first (lesson 5, debugging, and lesson 6, coding with an AI assistant, are recommended too). They set up Docker or Podman, `camera.env` and `cam.sh`, and teach settings and events.

Open a terminal and load your camera settings, so `cam.sh` works:

```sh
. ~/acap/Axis_ACAP_Tutorials/camera.env
```

Every `cam.sh` command prints the `curl` request it sends to the camera's VAPIX API; [Foundations lesson 1](https://axis.mohome.net/Axis_ACAP_Tutorials/01-hello/) lists them all.

Then get this track's code next to the Foundations, in `~/acap`, and build the lesson. `./build.sh` builds the app in Docker or Podman and writes the package to `build/*.eap`. The curl tab shows the same two Docker commands without the script (use `podman` in place of `docker` if you use Podman).

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_Overlays.git
cd Axis_ACAP_Tutorial_Overlays/lessons/01-clock
./build.sh
cam.sh install build/Overlay_1_Clock_1_1_1_aarch64.eap
cam.sh start ov_clock
cam.sh logs ov_clock
```

### curl

```sh
cd ~/acap
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_Overlays.git
cd Axis_ACAP_Tutorial_Overlays/lessons/01-clock
docker build --platform linux/amd64 --build-arg ARCH=aarch64 \
  --build-arg VENDOR="$VENDOR" --build-arg VENDOR_ID="$VENDOR_ID" --tag acap-tutorial-01-clock-aarch64 .
rm -rf build
container=$(docker create --platform linux/amd64 acap-tutorial-01-clock-aarch64)
docker cp "$container:/opt/app" ./build
docker rm "$container"
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/Overlay_1_Clock_1_1_1_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=ov_clock"
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i ov_clock
```
<!-- /tabs -->

## What you should see

The app logs this:

```text
ov_clock[3321114]: Clock ready: one overlay for each video stream
ov_clock[3321114]: Stream 2076 (3840x2160): clock is 844x183
ov_clock[3321114]: Stream 2091 (3840x2160): clock is 844x183
```

Open the camera's live view: the clock is in the top-right corner, ticking. A `Stream` line appears for every stream that starts, such as when you open the live view; the numbers are the stream's own ID and size. On our camera the stream is 4K (3840x2160), so the clock is 844 pixels wide. Your size depends on your streams.

## How the code works

Open [`app/main.c`](app/main.c).

### 1. Permission to draw overlays

```json
"resources": {
  "overlay": { "enabled": true, "required": true }
}
```

This asks the Axis device for access to the overlay service. With `required: true`, installing fails on a device that has no overlays, such as a speaker.

### 2. Connect, and listen for streams

```c
axo_start(NULL, &axo_error);

events = vdo_stream_get(0, &error);              // stream 0: news about all streams
vdo_map_set_string(filter, "filter", "overlay"); // only streams that show overlays
vdo_stream_attach(events, filter, &error);
fd = vdo_stream_get_event_fd(events, &error);
g_io_add_watch(channel, G_IO_IN | ..., on_stream_event, loop);
```

`axo_start()` connects to the overlay service. Stream 0 is a special VDO stream that never carries video: it reports other streams starting and stopping. The filter skips streams that never show overlays, such as the small frames an AI app reads. `g_io_add_watch()` makes the GLib main loop call `on_stream_event()` whenever VDO has news.

### 3. One overlay per stream

```c
unsigned width  = stream_w * WIDTH_FRACTION;    // 22% of the stream's width
unsigned height = stream_h * HEIGHT_FRACTION;
axo_get_aligned_size(AXO_FORMAT_ARGB32, width, height, &full_w, &full_h, &error);

axo_props_set_format(props, AXO_FORMAT_ARGB32);
axo_props_set_size(props, full_w, full_h);
axo_props_set_position(props, 1.0, -1.0);       // the stream's top-right corner
axo_props_set_anchor_point(props, 1.0, 0.0);    // the overlay's own top-right corner
axo_match_stream_id(match, stream_id);
int id = axo_create_overlay(props, match, &error);
```

- The size is a fraction of **this stream's** size, so the clock looks the same in a small preview and in 4K.
- The overlay system needs widths and heights the hardware likes. `axo_get_aligned_size()` rounds them up; the app draws in the size it asked for, and the extra pixels stay transparent.
- `ARGB32` gives every pixel a full color and its own transparency.
- **Position** is measured from the stream's center: -1 is the left or top edge, 1 the right or bottom edge. The **anchor point** says which point of the overlay goes there, from 0 to 1 across it. So (1, -1) with anchor (1, 0) puts the overlay's top-right corner in the stream's top-right corner.

When a stream stops, the app removes its overlay (`axo_remove_overlay()`).

### 4. Draw, then hand it over

```c
axo_buffer* buffer = axo_get_buffer(overlay->id, NULL, &error);
cairo_t* cr = cairo_create(overlay->surface);
draw_clock(cr, overlay->width, overlay->height);
...
memcpy(axo_buffer_get_data(buffer, NULL), cairo_image_surface_get_data(overlay->surface),
       overlay->byte_size);
axo_submit_buffer(buffer, NULL, &error);
```

- Each overlay has two buffers by default, so the app can draw the next picture while the video shows the last one.
- Overlay buffers are device memory, which the processor writes to slowly. So the app draws in an ordinary Cairo surface first and copies the result over in one go.
- If no buffer becomes free in time, `axo_get_buffer()` fails with the error code `AXO_ERR_WAIT`. The app skips this update, and the next one catches up:

```c
axo_err_code code = axo_err_get_code(error);
if (code != AXO_ERR_WAIT && code != AXO_ERR_NO_STREAM) {
    syslog(LOG_WARNING, "No buffer for overlay %d: %s", overlay->id,
           axo_err_get_message(error));
}
axo_err_clear(&error);
return;
```

- If the buffer it gets has no data or is too small, the app logs a warning and submits it anyway. Submitting is how a buffer goes back to the overlay system.

In `draw_clock()`, every size is a fraction of the overlay's width and height:

```c
cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
cairo_set_source_rgba(cr, 0, 0, 0, 0);
cairo_paint(cr);                       // clear to fully transparent
...
cairo_set_source_rgba(cr, 0, 0, 0, 0.55);
cairo_fill(cr);                        // the dark box, 55% opaque
...
cairo_show_text(cr, text);             // the time, in white
```

The surface keeps what you drew last time, so each picture starts by painting it fully transparent.

### 5. Redraw when the time changes

```c
g_timeout_add(200, tick, NULL);
```

Five times a second, `tick()` checks the clock, and only when the second has changed does it draw a new picture for every overlay. Checking often keeps the clock within a fifth of a second of the real time, while drawing only once a second keeps the work small.

### 6. Fonts need somewhere to write

```c
setenv("XDG_CACHE_HOME", "/usr/local/packages/" APP_NAME "/localdata", 1);
```

Cairo finds fonts with **fontconfig**, which keeps a cache. An app may only write in its own `localdata` folder, so the cache goes there.

## The older axoverlay API

Before Axoverlay 2, apps used **axoverlay** (`axoverlay.h`). Axis has deprecated it since AXIS OS 12.11 and recommends Axoverlay 2 for new apps, but you'll still find it in older code and examples, and it still works. The [`legacy/`](legacy/) folder has this lesson's clock written with it, ready to build and compare.

**Before AXIS OS 12.10, use this version:** older versions, such as AXIS OS 11.11 and 12.3, have an older Axoverlay 2 that lacks functions these lessons use, so the Axoverlay 2 app stops with `undefined symbol: axo_get_aligned_size`. The legacy version works there.

Build it in the `legacy` folder:

```sh
cd legacy
./build.sh
```

Then install and start it:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh install build/Overlay_1_Clock_legacy_1_0_2_aarch64.eap
cam.sh start ov_clock
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/Overlay_1_Clock_legacy_1_0_2_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=ov_clock"
```
<!-- /tabs -->

It has the same `appName`, so it replaces the Axoverlay 2 version on the camera. The main differences:

| | axoverlay (legacy) | Axoverlay 2 |
| --- | --- | --- |
| Who decides when to draw | The overlay service calls your render callback | Your app: get a buffer, draw, submit |
| Streams | One overlay, scaled by the service to every stream | One overlay per stream, made by your app when VDO reports the stream |
| Size | For the camera's largest picture, in multiples of 16 | For each stream, rounded by `axo_get_aligned_size()` |
| Position | Four fixed corners, or a custom position | Position and anchor point, anywhere |
| Manifest | D-Bus access to `com.axis.Graphics2.*` and `com.axis.Overlay2.*` | The `overlay` resource |
| Needs a GLib main loop | Yes | No; this lesson uses one for its timer |

## Try it yourself

1. **Add the date.** Show `%Y-%m-%d` on a second, smaller line. Make the overlay taller to fit.
2. **Another corner.** Move the clock to the bottom-left: position (-1, 1), anchor point (0, 1).
3. **Colors.** Make the text green, or the box fully opaque. What happens with an alpha of 0?
4. **A countdown.** Show the seconds left until the next full hour.

## Build it yourself

Would you rather write the code than read it? The `exercise` folder is this lesson's app with the important pieces taken out, and a `TODO` comment where each one was. Fill them in, with *How the code works* above as your guide, then build and install it as before:

```sh
cd ~/acap/Axis_ACAP_Tutorial_Overlays/lessons/01-clock/exercise
./build.sh
```

<!-- exercise-steps -->

1. `app/manifest.json`: Ask for the overlay service: resources.overlay, enabled and required, so the app cannot be installed on a device without overlays.

   <details><summary>Hint</summary>

   resources sits at the top level, before acapPackageConf. enabled and required are true or false, without quotes.

   </details>

2. `app/main.c`: Ask axo_get_aligned_size() for the size the overlay system needs for an ARGB32 overlay of width x height, into full_w and full_h. If it fails, log the error, clear it and return.

   <details><summary>Hint</summary>

   The hardware pads the size, so full_w and full_h can be bigger than width and height. axo_err_get_message() gives the error's text and axo_err_clear() frees it.

   </details>

3. `app/main.c`: Put the overlay in the stream's top-right corner with axo_props_set_position() and axo_props_set_anchor_point().

   <details><summary>Hint</summary>

   The position runs from -1 to 1 across the stream: (1, -1) is its top-right. The anchor point is the overlay's own point placed there, from 0 to 1: (1, 0) is its top-right corner.

   </details>

4. `app/main.c`: Center the time in the box: cairo_move_to() to where the text must start, from its size in extents.

   <details><summary>Hint</summary>

   Half the space left over on each side: (width - extents.width) / 2. Cairo measures from the text's start point, so subtract the bearings, extents.x_bearing and extents.y_bearing.

   </details>

5. `app/main.c`: Copy the drawing into the overlay's buffer: byte_size bytes from the Cairo surface's memory to data.

   <details><summary>Hint</summary>

   cairo_image_surface_get_data() gives the surface's memory. The check above makes sure the buffer is big enough.

   </details>

6. `app/main.c`: Hand the buffer over with axo_submit_buffer(), so the camera shows it. If that fails, log a warning with the overlay's id and the error, and clear the error.

   <details><summary>Hint</summary>

   Submit even when nothing was drawn: that is how the buffer goes back. Without it, the overlay runs out of buffers.

   </details>

<!-- /exercise-steps -->

The exercise builds with the TODOs open. Until TODO 1, the Axis device doesn't let the app use the overlay service: it logs `Could not start Axoverlay 2: ... Unauthorized Access` and stops, again and again, until the Axis device gives up and shows it as stopped. Stuck? Open a step's hint above, or run `./check.sh` in the `exercise` folder: it shows only the lines where your files differ from the lesson's. The finished code is in [`app/`](app/).

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
In lessons/01-clock/app/main.c, how does the app decide the size and position of the clock for each video stream? What happens when a new stream starts?
```

**Change it.** This is exercise 1 from *Try it yourself*. In **Agent** mode:

```text
In lessons/01-clock, show the date as YYYY-MM-DD on a second, smaller line under the time, and make the overlay taller to fit. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- Look at the video, not just the log: a wrong color or position builds and runs without an error.
- In Cairo the color is a setting that stays until you change it. The text color must be set again after drawing the background. A common mistake is that the assistant draws the time in the background's dark color, so it is almost invisible.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
The date appears, but the time has disappeared. Here is the drawing code you changed:
<paste the function>
```

> [!NOTE]
> **What we saw.** Copilot first made the same color mistake, found it in its own review, and fixed it. The result showed the time in white with the date below it.

## If something goes wrong

<details>
<summary><code>Could not start Axoverlay 2</code></summary>

Check that the manifest has the `overlay` resource above, and that the Axis device has AXIS OS 12.10 up to 13. On an older AXIS OS, use the [legacy version](#the-older-axoverlay-api).

</details>

<details>
<summary><code>undefined symbol: axo_get_aligned_size</code></summary>

The Axis device's Axoverlay 2 is older than the one these lessons need, as on AXIS OS 11.11 and 12.3. Install the [legacy version](#the-older-axoverlay-api) of the app instead, or upgrade the Axis device to AXIS OS 12.10 or newer.

</details>

<details>
<summary><code>error while loading shared libraries: libaxoverlay2.so.2</code></summary>

The camera has no overlay API: it only exists on cameras with an ARTPEC-7, ARTPEC-8 or ARTPEC-9 chip. `cam.sh info` shows your chip as `Soc`. The app can't run on this camera, but [lesson 4](../04-boxes/README.md) can: the Bounding Box API also works on Ambarella CV25 and CV75 cameras.

</details>

<details>
<summary>The text is wider than the box</summary>

The box size is a fraction of the stream's size, which suits wide streams. On a tall, rotated stream (portrait or corridor format) the text is wider than the box. Make the box taller and narrower, or use a smaller font.

</details>

<details>
<summary>No <code>Stream</code> lines in the log</summary>

The app only draws on streams that are running. Open the live view, and a `Stream` line appears within a second.

</details>

<details>
<summary>The clock isn't in a snapshot</summary>

A snapshot taken when no stream is running starts a new stream just for the picture, and the snapshot is taken before your app has drawn on it. Look at the live view, or a recording, instead.

</details>

<details>
<summary>The text is drawn as boxes, or the app is slow to start</summary>

fontconfig couldn't write its cache. Check the `XDG_CACHE_HOME` line, and that it names your app's own folder.

</details>

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`axoverlay2`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/axoverlay2): drawing on the video with Axoverlay 2.
- [`axoverlay`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/axoverlay): the same with the legacy axoverlay API.

## Next

In [lesson 2](../02-values/README.md) the overlay shows live readings from the camera, and its position and colors become settings.
