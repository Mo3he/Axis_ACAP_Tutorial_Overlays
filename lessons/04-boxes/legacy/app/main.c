// Overlays 4: draw what a detector finds, on the live video.
//
// This is the legacy version of the lesson, for cameras where the Bounding
// Box API (bbox) is not available to apps, such as AXIS OS 11. It draws the
// same boxes with the older axoverlay API and Cairo, as in the legacy
// versions of lessons 1 to 3:
//
//   axoverlay_create_overlay()  one transparent overlay over the whole picture
//   axoverlay_redraw()          after each frame: "please draw again"
//   render callback             draws the latest boxes with Cairo
//
// axoverlay works through GLib, so the frame loop lets GLib run its pending
// work after each frame, as the computer vision track's lesson 4 does.
//
// One more change from the detector lesson: the frames keep the camera's
// wide shape, and larod squeezes them into the model's square. The model
// then sees the whole picture, so its box coordinates are fractions of the
// whole picture too, ready to scale to the overlay.

#include <axsdk/axparameter.h>
#include <axoverlay.h>
#include <cairo/cairo.h>
#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <larod.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <syslog.h>
#include <time.h>
#include <unistd.h>
#include <vdo-buffer.h>
#include <vdo-error.h>
#include <vdo-map.h>
#include <vdo-stream.h>
#include <vdo-types.h>

#define APP_NAME "ov_boxes"
#define MODEL_PATH "model/model.tflite"
#define LABELS_PATH "model/labels.txt"

// The order the model returns its four output lists in.
enum { OUT_BOXES, OUT_CLASSES, OUT_SCORES, OUT_COUNT, NUM_OUTPUTS };

static const char* const PREFERRED_DEVICES[] = {
    "a9-dlpu-tflite",       // ARTPEC-9
    "axis-a8-dlpu-tflite",  // ARTPEC-8
    "cpu-tflite",           // any camera, slow
};

static volatile sig_atomic_t running = 1;

// The boxes to draw, from the latest frame, in fractions of the picture.
#define MAX_BOXES 20
typedef struct {
    float x1, y1, x2, y2;
    gboolean person;
} Box;
static Box shown_boxes[MAX_BOXES];
static size_t num_shown_boxes = 0;

// The overlay's size, set when it is created: the camera's largest picture.
static gint overlay_w = 0, overlay_h = 0;

// Called by the camera for every stream, each time the overlay is redrawn.
// axoverlay has already scaled the Cairo context to the stream, so we draw in
// the overlay's own size, overlay_w x overlay_h, whatever the stream's size.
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
    (void)width;
    (void)height;
    (void)user_data;
    cairo_t* cr = cairo_context;

    // Start from fully transparent, then draw an outline for every box.
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    cairo_set_line_width(cr, MAX(4.0, overlay_h / 270.0));
    for (size_t i = 0; i < num_shown_boxes; i++) {
        const Box* b = &shown_boxes[i];
        // People in green, everything else in yellow, as in the bbox version.
        if (b->person) {
            cairo_set_source_rgb(cr, 0x4a / 255.0, 0xde / 255.0, 0x80 / 255.0);
        } else {
            cairo_set_source_rgb(cr, 0xfa / 255.0, 0xcc / 255.0, 0x15 / 255.0);
        }
        cairo_rectangle(cr, b->x1 * overlay_w, b->y1 * overlay_h, (b->x2 - b->x1) * overlay_w,
                        (b->y2 - b->y1) * overlay_h);
        cairo_stroke(cr);
    }
}

static void on_signal(int sig) {
    (void)sig;
    running = 0;
}

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

static void fail(const char* what, larodError* error) {
    syslog(LOG_ERR, "%s: %s", what, error ? error->msg : "unknown error");
    exit(EXIT_FAILURE);
}

static const larodDevice* pick_device(larodConnection* conn) {
    larodError* error = NULL;
    for (size_t i = 0; i < G_N_ELEMENTS(PREFERRED_DEVICES); i++) {
        const larodDevice* device = larodGetDevice(conn, PREFERRED_DEVICES[i], 0, &error);
        if (device) {
            syslog(LOG_INFO, "Using larod device %s", PREFERRED_DEVICES[i]);
            return device;
        }
        larodClearError(&error);
    }
    syslog(LOG_ERR, "None of the supported larod devices is available");
    exit(EXIT_FAILURE);
}

static larodModel* load_model(larodConnection* conn, const larodDevice* device, int fd) {
    larodError* error = NULL;
    for (int attempt = 1; attempt <= 50; attempt++) {
        larodModel* model =
            larodLoadModel(conn, fd, device, LAROD_ACCESS_PRIVATE, APP_NAME, NULL, &error);
        if (model) {
            return model;
        }
        if (error->code != LAROD_ERROR_POWER_NOT_AVAILABLE) {
            fail("Could not load the model", error);
        }
        larodClearError(&error);
        syslog(LOG_INFO, "AI accelerator not powered yet, retrying (%d)", attempt);
        usleep(250 * 1000 * attempt);
    }
    syslog(LOG_ERR, "Gave up waiting for the AI accelerator");
    exit(EXIT_FAILURE);
}

static void* map_tensor(larodTensor* tensor, int prot, size_t* size) {
    larodError* error = NULL;
    int fd            = larodGetTensorFd(tensor, &error);
    if (fd == LAROD_INVALID_FD) {
        fail("Could not get tensor fd", error);
    }
    if (!larodGetTensorFdSize(tensor, size, &error)) {
        fail("Could not get tensor size", error);
    }
    void* data = mmap(NULL, *size, prot, MAP_SHARED, fd, 0);
    if (data == MAP_FAILED) {
        syslog(LOG_ERR, "Could not map tensor: %s", strerror(errno));
        exit(EXIT_FAILURE);
    }
    return data;
}

static gchar** load_labels(size_t* count) {
    gchar* text = NULL;
    if (!g_file_get_contents(LABELS_PATH, &text, NULL, NULL)) {
        syslog(LOG_ERR, "Could not read %s", LABELS_PATH);
        exit(EXIT_FAILURE);
    }
    g_strchomp(text);
    gchar** labels = g_strsplit(text, "\n", -1);
    g_free(text);
    *count = g_strv_length(labels);
    return labels;
}

// A larod "preprocessing model" converts and scales images instead of running
// a neural network. This one turns an NV12 frame into an RGB model input.
static larodModel* create_preprocessing(larodConnection* conn,
                                        unsigned in_w,
                                        unsigned in_h,
                                        unsigned in_pitch,
                                        unsigned out_w,
                                        unsigned out_h,
                                        unsigned out_pitch) {
    larodError* error = NULL;
    larodMap* map     = larodCreateMap(&error);
    if (!map || !larodMapSetStr(map, "image.input.format", "nv12", &error) ||
        !larodMapSetIntArr2(map, "image.input.size", in_w, in_h, &error) ||
        !larodMapSetInt(map, "image.input.row-pitch", in_pitch, &error) ||
        !larodMapSetStr(map, "image.output.format", "rgb-interleaved", &error) ||
        !larodMapSetIntArr2(map, "image.output.size", out_w, out_h, &error) ||
        !larodMapSetInt(map, "image.output.row-pitch", out_pitch, &error)) {
        fail("Could not describe the preprocessing", error);
    }
    // cpu-proc exists on every camera and is fast enough for small images.
    const larodDevice* cpu = larodGetDevice(conn, "cpu-proc", 0, &error);
    if (!cpu) {
        fail("No cpu-proc device", error);
    }
    larodModel* pp = larodLoadModel(conn, -1, cpu, LAROD_ACCESS_PRIVATE, "", map, &error);
    if (!pp) {
        fail("Could not create the preprocessing", error);
    }
    larodDestroyMap(&map);
    return pp;
}

// MinConfidence, as the camera last sent it. Asking the camera each second,
// with ax_parameter_get(), can stall the app: right after several settings
// were saved at once, the camera took a whole minute to answer, and no frames
// were looked at meanwhile. So the app asks once, at the start, and the camera
// calls on_min_confidence() with each new value. The call comes from
// g_main_context_iteration() in the frame loop.
static float min_confidence = 0.5f;

static void on_min_confidence(const gchar* name, const gchar* value, gpointer user_data) {
    (void)name;
    (void)user_data;
    if (value) {
        min_confidence = CLAMP(atoi(value), 1, 99) / 100.0f;
    }
}

static void watch_min_confidence(AXParameter* params) {
    gchar* value = NULL;
    if (ax_parameter_get(params, "MinConfidence", &value, NULL)) {
        on_min_confidence("MinConfidence", value, NULL);
    }
    g_free(value);
    GError* error = NULL;
    if (!ax_parameter_register_callback(params, "MinConfidence", on_min_confidence, NULL, &error)) {
        syslog(LOG_WARNING, "Could not watch MinConfidence: %s", error->message);
        g_error_free(error);
    }
}

int main(void) {
    openlog(APP_NAME, LOG_PID, LOG_USER);
    signal(SIGTERM, on_signal);
    signal(SIGINT, on_signal);

    larodError* error   = NULL;
    GError* perror      = NULL;
    AXParameter* params = ax_parameter_new(APP_NAME, &perror);
    if (!params) {
        syslog(LOG_ERR, "Could not open parameters: %s", perror->message);
        return EXIT_FAILURE;
    }
    watch_min_confidence(params);
    size_t num_labels = 0;
    gchar** labels    = load_labels(&num_labels);

    // 1. Load the model, exactly as in computer vision lesson 2.
    larodConnection* conn = NULL;
    if (!larodConnect(&conn, &error)) {
        fail("Could not connect to larod", error);
    }
    const larodDevice* device = pick_device(conn);
    int model_fd              = open(MODEL_PATH, O_RDONLY);
    if (model_fd < 0) {
        syslog(LOG_ERR, "Could not open %s: %s", MODEL_PATH, strerror(errno));
        return EXIT_FAILURE;
    }
    syslog(LOG_INFO, "Loading model (the first load on a camera can take a minute)");
    double t0         = now_ms();
    larodModel* model = load_model(conn, device, model_fd);
    syslog(LOG_INFO, "Model loaded in %.0f ms", now_ms() - t0);

    size_t num_inputs = 0, num_outputs = 0;
    larodTensor** inputs = larodAllocModelInputs(conn, model, 0, &num_inputs, NULL, &error);
    larodTensor** outputs = larodAllocModelOutputs(
        conn, model, LAROD_FD_PROP_MAP | LAROD_FD_PROP_READWRITE, &num_outputs, NULL, &error);
    if (!inputs || !outputs) {
        fail("Could not allocate tensors", error);
    }
    if (num_outputs != NUM_OUTPUTS) {
        syslog(LOG_ERR, "Expected %d model outputs, got %zu", NUM_OUTPUTS, num_outputs);
        return EXIT_FAILURE;
    }

    const larodTensorDims* dims       = larodGetTensorDims(inputs[0], &error);
    const larodTensorPitches* pitches = larodGetTensorPitches(inputs[0], &error);
    if (!dims || !pitches || dims->len != 4) {
        fail("Unexpected input tensor shape", error);
    }
    unsigned model_h        = dims->dims[1];
    unsigned model_w        = dims->dims[2];
    size_t tensor_row_pitch = pitches->pitches[2];
    syslog(LOG_INFO, "Model input %ux%u RGB", model_w, model_h);

    size_t size = 0;
    float* out[NUM_OUTPUTS];
    for (int i = 0; i < NUM_OUTPUTS; i++) {
        out[i] = map_tensor(outputs[i], PROT_READ, &size);
    }
    const larodTensorDims* score_dims = larodGetTensorDims(outputs[OUT_SCORES], &error);
    size_t max_detections = score_dims ? score_dims->dims[score_dims->len - 1] : 10;

    // 2. Ask for small YUV frames in the camera's wide 16:9 shape. Unlike a
    //    square size, this keeps the whole picture; larod squeezes it below.
    g_autoptr(GError) gerror   = NULL;
    g_autoptr(VdoMap) settings = vdo_map_new();
    VdoPair32u resolution      = {.w = 512, .h = 288};
    vdo_map_set_uint32(settings, "format", VDO_FORMAT_YUV);
    vdo_map_set_string(settings, "subformat", "NV12");
    vdo_map_set_pair32u(settings, "resolution", resolution);
    vdo_map_set_double(settings, "framerate", 10.0);
    vdo_map_set_uint32(settings, "buffer.count", 2);
    g_autoptr(VdoStream) stream = vdo_stream_new(settings, NULL, &gerror);
    if (!stream) {
        syslog(LOG_ERR, "Could not create the VDO stream: %s", gerror->message);
        return EXIT_FAILURE;
    }
    // The camera may round the size; use what it actually delivers.
    g_autoptr(VdoMap) info = vdo_stream_get_info(stream, &gerror);
    unsigned frame_w       = vdo_map_get_uint32(info, "width", model_w);
    unsigned frame_h       = vdo_map_get_uint32(info, "height", model_h);
    unsigned frame_pitch   = vdo_map_get_uint32(info, "pitch", frame_w);
    syslog(LOG_INFO, "Frames: %ux%u NV12, row pitch %u", frame_w, frame_h, frame_pitch);

    // 3. Preprocessing: the 512x288 NV12 frame in, the model's 300x300 RGB
    //    out. Different sizes, so larod scales it as well as converting it.
    larodModel* pp = create_preprocessing(
        conn, frame_w, frame_h, frame_pitch, model_w, model_h, tensor_row_pitch);
    size_t pp_num_inputs = 0, pp_num_outputs = 0;
    larodTensor** pp_inputs = larodAllocModelInputs(
        conn, pp, LAROD_FD_PROP_MAP | LAROD_FD_PROP_READWRITE, &pp_num_inputs, NULL, &error);
    larodTensor** pp_outputs = larodAllocModelOutputs(conn, pp, 0, &pp_num_outputs, NULL, &error);
    if (!pp_inputs || !pp_outputs) {
        fail("Could not allocate preprocessing tensors", error);
    }
    size_t frame_size = 0;
    uint8_t* frame    = map_tensor(pp_inputs[0], PROT_READ | PROT_WRITE, &frame_size);

    larodJobRequest* pp_job = larodCreateJobRequest(
        pp, pp_inputs, pp_num_inputs, pp_outputs, pp_num_outputs, NULL, &error);
    larodJobRequest* job = larodCreateJobRequest(
        model, pp_outputs, pp_num_outputs, outputs, num_outputs, NULL, &error);
    if (!pp_job || !job) {
        fail("Could not create the jobs", error);
    }

    // NEW: one overlay over the whole picture, sized for the largest picture
    // the camera makes (video channel 1); the camera scales it to each stream.
    struct axoverlay_settings ov_settings;
    axoverlay_init_axoverlay_settings(&ov_settings);
    ov_settings.render_callback = render;
    ov_settings.backend         = AXOVERLAY_CAIRO_IMAGE_BACKEND;
    axoverlay_init(&ov_settings, &gerror);
    if (gerror) {
        syslog(LOG_ERR, "Could not start axoverlay: %s", gerror->message);
        return EXIT_FAILURE;
    }
    gint max_w = axoverlay_get_max_resolution_width(1, &gerror);
    gint max_h = axoverlay_get_max_resolution_height(1, &gerror);
    if (gerror) {
        syslog(LOG_ERR, "Could not read the camera's resolution: %s", gerror->message);
        return EXIT_FAILURE;
    }
    struct axoverlay_overlay_data ov_data;
    axoverlay_init_overlay_data(&ov_data);
    ov_data.postype    = AXOVERLAY_TOP_LEFT;
    ov_data.width      = max_w / 16 * 16;  // must be a multiple of 16
    ov_data.height     = max_h / 16 * 16;
    ov_data.colorspace = AXOVERLAY_COLORSPACE_ARGB32;
    gint overlay_id    = axoverlay_create_overlay(&ov_data, NULL, &gerror);
    if (gerror) {
        syslog(LOG_ERR, "Could not create the overlay: %s", gerror->message);
        return EXIT_FAILURE;
    }
    overlay_w = ov_data.width;
    overlay_h = ov_data.height;
    syslog(LOG_INFO, "Box overlay %dx%d", overlay_w, overlay_h);

    if (!vdo_stream_start(stream, &gerror)) {
        syslog(LOG_ERR, "Could not start the stream: %s", gerror->message);
        return EXIT_FAILURE;
    }

    double last_log = 0;
    while (running) {
        g_autoptr(VdoBuffer) buffer = vdo_stream_get_buffer(stream, &gerror);
        if (!buffer) {
            // A stop signal interrupts the wait for a frame: just stop.
            if (!running) {
                break;
            }
            if (g_error_matches(gerror, VDO_ERROR, VDO_ERROR_NO_DATA)) {
                g_clear_error(&gerror);
                continue;
            }
            if (vdo_error_is_expected(&gerror)) {
                syslog(LOG_INFO, "Video restarted (%s), exiting", gerror->message);
                break;
            }
            syslog(LOG_ERR, "Could not get a frame: %s", gerror->message);
            return EXIT_FAILURE;
        }
        // An NV12 frame is the Y plane (one byte per pixel) followed by the
        // UV plane (half as many rows), both with the same row pitch.
        memcpy(frame, vdo_buffer_get_data(buffer), MIN(frame_size, vdo_buffer_get_capacity(buffer)));
        if (!vdo_stream_buffer_unref(stream, &buffer, &gerror)) {
            g_clear_error(&gerror);
        }

        double start = now_ms();
        if (!larodRunJob(conn, pp_job, &error)) {
            fail("Preprocessing failed", error);
        }
        if (!larodRunJob(conn, job, &error)) {
            if (error->code == LAROD_ERROR_POWER_NOT_AVAILABLE) {
                larodClearError(&error);
                usleep(100 * 1000);
                continue;
            }
            fail("Inference failed", error);
        }
        double inference_ms = now_ms() - start;

        // NEW: draw every object above MinConfidence, for every frame.
        // People in green, everything else in yellow.
        size_t count    = MIN((size_t)out[OUT_COUNT][0], max_detections);
        GString* line   = g_string_new(NULL);
        unsigned shown  = 0;
        num_shown_boxes = 0;
        for (size_t i = 0; i < count; i++) {
            float score = out[OUT_SCORES][i];
            if (score < min_confidence) {
                continue;
            }
            size_t cls        = (size_t)out[OUT_CLASSES][i];
            const char* label = cls < num_labels ? labels[cls] : "?";
            const float* box  = &out[OUT_BOXES][i * 4];  // top, left, bottom, right
            if (num_shown_boxes < MAX_BOXES) {
                shown_boxes[num_shown_boxes++] = (Box){.x1     = box[1],
                                                       .y1     = box[0],
                                                       .x2     = box[3],
                                                       .y2     = box[2],
                                                       .person = cls == 0};  // class 0 is "person"
            }
            g_string_append_printf(line,
                                   "%s%s %.0f%% at x %.2f-%.2f y %.2f-%.2f",
                                   shown++ ? "; " : "",
                                   label,
                                   score * 100,
                                   box[1],
                                   box[3],
                                   box[0],
                                   box[2]);
        }
        axoverlay_redraw(&gerror);
        if (gerror) {
            // The overlay service restarts now and then; axoverlay reconnects.
            syslog(LOG_WARNING, "Could not redraw: %s", gerror->message);
            g_clear_error(&gerror);
        }
        // Let GLib run axoverlay's pending work, including the render callback,
        // and on_min_confidence() when the setting changes.
        while (g_main_context_iteration(NULL, FALSE)) {
        }

        // Log once a second, as in the detector lesson.
        if (now_ms() - last_log < 1000) {
            g_string_free(line, TRUE);
            continue;
        }
        last_log = now_ms();
        syslog(LOG_INFO,
               "[%.1f ms] %u object%s: %s",
               inference_ms,
               shown,
               shown == 1 ? "" : "s",
               shown ? line->str : "none above the minimum confidence");
        g_string_free(line, TRUE);
    }

    // Remove the boxes from the video before stopping.
    axoverlay_destroy_overlay(overlay_id, NULL);
    axoverlay_cleanup();
    larodDestroyJobRequest(&job);
    larodDestroyJobRequest(&pp_job);
    larodDestroyTensors(conn, &pp_inputs, pp_num_inputs, NULL);
    larodDestroyTensors(conn, &pp_outputs, pp_num_outputs, NULL);
    larodDestroyModel(&pp);
    larodDestroyTensors(conn, &inputs, num_inputs, NULL);
    larodDestroyTensors(conn, &outputs, num_outputs, NULL);
    larodDestroyModel(&model);
    larodDisconnect(&conn, NULL);
    close(model_fd);
    g_strfreev(labels);
    ax_parameter_free(params);
    syslog(LOG_INFO, "Stopped");
    return EXIT_SUCCESS;
}
