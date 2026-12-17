#pragma once
// Hand-written hash table: open addressing with linear probing.
//   HashMap<K, V>   key -> value
//   HashSet<K>      keys only
// find / insert / erase are O(1) on average, O(n) in the worst case (everything in one cluster).
//
//  - Capacity is always a power of two, so "hash % capacity" is the cheap "hash & (capacity - 1)".
//  - The table doubles when it would become more than 70% full, so probe sequences stay short.
//    One resize costs O(n) but happens after O(n) inserts: amortized O(1) per insert.
//  - Erase uses backward-shift deletion: later entries of the cluster move back to fill the hole.
//    So there are no "deleted" markers (tombstones) to slow down later searches.
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

// Integers: mix the bits so that close ids (1, 2, 3...) spread over the table (splitmix64 finalizer).
inline uint64_t hashKey(uint64_t x) {
    x ^= x >> 30;
    x *= 0xbf58476d1ce4e5b9ULL;
    x ^= x >> 27;
    x *= 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}
inline uint64_t hashKey(int x) { return hashKey((uint64_t)(uint32_t)x); }
// Strings: FNV-1a (xor each byte in, multiply by a prime), then mix.
inline uint64_t hashKey(const std::string& s) {
    uint64_t h = 1469598103934665603ULL;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    return hashKey(h);
}

// Shared engine. Entry is what a slot stores; KeyOf::get(entry) extracts its key.
template <typename K, typename Entry, typename KeyOf>
class HashTable {
protected:
    static constexpr size_t npos = (size_t)-1;
    std::vector<Entry> slots_;
    std::vector<char> used_;
    size_t size_ = 0;

    size_t mask() const { return slots_.size() - 1; }
    size_t home(const K& key) const { return (size_t)hashKey(key) & mask(); }

    // Walk from the home slot until the key or an empty slot is found.
    size_t locate(const K& key) const {
        if (size_ == 0) return npos;
        for (size_t i = home(key); used_[i]; i = (i + 1) & mask())
            if (KeyOf::get(slots_[i]) == key) return i;
        return npos;
    }

    // Precondition: the key is not in the table. Returns the slot used.
    size_t insertNew(Entry e) {
        if ((size_ + 1) * 10 > slots_.size() * 7) grow();
        size_t i = home(KeyOf::get(e));
        while (used_[i]) i = (i + 1) & mask();
        slots_[i] = std::move(e);
        used_[i] = 1;
        ++size_;
        return i;
    }

    void grow() {
        std::vector<Entry> oldSlots = std::move(slots_);
        std::vector<char> oldUsed = std::move(used_);
        size_t cap = oldSlots.empty() ? 8 : oldSlots.size() * 2;
        slots_ = std::vector<Entry>(cap);
        used_.assign(cap, 0);
        size_ = 0;
        for (size_t i = 0; i < oldSlots.size(); ++i)
            if (oldUsed[i]) insertNew(std::move(oldSlots[i]));  // positions change: capacity changed
    }

    template <typename Table, typename Ref>
    class Iter {
        Table* t_;
        size_t i_;
        void skipEmpty() {
            while (i_ < t_->slots_.size() && !t_->used_[i_]) ++i_;
        }

    public:
        Iter(Table* t, size_t i) : t_(t), i_(i) { skipEmpty(); }
        Ref operator*() const { return t_->slots_[i_]; }
        Iter& operator++() {
            ++i_;
            skipEmpty();
            return *this;
        }
        bool operator==(const Iter& o) const { return i_ == o.i_; }
        bool operator!=(const Iter& o) const { return i_ != o.i_; }
    };

public:
    using const_iterator = Iter<const HashTable, const Entry&>;
    const_iterator begin() const { return {this, 0}; }
    const_iterator end() const { return {this, slots_.size()}; }

    size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    size_t capacity() const { return slots_.size(); }
    size_t count(const K& key) const { return locate(key) == npos ? 0 : 1; }

    bool erase(const K& key) {
        size_t hole = locate(key);
        if (hole == npos) return false;
        for (size_t j = (hole + 1) & mask(); used_[j]; j = (j + 1) & mask()) {
            // Entry j may move back into the hole only if its home is not between the hole and j.
            size_t fromHome = (j - home(KeyOf::get(slots_[j]))) & mask();
            size_t fromHole = (j - hole) & mask();
            if (fromHome >= fromHole) {
                slots_[hole] = std::move(slots_[j]);
                hole = j;
            }
        }
        slots_[hole] = Entry{};
        used_[hole] = 0;
        --size_;
        return true;
    }

    void clear() {
        slots_ = std::vector<Entry>();
        used_ = std::vector<char>();
        size_ = 0;
    }
};

template <typename K>
struct SetKeyOf {
    static const K& get(const K& k) { return k; }
};
template <typename K, typename V>
struct MapKeyOf {
    static const K& get(const std::pair<K, V>& e) { return e.first; }
};

template <typename K>
class HashSet : public HashTable<K, K, SetKeyOf<K>> {
public:
    // Returns true if the key was new.
    bool insert(const K& key) {
        if (this->locate(key) != this->npos) return false;
        this->insertNew(key);
        return true;
    }
    template <typename Range>
    void insertAll(const Range& r) {
        for (const K& x : r) insert(x);
    }
    std::vector<K> toVector() const {
        std::vector<K> out;
        out.reserve(this->size());
        for (const K& x : *this) out.push_back(x);
        return out;
    }
};

template <typename K, typename V>
class HashMap : public HashTable<K, std::pair<K, V>, MapKeyOf<K, V>> {
public:
    // Pointer to the value, or nullptr. Valid until the next insert / erase.
    const V* find(const K& key) const {
        size_t i = this->locate(key);
        return i == this->npos ? nullptr : &this->slots_[i].second;
    }
    V* find(const K& key) {
        size_t i = this->locate(key);
        return i == this->npos ? nullptr : &this->slots_[i].second;
    }
    V& operator[](const K& key) {
        size_t i = this->locate(key);
        if (i == this->npos) i = this->insertNew({key, V{}});
        return this->slots_[i].second;
    }
};
