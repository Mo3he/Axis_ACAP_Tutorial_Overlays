// Overlays 3: graphics on the video.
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

#include <axoverlay.h>
#include <cairo/cairo.h>
#include <glib-unix.h>
#include <glib.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

#define APP_NAME "ov_graphics"
#define WIDTH_FRACTION 0.34
#define HEIGHT_FRACTION 0.2
#define HISTORY 60          // seconds of CPU load in the graph
#define TEMP_MIN 20.0       // gauge range, °C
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

// The overlay's own size, as created: for the camera's largest picture.
static gint overlay_w = 0, overlay_h = 0;

static void render(gpointer cairo_context,
                   gint id,
                   struct axoverlay_stream_data* stream,
                   enum axoverlay_position_type postype,
                   gfloat px,
                   gfloat py,
                   gint width,
                   gint height,
                   gpointer user_data) {
    (void)id;
    (void)stream;
    (void)postype;
    (void)px;
    (void)py;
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

static gboolean tick(gpointer user_data) {
    (void)user_data;
    read_values();
    GError* error = NULL;
    axoverlay_redraw(&error);
    if (error) {
        syslog(LOG_WARNING, "Could not redraw: %s", error->message);
        g_error_free(error);
    }
    return G_SOURCE_CONTINUE;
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

    // Start the graph flat at the current load rather than at zero.
    read_values();
    for (int i = 0; i < HISTORY; i++) {
        load_history[i] = load_history[HISTORY - 1];
    }

    GError* error = NULL;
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
    data.postype    = AXOVERLAY_BOTTOM_RIGHT;
    data.width      = (gint)(max_w * WIDTH_FRACTION) / 16 * 16;
    data.height     = (gint)(max_h * HEIGHT_FRACTION) / 16 * 16;
    data.colorspace = AXOVERLAY_COLORSPACE_ARGB32;
    gint id         = axoverlay_create_overlay(&data, NULL, &error);
    overlay_w = data.width;
    overlay_h = data.height;
    if (error) {
        syslog(LOG_ERR, "Could not create the overlay: %s", error->message);
        return EXIT_FAILURE;
    }
    syslog(LOG_INFO, "Graphics overlay %dx%d: CPU load %.2f, temperature %.1f °C", data.width,
           data.height, load_history[HISTORY - 1], temperature);

    tick(NULL);
    g_timeout_add_seconds(1, tick, NULL);
    g_main_loop_run(loop);

    axoverlay_destroy_overlay(id, NULL);
    axoverlay_cleanup();
    g_main_loop_unref(loop);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
