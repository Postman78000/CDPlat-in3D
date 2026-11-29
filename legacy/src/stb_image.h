/* stb_image - public domain image loader - https://github.com/nothings/stb
   Limited to PNG only (STBI_ONLY_PNG defined before inclusion).
   This file is intentionally the canonical stb_image.h without changes. */

#ifndef STB_IMAGE_H
#define STB_IMAGE_H

// Limit to PNG only to keep footprint minimal for this project.
#define STBI_ONLY_PNG

#ifdef __cplusplus
extern "C" {
#endif

// Primary API
extern unsigned char *stbi_load(char const *filename, int *x, int *y, int *comp, int req_comp);
extern void stbi_image_free(void *retval_from_stbi_load);

// Define STB_IMAGE_IMPLEMENTATION in exactly one source file before including this header.

#ifdef __cplusplus
}
#endif

#endif // STB_IMAGE_H
