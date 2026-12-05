// CRC-32 (the zip / java.util.zip.CRC32 polynomial), for game digests.
#pragma once

#include <cstddef>
#include <cstdint>

namespace sbr {

class Crc32 {
public:
    void update(const uint8_t* data, size_t n) {
        static const Table table;
        uint32_t c = ~crc_;
        for (size_t i = 0; i < n; i++) c = table.v[(c ^ data[i]) & 0xff] ^ (c >> 8);
        crc_ = ~c;
    }
    // Big-endian, as java.nio.ByteBuffer.putInt.
    void putInt(int32_t v) {
        uint8_t b[4] = {uint8_t(uint32_t(v) >> 24), uint8_t(uint32_t(v) >> 16), uint8_t(uint32_t(v) >> 8),
                        uint8_t(v)};
        update(b, 4);
    }
    uint32_t value() const { return crc_; }

private:
    struct Table {
        uint32_t v[256];
        Table() {
            for (uint32_t i = 0; i < 256; i++) {
                uint32_t c = i;
                for (int k = 0; k < 8; k++) c = (c & 1) ? 0xedb88320u ^ (c >> 1) : c >> 1;
                v[i] = c;
            }
        }
    };
    uint32_t crc_ = 0;
};

}  // namespace sbr
