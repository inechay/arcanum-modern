#include "hd_provenance.h"
#include "tig/memory.h"
int main(int argc, char **argv)
{
    TigInitInfo init={0}; tig_memory_init(&init);
    for (int i=1; i<argc; ++i) if (!tig_file_repository_add(argv[i])) return 2;
    const char *key="ART\\unit.art";
    HdStamp receipt; TigFile *warm=tig_file_fopen(key,"rb");
    if (!warm || !hd_file_stamp(warm,receipt)) return 3;
    tig_file_fclose(warm);
    if (getenv("HD_TEST_SWAP_FILE") && rename("new","base/art/unit.art")) return 4;
    TigFile *f=hd_verified_open(key,receipt);
    putchar(f?tig_file_fgetc(f):'-');
    if (f) tig_file_fclose(f);
    tig_file_exit(); tig_memory_exit();
}
