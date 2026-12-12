/* The actual game mount routines are private. Compile them into this fixture-only
 * executable; section GC discards unrelated game code. Never run on an install. */
#include "game/gamelib.c"
#include "world_updates_codec.h"
void modern_compat_load(void) {}
void modern_house_load(void) {}
void modern_tutorial_load(void) {}
bool modern_world_updates_resources_init(void) { return true; } /* no optional packages in fixture */
extern bool fixture_action(TigFile*, int*);
/* Observe the successful physical read; do not infer origin from the digest. */
extern FILE* __real_compat_fopen(const char*, const char*);
static char origin[TIG_MAX_PATH];
static int observing, opened;
FILE* __wrap_compat_fopen(const char* path, const char* mode)
{
    FILE* f = __real_compat_fopen(path, mode);
    if (f && observing) { ++opened; SDL_strlcpy(origin, strncmp(path, "./", 2) ? path : path + 2, sizeof(origin)); }
    return f;
}
int main(int argc, char** argv)
{
    FILE* marker = fopen("synthetic-726-only", "rb");
    if (!marker || fgetc(marker) != '7') return 2;
    fclose(marker);
    if (tig_memory_init(NULL) != TIG_OK || tig_file_init(NULL) != TIG_OK ||
        !gamelib_load_data() || !gamelib_load_module_data("Arcanum")) return 2;
    if (argc > 2 || (argc == 2 && strcmp(argv[1], "art/a.art"))) return 2;
    observing = 1;
    TigFile* file = tig_file_fopen(argc == 1 ? "art/unit.art" : argv[1], "rb");
    observing = 0;
    if (opened != 1) return 2;
    int n = file ? tig_file_filelength(file) : -1, action;
    uint8_t bytes[64 * 1024], digest[32];
    if (n <= 0 || (size_t)n > sizeof(bytes) || !fixture_action(file, &action) ||
        tig_file_fseek(file, 0, SEEK_SET) || tig_file_fread(bytes, 1, n, file) != (size_t)n) return 2;
    rw_sha256(bytes, (size_t)n, digest);
    for (unsigned i = 0; i < sizeof(digest); ++i) printf("%02x", digest[i]);
    printf("@%s %d\n", origin, action);
    tig_file_fclose(file);
    tig_file_exit();
    tig_memory_exit();
    return 0;
}
