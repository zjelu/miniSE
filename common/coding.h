#pragma once
#include <cstdint>

namespace ministore{

    void encodeFixed32LE(
        std::uint8_t* dst,
        std::uint32_t value
    );

    [[nodiscard]] std::uint32_t decodeFixed32LE(
        const std::uint8_t* src
    );

}