// Overlays 2: live readings on the video, styled by settings.
//
// Builds on lesson 1's clock. New here:
//
//   - several lines of text, laid out as a small table
//   - settings (parameters) for the title, corner, text color and how
//     see-through the background is, applied the moment they change
//   - moving an overlay with axoverlay_set_overlay_position()
//
// The readings come from Linux itself: the chip temperature, how busy the
// processor is, memory in use and how long the camera has been on.

#include <axoverlay.h>
#include <axsdk/axparameter.h>
#include <cairo/cairo.h>
#include <glib-unix.h>
#include <glib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

#define APP_NAME "ov_values"
#define WIDTH_FRACTION 0.24
#define HEIGHT_FRACTION 0.22
#define ROWS 4

typedef struct {
    AXParameter* params;
    GHashTable* settings;  // the settings: name -> newest value
    gint overlay_id;
    gint apply_pending;
    // Settings
    gchar* title;
    enum axoverlay_position_type position;
    double color[3];
    double opacity;
    // Readings, as text: "label", "value"
    const char* labels[ROWS];
    gchar* values[ROWS];
} App;

static App app = {.overlay_id = -1};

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

// The overlay's own size, as created: for the camera's largest picture.
static gint overlay_w = 0, overlay_h = 0;

static void render(gpointer cairo_context,
                   gint id,
                   struct axoverlay_stream_data* stream,
                   enum axoverlay_position_type postype,
                   gfloat x,
                   gfloat y,
                   gint width,
                   gint height,
                   gpointer user_data) {
    (void)id;
    (void)stream;
    (void)postype;
    (void)x;
    (void)y;
    (void)user_data;
    cairo_t* cr = cairo_context;

    // axoverlay has already scaled the Cairo context to this stream, so draw
    // in the overlay's own size, not the stream's width and height.
    width  = overlay_w;
    height = overlay_h;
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

static void redraw(void) {
    GError* error = NULL;
    axoverlay_redraw(&error);
    if (error) {
        syslog(LOG_WARNING, "Could not redraw: %s", error->message);
        g_error_free(error);
    }
}

static gboolean tick(gpointer user_data) {
    (void)user_data;
    read_values();
    redraw();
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

static enum axoverlay_position_type parse_position(const char* text) {
    if (g_strcmp0(text, "topRight") == 0) {
        return AXOVERLAY_TOP_RIGHT;
    }
    if (g_strcmp0(text, "bottomLeft") == 0) {
        return AXOVERLAY_BOTTOM_LEFT;
    }
    if (g_strcmp0(text, "bottomRight") == 0) {
        return AXOVERLAY_BOTTOM_RIGHT;
    }
    return AXOVERLAY_TOP_LEFT;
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
    app.position = parse_position(position);
    parse_color(color, app.color);

    // Moving an overlay must happen outside the render callbacks, like here.
    if (app.overlay_id >= 0) {
        GError* error = NULL;
        axoverlay_set_overlay_position(app.overlay_id, app.position, 0, 0, &error);
        if (error) {
            syslog(LOG_WARNING, "Could not move the overlay: %s", error->message);
            g_error_free(error);
        }
        redraw();
    }
    syslog(LOG_INFO, "Settings: Title='%s' Position=%s TextColor=%s BackgroundOpacity=%s",
           app.title, position, color, opacity);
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
    apply_settings(NULL);
    read_values();

    struct axoverlay_settings settings;
    axoverlay_init_axoverlay_settings(&settings);
    settings.render_callback = render;
    settings.backend         = AXOVERLAY_CAIRO_IMAGE_BACKEND;
    axoverlay_init(&settings, &error);
    if (error) {
        syslog(LOG_ERR, "Could not start axoverlay: %s", error->message);
        return EXIT_FAILURE;
    }
    gint max_w = axoverlay_get_max_resolution_width(1, &error);
    gint max_h = axoverlay_get_max_resolution_height(1, &error);
    if (error) {
        syslog(LOG_ERR, "Could not read the camera's resolution: %s", error->message);
        return EXIT_FAILURE;
    }
    struct axoverlay_overlay_data data;
    axoverlay_init_overlay_data(&data);
    data.postype    = app.position;
    data.width      = (gint)(max_w * WIDTH_FRACTION) / 16 * 16;
    data.height     = (gint)(max_h * HEIGHT_FRACTION) / 16 * 16;
    data.colorspace = AXOVERLAY_COLORSPACE_ARGB32;
    app.overlay_id  = axoverlay_create_overlay(&data, NULL, &error);
    overlay_w = data.width;
    overlay_h = data.height;
    if (error) {
        syslog(LOG_ERR, "Could not create the overlay: %s", error->message);
        return EXIT_FAILURE;
    }
    syslog(LOG_INFO, "Values overlay %dx%d: %s %s, %s %s, %s %s, %s %s", data.width,
           data.height, app.labels[0], app.values[0], app.labels[1], app.values[1],
           app.labels[2], app.values[2], app.labels[3], app.values[3]);

    redraw();
    g_timeout_add_seconds(2, tick, NULL);
    g_main_loop_run(loop);

    axoverlay_destroy_overlay(app.overlay_id, NULL);
    axoverlay_cleanup();
    ax_parameter_free(app.params);
    g_hash_table_unref(app.settings);
    g_main_loop_unref(loop);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
