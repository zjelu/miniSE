#include <cstdint>
#include <string_view>
    #include <cassert>


    constexpr std::uint64_t OFFSET =
        14695981039346656037ULL;
    
    constexpr std::uint64_t PRIME =
        1099511628211ULL;

struct MyHasher {


    std::uint64_t operator()(
        std::string_view key
    ) const noexcept {
        // TODO: FNV-1a 64-bit
        std::uint64_t hash = OFFSET;
        for(unsigned char byte : key){
            hash^=byte;
            hash*=PRIME; //uint64_t 保证结果遵循模 \(2^{64}\) 的运算规则；
        }

        return hash;
    }
};

