/* TIG main thread. The event watch only signals; it never consumes events
 * or touches the renderer, targets or publication from another thread. */
static SDL_AtomicInt reset_pending, device_lost;
static SDL_Texture *physical;
static HdPublication published;
static bool watching, armed;

HdPublication tig_video_publication(void) { return published; }

static bool SDLCALL hd_reset_watch(void *data, SDL_Event *event)
{
    (void)data;
    if (event->type == SDL_EVENT_RENDER_DEVICE_LOST) SDL_SetAtomicInt(&device_lost, 1);
    if (event->type == SDL_EVENT_RENDER_DEVICE_RESET || event->type == SDL_EVENT_RENDER_TARGETS_RESET)
        SDL_SetAtomicInt(&reset_pending, 1);
    return true;
}

static void hd_start_watch(void)
{
    SDL_SetAtomicInt(&device_lost, 0);
    SDL_SetAtomicInt(&reset_pending, 0);
    watching = SDL_AddEventWatch(hd_reset_watch, NULL);
}

static void hd_release_texture(void)
{
    if (physical) SDL_DestroyTexture(physical);
    physical = NULL;
}

static bool hd_current(const HdPublication *frame)
{
    if (SDL_GetAtomicInt(&reset_pending) || SDL_GetAtomicInt(&device_lost) || hd_front_incomplete)
        return false;
    if (!frame->hd) return true;
    const HdTarget *t = hd_target_get(tig_video_state.surface);
    return t && t->valid && t->generation == frame->generation && t->order == frame->order
        && !hd_targets_pending() && !hd_targets_rejections();
}

static bool hd_fits(SDL_Renderer *r, const HdTarget *t)
{
    SDL_FRect dst;
    int width, height, w, h;
    float x, y;
    SDL_RendererLogicalPresentation mode;
    return SDL_GetRenderOutputSize(r, &width, &height)
        && SDL_GetRenderLogicalPresentation(r, &w, &h, &mode)
        && mode == SDL_LOGICAL_PRESENTATION_LETTERBOX && w == t->w/2 && h == t->h/2
        && SDL_GetRenderLogicalPresentationRect(r, &dst) && dst.w == t->w && dst.h == t->h
        && dst.x >= 0 && dst.y >= 0 && dst.x + dst.w <= width && dst.y + dst.h <= height
        && dst.x == SDL_floorf(dst.x) && dst.y == SDL_floorf(dst.y)
        && SDL_GetRenderScale(r, &x, &y) && x == 1 && y == 1;
}

static bool hd_draw_base(SDL_Texture *texture, const void *pixels, int width, int height, int pitch)
{
    SDL_Renderer *r = tig_video_state.renderer;
    if (!texture || texture->w != width || texture->h != height || pitch/4 < width) return false;
    (void)bench_stage(BS_UPLOAD);
    bool ok = SDL_UpdateTexture(texture, NULL, pixels, pitch);
    (void)bench_stage(BS_FINAL);
    bench_upload(width, height, pitch, SDL_PIXELFORMAT_XRGB8888, ok);
    return ok && SDL_RenderClear(r) && SDL_RenderTexture(r, texture, NULL, NULL) && SDL_FlushRenderer(r);
}

/* No layer, input or game work is replayed. A failed HD attempt is replaced
 * with the same state's retained logical pixels before the first overlay. */
static bool hd_publish_frame(HdPublication *next)
{
    TigVideoState *v = &tig_video_state;
    SDL_Surface *s = v->surface;
    SDL_Renderer *r = v->renderer;
    armed |= hd_targets_enabled();
    if (!r || !s || !s->pixels || (s->flags & SDL_SURFACE_LOCKED) || hd_front_incomplete
        || SDL_GetAtomicInt(&device_lost)) return false;
    if (armed && (SDL_GetRenderTarget(r) || SDL_RenderViewportSet(r)
        || SDL_RenderClipEnabled(r))) return false;

    const HdTarget *t = hd_target_get(s);
    if (SDL_SetAtomicInt(&reset_pending, 0)) {
        SDL_Texture *fresh = SDL_CreateTexture(r, s->format, SDL_TEXTUREACCESS_STREAMING, s->w, s->h);
        if (!fresh) {
            SDL_SetAtomicInt(&reset_pending, 1);
            return false;
        }
        SDL_DestroyTexture(v->texture);
        v->texture = fresh;
        next->reason = HD_RESET;
    } else if (!armed) {
        /* Preserve the legacy path and its diagnostics until first activation. */
        bool ok = SDL_UpdateTexture(v->texture, NULL, s->pixels, s->pitch);
        (void)bench_stage(BS_FINAL);
        bench_upload(s->w, s->h, s->pitch, s->format, ok);
        SDL_RenderClear(r);
        SDL_RenderTexture(r, v->texture, NULL, NULL);
        return true;
    } else if (!hd_targets_enabled()) {
        next->reason = HD_CLASSIC;
    } else if (hd_targets_rejections()) {
        next->reason = HD_REJECTED;
    } else if (!t || !t->valid || hd_targets_pending()) {
        next->reason = HD_INCOMPLETE;
    } else if (!watching || !hd_fits(r, t)) {
        next->reason = HD_OUTPUT;
    } else {
        if (!physical) {
            physical = SDL_CreateTexture(r, SDL_PIXELFORMAT_XRGB8888, SDL_TEXTUREACCESS_STREAMING, t->w, t->h);
            if (physical && !SDL_SetTextureScaleMode(physical, SDL_SCALEMODE_NEAREST)) hd_release_texture();
        }
        next->generation = t->generation;
        next->order = t->order;
        next->hd = true;
        if (physical && hd_draw_base(physical, t->pixels, t->w, t->h, t->pitch) && hd_current(next)) {
            next->reason = HD_READY;
            return true;
        }
        next->hd = false;
        next->generation = next->order = 0;
        next->reason = HD_TEXTURE;
    }
    hd_release_texture();
    return hd_current(next) && hd_draw_base(v->texture, s->pixels, s->w, s->h, s->pitch);
}
