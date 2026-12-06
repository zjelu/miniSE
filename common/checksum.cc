
#include "checksum.h"
#include <zlib.h>


namespace ministore {
    [[nodiscard]] std::uint32_t crc32(
        const std::uint8_t* data,
        std::size_t len
    ){
        const auto initial = ::crc32(0L, Z_NULL, 0);

        const auto actual = ::crc32_z(
            initial,
            reinterpret_cast<const Bytef*>(data),
            len
        );

        return actual;
    }
}
