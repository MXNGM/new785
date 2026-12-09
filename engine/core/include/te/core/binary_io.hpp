#pragma once

// Little-endian binary writer/reader for file formats and snapshots.
// The reader has a sticky error flag: read everything, then check ok() once.

#include "te/core/types.hpp"

#include <bit>
#include <cstring>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

namespace te {

static_assert(std::endian::native == std::endian::little, "binary_io assumes a little-endian host");

class ByteWriter {
public:
    template <typename T>
        requires std::is_arithmetic_v<T>
    void write(T value) {
        const auto* p = reinterpret_cast<const u8*>(&value);
        m_bytes.insert(m_bytes.end(), p, p + sizeof(T));
    }
    void writeBytes(std::span<const u8> bytes) { m_bytes.insert(m_bytes.end(), bytes.begin(), bytes.end()); }
    void writeString(const std::string& s);

    // Reserves a u64 to be filled later (section sizes).
    [[nodiscard]] usize reserveU64();
    void patchU64(usize offset, u64 value);

    [[nodiscard]] usize size() const noexcept { return m_bytes.size(); }
    [[nodiscard]] const std::vector<u8>& bytes() const noexcept { return m_bytes; }
    [[nodiscard]] std::vector<u8> take() noexcept { return std::move(m_bytes); }

private:
    std::vector<u8> m_bytes;
};

class ByteReader {
public:
    explicit ByteReader(std::span<const u8> bytes) : m_bytes(bytes) {}

    template <typename T>
        requires std::is_arithmetic_v<T>
    T read() {
        T value{};
        if (m_failed || m_offset + sizeof(T) > m_bytes.size()) {
            m_failed = true;
            return value;
        }
        std::memcpy(&value, m_bytes.data() + m_offset, sizeof(T));
        m_offset += sizeof(T);
        return value;
    }
    std::string readString(usize maxLength = 4096);
    // Returns a view of the next n bytes (empty + failed if not available).
    std::span<const u8> readBytes(usize n);
    void skip(usize n) { (void)readBytes(n); }

    [[nodiscard]] bool ok() const noexcept { return !m_failed; }
    void fail() noexcept { m_failed = true; }
    [[nodiscard]] usize offset() const noexcept { return m_offset; }
    [[nodiscard]] usize remaining() const noexcept { return m_bytes.size() - m_offset; }

private:
    std::span<const u8> m_bytes;
    usize m_offset = 0;
    bool m_failed = false;
};

} // namespace te
