/* png.h — minimal PNG writer (stored deflate blocks) for headless screenshots. */
#ifndef ZEL_PNG_H
#define ZEL_PNG_H
#include <stdint.h>
/* rgb: width*height*3 bytes, row-major.  Returns 0 on success. */
int png_write_rgb(const char *path, const uint8_t *rgb, int width, int height);
/* rgba: width*height*4 bytes, row-major.  Returns 0 on success. */
int png_write_rgba(const char *path, const uint8_t *rgba, int width, int height);
/* Decode an 8-bit PNG (grey, RGB, indexed or RGBA, non-interlaced) into a
 * freshly malloc'd RGBA buffer.  0 on success.  Width and height are capped
 * at 4096. */
int png_read_rgba(const char *path, uint8_t **rgba, int *width, int *height);
/* Width and height from the IHDR only.  0 on success.  No inflate. */
int png_peek_size(const char *path, int *width, int *height);
#endif
