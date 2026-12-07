#ifndef VTC_OCR_BRIDGE_H
#define VTC_OCR_BRIDGE_H
/* On-device OCR for the capture plugin: dialogue-line detection + recogniser.
 *
 * The runtime is vendored from bee-san/vita-vn-ocr (GPL-3.0, see ../local-ocr).
 * The model weights are not distributed: the user supplies them under
 * ux0:data/vitatranslate/ocr/ (they are licensed for non-commercial use only).
 */
#include <stddef.h>

/* The project already owns ux0:data/VitaTranslateOffline (VOU_ROOT); the OCR
 * files live under its ocr/ subdirectory so there is one data root, not two. */
#define VTC_OCR_ROOT        "ux0:data/VitaTranslateOffline"
#define VTC_OCR_DIR         VTC_OCR_ROOT "/ocr"
#define VTC_OCR_MODEL_PATH  VTC_OCR_DIR "/VOCR6.2_N_w8g2.vocr"
#define VTC_OCR_SPOT_PATH   VTC_OCR_DIR "/textspot8_t64n8c16_w8.vtsp"
#define VTC_OCR_STATUS_PATH VTC_OCR_ROOT "/ocr-status.txt"

/* 0 on success. Negative on failure; vtc_ocr_error() names the reason. */
int vtc_ocr_init(void);
int vtc_ocr_ready(void);
const char *vtc_ocr_error(void);
int vtc_ocr_model_bytes(void);
size_t vtc_ocr_arena_bytes(void);

/* Recognise every text line of a region. `stride` is in bytes.
 * vtc_ocr_read_grey() takes the plugin's packed luma buffer (1 byte per pixel,
 * what capture_protocol.h's vtc_copy() produces); vtc_ocr_read_rgba() takes
 * RGBA8 (4 bytes per pixel). out receives UTF-8 lines separated by '\n'.
 * Returns the byte count written, or a negative error. Safe to call before
 * vtc_ocr_init(): returns -1. */
int vtc_ocr_read_grey(const unsigned char *pixels, unsigned width, unsigned height,
                      size_t stride, char *out, size_t cap);
int vtc_ocr_read_rgba(const unsigned char *pixels, unsigned width, unsigned height,
                      size_t stride, char *out, size_t cap);

/* Write a short diagnostic to VTC_OCR_STATUS_PATH (model bytes, arena sizes and
 * the result of the last call). Errors are ignored; this is for observing a run
 * on hardware. */
void vtc_ocr_write_status(const char *label, int rc, int ms, const char *text);

#endif
