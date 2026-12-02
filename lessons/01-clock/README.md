---
title: A clock on the video
summary: Draw your own text on the live video with axoverlay and Cairo, and keep it up to date. The basis of every overlay app.
time: 30 minutes
needs: ACAP Foundations
code: yes
---

# Lesson 1: A clock on the video

## What you'll learn

- What an **overlay** is, and how the camera blends it into every stream
- How **axoverlay** asks your app to draw, and **Cairo** does the drawing
- How to size and place an overlay so it looks the same on any camera
- How to redraw it when something changes

## The idea

An **overlay** is a small, mostly transparent picture that the camera blends into the video. It appears in the live view, in recordings and in every stream, at every resolution. The camera already uses overlays for its own date and time text.

Your app never touches the video itself. It asks the camera's overlay service for a picture of a certain size in a certain place, and the service calls your app back whenever it needs the picture drawn:

```sequence
App [ov_clock] | Overlay service [in the camera] | Video [every stream]
App -> Overlay service: `axoverlay_create_overlay()`: 416x80, top right
App -> Overlay service: `axoverlay_redraw()`, once a second
Overlay service -> App: render callback, with a Cairo context
App: draws the box and the time
Overlay service -> Video: blends the picture into each frame
```

**Cairo** is a 2D drawing library: you set a color, describe a shape (a rectangle, an arc, some text) and fill it. The overlay service hands your render callback a Cairo "context" that draws straight into the overlay's picture.

![A dark rounded box with the current time in the top-right corner of the video](images/clock.webp "The clock in the corner of the live video")

## Build, install and run

If you haven't done the [ACAP Foundations](https://axis.mohome.net/Axis_ACAP_Tutorials/) yet, do lessons 0 and 1 there first: they set up Docker or Podman, `camera.env` and `cam.sh`. Then get this track's code and build the lesson:

<!-- tabs:install -->
### cam.sh

```sh
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_Overlays.git
cd Axis_ACAP_Tutorial_Overlays/lessons/01-clock
./build.sh
cam.sh install build/Overlay_1_Clock_1_0_0_aarch64.eap
cam.sh start ov_clock
cam.sh logs ov_clock
```

### curl

```sh
git clone https://github.com/Mo3he/Axis_ACAP_Tutorial_Overlays.git
cd Axis_ACAP_Tutorial_Overlays/lessons/01-clock
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/Overlay_1_Clock_1_0_0_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=ov_clock"
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep ov_clock
```
<!-- /tabs -->

`cam.sh` comes from the Foundations repository. If your new terminal doesn't find it, run `source camera.env` in the `Axis_ACAP_Tutorials` folder first. Each `cam.sh` command prints the `curl` request it sends to the camera's VAPIX API; [Foundations lesson 1](https://axis.mohome.net/Axis_ACAP_Tutorials/01-hello/) lists them all.

## What you should see

```text
ov_clock[559042]: Clock overlay 416x80 on a 1920x1080 camera
ov_clock[559042]: Stream 1920x1080 (rotation 0): clock is 416x80
```

Open the camera's live view: the clock is in the top-right corner, ticking. The second line appears each time a stream starts, such as when you open the live view.

## How the code works

Open [`app/main.c`](app/main.c).

### 1. Permission to use the overlay service

The overlay service is reached over **D-Bus**, the camera's internal message system. An app may only call the D-Bus services its manifest lists:

```json
"resources": {
  "dbus": {
    "requiredMethods": ["com.axis.Graphics2.*", "com.axis.Overlay2.*"]
  }
}
```

### 2. Connect, and say how you'll draw

```c
axoverlay_init_axoverlay_settings(&settings);
settings.render_callback     = render;
settings.adjustment_callback = adjust;
settings.backend             = AXOVERLAY_CAIRO_IMAGE_BACKEND;
axoverlay_init(&settings, &error);
```

`render` is called to draw, and `adjust` when a stream starts or changes. The Cairo backend means the app draws with Cairo.

### 3. Ask for an overlay

```c
gint max_w = axoverlay_get_max_resolution_width(1, &error);
...
data.postype    = AXOVERLAY_TOP_RIGHT;
data.width      = (gint)(max_w * WIDTH_FRACTION) / 16 * 16;
data.height     = (gint)(max_h * HEIGHT_FRACTION) / 16 * 16;
data.colorspace = AXOVERLAY_COLORSPACE_ARGB32;
overlay_id      = axoverlay_create_overlay(&data, NULL, &error);
```

- The size is for the camera's **largest** picture, here 22% of its width. The service scales it down for smaller streams, so the clock looks the same in all of them, and on a 4K camera too.
- Widths and heights must be **multiples of 16**: `/ 16 * 16` rounds down.
- `ARGB32` gives every pixel a full color and its own transparency.
- `AXOVERLAY_TOP_RIGHT` pins it to a corner. The other choices are the other three corners, or your own position.

### 4. Draw

```c
cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
cairo_set_source_rgba(cr, 0, 0, 0, 0);
cairo_paint(cr);                       // clear to fully transparent
...
cairo_set_source_rgba(cr, 0, 0, 0, 0.55);
cairo_fill(cr);                        // the dark box, 55% opaque
...
cairo_set_font_size(cr, (y1 - y0) * 0.65);
cairo_show_text(cr, text);             // the time, in white
```

The picture keeps what you drew last time, so each render starts by painting it fully transparent. Every size is a fraction of the overlay's `width` and `height`, which is what lets the service scale it.

### 5. Redraw when the time changes

```c
g_timeout_add(200, tick, NULL);
```

Five times a second, `tick()` checks the clock, and only when the second has changed does it call `axoverlay_redraw()`. Checking often keeps the clock within a fifth of a second of the real time, while drawing only once a second keeps the work small.

### 6. Fonts need somewhere to write

```c
setenv("XDG_CACHE_HOME", "/usr/local/packages/" APP_NAME "/localdata", 1);
```

Cairo finds fonts with **fontconfig**, which keeps a cache. An app may only write in its own `localdata` folder, so the cache goes there.

## Try it yourself

1. **Add the date.** Show `%Y-%m-%d` on a second, smaller line. Make the overlay taller to fit.
2. **Another corner.** Move the clock to the bottom-left with `AXOVERLAY_BOTTOM_LEFT`.
3. **Colors.** Make the text green, or the box fully opaque. What happens with an alpha of 0?
4. **A countdown.** Show the seconds left until the next full hour.

## If something goes wrong

<details>
<summary><code>Could not start axoverlay</code></summary>

Check that the manifest has the `dbus` section above. Without it the app isn't allowed to talk to the overlay service.

</details>

<details>
<summary>The clock isn't in a snapshot</summary>

A snapshot taken when no stream is running is captured the moment the video starts, before your app has drawn anything. Look at the live view, or a recording, instead.

</details>

<details>
<summary>The text is drawn as boxes, or the app is slow to start</summary>

fontconfig couldn't write its cache. Check the `XDG_CACHE_HOME` line, and that it names your app's own folder.

</details>

## Next

In [lesson 2](../02-values/README.md) the overlay shows live readings from the camera, and its position and colors become settings.
