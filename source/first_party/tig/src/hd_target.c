#include "hd_target.h"

typedef struct {
    SDL_Surface *logical;
    HdTarget target;
    bool pending, was_valid;
} Slot;

static Slot slots[16];
static size_t used, limit;
static int axis;
static bool in_window;
static uint64_t serial;

static void clear(Slot *slot)
{
    HdTarget *t = &slot->target;
    used -= (size_t)t->pitch * t->h;
    SDL_free(t->pixels);
    *slot = (Slot){0};
}

void hd_targets_configure(size_t bytes, int renderer_axis)
{
    for (size_t i = 0; i < SDL_arraysize(slots); ++i) clear(&slots[i]);
    limit = SDL_min(bytes, 64u * 1024 * 1024);
    axis = SDL_clamp(renderer_axis, 0, 16384);
    in_window = false;
}

size_t hd_targets_bytes(void) { return used; }
void hd_targets_window(bool composing) { in_window = composing; }

static Slot *lookup(SDL_Surface *s)
{
    if (!limit || !s) return NULL;
    for (size_t i = 0; i < SDL_arraysize(slots); ++i) {
        SDL_Surface *other = slots[i].logical;
        if (!other) continue;
        if (other == s) return &slots[i];
        /* A second wrapper over the same storage is not an independent target. */
        uintptr_t a = (uintptr_t)s->pixels, b = (uintptr_t)other->pixels;
        if (a < b ? b - a < (uint64_t)s->pitch * s->h : a - b < (uint64_t)other->pitch * other->h) {
            hd_targets_configure(0, 0);
            break;
        }
    }
    return NULL;
}

const HdTarget *hd_target_get(SDL_Surface *s)
{
    Slot *slot = lookup(s);
    return slot ? &slot->target : NULL;
}

void hd_target_release(SDL_Surface *s)
{
    Slot *slot = lookup(s);
    if (slot) clear(slot);
}

static Slot *acquire(SDL_Surface *s)
{
    Slot *slot = lookup(s);
    if (slot || !limit) return slot;
    /* Axis already bounded, so even padded pitch * height fits in 32 bits. */
    int pitch = (8 * s->w + 63) & ~63;
    size_t bytes = (size_t)pitch * (2 * s->h);
    if (bytes > limit - used) return NULL;
    for (size_t i = 0; i < SDL_arraysize(slots); ++i) {
        if (slots[i].logical) continue;
        uint32_t *pixels = SDL_malloc(bytes);
        if (!pixels) break;
        used += bytes;
        slots[i].logical = s;
        slots[i].target = (HdTarget){.pixels=pixels, .w=2*s->w, .h=2*s->h,
            .pitch=pitch, .generation=serial};
        return &slots[i];
    }
    return NULL;
}

static const HdTarget *begin(SDL_Surface *s, const TigRect *rect, bool physical)
{
    if (!limit) return NULL;
    if (!s || s->format != SDL_PIXELFORMAT_XRGB8888 || !s->pixels ||
        s->w <= 0 || s->h <= 0 || s->w > axis / 2 || s->h > axis / 2 ||
        s->pitch < 4 * s->w || serial == UINT64_MAX) goto suspend;

    TigRect r = rect ? *rect : (TigRect){0, 0, s->w, s->h};
    SDL_Rect bounds = {0, 0, s->w, s->h};
    /* A NULL legacy rect denotes raw CPU access, unconstrained by SDL. */
    if ((physical || rect) && !SDL_GetSurfaceClipRect(s, &bounds)) goto suspend;
    int x = SDL_max(bounds.x, r.x), y = SDL_max(bounds.y, r.y);
    int64_t right = SDL_min(bounds.x + bounds.w, (int64_t)r.x + r.width);
    int64_t bottom = SDL_min(bounds.y + bounds.h, (int64_t)r.y + r.height);
    if (right <= x || bottom <= y) return NULL;

    ++serial;
    Slot *slot = acquire(s);
    if (!slot) goto suspend;
    HdTarget *t = &slot->target;
    t->clip = (SDL_Rect){2*x, 2*y, 2*(right-x), 2*(bottom-y)};
    t->order = serial;
    slot->pending = physical;
    slot->was_valid = t->valid;
    t->valid = false;
    return t;

suspend:
    hd_targets_configure(0, 0);
    return NULL;
}

const HdTarget *hd_target_begin(SDL_Surface *s, const TigRect *rect)
{
    return begin(s, rect, true);
}

void hd_target_finish(SDL_Surface *s, uint64_t order, bool overwrite)
{
    Slot *slot = lookup(s);
    if (!slot || !slot->pending || slot->target.order != order) return;
    HdTarget *t = &slot->target;
    slot->pending = false;
    t->valid = slot->was_valid || (overwrite && t->clip.w == t->w && t->clip.h == t->h);
}

void hd_target_legacy(SDL_Surface *src, SDL_Surface *dst, const TigRect *rect)
{
    /* Only follow actual composition destinations or an already traced chain.
     * Logical writes alone cannot initialize or repair physical samples. */
    if (!limit || !(in_window || lookup(src) || lookup(dst))) return;
    begin(dst, rect, false);
}

void hd_target_blit(SDL_Surface *src, const SDL_Rect *from, SDL_Surface *dst, const SDL_Rect *to)
{
    /* SDL_BlitSurface ignores destination size; cropping the source shifts its origin. */
    SDL_Rect r;
    if (!limit || !SDL_GetRectIntersection(from, &(SDL_Rect){0,0,src->w,src->h}, &r)) return;
    int64_t x = (int64_t)to->x + r.x - from->x, y = (int64_t)to->y + r.y - from->y;
    if (x < dst->w && y < dst->h) hd_target_legacy(src, dst, &(TigRect){x,y,r.w,r.h});
}
