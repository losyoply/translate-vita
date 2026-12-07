/* On-device OCR: keeps the vendored VOCR6 runtime behind a tiny interface the
 * capture plugin can call with the frame buffer it already has.
 *
 * Memory: the weights blob is read into a static buffer (largest released model
 * is 2.48 MB), the recogniser and line finder get static arenas whose sizes are
 * checked against the values the runtime reports, and nothing is allocated.
 */
#include <psp2/io/fcntl.h>
#include <psp2/types.h>
#include <string.h>
#include "ocr_bridge.h"
#include "vocr.h"
#include "vocr_lines.h"

#define MODEL_MAX       (3u << 20)     /* VOCR6-L is 2,475,680 bytes */
#define ARENA_MAX       (2u << 20)     /* vocr_arena_bytes() for a 1024 px line */
#define LINES_ARENA_MAX (160u << 10)   /* 83,323 bytes for a 960x544 region */

static unsigned char model_blob[MODEL_MAX] __attribute__((aligned(16)));
static unsigned char ocr_arena[ARENA_MAX] __attribute__((aligned(16)));
static unsigned char lines_arena[LINES_ARENA_MAX] __attribute__((aligned(16)));

static vocr_model model;
static vocr_ctx ctx;
static vocr_opts opts;

static unsigned model_bytes;
static size_t arena_need;
static int ready;
static const char *error = "not initialised";

/* The plugin links -nostdlib and main.c owns memcpy/memset; fabsf is the only
 * libm symbol the recogniser references. */
float fabsf(float x) { return x < 0.0f ? -x : x; }

static int read_file(const char *path, unsigned char *dst, size_t cap, unsigned *out_len) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return -1;
    size_t total = 0;
    for (;;) {
        if (total >= cap) { sceIoClose(fd); return -2; }
        int n = sceIoRead(fd, dst + total, (unsigned)(cap - total));
        if (n < 0) { sceIoClose(fd); return -1; }
        if (!n) break;
        total += (unsigned)n;
    }
    sceIoClose(fd);
    *out_len = (unsigned)total;
    return 0;
}

/* Larger tiles and head batches trade arena for speed and never change the
 * output, so pick the most aggressive plan that still fits our arena. */
static int plan_arena(void) {
    unsigned whole = model.stride ? (model.max_width / model.stride + 1u) : 0u;
    struct { unsigned tile, head; } candidates[] = {
        { whole, 64u }, { whole, 32u },
        { 16u, 64u }, { 16u, 32u },
        { 8u, 64u }, { 8u, 32u }, { 8u, 16u },
        { 0u, 0u }
    };
    for (unsigned i = 0; i < sizeof(candidates) / sizeof(*candidates); i++) {
        opts.tile_frames = candidates[i].tile;
        opts.head_frames = candidates[i].head;
        size_t need = vocr_arena_bytes(&model, &opts);
        if (need && need <= sizeof(ocr_arena)) { arena_need = need; return 0; }
    }
    error = "arena too small";
    return -1;
}

static const char *const model_paths[] = {
    VTC_OCR_DIR "/VOCR6.2_N_w8g2.vocr",   /* Normal: the default size */
    VTC_OCR_DIR "/VOCR6.2_S_w8.vocr",     /* Small: faster, slightly less accurate */
};

static int load_model(void) {
    for (unsigned i = 0; i < sizeof(model_paths) / sizeof(*model_paths); i++) {
        unsigned n = 0;
        if (read_file(model_paths[i], model_blob, sizeof(model_blob), &n) < 0 || !n) continue;
        if (vocr_load(&model, model_blob, n) != VOCR_OK) continue;
        model_bytes = n;
        return 0;
    }
    error = "model file missing";
    return -1;
}

int vtc_ocr_init(void) {
    if (ready) return 0;
    if (load_model() < 0) return -1;

    memset(&opts, 0, sizeof(opts));
    if (plan_arena() < 0) return -3;

    int rc = vocr_init(&ctx, &model, &opts, ocr_arena, arena_need);
    if (rc != VOCR_OK) { error = vocr_strerror(rc); return -5; }

    ready = 1;
    error = "";
    return 0;
}

int vtc_ocr_ready(void) { return ready; }
const char *vtc_ocr_error(void) { return error; }
int vtc_ocr_model_bytes(void) { return (int)model_bytes; }
size_t vtc_ocr_arena_bytes(void) { return arena_need; }

static int ocr_read(const unsigned char *pixels, unsigned width, unsigned height,
                    size_t stride, unsigned bpp, int voxr_format,
                    char *out, size_t cap) {
    if (!ready || !pixels || !out || cap < 2) return -1;
    if (width < 8 || height < 8) return -2;
    if (stride < (size_t)width * bpp) return -2;
    if (vocr_lines_arena_bytes(width, height) > sizeof(lines_arena)) return -3;

    VocrLinesImage im;
    im.pixels = pixels; im.width = width; im.height = height;
    im.stride = stride;
    im.bpp = (bpp == 1) ? VOCR_LINES_GREY : VOCR_LINES_RGBA;

    VocrLineSet set;
    int rc = vocr_find_lines(&im, VOCR_LINES_GRAD, lines_arena, sizeof(lines_arena), &set);
    if (rc != VOCR_LINES_OK) return -4;

    size_t used = 0;
    for (unsigned i = 0; i < set.count && used + 2 < cap; i++) {
        const VocrLine *line = &set.lines[i];
        if (!line->w || !line->h) continue;
        if (line->x + line->w > width || line->y + line->h > height) continue;

        vocr_image crop;
        crop.pixels = pixels + (size_t)line->y * stride + (size_t)line->x * bpp;
        crop.width = line->w; crop.height = line->h; crop.stride = stride;
        crop.format = voxr_format | (line->dark ? VOCR_INVERT : 0);

        char buf[768];
        if (vocr_run(&ctx, &crop, buf, sizeof(buf), 0) != VOCR_OK) continue;
        for (const char *p = buf; *p && used + 1 < cap; p++) out[used++] = *p;
        if (used + 1 < cap) out[used++] = '\n';
    }
    out[used] = 0;
    return (int)used;
}

int vtc_ocr_read_grey(const unsigned char *pixels, unsigned width, unsigned height,
                      size_t stride, char *out, size_t cap) {
    return ocr_read(pixels, width, height, stride, 1u, VOCR_GREY8, out, cap);
}

int vtc_ocr_read_rgba(const unsigned char *pixels, unsigned width, unsigned height,
                      size_t stride, char *out, size_t cap) {
    return ocr_read(pixels, width, height, stride, 4u, VOCR_RGBA8, out, cap);
}

static char *put_num(char *p, unsigned v) {
    char tmp[12];
    int n = 0;
    if (!v) { *p++ = '0'; return p; }
    while (v) { tmp[n++] = (char)('0' + v % 10u); v /= 10u; }
    while (n) *p++ = tmp[--n];
    return p;
}

static char *put_str(char *p, const char *s) {
    if (s) while (*s) *p++ = *s++;
    return p;
}

void vtc_ocr_write_status(const char *label, int rc, int ms, const char *text) {
    char buf[512];
    char *p = buf;
    p = put_str(p, label ? label : "?");
    p = put_str(p, rc < 0 ? " rc=-" : " rc=");
    p = put_num(p, (unsigned)(rc < 0 ? -rc : rc));
    p = put_str(p, rc < 0 ? " FAIL" : " OK");
    p = put_str(p, " ms=");
    p = put_num(p, (unsigned)(ms < 0 ? 0 : ms));
    p = put_str(p, " model=");
    p = put_num(p, model_bytes);
    p = put_str(p, " arena=");
    p = put_num(p, (unsigned)arena_need);
    p = put_str(p, " tile=");
    p = put_num(p, opts.tile_frames);
    p = put_str(p, " head=");
    p = put_num(p, opts.head_frames);
    p = put_str(p, " ready=");
    p = put_num(p, (unsigned)ready);
    if (error && *error) { p = put_str(p, " err="); p = put_str(p, error); }
    if (text) {
        p = put_str(p, " text=");
        for (const char *q = text; *q && p < buf + sizeof(buf) - 2; q++) *p++ = (*q == '\n' ? '|' : *q);
    }
    *p++ = '\n';
    *p = 0;
    SceUID fd = sceIoOpen(VTC_OCR_STATUS_PATH, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd >= 0) { sceIoWrite(fd, buf, (unsigned)(p - buf)); sceIoClose(fd); }
}
