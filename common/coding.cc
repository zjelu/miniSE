#include "coding.h"

namespace ministore{

    void encodeFixed32LE(
        std::uint8_t* dst,
        std::uint32_t value
    ) {
        dst[0] = static_cast<std::uint8_t>(value);
        dst[1] = static_cast<std::uint8_t>(value >> 8);
        dst[2] = static_cast<std::uint8_t>(value >> 16);
        dst[3] = static_cast<std::uint8_t>(value >> 24);
    }

    std::uint32_t decodeFixed32LE(
        const std::uint8_t* src
    ) {
        return static_cast<std::uint32_t>(src[0])
            | (static_cast<std::uint32_t>(src[1]) << 8)
            | (static_cast<std::uint32_t>(src[2]) << 16)
            | (static_cast<std::uint32_t>(src[3]) << 24);
    }

}

