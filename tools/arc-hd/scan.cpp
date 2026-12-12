#include "worlded/assets.hpp"
#include "world_updates_codec.h"
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using namespace worlded;
constexpr auto token = "abcdefghijklmnopqrstuvwxyz0123456789_-";
void require(bool ok, const std::string& reason) { if (!ok) throw std::runtime_error(reason); }

std::string hash(const void* data, std::size_t n) {
    std::uint8_t digest[32];
    rw_sha256(data, n, digest);
    constexpr char hex[] = "0123456789abcdef";
    std::string out;
    for (auto c : digest) { out += hex[c >> 4]; out += hex[c & 15]; }
    return out;
}

std::string art_path(const std::string& raw) {
    auto p = resource_name(raw);
    auto slash = p.rfind('/');
    require(p.size() <= 512 && p.rfind("art/", 0) == 0 && p.size() > slash + 5
        && p.compare(p.size()-4, 4, ".art") == 0, "Expected an archive-relative ART path");
    require(p.substr(0, slash).find_first_not_of(std::string(token) + "/") == p.npos
        && p.substr(slash+1).find_first_not_of(std::string(token) + ".") == p.npos,
        "ART path is not representable in v1");
    return p;
}

void inspect(std::ostream& out, const Installation& install, const fs::path& root, const std::string& path,
             const std::string& expected, std::uint64_t& pixel_budget, unsigned& frames_left) {
    require(install.contains(path), "Missing selected member: " + path);
    const auto& source = install.resources().at(path).back();
    const auto relative = fs::canonical(source.file).lexically_relative(root);
    require(!relative.empty() && *relative.begin() != "..", "Source outside installation");
    const auto origin = relative.generic_u8string();
    for (unsigned char c : origin) require(c >= 32 && c < 127 && c != '"' && c != '\\',
        "Cannot represent winning location as portable ASCII");
    auto data = install.read(path); // The last active source only; never retry a shadowed entry.
    const auto sha = hash(data.data(), data.size());
    require(expected.empty() || expected == sha, "Runtime winner mismatch: " + path);
    Art art(std::move(data));
    const auto count = art.rotations() * art.frames();
    require(count <= frames_left, "Family exceeds 32768 stored frames");
    frames_left -= count;
    require(art.fps() >= 1 && art.fps() <= 1000 && art.action_frame() >= -1
        && art.action_frame() < static_cast<int>(art.frames()), "Unsupported ART timing: " + path);
    out << "{\"art_path\":\"" << path << "\",\"source_sha256\":\"" << sha
        << "\",\"path_sha256\":\"" << hash(path.data(), path.size()) << "\",\"source_kind\":\""
        << (source.archive ? "archive" : "loose") << "\",\"source_location\":\"" << origin
        << "\",\"rotations\":" << art.rotations() << ",\"frames_per_rotation\":" << art.frames()
        << ",\"fps\":" << art.fps() << ",\"action_frame\":" << art.action_frame() << ",\"palettes\":[";
    for (unsigned p=0; p<4; ++p) if (art.palette_available(p)) out << (p ? "," : "") << p;
    out << "],\"frames\":[";
    for (unsigned r=0; r<art.rotations(); ++r) for (unsigned i=0; i<art.frames(); ++i) {
        const auto& f = art.frame(r, i);
        const auto area = std::uint64_t(f.width) * f.height;
        require(area <= pixel_budget, "Family exceeds indexed validation budget");
        pixel_budget -= area;
        (void)art.indexed(r, i); // Validate exact RLE expansion in memory; no palette/pixel export.
        out << (r || i ? "," : "") << "{\"rotation\":" << r << ",\"frame\":" << i
            << ",\"logical_size\":[" << f.width << ',' << f.height << "],\"anchor\":["
            << f.hot_x << ',' << f.hot_y << "],\"offset\":[" << f.offset_x << ',' << f.offset_y << "]}";
    }
    out << "]}";
}
}

int main(int argc, char** argv) try {
    const bool plan = argc > 1 && std::string(argv[1]) == "plan";
    const int stride = plan ? 2 : 1;
    require(argc >= 5+stride && (plan || std::string(argv[1]) == "scan") && (argc-5)%stride == 0
        && (argc-5)/stride <= 64,
        "Usage: arc-hd scan ROOT MODULE FAMILY ART... | arc-hd plan ROOT MODULE FAMILY ART RUNTIME_SHA256 [ART SHA...]");
    const std::string module = argv[3], family = argv[4];
    require(!module.empty() && module.size() <= 64 && module.find_first_not_of(
        std::string(token) + "ABCDEFGHIJKLMNOPQRSTUVWXYZ") == module.npos, "Invalid module");
    require(!family.empty() && family.size() <= 64 && family.find_first_not_of(token) == family.npos,
        "Invalid family identifier");
    std::map<std::string,std::string> selected;
    for (int i=5; i<argc; i+=stride) {
        auto path = art_path(argv[i]);
        std::string sha = plan ? argv[i+1] : "";
        require(!plan || (sha.size()==64 && sha.find_first_not_of("0123456789abcdef")==sha.npos),
            "Expected independent runtime SHA-256 for " + path);
        require(selected.emplace(path, sha).second, "Duplicate canonical family member: " + path);
    }
    const auto root = fs::canonical(fs::u8path(argv[2]));
    require(fs::is_directory(root), "Expected an installation root, not an individual archive");
    Installation install(root, module);
    std::ostringstream out; // Publish nothing unless every member passes.
    out << "{\"family\":\"" << family << "\",\"runtime_verified\":" << (plan ? "true" : "false") << ",\"resources\":[";
    std::uint64_t budget = resource_limit;
    unsigned frames_left = 32768;
    bool first = true;
    for (const auto& [path, sha] : selected) {
        if (!first) out << ',';
        first = false;
        inspect(out, install, root, path, sha, budget, frames_left);
    }
    std::cout << out.str() << "]}\n";
    return 0;
} catch (const std::exception& e) { std::cerr << "arc-hd: " << e.what() << '\n'; return 1; }
