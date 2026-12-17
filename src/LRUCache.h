#pragma once
// LRU cache: hash map (O(1) lookup) + hand-written doubly linked list
// (O(1) move-to-front and evict-from-back). get/put are O(1).
#include <unordered_map>
#include <utility>
#include <vector>

template <typename K, typename V>
class LRUCache {
    struct Node {
        K key{};
        V value{};
        Node* prev = nullptr;
        Node* next = nullptr;
    };
    size_t cap_;
    std::unordered_map<K, Node*> map_;
    Node* head_;  // sentinel: most recent is head_->next
    Node* tail_;  // sentinel: least recent is tail_->prev

    void unlink(Node* n) {
        n->prev->next = n->next;
        n->next->prev = n->prev;
    }
    void pushFront(Node* n) {
        n->next = head_->next;
        n->prev = head_;
        head_->next->prev = n;
        head_->next = n;
    }

public:
    explicit LRUCache(size_t capacity) : cap_(capacity) {
        head_ = new Node;
        tail_ = new Node;
        head_->next = tail_;
        tail_->prev = head_;
    }
    ~LRUCache() {
        clear();
        delete head_;
        delete tail_;
    }
    LRUCache(const LRUCache&) = delete;
    LRUCache& operator=(const LRUCache&) = delete;

    bool get(const K& key, V& out) {
        auto it = map_.find(key);
        if (it == map_.end()) return false;
        Node* n = it->second;
        unlink(n);
        pushFront(n);
        out = n->value;
        return true;
    }

    void put(const K& key, V value) {
        auto it = map_.find(key);
        if (it != map_.end()) {
            Node* n = it->second;
            n->value = std::move(value);
            unlink(n);
            pushFront(n);
            return;
        }
        if (map_.size() >= cap_) {
            Node* lru = tail_->prev;
            unlink(lru);
            map_.erase(lru->key);
            delete lru;
        }
        Node* n = new Node;
        n->key = key;
        n->value = std::move(value);
        pushFront(n);
        map_[key] = n;
    }

    std::vector<K> keysMostRecentFirst() const {
        std::vector<K> out;
        for (Node* n = head_->next; n != tail_; n = n->next) out.push_back(n->key);
        return out;
    }
    size_t size() const { return map_.size(); }
    void clear() {
        Node* n = head_->next;
        while (n != tail_) {
            Node* nx = n->next;
            delete n;
            n = nx;
        }
        head_->next = tail_;
        tail_->prev = head_;
        map_.clear();
    }
};
