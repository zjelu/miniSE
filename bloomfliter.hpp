class BloomFilter {
public:
    BloomFilter(std::size_t bit_count,
                std::size_t hash_count):
                bitmap(bit_count),
                hash_count(hash_count){}

    void add(std::string_view key);

    bool mayContain(std::string_view key)const;

private:
    Bitmap bitmap;
    MyHasher hasher;
    std::size_t hash_count;
};