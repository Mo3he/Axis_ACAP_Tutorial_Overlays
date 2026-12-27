---
title: Graphics on the video
summary: Draw a live graph, a gauge and a vector icon with Cairo paths. Shapes that scale to any stream and need no image files.
time: 30 to 60 minutes
needs: Lesson 2
code: yes
---

# Lesson 3: Graphics on the video

## What you'll learn

- How Cairo draws with **paths**: lines, arcs, fills and strokes
- How to keep a short history of values and draw it as a **graph**
- How to draw a **gauge** with arcs, and color it by value
- How to draw an **icon** from shapes instead of an image file

## The idea

Text tells people a number; graphics show them at a glance whether it's normal. This app draws one panel in the bottom-right corner with three things in it:

- a line graph of the CPU load average over the last minute
- a thermometer icon
- a gauge for the chip temperature, green when cool and red when hot

![Inside the camera, every second the app, ov_graphics: 1, reads the CPU load from /proc/loadavg and the temperature from /sys, and keeps the last 60 load values. 2, draws one panel with Cairo: a line graph of the load history, a thermometer icon, and a gauge of the temperature. 3, submits it to each stream's overlay. 4, the overlay service blends it into the stream.](images/how-it-works.webp)

![A dark panel with a green line graph titled CPU load, last minute, a red and white thermometer, and a round gauge reading 53°](images/graphics.webp "The panel on the live video")

Everything in Cairo is drawn the same way:

1. **Describe a path**: `cairo_move_to()`, `cairo_line_to()`, `cairo_arc()`, `cairo_rectangle()`. Nothing is drawn yet.
2. **Set how it looks**: `cairo_set_source_rgb()` for the color, `cairo_set_line_width()` for the thickness.
3. **Paint it**: `cairo_stroke()` draws along the path, `cairo_fill()` fills it in.

## Build, install and run

Overlays from different apps stack on the same video, so stop the earlier lessons' apps first:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh stop ov_clock
cam.sh stop ov_values
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=stop&package=ov_clock"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=stop&package=ov_values"
```
<!-- /tabs -->

If you opened a new terminal, load `camera.env` first. Then move to this lesson's folder, and build, install and start the app:

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap/Axis_ACAP_Tutorial_Overlays/lessons/03-graphics
./build.sh
cam.sh install build/Overlay_3_Graphics_1_1_1_aarch64.eap
cam.sh start ov_graphics
cam.sh logs ov_graphics
```

### curl

```sh
cd ~/acap/Axis_ACAP_Tutorial_Overlays/lessons/03-graphics
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/Overlay_3_Graphics_1_1_1_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=ov_graphics"
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i ov_graphics
```
<!-- /tabs -->

## What you should see

The app logs this:

```text
ov_graphics[3356141]: Graphics ready: CPU load 1.84, temperature 52.0 °C
ov_graphics[3356141]: Stream 2076 (3840x2160): panel is 1305x432
```

Watch the panel in the live view for a minute. The graph moves left, one point per second. It shows the kernel's one-minute load average from `/proc/loadavg`, which changes in steps about every 5 seconds and rises over about a minute, so expect slow ramps, not spikes. This is optional: to make it rise, start an app that keeps the main processor busy, such as the classifier from [computer vision lesson 2](https://axis.mohome.net/Axis_ACAP_Tutorial_CV/02-classify/) set to run on the CPU (its "Run it on the CPU" exercise). On the AI accelerator (DLPU), the classifier hardly changes the CPU load.

## How the code works

Open [`app/main.c`](app/main.c).

### 1. A minute of history

```c
memmove(load_history, load_history + 1, (HISTORY - 1) * sizeof(double));
load_history[HISTORY - 1] = read_number("/proc/loadavg");
```

Every second the oldest value moves out on the left, and the newest goes in on the right.

### 2. The graph: one path, stroked and filled

```c
cairo_move_to(cr, x, y + h - load_history[0] / top * h);
for (int i = 1; i < HISTORY; i++) {
    cairo_line_to(cr, x + w * i / (HISTORY - 1), y + h - load_history[i] / top * h);
}
cairo_stroke_preserve(cr);   // draw the line, and keep the path
cairo_line_to(cr, x + w, y + h);
cairo_line_to(cr, x, y + h);
cairo_close_path(cr);
cairo_fill(cr);              // fill the area under it, see-through
```

`HISTORY` is 60, the number of values kept. `top` is the value at the top of the graph: at least 1, and larger if any load in the history is larger. So the graph scales itself and the line never leaves the box.

Screen coordinates grow **downwards**, so a high value means a small `y`: `y + h - value * h`. `cairo_stroke_preserve()` draws the line but keeps the path, so the same path can be closed along the bottom and filled.

### 3. The gauge: two arcs

```c
cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);                  // round ends on the arcs
cairo_arc(cr, cx, cy, radius, start, start + sweep);           // the gray track
cairo_stroke(cr);
cairo_set_source_rgb(cr, MIN(1, share * 2), MIN(1, 2 - share * 2), 0.2);
cairo_arc(cr, cx, cy, radius, start, start + sweep * share);   // the colored part
cairo_stroke(cr);
```

Angles are in radians, measured clockwise from 3 o'clock. The gauge starts at `0.75 * G_PI` (lower left) and sweeps three quarters of a circle. `share` is how far the temperature is between 20 and 80 °C; the color goes from green through yellow to red as it grows. `CAIRO_LINE_CAP_ROUND` gives the arcs round ends.

### 4. An icon made of shapes

```c
rounded_box(cr, x - tube / 2, y, tube, h - bulb, tube / 2);   // the tube
cairo_fill(cr);
cairo_arc(cr, x, y + h - bulb, bulb, 0, 2 * G_PI);            // the bulb
cairo_fill(cr);
```

A white tube and a white circle, then a smaller red tube and circle inside them. Drawn like this, the icon stays sharp at any size and needs no image file in the package.

## The older axoverlay API

The [`legacy/`](legacy/) folder has this lesson's app written with the deprecated **axoverlay** API, for comparison with code you may meet elsewhere. Build it with `./build.sh` in that folder; it builds `build/Overlay_3_Graphics_legacy_1_0_2_aarch64.eap`. Install and start it the same way as [lesson 1's legacy clock](../01-clock/README.md#the-older-axoverlay-api), with `ov_graphics` as the app name; lesson 1 also explains the differences.

**Before AXIS OS 12.10, use this version:** older versions, such as AXIS OS 11.11 and 12.3, have an older Axoverlay 2 that lacks functions these lessons use, so the Axoverlay 2 app stops with `undefined symbol: axo_get_aligned_size`. The legacy version works there.

## Try it yourself

1. **A memory graph.** Add a second line, in another color, for memory use from `/proc/meminfo`.
2. **Scale labels.** Write the graph's top value next to its top-left corner.
3. **Your own icon.** Draw a small lightning bolt next to the CPU graph with `cairo_move_to()` and a few `cairo_line_to()` calls.
4. **Smoother.** Use `cairo_curve_to()` instead of straight lines between points.

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
In lessons/03-graphics/app/main.c, how does the app keep the last values for the graph, and how does it scale them to the panel?
```

**Change it.** This is exercise 1 from *Try it yourself*. In **Agent** mode:

```text
In lessons/03-graphics, add a second line to the graph, in another color, for memory use from /proc/meminfo. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- Memory use is `MemTotal - MemAvailable`, as a percentage of `MemTotal`.
- The two lines have different scales: memory in percent, CPU load scaled to its own maximum. Without a legend nobody can tell them apart. Ask for one, or a different title.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
The memory line stays at 0. Here is what the app logs:
<paste the log lines>
```

> [!NOTE]
> **What we saw.** Copilot's version drew a blue memory line over the green CPU graph on our camera, with the title `CPU load / memory use (%)`, which suggests both are percentages.

## If something goes wrong

<details>
<summary><code>undefined symbol: axo_get_aligned_size</code></summary>

The Axis device's Axoverlay 2 is older than the one these lessons need, as on AXIS OS 11.11 and 12.3. Install the [legacy version](#the-older-axoverlay-api) of the app instead, or upgrade the Axis device to AXIS OS 12.10 or newer.

</details>

<details>
<summary>The graph is upside down</summary>

`y` grows downwards in Cairo. A value of 0 belongs at the bottom, `y + h`, not at the top.

</details>

<details>
<summary>A shape picks up lines from the one before</summary>

Paths continue until they are stroked or filled. Start a separate shape with `cairo_new_sub_path()` or `cairo_new_path()`, or stroke the first one before you begin the next.

</details>

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`axoverlay2`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/axoverlay2): drawing on the video with Axoverlay 2.
- [`axoverlay`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/axoverlay): the same with the legacy axoverlay API.

## Next

In [lesson 4](../04-boxes/README.md) the overlay shows what an AI model sees: boxes around the objects it detects.
