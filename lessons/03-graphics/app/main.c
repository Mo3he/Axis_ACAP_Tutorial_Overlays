// Overlays 3: graphics on the video, with Axoverlay 2.
//
// Text is only the start. Cairo draws with paths: you move a pen, add lines,
// arcs and curves, then fill or stroke the shape. This app draws three
// things in one panel at the bottom-right of the picture:
//
//   - a line graph of the CPU load over the last minute
//   - a gauge (an arc) showing the chip temperature
//   - a thermometer icon, drawn from simple shapes instead of an image file
//
// Everything is measured in fractions of the overlay's size, so it scales
// with the stream.

#include <axoverlay2.h>
#include <cairo/cairo.h>
#include <glib-unix.h>
#include <glib.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <vdo-error.h>
#include <vdo-stream.h>

#define APP_NAME "ov_graphics"
#define WIDTH_FRACTION 0.34
#define HEIGHT_FRACTION 0.2
#define HISTORY 60     // seconds of CPU load in the graph
#define TEMP_MIN 20.0  // gauge range, °C
#define TEMP_MAX 80.0

static double load_history[HISTORY];  // oldest first
static double temperature = 0;

// --- Readings ------------------------------------------------------------

static double read_number(const char* path) {
    g_autofree gchar* text = NULL;
    return g_file_get_contents(path, &text, NULL, NULL) ? g_ascii_strtod(text, NULL) : 0;
}

static void read_values(void) {
    memmove(load_history, load_history + 1, (HISTORY - 1) * sizeof(double));
    load_history[HISTORY - 1] = read_number("/proc/loadavg");
    temperature               = read_number("/sys/class/thermal/thermal_zone0/temp") / 1000.0;
}

// --- Drawing helpers -----------------------------------------------------

static void rounded_box(cairo_t* cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -G_PI / 2, 0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0, G_PI / 2);
    cairo_arc(cr, x + r, y + h - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, x + r, y + r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
}

static void label(cairo_t* cr, double x, double y, double size, const char* text) {
    cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, size);
    cairo_move_to(cr, x, y);
    cairo_show_text(cr, text);
}

// The CPU load graph: a filled area under a line, inside (x, y, w, h).
static void draw_graph(cairo_t* cr, double x, double y, double w, double h) {
    double top = 1.0;  // the graph's top value: at least 1, more if needed
    for (int i = 0; i < HISTORY; i++) {
        top = MAX(top, load_history[i]);
    }
    // Faint grid lines at a quarter, half and three quarters.
    cairo_set_source_rgba(cr, 1, 1, 1, 0.15);
    cairo_set_line_width(cr, h * 0.01);
    for (int i = 1; i < 4; i++) {
        cairo_move_to(cr, x, y + h * i / 4);
        cairo_line_to(cr, x + w, y + h * i / 4);
    }
    cairo_stroke(cr);

    // The line, one point per second, left (oldest) to right (now).
    cairo_move_to(cr, x, y + h - load_history[0] / top * h);
    for (int i = 1; i < HISTORY; i++) {
        cairo_line_to(cr, x + w * i / (HISTORY - 1), y + h - load_history[i] / top * h);
    }
    cairo_set_source_rgb(cr, 0.29, 0.87, 0.5);
    cairo_set_line_width(cr, h * 0.025);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
    cairo_stroke_preserve(cr);  // keep the path to fill under it
    cairo_line_to(cr, x + w, y + h);
    cairo_line_to(cr, x, y + h);
    cairo_close_path(cr);
    cairo_set_source_rgba(cr, 0.29, 0.87, 0.5, 0.25);
    cairo_fill(cr);
}

// The temperature gauge: a gray track and a colored arc, from the lower left
// round to the lower right, like a speedometer.
static void draw_gauge(cairo_t* cr, double cx, double cy, double radius) {
    double start = G_PI * 0.75, sweep = G_PI * 1.5;
    double share = CLAMP((temperature - TEMP_MIN) / (TEMP_MAX - TEMP_MIN), 0, 1);

    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_width(cr, radius * 0.22);
    cairo_set_source_rgba(cr, 1, 1, 1, 0.2);
    cairo_arc(cr, cx, cy, radius, start, start + sweep);
    cairo_stroke(cr);

    // Green when cool, through yellow, to red when hot.
    cairo_set_source_rgb(cr, MIN(1, share * 2), MIN(1, 2 - share * 2), 0.2);
    cairo_arc(cr, cx, cy, radius, start, start + sweep * share);
    cairo_stroke(cr);

    char text[16];
    g_snprintf(text, sizeof(text), "%.0f°", temperature);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, radius * 0.6);
    cairo_text_extents_t e;
    cairo_text_extents(cr, text, &e);
    cairo_move_to(cr, cx - e.width / 2 - e.x_bearing, cy - e.height / 2 - e.y_bearing);
    cairo_show_text(cr, text);
}

// A thermometer: a rounded tube and a bulb, then the "mercury" inside.
// No image file needed, and it stays sharp at any size.
static void draw_thermometer(cairo_t* cr, double x, double y, double h) {
    double tube = h * 0.22, bulb = h * 0.2;
    cairo_set_source_rgb(cr, 1, 1, 1);
    rounded_box(cr, x - tube / 2, y, tube, h - bulb, tube / 2);
    cairo_fill(cr);
    cairo_arc(cr, x, y + h - bulb, bulb, 0, 2 * G_PI);
    cairo_fill(cr);

    cairo_set_source_rgb(cr, 0.94, 0.27, 0.27);
    rounded_box(cr, x - tube / 4, y + h * 0.35, tube / 2, h * 0.5, tube / 4);
    cairo_fill(cr);
    cairo_arc(cr, x, y + h - bulb, bulb * 0.65, 0, 2 * G_PI);
    cairo_fill(cr);
}

// --- Overlay -------------------------------------------------------------

// One overlay per stream: what the app needs to draw it.
typedef struct {
    int id;                    // from axo_create_overlay()
    unsigned width, height;    // the part we draw in
    cairo_surface_t* surface;  // where Cairo draws, copied into the overlay's buffer
    size_t byte_size;          // the whole buffer, including padding
} Overlay;

static GHashTable* overlays;  // stream id -> Overlay
static VdoStream* events;     // stream 0: events about all streams

static void draw_panel(cairo_t* cr, double width, double height) {
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    double m = height * 0.05;
    rounded_box(cr, m, m, width - 2 * m, height - 2 * m, height * 0.06);
    cairo_set_source_rgba(cr, 0, 0, 0, 0.6);
    cairo_fill(cr);

    // Left two thirds: the graph with its title. Right third: icon and gauge.
    double pad = height * 0.1;
    double gw  = width * 0.62;
    cairo_set_source_rgb(cr, 1, 1, 1);
    label(cr, m + pad, m + pad + height * 0.1, height * 0.11, "CPU load, last minute");
    draw_graph(cr, m + pad, m + pad + height * 0.18, gw - 2 * pad, height - 2 * m - 2 * pad - height * 0.18);

    double right = m + gw;
    draw_thermometer(cr, right + height * 0.08, m + pad + height * 0.12, height * 0.5);
    draw_gauge(cr, right + (width - m - right) * 0.6, height * 0.52, height * 0.24);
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
    draw_panel(cr, overlay->width, overlay->height);
    cairo_destroy(cr);
    cairo_surface_flush(overlay->surface);
    char* data = axo_buffer_get_data(buffer, NULL);
    if (data && axo_buffer_get_byte_size(buffer) >= overlay->byte_size) {
        memcpy(data, cairo_image_surface_get_data(overlay->surface), overlay->byte_size);
    } else {
        syslog(LOG_WARNING, "Overlay %d: the buffer is missing or too small", overlay->id);
    }
    // Submit even when nothing was drawn: that's how the buffer goes back.
    if (!axo_submit_buffer(buffer, NULL, &error)) {
        syslog(LOG_WARNING, "Could not show overlay %d: %s", overlay->id,
               axo_err_get_message(error));
        axo_err_clear(&error);
    }
}

// Every second: a new reading, and a new picture on every overlay.
static gboolean tick(gpointer user_data) {
    (void)user_data;
    read_values();
    GHashTableIter iter;
    gpointer overlay;
    g_hash_table_iter_init(&iter, overlays);
    while (g_hash_table_iter_next(&iter, NULL, &overlay)) {
        update(overlay);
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
    if (!axo_get_aligned_size(AXO_FORMAT_ARGB32, width, height, &full_w, &full_h, &error)) {
        syslog(LOG_ERR, "Could not size the overlay: %s", axo_err_get_message(error));
        axo_err_clear(&error);
        return;
    }

    // Bottom-right corner: position (1, 1) is the stream's bottom-right, and
    // the anchor point (1, 1) is the overlay's own bottom-right corner.
    axo_props* props = axo_props_new();
    axo_props_set_format(props, AXO_FORMAT_ARGB32);
    axo_props_set_size(props, full_w, full_h);
    axo_props_set_position(props, 1.0, 1.0);
    axo_props_set_anchor_point(props, 1.0, 1.0);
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
    syslog(LOG_INFO, "Stream %u (%ux%u): panel is %ux%u", stream_id, stream_w, stream_h, width,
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

    // Start the graph flat at the current load rather than at zero.
    read_values();
    for (int i = 0; i < HISTORY; i++) {
        load_history[i] = load_history[HISTORY - 1];
    }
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
    syslog(LOG_INFO, "Graphics ready: CPU load %.2f, temperature %.1f °C", load_history[HISTORY - 1],
           temperature);

    // 3. Redraw every second, with a new reading.
    g_timeout_add_seconds(1, tick, NULL);
    g_main_loop_run(loop);

    g_hash_table_destroy(overlays);
    g_io_channel_unref(channel);
    g_object_unref(events);
    axo_stop(NULL);
    g_main_loop_unref(loop);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
