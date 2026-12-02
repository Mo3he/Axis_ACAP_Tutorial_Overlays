---
title: Live values, your style
summary: Show live readings from the camera in a styled panel, and let people choose its corner, colors and title in the camera's settings.
time: 30 minutes
needs: Lesson 1
code: yes
---

# Lesson 2: Live values, your style

## What you'll learn

- How to lay out several lines of text as a small table
- How to read values from Linux on the camera: temperature, load, memory, uptime
- How to make an overlay's look a **setting**, applied the moment it changes
- How to move an overlay after it's created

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
| Uptime | `/proc/uptime`: seconds since the camera started |

![A dark panel titled Camera with Temperature 32.0 °C, CPU load 0.63, Memory 64 % and Uptime 2d 11:45](images/values.webp "The panel in the bottom-left corner of the live video")

## Build, install and run

<!-- tabs:install -->
### cam.sh

```sh
cd ../02-values
./build.sh
cam.sh install build/Overlay_2_Values_1_0_0_aarch64.eap
cam.sh start ov_values
cam.sh logs ov_values
```

### curl

```sh
cd ../02-values
./build.sh
curl --anyauth -u "$CAM_USER:$CAM_PASS" -F packfil=@build/Overlay_2_Values_1_0_0_aarch64.eap \
  "http://$CAM/axis-cgi/applications/upload.cgi"
curl --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/applications/control.cgi?action=start&package=ov_values"
curl -s --anyauth -u "$CAM_USER:$CAM_PASS" \
  "http://$CAM/axis-cgi/admin/systemlog.cgi" | grep ov_values
```
<!-- /tabs -->

## What you should see

```text
ov_values[557179]: Settings: Title='Camera' Position=bottomLeft TextColor=#ffffff BackgroundOpacity=60
ov_values[557179]: Values overlay 448x224: Temperature 32.0 °C, CPU load 0.65, Memory 64 %, Uptime 2d 11:45
```

The panel is in the bottom-left corner of the live view, and updates every two seconds. Now restyle it while it runs:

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
  --data-urlencode "root.ov_values.Position=topRight" \
  --data-urlencode "root.ov_values.TextColor=#ffcc00" \
  --data-urlencode "root.ov_values.Title=Test room"
```

### Web page

Go to **Apps**, open the menu of **Overlay 2 Values** and choose **Settings**. `Position` is a list, because the manifest says it's an `enum`.
<!-- /tabs -->

The panel jumps to the top-right corner, in yellow, at once.

> [!NOTE]
> Overlays from different apps simply stack. The camera's own date and time are in the top-left corner by default, and lesson 1's clock in the top right: pick a free corner, or stop the other apps.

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

An `enum` lists the allowed values, separated by commas. Each is `value|Nice name`: the app sees the value, and the settings page shows the nice name. The camera rejects any other value.

### 2. Apply settings the moment they change

This is the pattern from [Foundations lesson 2](https://axis.mohome.net/Axis_ACAP_Tutorials/02-parameters/): the callback only schedules the work, and `apply_settings()` runs on the main loop.

```c
app.position = parse_position(position);
parse_color(color, app.color);
...
axoverlay_set_overlay_position(app.overlay_id, app.position, 0, 0, &error);
redraw();
```

`axoverlay_set_overlay_position()` moves the overlay without creating a new one. Like creating one, it must not be called from inside the render callback.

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

## Try it yourself

1. **A fifth reading.** Add the number of running processes (the fourth field of `/proc/loadavg`, such as `3/180`).
2. **Font size as a setting.** Add a `TextSize` setting and scale the overlay with `axoverlay_set_overlay_size()`.
3. **Warn when hot.** Draw the temperature in red above 60 °C.
4. **Hide it.** Add an `Enabled` setting (`bool:no,yes`) that draws nothing when off.

## If something goes wrong

<details>
<summary><code>Error setting 'root.ov_values.Position'</code></summary>

The value isn't in the `enum` list. Values are case-sensitive: `topRight`, not `TopRight`.

</details>

<details>
<summary>A changed <code>enum</code> list doesn't show up</summary>

The camera keeps a setting's definition when you upgrade an app. Remove the app, then install it again.

</details>

<details>
<summary>The log says <code>TextColor '...' is not like #ffcc00</code></summary>

The color must be `#` and exactly six hexadecimal digits. On the command line, put it in quotes: an unquoted `#` starts a comment in the shell.

</details>

## Next

[Lesson 3](../03-graphics/README.md) goes beyond text: a graph, a gauge and an icon, all drawn with Cairo paths.
