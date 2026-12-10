# Exercise: 01-clock

This is the lesson's app with 6 pieces taken out. Fill in each TODO, then build and install it as in the lesson. The [lesson](../README.md#build-it-yourself) explains each step; the finished code is in [../app](../app).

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


To compare your files with the lesson's, run `./check.sh` in this folder. It shows only the lines that differ.

This folder is generated from the lesson by `tools/exercises.mjs`; change the lesson and `exercise.json`, not these files.
