#include "te/osm/osm_data.hpp"

#include <fstream>
#include <iterator>

#if defined(_MSC_VER)
#pragma warning(push, 0)
#elif defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#endif
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include <stb_image.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace te::osm {

Result<std::string> gunzip(std::string_view bytes) {
    const auto* b = reinterpret_cast<const unsigned char*>(bytes.data());
    const usize n = bytes.size();
    if (n < 18 || b[0] != 0x1f || b[1] != 0x8b || b[2] != 8) return Error{"not a gzip file"};
    const unsigned flags = b[3];
    usize p = 10;
    if (flags & 4u) {
        if (p + 2 > n) return Error{"bad gzip header"};
        p += 2 + (static_cast<usize>(b[p]) | static_cast<usize>(b[p + 1]) << 8);
    }
    if (flags & 8u) {
        while (p < n && b[p] != 0) ++p;
        ++p;
    }
    if (flags & 16u) {
        while (p < n && b[p] != 0) ++p;
        ++p;
    }
    if (flags & 2u) p += 2;
    if (p + 8 > n) return Error{"bad gzip header"};
    const usize expected = static_cast<usize>(b[n - 4]) | static_cast<usize>(b[n - 3]) << 8 |
                           static_cast<usize>(b[n - 2]) << 16 | static_cast<usize>(b[n - 1]) << 24;
    const usize deflated = n - 8 - p;
    if (deflated > 0x7fffffffu) return Error{"gzip too large"};
    std::string out;
    out.resize(expected + 1);
    const int got = stbi_zlib_decode_noheader_buffer(out.data(), static_cast<int>(out.size()),
                                                     bytes.data() + p, static_cast<int>(deflated));
    if (got < 0) return Error{"gzip: bad deflate stream"};
    out.resize(static_cast<usize>(got));
    return out;
}

Result<std::string> inflateZlib(std::string_view bytes, usize rawSize) {
    if (bytes.size() < 3 || bytes.size() > 0x7fffffffu || rawSize > 0x7ffffff0u) return Error{"bad zlib blob"};
    std::string out;
    out.resize(rawSize + 1);
    const int got = stbi_zlib_decode_noheader_buffer(out.data(), static_cast<int>(out.size()), bytes.data() + 2,
                                                     static_cast<int>(bytes.size() - 2));
    if (got < 0) return Error{"bad zlib stream"};
    out.resize(static_cast<usize>(got));
    return out;
}

Result<std::string> readMaybeGzip(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return Error{"cannot open " + path.string()};
    std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0x1f && static_cast<unsigned char>(bytes[1]) == 0x8b) {
        auto r = gunzip(bytes);
        if (!r) return Error{path.filename().string() + ": " + r.error().message};
        return std::move(r).value();
    }
    return bytes;
}

} // namespace te::osm
