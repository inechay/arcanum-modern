/* Compare action-frame interpretation with TIG's actual on-disk header reader. */
#include "art.c"
bool fixture_action(TigFile* file, int* frame)
{
    TigArtHeader hdr = {0};
    if (!art_read_header(&hdr, file)) return false;
    *frame = hdr.action_frame;
    return true;
}
