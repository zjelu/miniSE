#pragma once
#include <cstdint>
#include <cstddef>

constexpr uint32_t INIT = 0xFFFFFFFF;
constexpr uint32_t POLY = 0xEDB88320;
constexpr uint32_t XOR_OUT = 0xFFFFFFFF;

namespace ministore {

[[nodiscard]] std::uint32_t crc32(
    const std::uint8_t* data,
    std::size_t len
);

}