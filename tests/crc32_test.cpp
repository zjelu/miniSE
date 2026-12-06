#pragma once
#include <iostream>
#include <string_view>
#include "common/checksum.h"
#include "common/coding.h"



int main() {
    const std::string_view input = "123456789";


   /* const auto actual = ::crc32_z(
        initial,
        reinterpret_cast<const Bytef*>(input.data()),
        input.size()
    );*/

    const auto actual =ministore::crc32(reinterpret_cast<const std::uint8_t*>(input.data()),input.size());

    std::cout << std::hex << actual << '\n';

    if (actual != 0xCBF43926UL) {
        std::cerr << "CRC32 mismatch\n";
        return 1;
    }

    std::uint8_t buf[4];
    std::uint8_t* dst = buf;
    ministore::encodeFixed32LE(dst, 0x12345678);
    std::cout << std::hex << static_cast<int>(*dst) << '\n';
    const auto actual1 = ministore::decodeFixed32LE(dst);
    std::cout << std::hex << static_cast<int>(actual1) << '\n';

    

    return 0;
}