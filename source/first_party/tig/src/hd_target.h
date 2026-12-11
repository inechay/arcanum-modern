#ifndef TIG_HD_TARGET_H
#define TIG_HD_TARGET_H

#include "tig/rect.h"

typedef struct {
    uint32_t *pixels;
    int w, h, pitch; /* physical XRGB8888, byte stride */
    SDL_Rect clip;
    uint64_t generation, order;
    bool valid;
} HdTarget;

/* Main thread only. Zero disables; a fresh configuration discards all backings.
 * Views are borrowed until the next mutation. Never sample an invalid target. */
void hd_targets_configure(size_t bytes, int renderer_axis);
size_t hd_targets_bytes(void);
const HdTarget *hd_target_get(SDL_Surface *logical);
void hd_target_release(SDL_Surface *logical);
void hd_targets_window(bool composing);
void hd_target_legacy(SDL_Surface *src, SDL_Surface *dst, const TigRect *rect);

/* Begin only a participating physical write. On success acknowledge its saved
 * order; 'overwrite' means every sample in the returned clip was defined. */
const HdTarget *hd_target_begin(SDL_Surface *logical, const TigRect *rect);
void hd_target_finish(SDL_Surface *logical, uint64_t order, bool overwrite);
#endif
