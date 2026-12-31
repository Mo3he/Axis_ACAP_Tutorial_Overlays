// Overlays 2: live readings on the video, styled by settings, with Axoverlay 2.
//
// Builds on lesson 1's clock. New here:
//
//   - several lines of text, laid out as a small table
//   - settings (parameters) for the title, corner, text color and how
//     see-through the background is, applied the moment they change
//   - moving overlays with axo_adjust_overlay()
//
// The readings come from Linux itself: the chip temperature, how busy the
// processor is, memory in use and how long the camera has been on.

#include <axoverlay2.h>
#include <axsdk/axparameter.h>
#include <cairo/cairo.h>
#include <glib-unix.h>
#include <glib.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>
#include <vdo-error.h>
#include <vdo-stream.h>

#define APP_NAME "ov_values"
#define WIDTH_FRACTION 0.24
#define HEIGHT_FRACTION 0.22
#define ROWS 4

// The four corners: where on the stream (-1 to 1 from the center), and which
// point of the overlay sits there (0 to 1 across the overlay).
typedef enum { TOP_LEFT, TOP_RIGHT, BOTTOM_LEFT, BOTTOM_RIGHT } Corner;
static const char* const CORNER_NAMES[] = {"topLeft", "topRight", "bottomLeft", "bottomRight"};
static const double CORNERS[][4] = {
    // position x, y; anchor x, y
    {-1.0, -1.0, 0.0, 0.0},
    {1.0, -1.0, 1.0, 0.0},
    {-1.0, 1.0, 0.0, 1.0},
    {1.0, 1.0, 1.0, 1.0},
};

typedef struct {
    AXParameter* params;
    GHashTable* settings;  // the settings: name -> newest value
    gint apply_pending;
    // Settings
    gchar* title;
    Corner corner;
    double color[3];
    double opacity;
    // Readings, as text: "label", "value"
    const char* labels[ROWS];
    gchar* values[ROWS];
} App;

static App app;

// One overlay per stream: what the app needs to draw it.
typedef struct {
    int id;                    // from axo_create_overlay()
    unsigned width, height;    // the part we draw in
    cairo_surface_t* surface;  // where Cairo draws, copied into the overlay's buffer
    size_t byte_size;          // the whole buffer, including padding
    unsigned stream_w, stream_h;
} Overlay;

static GHashTable* overlays;  // stream id -> Overlay
static VdoStream* events;     // stream 0: events about all streams

// --- Readings ------------------------------------------------------------

static gchar* read_file(const char* path) {
    gchar* text = NULL;
    return g_file_get_contents(path, &text, NULL, NULL) ? g_strchomp(text) : NULL;
}

static gchar* temperature(void) {
    g_autofree gchar* text = read_file("/sys/class/thermal/thermal_zone0/temp");
    return text ? g_strdup_printf("%.1f °C", atoi(text) / 1000.0) : g_strdup("n/a");
}

static gchar* cpu_load(void) {
    g_autofree gchar* text = read_file("/proc/loadavg");  // "0.52 0.48 0.40 ..."
    return text ? g_strdup_printf("%.2f", g_ascii_strtod(text, NULL)) : g_strdup("n/a");
}

static gchar* memory_used(void) {
    g_autofree gchar* text = read_file("/proc/meminfo");
    const char* total      = text ? strstr(text, "MemTotal:") : NULL;
    const char* available  = text ? strstr(text, "MemAvailable:") : NULL;
    if (!total || !available) {
        return g_strdup("n/a");
    }
    double t = g_ascii_strtod(total + strlen("MemTotal:"), NULL);
    double a = g_ascii_strtod(available + strlen("MemAvailable:"), NULL);
    return g_strdup_printf("%.0f %%", 100.0 * (t - a) / t);
}

static gchar* uptime(void) {
    g_autofree gchar* text = read_file("/proc/uptime");  // seconds since boot
    if (!text) {
        return g_strdup("n/a");
    }
    long s = (long)g_ascii_strtod(text, NULL);
    return g_strdup_printf("%ldd %02ld:%02ld", s / 86400, s / 3600 % 24, s / 60 % 60);
}

static void read_values(void) {
    static const char* const labels[ROWS] = {"Temperature", "CPU load", "Memory", "Uptime"};
    gchar* (*const readers[ROWS])(void)   = {temperature, cpu_load, memory_used, uptime};
    for (int i = 0; i < ROWS; i++) {
        g_free(app.values[i]);
        app.labels[i] = labels[i];
        app.values[i] = readers[i]();
    }
}

// --- Drawing -------------------------------------------------------------

static void rounded_box(cairo_t* cr, double x0, double y0, double x1, double y1, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x1 - r, y0 + r, r, -G_PI / 2, 0);
    cairo_arc(cr, x1 - r, y1 - r, r, 0, G_PI / 2);
    cairo_arc(cr, x0 + r, y1 - r, r, G_PI / 2, G_PI);
    cairo_arc(cr, x0 + r, y0 + r, r, G_PI, 3 * G_PI / 2);
    cairo_close_path(cr);
}

static void draw_panel(cairo_t* cr, double width, double height) {
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    double m = height * 0.05;
    rounded_box(cr, m, m, width - m, height - m, height * 0.06);
    cairo_set_source_rgba(cr, 0, 0, 0, app.opacity);
    cairo_fill(cr);

    // One title line and ROWS table rows share the height.
    double line = (height - 2 * m) / (ROWS + 1.6);
    double pad  = width * 0.05;
    cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, line * 0.75);
    cairo_set_source_rgb(cr, app.color[0], app.color[1], app.color[2]);
    cairo_move_to(cr, m + pad, m + line * 1.05);
    cairo_show_text(cr, app.title);

    cairo_set_font_size(cr, line * 0.6);
    for (int i = 0; i < ROWS; i++) {
        double baseline = m + line * (2.3 + i);
        // Labels a little dimmer, values right-aligned.
        cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_NORMAL);
        cairo_set_source_rgba(cr, app.color[0], app.color[1], app.color[2], 0.8);
        cairo_move_to(cr, m + pad, baseline);
        cairo_show_text(cr, app.labels[i]);

        cairo_select_font_face(cr, "sans-serif", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
        cairo_set_source_rgb(cr, app.color[0], app.color[1], app.color[2]);
        cairo_text_extents_t e;
        cairo_text_extents(cr, app.values[i], &e);
        cairo_move_to(cr, width - m - pad - e.x_advance, baseline);
        cairo_show_text(cr, app.values[i]);
    }
}

static void set_corner(axo_props* props, Corner corner) {
    axo_props_set_position(props, CORNERS[corner][0], CORNERS[corner][1]);
    axo_props_set_anchor_point(props, CORNERS[corner][2], CORNERS[corner][3]);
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

static void update_all(void) {
    GHashTableIter iter;
    gpointer overlay;
    g_hash_table_iter_init(&iter, overlays);
    while (g_hash_table_iter_next(&iter, NULL, &overlay)) {
        update(overlay);
    }
}

static gboolean tick(gpointer user_data) {
    (void)user_data;
    read_values();
    update_all();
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

    axo_props* props = axo_props_new();
    axo_props_set_format(props, AXO_FORMAT_ARGB32);
    axo_props_set_size(props, full_w, full_h);
    set_corner(props, app.corner);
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
    overlay->stream_w  = stream_w;
    overlay->stream_h  = stream_h;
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

// --- Settings ------------------------------------------------------------

// Asks the camera for a setting and keeps its value. Only at the start: later the
// camera may just be sending a change, and then the app and the camera wait for
// each other.
static void read_setting(const char* name) {
    gchar* value = NULL;
    if (ax_parameter_get(app.params, name, &value, NULL)) {
        g_hash_table_replace(app.settings, g_strdup(name), value);
    }
}

// A copy of the newest value of a setting, as the camera sent it.
static gchar* get_setting(const char* name, const char* fallback) {
    const gchar* value = g_hash_table_lookup(app.settings, name);
    return g_strdup(value ? value : fallback);
}

// "#ffcc00" -> red, green and blue from 0.0 to 1.0. Anything else: white.
static void parse_color(const char* text, double rgb[3]) {
    unsigned r = 255, g = 255, b = 255;
    if (!text || sscanf(text, "#%02x%02x%02x", &r, &g, &b) != 3) {
        syslog(LOG_WARNING, "TextColor '%s' is not like #ffcc00, using white", text);
        r = g = b = 255;
    }
    rgb[0] = r / 255.0;
    rgb[1] = g / 255.0;
    rgb[2] = b / 255.0;
}

static Corner parse_corner(const char* text) {
    for (Corner c = TOP_LEFT; c <= BOTTOM_RIGHT; c++) {
        if (g_strcmp0(text, CORNER_NAMES[c]) == 0) {
            return c;
        }
    }
    return BOTTOM_LEFT;
}

static gboolean apply_settings(gpointer user_data) {
    (void)user_data;
    g_atomic_int_set(&app.apply_pending, 0);
    g_autofree gchar* position = get_setting("Position", "bottomLeft");
    g_autofree gchar* color    = get_setting("TextColor", "#ffffff");
    g_autofree gchar* opacity  = get_setting("BackgroundOpacity", "60");
    g_free(app.title);
    app.title    = get_setting("Title", "Camera");
    app.opacity  = CLAMP(atoi(opacity), 0, 100) / 100.0;
    Corner moved = parse_corner(position);
    parse_color(color, app.color);

    // Move every overlay to the new corner, without creating them again.
    // Moving isn't always possible: those overlays are made again below.
    g_autoptr(GArray) failed = g_array_new(FALSE, FALSE, sizeof(guint));
    if (overlays && moved != app.corner) {
        GHashTableIter iter;
        gpointer key, value;
        g_hash_table_iter_init(&iter, overlays);
        while (g_hash_table_iter_next(&iter, &key, &value)) {
            Overlay* overlay = value;
            axo_err* error   = NULL;
            axo_props* props = axo_props_new();
            set_corner(props, moved);
            if (!axo_adjust_overlay(overlay->id, props, &error)) {
                syslog(LOG_INFO, "Could not move overlay %d (%s), making it again", overlay->id,
                       axo_err_get_message(error));
                axo_err_clear(&error);
                guint stream_id = GPOINTER_TO_UINT(key);
                g_array_append_val(failed, stream_id);
            }
            axo_props_free(props);
        }
    }
    app.corner = moved;
    for (guint i = 0; i < failed->len; i++) {
        guint stream_id  = g_array_index(failed, guint, i);
        Overlay* overlay = g_hash_table_lookup(overlays, GUINT_TO_POINTER(stream_id));
        unsigned w = overlay->stream_w, h = overlay->stream_h;
        g_hash_table_remove(overlays, GUINT_TO_POINTER(stream_id));
        add_overlay(stream_id, w, h);
    }
    if (overlays) {
        update_all();
    }
    syslog(LOG_INFO, "Settings: Title='%s' Position=%s TextColor=%s BackgroundOpacity=%s",
           app.title, CORNER_NAMES[app.corner], color, opacity);
    return G_SOURCE_REMOVE;
}

// Runs inside axparameter, which must not be called from here: only keep
// the value and schedule the work, for a moment later, once the camera has reported every changed
// setting (Foundations 2).
static void on_param_changed(const gchar* name, const gchar* value, gpointer user_data) {
    (void)user_data;
    // Keep the new value. The name comes as root.<app>.<setting>.
    const char* dot = strrchr(name, '.');
    g_hash_table_replace(app.settings, g_strdup(dot ? dot + 1 : name),
                         g_strdup(value ? value : ""));
    if (g_atomic_int_compare_and_exchange(&app.apply_pending, 0, 1)) {
        g_timeout_add(300, apply_settings, NULL);
    }
}

static gboolean on_signal(gpointer loop) {
    g_main_loop_quit(loop);
    return G_SOURCE_REMOVE;
}

int main(void) {
    openlog(APP_NAME, LOG_PID, LOG_USER);
    setenv("XDG_CACHE_HOME", "/usr/local/packages/" APP_NAME "/localdata", 1);

    GMainLoop* loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, on_signal, loop);
    g_unix_signal_add(SIGINT, on_signal, loop);

    // Settings first, so the overlays start in the right corner.
    GError* error = NULL;
    app.params    = ax_parameter_new(APP_NAME, &error);
    if (!app.params) {
        syslog(LOG_ERR, "Could not open parameters: %s", error->message);
        return EXIT_FAILURE;
    }
    app.settings = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    const char* names[] = {"Title", "Position", "TextColor", "BackgroundOpacity"};
    for (size_t i = 0; i < G_N_ELEMENTS(names); i++) {
        if (!ax_parameter_register_callback(app.params, names[i], on_param_changed, NULL, &error)) {
            syslog(LOG_ERR, "Could not watch %s: %s", names[i], error->message);
            return EXIT_FAILURE;
        }
        read_setting(names[i]);
    }
    app.corner = BOTTOM_LEFT;
    apply_settings(NULL);
    read_values();

    // Connect to the overlay service, and get an event for every stream
    // that wants overlays, as in lesson 1.
    axo_err* axo_error = NULL;
    if (!axo_start(NULL, &axo_error)) {
        syslog(LOG_ERR, "Could not start Axoverlay 2: %s", axo_err_get_message(axo_error));
        return EXIT_FAILURE;
    }
    overlays       = g_hash_table_new_full(g_direct_hash, g_direct_equal, NULL, free_overlay);
    events         = vdo_stream_get(0, &error);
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
    syslog(LOG_INFO, "Values: %s %s, %s %s, %s %s, %s %s", app.labels[0], app.values[0],
           app.labels[1], app.values[1], app.labels[2], app.values[2], app.labels[3],
           app.values[3]);

    g_timeout_add_seconds(2, tick, NULL);
    g_main_loop_run(loop);

    g_hash_table_destroy(overlays);
    g_io_channel_unref(channel);
    g_object_unref(events);
    axo_stop(NULL);
    ax_parameter_free(app.params);
    g_hash_table_unref(app.settings);
    g_main_loop_unref(loop);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
