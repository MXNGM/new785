#include "te/osm/nmt.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>

namespace te::osm {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();

u32 rd16(std::span<const u8> b, usize o) { return static_cast<u32>(b[o]) | (static_cast<u32>(b[o + 1]) << 8); }
u32 rd32(std::span<const u8> b, usize o) { return rd16(b, o) | (rd16(b, o + 2) << 16); }

} // namespace

std::pair<double, double> lonLatToPl1992(double lon, double lat) noexcept {
    constexpr double a = 6378137.0, f = 1.0 / 298.257222101, k0 = 0.9993, lon0 = 19.0;
    const double e2 = 2.0 * f - f * f, ep2 = e2 / (1.0 - e2);
    const double phi = lat * kPi / 180.0, lam = (lon - lon0) * kPi / 180.0;
    const double s = std::sin(phi), c = std::cos(phi), t = std::tan(phi);
    const double n = a / std::sqrt(1.0 - e2 * s * s);
    const double T = t * t, C = ep2 * c * c, A = lam * c;
    const double e4 = e2 * e2, e6 = e4 * e2;
    const double m = a * ((1.0 - e2 / 4.0 - 3.0 * e4 / 64.0 - 5.0 * e6 / 256.0) * phi - (3.0 * e2 / 8.0 + 3.0 * e4 / 32.0 + 45.0 * e6 / 1024.0) * std::sin(2.0 * phi) +
                          (15.0 * e4 / 256.0 + 45.0 * e6 / 1024.0) * std::sin(4.0 * phi) - 35.0 * e6 / 3072.0 * std::sin(6.0 * phi));
    const double A2 = A * A, A3 = A2 * A, A4 = A2 * A2, A5 = A4 * A, A6 = A4 * A2;
    const double x = k0 * n * (A + (1.0 - T + C) * A3 / 6.0 + (5.0 - 18.0 * T + T * T + 72.0 * C - 58.0 * ep2) * A5 / 120.0) + 500000.0;
    const double y = k0 * (m + n * t * (A2 / 2.0 + (5.0 - T + 9.0 * C + 4.0 * C * C) * A4 / 24.0 + (61.0 - 58.0 * T + T * T + 600.0 * C - 330.0 * ep2) * A6 / 720.0)) - 5300000.0;
    return {x, y};
}

NmtRequest nmtRequest(const GeoBox& box, double marginM, double cell) {
    NmtRequest r;
    r.e0 = r.n0 = std::numeric_limits<double>::max();
    r.e1 = r.n1 = std::numeric_limits<double>::lowest();
    for (const double lat : {box.south, box.north}) {
        for (const double lon : {box.west, box.east}) {
            const auto [e, n] = lonLatToPl1992(lon, lat);
            r.e0 = std::min(r.e0, e);
            r.e1 = std::max(r.e1, e);
            r.n0 = std::min(r.n0, n);
            r.n1 = std::max(r.n1, n);
        }
    }
    r.e0 = std::floor(r.e0 - marginM);
    r.n0 = std::floor(r.n0 - marginM);
    r.e1 = std::ceil(r.e1 + marginM);
    r.n1 = std::ceil(r.n1 + marginM);
    const double span = std::max(r.e1 - r.e0, r.n1 - r.n0);
    cell = std::max(cell, span / 1200.0);
    r.width = std::max(2, static_cast<int>(std::ceil((r.e1 - r.e0) / cell)));
    r.height = std::max(2, static_cast<int>(std::ceil((r.n1 - r.n0) / cell)));
    r.e1 = r.e0 + r.width * cell;
    r.n1 = r.n0 + r.height * cell;
    r.url = std::format(
        "https://mapy.geoportal.gov.pl/wss/service/PZGIK/NMT/GRID1/WCS/DigitalTerrainModelFormatTIFF?SERVICE=WCS&VERSION=1.0.0&REQUEST=GetCoverage"
        "&COVERAGE=DTM_PL-KRON86-NH_TIFF&CRS=EPSG:2180&BBOX={:.1f},{:.1f},{:.1f},{:.1f}&WIDTH={}&HEIGHT={}&FORMAT=image/tiff",
        r.e0, r.n0, r.e1, r.n1, r.width, r.height);
    return r;
}

double Raster::at(double e, double n) const noexcept {
    if (w < 2 || h < 2) return kNaN;
    const double fx = (e - e0) / cell - 0.5, fy = (n1 - n) / cell - 0.5;
    if (fx < -0.5 || fy < -0.5 || fx > w - 0.5 || fy > h - 0.5) return kNaN;
    const double cx = std::clamp(fx, 0.0, static_cast<double>(w - 1)), cy = std::clamp(fy, 0.0, static_cast<double>(h - 1));
    const int i = std::min(static_cast<int>(cx), w - 2), j = std::min(static_cast<int>(cy), h - 2);
    const double tx = cx - i, ty = cy - j;
    const auto px = [&](int ii, int jj) { return static_cast<double>(v[static_cast<usize>(jj) * static_cast<usize>(w) + static_cast<usize>(ii)]); };
    const double a = px(i, j), b = px(i + 1, j), c = px(i, j + 1), d = px(i + 1, j + 1);
    if (std::isnan(a) || std::isnan(b) || std::isnan(c) || std::isnan(d)) return kNaN;
    return (a * (1.0 - tx) + b * tx) * (1.0 - ty) + (c * (1.0 - tx) + d * tx) * ty;
}

Result<Raster> parseNmtTiff(std::span<const u8> b, const NmtRequest& req) {
    if (b.size() < 16 || b[0] != 'I' || b[1] != 'I' || rd16(b, 2) != 42) return Error{"odpowiedź nie jest plikiem TIFF (usługa NMT zwróciła błąd)"};
    const usize ifd = rd32(b, 4);
    if (ifd + 2 > b.size()) return Error{"uszkodzony TIFF"};
    const usize entries = rd16(b, ifd);
    u32 width = 0, height = 0, bits = 0, compression = 0, rowsPerStrip = 0, format = 1, samples = 1;
    std::vector<u32> offsets, counts;
    const auto values = [&](usize pos, u32 type, u32 count) {
        std::vector<u32> out;
        const usize size = type == 3 ? 2 : 4;
        const usize at = count * size <= 4 ? pos + 8 : rd32(b, pos + 8);
        for (u32 k = 0; k < count && at + (k + 1) * size <= b.size(); ++k) out.push_back(type == 3 ? rd16(b, at + k * 2) : rd32(b, at + k * 4));
        return out;
    };
    for (usize k = 0; k < entries && ifd + 2 + (k + 1) * 12 <= b.size(); ++k) {
        const usize pos = ifd + 2 + k * 12;
        const u32 tag = rd16(b, pos), type = rd16(b, pos + 2), count = rd32(b, pos + 4);
        if (count > 100000) continue;
        const auto v = values(pos, type, count);
        const u32 first = v.empty() ? 0 : v[0];
        switch (tag) {
        case 256: width = first; break;
        case 257: height = first; break;
        case 258: bits = first; break;
        case 259: compression = first; break;
        case 273: offsets = v; break;
        case 277: samples = first; break;
        case 278: rowsPerStrip = first; break;
        case 279: counts = v; break;
        case 339: format = first; break;
        default: break;
        }
    }
    if (width < 2 || height < 2 || width > 4096 || height > 4096) return Error{"zły rozmiar TIFF"};
    if (compression != 1 || bits != 32 || format != 3 || samples != 1) return Error{"nieobsługiwany format TIFF (oczekiwano nieskompresowanego float32)"};
    if (offsets.empty() || offsets.size() != counts.size() || rowsPerStrip == 0) return Error{"brak pasków danych w TIFF"};
    Raster r;
    r.w = static_cast<int>(width);
    r.h = static_cast<int>(height);
    r.cell = (req.e1 - req.e0) / r.w;
    r.e0 = req.e0;
    r.n1 = req.n1;
    r.v.assign(static_cast<usize>(width) * height, std::numeric_limits<float>::quiet_NaN());
    for (usize s = 0; s < offsets.size(); ++s) {
        const usize first = static_cast<usize>(s) * rowsPerStrip * width;
        const usize n = std::min<usize>(counts[s] / 4, r.v.size() > first ? r.v.size() - first : 0);
        if (offsets[s] + n * 4 > b.size()) return Error{"TIFF ucięty"};
        for (usize k = 0; k < n; ++k) {
            const u32 raw = rd32(b, offsets[s] + k * 4);
            float f;
            std::memcpy(&f, &raw, 4);
            r.v[first + k] = (std::isfinite(f) && f > -500.f && f < 9000.f) ? f : std::numeric_limits<float>::quiet_NaN();
        }
    }
    return r;
}

Result<world::Terrain> buildTerrain(const Raster& raster, double lat0, double lon0, double x0, double z0, double x1, double z1, double cell) {
    const double kx = 111320.0 * std::cos(lat0 * kPi / 180.0), kz = 110540.0;
    const auto height = [&](double x, double z) {
        const auto [e, n] = lonLatToPl1992(lon0 + x / kx, lat0 - z / kz);
        return raster.at(e, n);
    };
    const double ref = height(0.0, 0.0);
    if (std::isnan(ref)) return Error{"brak danych NMT w punkcie odniesienia stacji"};
    world::Terrain t;
    t.x0 = std::floor(x0 / cell) * cell;
    t.z0 = std::floor(z0 / cell) * cell;
    t.cell = cell;
    t.nx = std::clamp(static_cast<int>(std::ceil((x1 - t.x0) / cell)) + 1, 2, 2048);
    t.nz = std::clamp(static_cast<int>(std::ceil((z1 - t.z0) / cell)) + 1, 2, 2048);
    t.h.assign(static_cast<usize>(t.nx) * static_cast<usize>(t.nz), std::numeric_limits<float>::quiet_NaN());
    int known = 0;
    for (int k = 0; k < t.nz; ++k) {
        for (int i = 0; i < t.nx; ++i) {
            const double v = height(t.x0 + i * cell, t.z0 + k * cell);
            if (!std::isnan(v)) {
                t.h[static_cast<usize>(k) * static_cast<usize>(t.nx) + static_cast<usize>(i)] = static_cast<float>(v - ref);
                ++known;
            }
        }
    }
    if (known < 4) return Error{"NMT nie pokrywa obszaru stacji"};
    for (int pass = 0; pass < 64; ++pass) {
        bool gap = false;
        std::vector<float> next = t.h;
        for (int k = 0; k < t.nz; ++k) {
            for (int i = 0; i < t.nx; ++i) {
                float& dst = next[static_cast<usize>(k) * static_cast<usize>(t.nx) + static_cast<usize>(i)];
                if (!std::isnan(dst)) continue;
                double sum = 0.0;
                int n = 0;
                for (const auto [di, dk] : {std::pair{-1, 0}, {1, 0}, {0, -1}, {0, 1}}) {
                    const int ii = i + di, kk = k + dk;
                    if (ii < 0 || kk < 0 || ii >= t.nx || kk >= t.nz) continue;
                    const float v = t.h[static_cast<usize>(kk) * static_cast<usize>(t.nx) + static_cast<usize>(ii)];
                    if (!std::isnan(v)) {
                        sum += v;
                        ++n;
                    }
                }
                if (n > 0) dst = static_cast<float>(sum / n);
                else gap = true;
            }
        }
        t.h = std::move(next);
        if (!gap) break;
    }
    for (float& v : t.h) {
        if (std::isnan(v)) v = 0.f;
    }
    return t;
}

} // namespace te::osm
