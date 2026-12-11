#ifndef TIG_HD_GROUP_H
#define TIG_HD_GROUP_H
#include "hd_manifest.h"
#include "hd_provenance.h"
typedef struct HdSource HdSource;
typedef struct { int w, h; unsigned char *rgba; } HdImage;
typedef struct HdGroup HdGroup;

/* TIG main thread only. Call at a safe generation boundary (also for changed sources).
   Roots are borrowed until reconfiguration. Old action pins remain valid. */
void hd_groups_configure(HdManifest *roots, size_t count, size_t resident, size_t staging, int renderer_axis);
bool hd_groups_enabled(void);
HdSource *hd_source_prepare(const char *winner, const HdStamp stamp);
void hd_source_release(HdSource *source);
/* Cold, before paint. Pin this handle (including NULL = original) for the action.
   Pass the requested ordinary palette, or -1 for custom/unknown. Never call per blit. */
HdGroup *tig_art_hd_begin(tig_art_id_t id, int palette);
HdGroup *hd_group_pin(HdSource *source, int effective_palette);
const HdImage *hd_group_frame(const HdGroup *group, int rotation, int frame);
void hd_group_release(HdGroup *group);
#endif
