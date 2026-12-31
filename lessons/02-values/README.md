---
title: Live values, your style
summary: Show live readings from the Axis device in a styled panel, and let people choose its corner, colors and title in the Axis device's settings.
time: 30 to 60 minutes
needs: Lesson 1
code: yes
---

# Lesson 2: Live values, your style

## What you'll learn

- How to lay out several lines of text as a small table
- How to read values from Linux on the Axis device: temperature, load, memory, uptime
- How to make an overlay's look a **setting**, applied the moment it changes
- How to move an overlay after it's created, with `axo_adjust_overlay()`

## The idea

Lesson 1's clock was fixed: one corner, one color. This app shows a small panel of live readings, and four settings decide how it looks:

| Setting | Default | What it does |
| --- | --- | --- |
| `Title` | `Camera` | The panel's heading |
| `Position` | `bottomLeft` | Which corner: top left, top right, bottom left or bottom right |
| `TextColor` | `#ffffff` | The text color, as a web color like `#ffcc00` |
| `BackgroundOpacity` | `60` | How solid the background is, from 0 (invisible) to 100 |

The readings come straight from Linux, the same files any Linux program reads:

| Reading | File |
| --- | --- |
| Temperature | `/sys/class/thermal/thermal_zone0/temp`, in thousandths of a degree |
| CPU load | `/proc/loadavg`: how many programs on average want the processor |
| Memory | `/proc/meminfo`: `MemTotal` and `MemAvailable` |
| Uptime | `/proc/uptime`: seconds since the Axis device started |

![Inside the camera: 1, every two seconds the app, ov_values, reads the temperature, load, memory and uptime from Linux files in /proc and /sys. 2, it draws the panel and submits it to each stream's overlay. 3, when someone changes the Title, Position, TextColor or BackgroundOpacity setting, the camera tells the app. 4, it moves the overlays with axo_adjust_overlay and redraws them. The overlay service blends the panel into every stream.](images/how-it-works.webp)

![A see-through dark panel titled Camera with Temperature 53.0 °C, CPU load 2.84, Memory 87 % and Uptime 4d 09:50](images/values.webp "The panel on the live video")

## Build, install and run

Overlays from different apps stack on the same video, so stop the earlier lessons' apps first:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh stop ov_clock
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=stop&package=ov_clock"
```
<!-- /tabs -->

If you opened a new terminal, load `camera.env` first (`. ~/acap/Axis_ACAP_Tutorials/camera.env`). Then move to this lesson's folder, and build, install and start the app:

<!-- tabs:install -->
### cam.sh

```sh
cd ~/acap/Axis_ACAP_Tutorial_Overlays/lessons/02-values
./build.sh
cam.sh install build/Overlay_2_Values_1_1_3_aarch64.eap
cam.sh start ov_values
cam.sh logs ov_values
```

### curl

```sh
cd ~/acap/Axis_ACAP_Tutorial_Overlays/lessons/02-values
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/Overlay_2_Values_1_1_3_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=ov_values"
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep -i ov_values
```
<!-- /tabs -->

## What you should see

The app logs this:

```text
ov_values[3353198]: Settings: Title='Camera' Position=bottomLeft TextColor=#ffffff BackgroundOpacity=60
ov_values[3353198]: Values: Temperature 52.0 °C, CPU load 2.04, Memory 84 %, Uptime 4d 07:37
ov_values[3353198]: Stream 2076 (3840x2160): panel is 921x475
```

The panel is in the bottom-left corner of the live view, and updates every two seconds. Like the clock, the app makes one panel for each stream that starts. Now restyle it while it runs:

<!-- tabs:install -->
### cam.sh

```sh
cam.sh set ov_values Position topRight
cam.sh set ov_values TextColor '#ffcc00'
cam.sh set ov_values Title 'Test room'
```

### curl

```sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" --get "http://$CAM/axis-cgi/param.cgi?action=update" \
  --data-urlencode 'root.ov_values.Position=topRight' \
  --data-urlencode 'root.ov_values.TextColor=#ffcc00' \
  --data-urlencode 'root.ov_values.Title=Test room'
```

### Web page

Go to **Apps**, open the menu of **Overlay 2 Values** and choose **Settings**. `Position` is a list, because the manifest says it's an `enum`.
<!-- /tabs -->

> [!NOTE]
> The Axis device tells the app when a setting changes. Right after the app starts, the first change can take up to a minute to show; after that, changes show within a few seconds. If nothing moves, wait a little and look for a new `Settings:` line in the log. It shows the app has the new values. If none comes, restart the app: now and then the device doesn't pass on a change made right after a start, but the app reads all its settings when it starts. The camera's own date and time are in the top-left corner by default, and overlays from different apps stack, so pick a free corner.

The panel moves to the top-right corner, in yellow, as soon as the change arrives.

## How the code works

Open [`app/main.c`](app/main.c). The overlay itself is set up exactly as in lesson 1.

### 1. A setting with a fixed list of choices

```json
{
  "name": "Position",
  "default": "bottomLeft",
  "type": "enum:topLeft|Top left, topRight|Top right, bottomLeft|Bottom left, bottomRight|Bottom right"
}
```

An `enum` lists the allowed values, separated by commas. Each is `value|Nice name`: the app sees the value, and the settings page shows the nice name. The Axis device rejects any other value.

### 2. Apply settings the moment they change

This is the pattern from [Foundations lesson 2](https://axis.mohome.net/Axis_ACAP_Tutorials/02-parameters/): the callback only keeps the new value and schedules the work, and `apply_settings()` runs on the main loop.

```c
Corner moved = parse_corner(position);
parse_color(color, app.color);
...
axo_props* props = axo_props_new();
set_corner(props, moved);                       // a new position and anchor point
axo_adjust_overlay(overlay->id, props, &error); // for each stream's overlay
...
update_all();                                   // redraw with the new colors
```

`axo_adjust_overlay()` changes an overlay's properties without creating it again, and without redrawing it. An `axo_props` object holds overlay properties (position, size, format and so on), as in lesson 1. A blank one means "change nothing"; the app only sets the position and anchor point. The four corners are a small table in the code:

| Corner | Position (x, y) | Anchor point (x, y) |
| --- | --- | --- |
| `topLeft` | -1, -1 | 0, 0 |
| `topRight` | 1, -1 | 1, 0 |
| `bottomLeft` | -1, 1 | 0, 1 |
| `bottomRight` | 1, 1 | 1, 1 |

### 3. Web colors to Cairo colors

```c
sscanf(text, "#%02x%02x%02x", &r, &g, &b);
rgb[0] = r / 255.0;
```

`#ffcc00` is three hexadecimal bytes: red, green and blue from 0 to 255. Cairo wants each from 0.0 to 1.0.

### 4. A table of text

```c
cairo_move_to(cr, m + pad, baseline);
cairo_show_text(cr, app.labels[i]);            // label on the left
cairo_text_extents(cr, app.values[i], &e);
cairo_move_to(cr, width - m - pad - e.x_advance, baseline);
cairo_show_text(cr, app.values[i]);            // value, right-aligned
```

`cairo_text_extents()` measures text before drawing it. `x_advance` is how far the text reaches, so starting it that far from the right edge lines all the values up on the right.

## The older axoverlay API

The [`legacy/`](legacy/) folder has this lesson's app written with the deprecated **axoverlay** API, for comparison with code you may meet elsewhere. Build it with `./build.sh` in that folder; it builds `build/Overlay_2_Values_legacy_1_0_2_aarch64.eap`. Install and start it the same way as [lesson 1's legacy clock](../01-clock/README.md#the-older-axoverlay-api), with `ov_values` as the app name; lesson 1 also explains the differences.

**Before AXIS OS 12.10, use this version:** older versions, such as AXIS OS 11.11 and 12.3, have an older Axoverlay 2 that lacks functions these lessons use, so the Axoverlay 2 app stops with `undefined symbol: axo_get_aligned_size`. The legacy version works there.

## Try it yourself

1. **A fifth reading.** Add the number of running processes (the fourth field of `/proc/loadavg`, such as `3/180`).
2. **Font size as a setting.** Add a `TextSize` setting and make the panels bigger or smaller. A new size means new buffers, so remove each overlay and create it again (`axo_adjust_overlay()` can't always resize).
3. **Warn when hot.** Draw the temperature in red above 60 °C.
4. **Hide it.** Add an `Enabled` setting (`bool:no,yes`) that draws nothing when off.

## Build it with AI

An AI assistant can explain this app, change it, and help when something breaks. [Foundations lesson 6](https://axis.mohome.net/Axis_ACAP_Tutorials/06-ai/) sets up VS Code with GitHub Copilot for these repositories and shows how to review what it does; the prompts work in other AI assistants too. Try the *Change it* exercise below yourself first, then with the assistant, and compare.

**Understand it.** In **Ask** mode:

```text
In lessons/02-values/app/main.c, why does the app create the overlay again when axo_adjust_overlay() fails?
```

**Change it.** This is exercise 3 from *Try it yourself*. In **Agent** mode:

```text
In lessons/02-values, draw the temperature in red when it is above 60 °C. Then build the lesson with ./build.sh and fix any errors.
```

**Check its work** before you keep it:

- The red is tied to the temperature value, not to "the first row". If you reorder the rows, it should still be the temperature that turns red.
- An Axis device rarely reaches 60 °C. To see the red, lower the limit to just below the current temperature for a test, then put it back.

**When it goes wrong**, paste the exact lines, not a description of them:

```text
The temperature never turns red, even with the limit at 20 °C. The log says:
<paste the log lines>
```

> [!NOTE]
> **What we saw.** Copilot also handled a temperature that can't be read: it then stays white.

## If something goes wrong

<details>
<summary><code>undefined symbol: axo_get_aligned_size</code></summary>

The Axis device's Axoverlay 2 is older than the one these lessons need, as on AXIS OS 11.11 and 12.3. Install the [legacy version](#the-older-axoverlay-api) of the app instead, or upgrade the Axis device to AXIS OS 12.10 or newer.

</details>

<details>
<summary><code>Error setting 'root.ov_values.Position'</code></summary>

The value isn't in the `enum` list. Values are case-sensitive: `topRight`, not `TopRight`.

</details>

<details>
<summary>A changed <code>enum</code> list doesn't show up</summary>

The Axis device keeps a setting's definition when you upgrade an app. Remove the app, then install it again.

</details>

<details>
<summary>The log says <code>TextColor '...' is not like #ffcc00</code></summary>

The color must be `#` and exactly six hexadecimal digits. On the command line, put it in quotes: an unquoted `#` starts a comment in the shell.

</details>

## Axis's examples

Axis's own example code for the same thing, to compare with:

- [`axoverlay2`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/axoverlay2): drawing on the video with Axoverlay 2.
- [`axoverlay`](https://github.com/AxisCommunications/acap-native-sdk-examples/tree/main/axoverlay): the same with the legacy axoverlay API.

## Next

[Lesson 3](../03-graphics/README.md) goes beyond text: a graph, a gauge and an icon, all drawn with Cairo paths.
