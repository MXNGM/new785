#include "te/core/binary_io.hpp"

namespace te {

void ByteWriter::writeString(const std::string& s) {
    write(static_cast<u32>(s.size()));
    writeBytes({reinterpret_cast<const u8*>(s.data()), s.size()});
}

usize ByteWriter::reserveU64() {
    const usize offset = m_bytes.size();
    write(u64{0});
    return offset;
}

void ByteWriter::patchU64(usize offset, u64 value) {
    std::memcpy(m_bytes.data() + offset, &value, sizeof(value));
}

std::string ByteReader::readString(usize maxLength) {
    const u32 n = read<u32>();
    if (n > maxLength) {
        m_failed = true;
        return {};
    }
    const auto bytes = readBytes(n);
    return {reinterpret_cast<const char*>(bytes.data()), bytes.size()};
}

std::span<const u8> ByteReader::readBytes(usize n) {
    if (m_failed || n > m_bytes.size() - m_offset) {
        m_failed = true;
        return {};
    }
    const auto view = m_bytes.subspan(m_offset, n);
    m_offset += n;
    return view;
}

} // namespace te
