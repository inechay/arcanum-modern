static int overlays;
static bool reset_at_cursor;
static SDL_Surface *base_capture;
static void capture(SDL_Renderer *r)
{
    base_capture = SDL_RenderReadPixels(r, NULL);
    CHECK(base_capture && base_capture->w == WIDTH*2 && base_capture->h == HEIGHT*2);
}

static void native_cursor(SDL_Renderer *r)
{
    ++overlays;
    CHECK(SDL_SetRenderLogicalPresentation(r,0,0,SDL_LOGICAL_PRESENTATION_DISABLED));
    cursor(r);
    CHECK(SDL_SetRenderLogicalPresentation(r,WIDTH,HEIGHT,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    if (reset_at_cursor) CHECK(SDL_PushEvent(&(SDL_Event){.type=SDL_EVENT_RENDER_DEVICE_RESET}));
}

static void verify_frame(SDL_Surface *output, int reason)
{
    uint64_t serial = published.serial;
    int attempts = present_count, layers = overlays, tick = frame;
    CHECK(!tig_video_flip() && present_count == attempts+1 && overlays == layers+1 && frame == tick);
    HdPublication result = tig_video_publication();
    CHECK(result.serial == serial+1 && result.reason == reason && result.hd == (reason == HD_READY));
    for (int y = 0; y < HEIGHT*2; ++y) {
        for (int x = 0; x < WIDTH*2; ++x) {
            uint32_t expected = x/2 == 2 && y/2 == 1 ? 0x456789 : result.hd ? checker(x,y) : 0x102030;
            uint32_t *p = (uint32_t *)((Uint8 *)base_capture->pixels + y*base_capture->pitch);
            CHECK((p[x] & 0xffffff) == expected);
            p = (uint32_t *)((Uint8 *)output->pixels + y*output->pitch);
            CHECK((p[1+x] & 0xffffff) == (x+1 == 9 && y == 6 ? 0xffffff : expected));
            float u,v;
            CHECK(SDL_RenderCoordinatesFromWindow(tig_video_state.renderer,1+x,y,&u,&v));
            CHECK((int)u == x/2 && (int)v == y/2);
        }
    }
    SDL_DestroySurface(base_capture);
}

static void test_publish(SDL_Surface *front)
{
    /* Extra physical column on either side: 2x world, 1x native cursor. */
    TigVideoState saved = tig_video_state;
    CHECK(SDL_Init(SDL_INIT_EVENTS));
    hd_start_watch();
    SDL_Surface *box = SDL_CreateSurface(2*WIDTH+2,2*HEIGHT,SDL_PIXELFORMAT_XRGB8888);
    CHECK(watching && box);
    SDL_Renderer *r = tig_video_state.renderer = SDL_CreateSoftwareRenderer(box);
    CHECK(r && SDL_SetRenderLogicalPresentation(r,WIDTH,HEIGHT,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    CHECK(SDL_SetDefaultTextureScaleMode(r,SDL_SCALEMODE_NEAREST));
    tig_video_state.texture = SDL_CreateTexture(r,front->format,SDL_TEXTUREACCESS_STREAMING,WIDTH,HEIGHT);
    tig_fade_state.enabled = false;
    cursor_overlay = NULL;
    hd_targets_configure(4096,4096);
    CHECK(!tig_video_buffer_fill(&world,NULL,0x102030));
    const HdTarget *t = hd_target_begin(world.surface,NULL);
    CHECK(t && tig_video_state.texture);
    for (int y = 0; y < t->h; ++y)
        for (int x = 0; x < t->w; ++x) t->pixels[y*(t->pitch/4)+x] = checker(x,y);
    hd_target_finish(world.surface,t->order,true);
    tig_window_invalidate_rect(NULL);
    CHECK(!tig_window_display() && published.hd);
    CHECK(SDL_SetRenderLogicalPresentation(r,8,4,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    CHECK(!tig_video_flip() && published.reason == HD_OUTPUT && !published.hd);
    CHECK(SDL_SetRenderLogicalPresentation(r,WIDTH,HEIGHT,SDL_LOGICAL_PRESENTATION_LETTERBOX));
    slide_overlay = capture;
    cursor_overlay = native_cursor;
    CHECK(!tig_video_fill(&(TigRect){2,1,1,1},0x456789));
    verify_frame(box,HD_READY);
    CHECK(published.generation == hd_target_get(front)->generation);
    fail_uploads = 1;
    verify_frame(box,HD_TEXTURE);
    verify_frame(box,HD_READY);
    int before = present_count;
    uint64_t serial = published.serial;
    fail_uploads = 2;
    CHECK(tig_video_flip() && !fail_uploads && published.reason == HD_HELD);
    CHECK(present_count == before && published.serial == serial && published.hd);
    reset_at_cursor = true;
    CHECK(tig_video_flip() && present_count == before && published.serial == serial);
    SDL_DestroySurface(base_capture);
    reset_at_cursor = false;
    verify_frame(box,HD_RESET);
    verify_frame(box,HD_READY);
    CHECK(hd_target_begin(world.surface,NULL));
    verify_frame(box,HD_INCOMPLETE);
    CHECK(!tig_video_buffer_lock(&world) && !tig_video_buffer_unlock(&world));
    verify_frame(box,HD_REJECTED);
    hd_targets_configure(0,0);
    verify_frame(box,HD_CLASSIC);
    CHECK(!physical);
    slide_overlay = cursor_overlay = NULL;
    hd_targets_configure(4096,4096);
    before = present_count;
    CHECK(SDL_LockSurface(world.surface));
    tig_window_invalidate_rect(NULL);
    CHECK(!tig_window_display() && hd_front_incomplete && present_count == before);
    SDL_UnlockSurface(world.surface);
    CHECK(!tig_window_display() && !hd_front_incomplete && present_count == before+1);
    hd_targets_configure(0,0);
    SDL_RemoveEventWatch(hd_reset_watch,NULL);
    watching = false;
    SDL_DestroyTexture(tig_video_state.texture);
    SDL_DestroyRenderer(r);
    SDL_DestroySurface(box);
    SDL_QuitSubSystem(SDL_INIT_EVENTS);
    tig_video_state = saved;
    fputs("PASS: ordered physical upload, occlusion, native edges, reset, hold and Classic fallback\n",stderr);
}
