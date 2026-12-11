#include "hd_manifest.h"
#include <stdlib.h>

int main(int argc, char **argv)
{
    HdManifest *packs = calloc((size_t)argc, sizeof(*packs));
    if (!packs) return 1;
    size_t n = hd_manifests_load(packs, (const char *const *)(argv + 1), argc - 1);
    for (size_t i = 0; i < n; i++)
        puts(json_string_value(json_object_get(packs[i].document, "pack_id")));
    puts("ready");
    fflush(stdout);
    getchar(); /* parent can replace an image after indexing */
    for (size_t i = 0; i < n; i++) {
        FILE *fp = hd_manifest_open_image(&packs[i], "images/unit.png");
        putchar(fp ? fgetc(fp) : '-');
        if (fp) fclose(fp);
        hd_manifest_close(&packs[i]);
    }
    puts("");
    free(packs);
}
