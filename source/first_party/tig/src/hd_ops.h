#ifndef TIG_HD_OPS_H
#define TIG_HD_OPS_H

#include "hd_target.h"

#ifndef ARC_HD_SLICE
#define hd_ops_fill(dst, rect, color) SDL_FillSurfaceRect(dst, rect, color)
#define hd_ops_blit(src, from, dst, to, flags) SDL_BlitSurface(src, from, dst, to)
#else
/* Always perform the logical operation exactly once and return only its result. */
bool hd_ops_fill(SDL_Surface *dst, const SDL_Rect *rect, uint32_t color);
bool hd_ops_blit(SDL_Surface *src, const SDL_Rect *from, SDL_Surface *dst, const SDL_Rect *to, unsigned flags);
#endif
#endif
