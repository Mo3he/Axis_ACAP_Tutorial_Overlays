// Overlays 1: a live clock on the video.
//
// An overlay is a small transparent picture that the camera blends into the
// video, in every stream and snapshot. The app never touches the video: it
// draws into the picture with Cairo, a 2D drawing library, whenever the
// camera asks it to.
//
//   axoverlay_create_overlay()  "I'd like a picture this big, in this corner"
//   axoverlay_redraw()          "please ask me to draw again"
//   render callback             the camera hands over a Cairo context: draw!
//
// The clock is redrawn every second, from a GLib timer.

#include <axoverlay.h>
#include <cairo/cairo.h>
#include <glib-unix.h>
#include <glib.h>
#include <stdlib.h>
#include <syslog.h>
#include <time.h>

#define APP_NAME "ov_clock"

// The overlay's size, as a fraction of the camera's largest picture. The
// camera scales it for smaller streams, so it looks the same in all of them.
#define WIDTH_FRACTION 0.22
#define HEIGHT_FRACTION 0.085

static gint overlay_id = -1;

// The overlay's own size, as created: for the camera's largest picture.
static gint overlay_w = 0, overlay_h = 0;

// Called by the camera for every stream that shows the overlay, each time it
// is redrawn. width and height are the overlay's size in this stream.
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

    // Start from fully transparent: the picture keeps what was drawn last time.
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);

    // A dark, see-through box with rounded corners, a little away from the
    // edge of the picture.
    double m  = height * 0.15;  // margin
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
    cairo_move_to(cr,
                  (width - extents.width) / 2 - extents.x_bearing,
                  (height - extents.height) / 2 - extents.y_bearing);
    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_show_text(cr, text);
}

// Called when a stream starts or changes. The camera already scales the
// overlay to the stream; we only log what happened.
static void adjust(gint id,
                   struct axoverlay_stream_data* stream,
                   enum axoverlay_position_type* postype,
                   gfloat* x,
                   gfloat* y,
                   gint* width,
                   gint* height,
                   gpointer user_data) {
    (void)id;
    (void)postype;
    (void)x;
    (void)y;
    (void)user_data;
    syslog(LOG_INFO, "Stream %dx%d (rotation %d): clock is %dx%d", stream->width,
           stream->height, stream->rotation, *width, *height);
}

// Checks the time five times a second and redraws when the second changes,
// so the clock never lags the real time by more than a fifth of a second.
static gboolean tick(gpointer user_data) {
    (void)user_data;
    static time_t shown = 0;
    time_t now          = time(NULL);
    if (now == shown) {
        return G_SOURCE_CONTINUE;
    }
    shown         = now;
    GError* error = NULL;
    axoverlay_redraw(&error);
    if (error) {
        // The overlay service restarts now and then; axoverlay reconnects.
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
    // Cairo finds fonts with fontconfig, which needs somewhere to write its
    // cache. The app's localdata folder is the one place it may write.
    setenv("XDG_CACHE_HOME", "/usr/local/packages/" APP_NAME "/localdata", 1);

    GMainLoop* loop = g_main_loop_new(NULL, FALSE);
    g_unix_signal_add(SIGTERM, on_signal, loop);
    g_unix_signal_add(SIGINT, on_signal, loop);

    // 1. Connect to the camera's overlay service.
    GError* error = NULL;
    struct axoverlay_settings settings;
    axoverlay_init_axoverlay_settings(&settings);
    settings.render_callback     = render;
    settings.adjustment_callback = adjust;
    settings.backend             = AXOVERLAY_CAIRO_IMAGE_BACKEND;
    axoverlay_init(&settings, &error);
    if (error) {
        syslog(LOG_ERR, "Could not start axoverlay: %s", error->message);
        return EXIT_FAILURE;
    }

    // 2. Ask for one overlay, in the top-right corner, sized for the largest
    //    picture the camera makes (video channel 1).
    gint max_w = axoverlay_get_max_resolution_width(1, &error);
    gint max_h = axoverlay_get_max_resolution_height(1, &error);
    if (error) {
        syslog(LOG_ERR, "Could not read the camera's resolution: %s", error->message);
        return EXIT_FAILURE;
    }
    struct axoverlay_overlay_data data;
    axoverlay_init_overlay_data(&data);
    data.postype    = AXOVERLAY_TOP_RIGHT;
    data.width      = (gint)(max_w * WIDTH_FRACTION) / 16 * 16;  // must be a multiple of 16
    data.height     = (gint)(max_h * HEIGHT_FRACTION) / 16 * 16;
    data.colorspace = AXOVERLAY_COLORSPACE_ARGB32;
    overlay_id      = axoverlay_create_overlay(&data, NULL, &error);
    overlay_w = data.width;
    overlay_h = data.height;
    if (error) {
        syslog(LOG_ERR, "Could not create the overlay: %s", error->message);
        return EXIT_FAILURE;
    }
    syslog(LOG_INFO, "Clock overlay %dx%d on a %dx%d camera", data.width, data.height, max_w,
           max_h);

    // 3. Draw now, then each time the second changes.
    tick(NULL);
    g_timeout_add(200, tick, NULL);
    g_main_loop_run(loop);

    axoverlay_destroy_overlay(overlay_id, NULL);
    axoverlay_cleanup();
    g_main_loop_unref(loop);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
