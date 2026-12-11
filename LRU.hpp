#include <map>
#include <list>
#include <optional>
#include <iostream>
#include <cassert>
#include <memory>
#include <utility>
#include <unordered_map>
#include "common/status.h"

/*这个变量是元素引用还是迭代器？ 要结构性操作就用迭代器。
这个对象什么时候被销毁？ erase/clear/pop_* 之后，指向它的引用全部作废，不要再碰。
我要返回引用吗？ 如果对象可能被容器淘汰，返回值或 shared_ptr。
这个状态容器是不是已经有了？ 有 size() 就别自己数。
读和写分开定义。 read 不插入，write 才插入；先查 key 再决定分支。
边界先枚举：空容器、容量 0、key 已存在、key 不存在、只有一个元素。
list 不要按 index 用；频繁 index 就该换 vector，或者加索引结构。
*/
enum class EntryState { Value, Tombstone };

// 返回三态，而不是 optional<Value>，才能区分“命中墓碑”和“缓存 miss”
enum class ReadStatus { Hit, Miss, Deleted };

template <typename Key, typename Value>
struct entry {
   entry(Key k, Value v)
        : key(std::move(k)), value(std::make_shared<const Value>(std::move(v))) {
            std::cerr<<"create entry once\n";
        }

    Key key;
    EntryState state;
    std::shared_ptr<const Value> value;
};

struct BigValue{
    BigValue(){
         std::cerr<<"create BigValue once\n";
    }
    BigValue(const BigValue&) { std::cerr << "copy ctor\n"; }
    BigValue(BigValue&&) noexcept { std::cerr << "move ctor\n"; }
};

struct TransparentStringHash {
    using is_transparent = void;                  // 缺一不可

    std::size_t operator()(std::string_view sv) const noexcept {
        return std::hash<std::string_view>{}(sv);
    }
    std::size_t operator()(const std::string& s) const noexcept {
        return operator()(std::string_view{s});
    }
    std::size_t operator()(const char* s) const noexcept {
        return operator()(std::string_view{s});
    }
};


template <
    typename Key,
    typename Value,
    typename Hash    = std::hash<Key>,        // 默认：标准哈希
    typename KeyEqual = std::equal_to<Key>>   // 默认：标准相等
class LRU{
    public:

     explicit LRU(std::size_t cap = 3) : max_size_(cap) {}
    
    template <typename K>
    ReadStatus find(const K& key, std::shared_ptr<const Value>& out) const {
        auto it = index_.find(key);
        if (it == index_.end()) return ReadStatus::Miss;
        auto node = it->second;
        if (node->state == EntryState::Tombstone) return ReadStatus::Deleted;
        out = node->value;
        return ReadStatus::Hit;
    }

   template <typename K>
    ReadStatus read(const K& key, std::shared_ptr<const Value>& out) {
    auto it = index_.find(key);
    if (it == index_.end()) {
        miss_count++;
        return ReadStatus::Miss;
    }

    auto list_node = it->second;
    if (list_node != lru_list_.begin())
        lru_list_.splice(lru_list_.begin(), lru_list_, list_node);

    if (list_node->state == EntryState::Tombstone)
    {
        hit_count++;
        return ReadStatus::Deleted;
    }

    out = list_node->value;
    hit_count++;
    return ReadStatus::Hit;
}


    void write(Key key,  Value value) {
    if (max_size_ == 0) return;
       auto it = index_.find(key);
       if (it != index_.end()){
             // 更新分支：先在堆上造好新智能指针（若这里抛异常，原节点和链表毫发无损）
            auto new_val = std::make_shared<const Value>(std::move(value));
            
            // 以下两步均为 noexcept，绝对安全！
            auto list_node = it->second;
            list_node->value = std::move(new_val);

            if(list_node != lru_list_.begin()){
                lru_list_.splice(lru_list_.begin(),lru_list_,list_node);
            }
            return;
       }
       else{
       
        //先在外部完成所有可能抛出异常的操作（节点分配、哈希表扩容）
        // 再执行绝对不会抛出异常的状态提交
        // 1. 在局部临时链表中构造节点（若堆分配或构造抛异常，lru_list_ 和 index_ 未受任何影响）
        List tmp_list;
        tmp_list.emplace_front(std::move(key), std::move(value));

        // 2. 先在哈希表中插入条目（若哈希表扩容抛 bad_alloc，函数退出时 tmp_list 自动析构清理节点！）
        index_.emplace(tmp_list.front().key, tmp_list.begin());

        // 3. 提交阶段（Commit）：以下操作全部是 noexcept（纯指针操作），绝不会失败！
        lru_list_.splice(lru_list_.begin(), tmp_list, tmp_list.begin());

        /*lru_list_.emplace_front(key, value); // ① 可能抛异常
        index_[key] = lru_list_.begin(); // ② 可能抛异常*/
        if (lru_list_.size() > max_size_) {
            auto last = std::prev(lru_list_.end());
            index_.erase(last->key);
            lru_list_.erase(last);
        }
       }
       return;
   }
   template <typename K>
    bool erase(const K& key) {
        auto it = index_.find(key);
        if (it == index_.end()) return false;

        auto list_node = it->second;
        index_.erase(it);             // 迭代器重载：不构造、不哈希 key
        lru_list_.erase(list_node);   // list 迭代器 O(1)
        return true;
    }

    std::size_t size() const { return lru_list_.size(); }
    std::size_t capacity() const { return max_size_; }

    private:
    //头部最近使用，尾部最久未使用
    using List = std::list<entry<Key,Value>>; 
    List lru_list_;

    //哈希表存list迭代器和对应的key
    std::unordered_map<Key, typename List::iterator, Hash, KeyEqual> index_;
    size_t max_size_=3;
    size_t hit_count=0;
    size_t miss_count=0;

};

