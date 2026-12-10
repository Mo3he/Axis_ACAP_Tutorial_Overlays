// Overlays 1: a live clock on the video, with the Axoverlay 2 API.
//
// An overlay is a small, mostly transparent picture that the camera blends
// into a video stream. With Axoverlay 2 your app is in charge:
//
//   1. VDO tells the app when a stream starts or stops (stream 0 is a special
//      stream that reports these events for all the others).
//   2. For each stream, the app creates an overlay of the size it wants.
//   3. Whenever it wants to change the picture, the app asks for a free
//      buffer, draws into it with Cairo, and submits it.
//
// The clock is redrawn each time the second changes.

#include <axoverlay2.h>
#include <cairo/cairo.h>
#include <glib-unix.h>
#include <glib.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <time.h>
#include <vdo-error.h>
#include <vdo-stream.h>

#define APP_NAME "ov_clock"

// The clock's size, as a fraction of the stream's width and height.
#define WIDTH_FRACTION 0.22
#define HEIGHT_FRACTION 0.085

// One overlay per stream: what the app needs to draw it.
typedef struct {
    int id;                    // from axo_create_overlay()
    unsigned width, height;    // the part we draw in
    cairo_surface_t* surface;  // where Cairo draws, copied into the overlay's buffer
    size_t byte_size;          // the whole buffer, including padding
} Overlay;

static GHashTable* overlays;  // stream id -> Overlay
static VdoStream* events;     // stream 0: events about all streams

static void draw_clock(cairo_t* cr, double width, double height) {
    // Start from fully transparent: the surface keeps what was drawn last time.
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    // A dark, see-through box with rounded corners, a little away from the
    // edge of the picture.
    double m  = height * 0.15;
    double x0 = m, y0 = m, x1 = width - m, y1 = height - m;
    double r  = (y1 - y0) * 0.25;
    cairo_new_sub_path(cr);
    cairo_arc(cr, x1 - r, y0 + r, r, -G_PI / 2, 0);
    cairo_arc(cr, x1 - r, y1 - r, r, 0, G_PI / 2);
    cairo_arc(cr, x0 + r, y1 - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, x0 + r, y0 + r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.55);
    cairo_fill(cr);

    // The time, in white, centered in the box.
    char text[16];
    time_t now = time(NULL);
    strftime(text, sizeof(text), "%H:%M:%S", localtime(&now));
    cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, (y1 - y0) * 0.65);
    cairo_text_extents_t extents;
    cairo_text_extents(cr, text, &extents);
    // TODO 4: Center the time in the box: cairo_move_to() to where the text must start, from its
    //    size in extents.
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_show_text(cr, text);
}

// Draw a new picture and hand it to the overlay.
static void update(Overlay* overlay) {
    axo_err* error     = NULL;
    axo_buffer* buffer = axo_get_buffer(overlay->id, NULL, &error);
    if (!buffer) {
        // No free buffer right now (the stream is busy or just stopped):
        // skip this update, the next one will catch up.
        axo_err_code code = axo_err_get_code(error);
        if (code != AXO_ERR_WAIT && code != AXO_ERR_NO_STREAM) {
            syslog(LOG_WARNING, "No buffer for overlay %d: %s", overlay->id,
                   axo_err_get_message(error));
        }
        axo_err_clear(&error);
        return;
    }
    // Overlay buffers are device memory, which the processor writes to
    // slowly. Draw in ordinary memory first, then copy it over in one go.
    cairo_t* cr = cairo_create(overlay->surface);
    draw_clock(cr, overlay->width, overlay->height);
    cairo_destroy(cr);
    cairo_surface_flush(overlay->surface);
    char* data = axo_buffer_get_data(buffer, NULL);
    if (data && axo_buffer_get_byte_size(buffer) >= overlay->byte_size) {
        // TODO 5: Copy the drawing into the overlay's buffer: byte_size bytes from the Cairo
        //    surface's memory to data.
    } else {
        syslog(LOG_WARNING, "Overlay %d: the buffer is missing or too small", overlay->id);
    }
    // Submit even when nothing was drawn: that's how the buffer goes back.
    // TODO 6: Hand the buffer over with axo_submit_buffer(), so the camera shows it. If that
    //    fails, log a warning with the overlay's id and the error, and clear the error.
}

// Five times a second: if the second has changed, redraw every overlay.
static gboolean tick(gpointer user_data) {
    (void)user_data;
    static time_t shown = 0;
    time_t now          = time(NULL);
    if (now != shown) {
        shown = now;
        GHashTableIter iter;
        gpointer overlay;
        g_hash_table_iter_init(&iter, overlays);
        while (g_hash_table_iter_next(&iter, NULL, &overlay)) {
            update(overlay);
        }
    }
    return G_SOURCE_CONTINUE;
}

static void add_overlay(unsigned stream_id, unsigned stream_w, unsigned stream_h) {
    axo_err* error = NULL;
    // The size we want, and the size the overlay system needs (it pads the
    // width and height to suit the hardware). We draw in the first, the
    // buffer has the second.
    unsigned width  = stream_w * WIDTH_FRACTION;
    unsigned height = stream_h * HEIGHT_FRACTION;
    unsigned full_w = 0, full_h = 0;
    // TODO 2: Ask axo_get_aligned_size() for the size the overlay system needs for an ARGB32
    //    overlay of width x height, into full_w and full_h. If it fails, log the error, clear it
    //    and return.

    // Top-right corner: position (1, -1) is the stream's top-right, and the
    // anchor point (1, 0) is the overlay's own top-right corner.
    axo_props* props = axo_props_new();
    axo_props_set_format(props, AXO_FORMAT_ARGB32);
    axo_props_set_size(props, full_w, full_h);
    // TODO 3: Put the overlay in the stream's top-right corner with axo_props_set_position() and
    //    axo_props_set_anchor_point().
    axo_match* match = axo_match_new();
    axo_match_stream_id(match, stream_id);
    int id = axo_create_overlay(props, match, &error);
    axo_props_free(props);
    axo_match_free(match);
    if (id < 0) {
        // The stream may already be gone: then VDO tells us so in a moment.
        if (axo_err_get_code(error) != AXO_ERR_NO_STREAM) {
            syslog(LOG_ERR, "Could not create an overlay on stream %u: %s", stream_id,
                   axo_err_get_message(error));
        }
        axo_err_clear(&error);
        return;
    }

    Overlay* overlay   = g_new0(Overlay, 1);
    overlay->id        = id;
    overlay->width     = width;
    overlay->height    = height;
    overlay->surface   = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, full_w, full_h);
    overlay->byte_size = (size_t)full_w * full_h * 4;
    g_hash_table_insert(overlays, GUINT_TO_POINTER(stream_id), overlay);
    syslog(LOG_INFO, "Stream %u (%ux%u): clock is %ux%u", stream_id, stream_w, stream_h, width,
           height);
    update(overlay);
}

static void free_overlay(gpointer data) {
    Overlay* overlay = data;
    axo_remove_overlay(overlay->id, NULL);
    cairo_surface_destroy(overlay->surface);
    g_free(overlay);
}

// VDO reports a stream starting or stopping.
static gboolean on_stream_event(GIOChannel* channel, GIOCondition condition, gpointer loop) {
    (void)channel;
    if (condition & (G_IO_ERR | G_IO_HUP)) {
        syslog(LOG_ERR, "Lost the connection to VDO");
        g_main_loop_quit(loop);
        return G_SOURCE_REMOVE;
    }
    g_autoptr(GError) error = NULL;
    g_autoptr(VdoMap) event = vdo_stream_get_event(events, &error);
    if (!event) {
        if (g_error_matches(error, VDO_ERROR, VDO_ERROR_NO_EVENT)) {
            return G_SOURCE_CONTINUE;  // woken up, but no event yet
        }
        syslog(LOG_ERR, "Could not read a stream event: %s", error->message);
        g_main_loop_quit(loop);
        return G_SOURCE_REMOVE;
    }
    unsigned type = vdo_map_get_uint32(event, "event", 0);
    unsigned id   = vdo_map_get_uint32(event, "id", 0);
    if (type == VDO_STREAM_EVENT_EXISTING || type == VDO_STREAM_EVENT_CREATED) {
        g_autoptr(VdoStream) stream = vdo_stream_get(id, NULL);
        g_autoptr(VdoMap) info      = stream ? vdo_stream_get_info(stream, NULL) : NULL;
        unsigned w                  = info ? vdo_map_get_uint32(info, "width", 0) : 0;
        unsigned h                  = info ? vdo_map_get_uint32(info, "height", 0) : 0;
        if (w && h) {
            add_overlay(id, w, h);
        }
    } else if (type == VDO_STREAM_EVENT_CLOSED) {
        if (g_hash_table_remove(overlays, GUINT_TO_POINTER(id))) {
            syslog(LOG_INFO, "Stream %u stopped", id);
        }
    }
    return G_SOURCE_CONTINUE;
}

static gboolean on_signal(gpointer loop) {
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

int main(void) {
    openlog(APP_NAME, LOG_PID, LOG_USER);
    // Cairo finds fonts with fontconfig, which needs somewhere to write its
    // cache. The app's localdata folder is the one place it may write.
    setenv("XDG_CACHE_HOME", "/usr/local/packages/" APP_NAME "/localdata", 1);

    GMainLoop* loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, on_signal, loop);
    g_unix_signal_add(SIGINT, on_signal, loop);

    // 1. Connect to the overlay service.
    axo_err* axo_error = NULL;
    if (!axo_start(NULL, &axo_error)) {
        syslog(LOG_ERR, "Could not start Axoverlay 2: %s", axo_err_get_message(axo_error));
        return EXIT_FAILURE;
    }
    overlays = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, free_overlay);

    // 2. Listen for streams that want overlays (some, like the AI app's
    //    frames in the computer vision track, don't).
    GError* error = NULL;
    events        = vdo_stream_get(0, &error);
    VdoMap* filter = vdo_map_new();
    vdo_map_set_string(filter, "filter", "overlay");
    int fd = -1;
    if (!events || !vdo_stream_attach(events, filter, &error) ||
        (fd = vdo_stream_get_event_fd(events, &error)) < 0) {
        syslog(LOG_ERR, "Could not watch video streams: %s", error ? error->message : "?");
        return EXIT_FAILURE;
    }
    g_object_unref(filter);
    GIOChannel* channel = g_io_channel_unix_new(fd);
    g_io_add_watch(channel, G_IO_IN | G_IO_PRI | G_IO_ERR | G_IO_HUP, on_stream_event, loop);
    syslog(LOG_INFO, "Clock ready: one overlay for each video stream");

    // 3. Check the time five times a second, and redraw when it changes.
    g_timeout_add(200, tick, NULL);
    g_main_loop_run(loop);

    g_hash_table_destroy(overlays);
    g_io_channel_unref(channel);
    g_object_unref(events);
    axo_stop(NULL);
    g_main_loop_unref(loop);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
