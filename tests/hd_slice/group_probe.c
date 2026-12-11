#include "hd_group.h"
#include "tig/tig.h"
static unsigned hashes;
void __real_rw_sha256(const void *, size_t, uint8_t *);
void __wrap_rw_sha256(const void *p,size_t n,uint8_t *d) { ++hashes; __real_rw_sha256(p,n,d); }
static int resolve(tig_art_id_t id, char *path, size_t n) {
    (void)id; SDL_strlcpy(path, "ART\\unit.art", n); return TIG_OK;
}
int main(int argc, char **argv)
{
    if (argc != 6) return 1;
    TigInitInfo init = {.bpp = 32, .art_file_path_resolver = resolve};
    tig_memory_init(&init); tig_color_init(&init); tig_palette_init(&init); tig_art_init(&init);
    if (!tig_file_repository_add(".")) return 2;
    if (SDL_GetPathInfo("sample.dat",NULL)) tig_file_repository_add("sample.dat");
    const char *roots[] = {"first", "second"};
    HdManifest packs[2];
    size_t n = hd_manifests_load(packs, roots, 2);
    hd_groups_configure(packs, n, strtoul(argv[2], NULL, 10), strtoul(argv[3], NULL, 10), atoi(argv[4]));
    tig_art_id_t actor = (unsigned)TIG_ART_TYPE_CRITTER << 28;
    TigRect pixel = {0,0,1,1};
    TigArtBlitInfo b = {.art_id=actor, .flags=TIG_ART_BLT_PALETTE_ORIGINAL, .src_rect=&pixel, .dst_rect=&pixel};
    if (tig_video_buffer_create(&(TigVideoBufferCreateInfo){.width=1,.height=1}, &b.dst_video_buffer)
        || tig_art_blit(&b) || hashes) return 5; /* A real cold blit must not hash. */
    tig_video_buffer_destroy(b.dst_video_buffer);
    if (SDL_GetPathInfo("next.art",NULL) && rename("next.art","art/unit.art")) return 6;
    HdGroup *g=tig_art_hd_begin(actor,atoi(argv[1]));
    unsigned cold=hashes;
    HdGroup *again=tig_art_hd_begin(actor,atoi(argv[1]));
    if (again!=g || hashes!=cold || (g && !cold)) return 3;
    hd_group_release(again);
    hd_groups_configure(NULL, 0, 0, 0, 0); /* old action survives invalidation and closed roots */
    for (size_t i = 0; i < n; ++i) hd_manifest_close(&packs[i]);
    if (!g) puts("original");
    else for (int i = 0; i < atoi(argv[5])*3; ++i) {
        const HdImage *im = hd_group_frame(g,i/3,i%3);
        if (!im || im->w != 4 || im->h != 2 || im->rgba[3] != 128) return 4;
        printf("%d ", im->rgba[0]);
    }
    hd_group_release(g); tig_art_exit(); tig_file_exit(); tig_palette_exit(); tig_color_exit(); tig_memory_exit();
    return 0;
}
