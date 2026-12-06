//把第三位设置为1 bits |= (1 << 3);
//检查某一位是否为1  bool exists = (bits & (1 << 3)) != 0;
//把某一位清零 bits &= ~(1 << 3);

#include <vector>

class Bitmap {
public:
    Bitmap(std::size_t bit_count):
        data((bit_count + 63) / 64, 0) {}


    void set(std::size_t pos){
        data[pos/64] |= (std::uint64_t{1} << pos%64);
    }

    void clear(std::size_t pos) {
        data[pos/64] &= ~(std::uint64_t{1} << pos%64);
    }

    bool test(std::size_t pos) const{
        bool exists = (data[pos/64] & (std::uint64_t{1} << pos % 64)) != 0;
        return exists;
    }
    



private:
    // 由你决定数据结构与成员变量
    std::vector<uint64_t> data;
    
};

