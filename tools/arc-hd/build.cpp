// Private in-memory bridge: scanner has already bounded this family and verified its witnesses.
#include "worlded/assets.hpp"
#include "world_updates_codec.h"
#include <cstring>
extern "C" const char* native_id() { return ARC_HD_ID; }

extern "C" int load_art(const char* root, const char* module, const char* path,
                        const void* expected, unsigned char* dst, size_t remaining) try {
    auto bytes = worlded::Installation(std::filesystem::u8path(root), module).read(path);
    uint8_t digest[32];
    rw_sha256(bytes.data(), bytes.size(), digest);
    if (memcmp(expected, digest, sizeof digest)) return 0;
    worlded::Art art(std::move(bytes));
    for (unsigned p = 0; p < 4; ++p) if (art.palette_available(p)) {
        if (remaining < 1024) return 0;
        remaining -= 1024;
        for (auto c : art.palette(p)) {
            *dst++ = c >> 16; *dst++ = c >> 8; *dst++ = c; *dst++ = 255;
        }
    }
    for (unsigned d = 0; d < art.rotations(); ++d) for (unsigned f = 0; f < art.frames(); ++f) {
        auto samples = art.indexed(d, f);
        if (samples.size() > remaining) return 0;
        memcpy(dst, samples.data(), samples.size());
        dst += samples.size();
        remaining -= samples.size();
    }
    return remaining == 0;
} catch (...) { return 0; }
