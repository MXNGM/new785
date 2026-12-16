#include "te/rail/track_io.hpp"

#include "te/core/binary_io.hpp"

#include <format>

namespace te::rail {
namespace {
constexpr u32 kMaxCount = 1u << 24;

void writeVec(ByteWriter& w, const glm::dvec3& v) {
    w.write(v.x);
    w.write(v.y);
    w.write(v.z);
}
glm::dvec3 readVec(ByteReader& r) {
    const double x = r.read<f64>();
    const double y = r.read<f64>();
    const double z = r.read<f64>();
    return {x, y, z};
}
} // namespace

std::vector<u8> serializeTrack(const TrackNetwork& track) {
    ByteWriter w;
    w.write(kTrackFormatVersion);
    w.write(static_cast<u32>(track.segments().size()));
    for (const TrackSegment& seg : track.segments()) {
        for (const glm::dvec3& p : seg.curve.controlPoints()) writeVec(w, p);
        w.write(seg.gauge);
        w.write(seg.cantStart);
        w.write(seg.cantEnd);
        w.write(seg.number);
        w.write(static_cast<u8>((seg.bufferStop[0] ? 1 : 0) | (seg.bufferStop[1] ? 2 : 0)));
    }
    w.write(static_cast<u32>(track.nodes().size()));
    for (const TrackNode& n : track.nodes()) {
        w.write(static_cast<u8>(n.kind));
        w.write(static_cast<u8>(n.state));
        w.write(n.number);
        const int count = n.kind == NodeKind::Joint ? 2 : 3;
        for (int i = 0; i < count; ++i) {
            w.write(n.ends[static_cast<usize>(i)].segment);
            w.write(static_cast<u8>(n.ends[static_cast<usize>(i)].end));
        }
    }
    return w.take();
}

Result<TrackNetwork> deserializeTrack(std::span<const u8> bytes) {
    ByteReader r(bytes);
    const u32 version = r.read<u32>();
    if (!r.ok() || version < 1 || version > kTrackFormatVersion) {
        return Error{std::format("track: unsupported version {}", version)};
    }
    TrackNetwork track;
    const u32 segCount = r.read<u32>();
    if (!r.ok() || segCount > kMaxCount) return Error{"track: bad segment count"};
    std::vector<u8> stopFlags;
    stopFlags.reserve(segCount);
    for (u32 i = 0; i < segCount; ++i) {
        const glm::dvec3 p0 = readVec(r), p1 = readVec(r), p2 = readVec(r), p3 = readVec(r);
        const double gauge = r.read<f64>();
        const double cantStart = version >= 3 ? r.read<f64>() : 0.0;
        const double cantEnd = version >= 3 ? r.read<f64>() : 0.0;
        const u16 number = version >= 4 ? r.read<u16>() : u16{0};
        const u8 stops = version >= 4 ? r.read<u8>() : u8{0};
        if (!r.ok()) return Error{"track: truncated segment data"};
        if (stops > 3) return Error{"track: bad buffer stop flags"};
        const SegmentId id = track.addSegment(CubicCurve(p0, p1, p2, p3), gauge);
        if (cantStart != 0.0 || cantEnd != 0.0) track.setSegmentCant(id, cantStart, cantEnd);
        if (number != 0) track.setSegmentNumber(id, number);
        stopFlags.push_back(stops);
    }
    const u32 nodeCount = r.read<u32>();
    if (!r.ok() || nodeCount > kMaxCount) return Error{"track: bad node count"};
    std::vector<u8> used(static_cast<usize>(segCount) * 2, 0);
    for (u32 i = 0; i < nodeCount; ++i) {
        const auto kind = static_cast<NodeKind>(r.read<u8>());
        const auto state = static_cast<SwitchState>(r.read<u8>());
        const u16 number = version >= 2 ? r.read<u16>() : u16{0};
        if (kind != NodeKind::Joint && kind != NodeKind::Switch) return Error{"track: bad node kind"};
        const int count = kind == NodeKind::Joint ? 2 : 3;
        EndRef ends[3];
        for (int k = 0; k < count; ++k) {
            ends[k].segment = r.read<u32>();
            const u8 end = r.read<u8>();
            if (!r.ok() || ends[k].segment >= segCount || end > 1) return Error{"track: bad node end"};
            ends[k].end = static_cast<End>(end);
            u8& slot = used[static_cast<usize>(ends[k].segment) * 2 + end];
            if (slot) return Error{"track: segment end connected twice"};
            slot = 1;
        }
        if (kind == NodeKind::Joint) {
            track.connect(ends[0], ends[1]);
        } else {
            const NodeId id = track.addSwitch(ends[0], ends[1], ends[2]);
            track.setSwitch(id, state);
            track.setSwitchNumber(id, number);
        }
    }
    if (!r.ok()) return Error{"track: truncated node data"};
    for (u32 i = 0; i < segCount; ++i) {
        if (stopFlags[i] & 1) track.setBufferStop({i, End::Start}, true);
        if (stopFlags[i] & 2) track.setBufferStop({i, End::Finish}, true);
    }
    return track;
}

} // namespace te::rail
