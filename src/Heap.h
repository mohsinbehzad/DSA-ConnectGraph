#pragma once
// Hand-written binary heap + a bounded top-K helper.
#include <algorithm>
#include <functional>
#include <utility>
#include <vector>

// Same convention as std::priority_queue: top() is the element that is
// "greatest" under Less. push/pop are O(log n), top is O(1).
template <typename T, typename Less = std::less<T>>
class Heap {
    std::vector<T> a_;
    Less less_;

    void siftUp(size_t i) {
        while (i > 0) {
            size_t p = (i - 1) / 2;
            if (!less_(a_[p], a_[i])) break;
            std::swap(a_[p], a_[i]);
            i = p;
        }
    }
    void siftDown(size_t i) {
        size_t n = a_.size();
        while (true) {
            size_t l = 2 * i + 1, r = l + 1, m = i;
            if (l < n && less_(a_[m], a_[l])) m = l;
            if (r < n && less_(a_[m], a_[r])) m = r;
            if (m == i) break;
            std::swap(a_[m], a_[i]);
            i = m;
        }
    }

public:
    explicit Heap(Less less = Less()) : less_(less) {}
    bool empty() const { return a_.empty(); }
    size_t size() const { return a_.size(); }
    const T& top() const { return a_.front(); }
    void push(T v) {
        a_.push_back(std::move(v));
        siftUp(a_.size() - 1);
    }
    T pop() {
        T out = std::move(a_.front());
        if (a_.size() > 1) {
            a_.front() = std::move(a_.back());
            a_.pop_back();
            siftDown(0);
        } else {
            a_.pop_back();
        }
        return out;
    }
};

// Best k items, best first. better(a, b) == true means a ranks above b.
// Keeps a heap of size k whose top is the WORST kept item, so each of the n
// items costs O(log k): total O(n log k), versus O(n log n) for a full sort.
template <typename T, typename Better>
std::vector<T> topK(const std::vector<T>& items, size_t k, Better better) {
    Heap<T, Better> h(better);
    for (const T& x : items) {
        h.push(x);
        if (h.size() > k) h.pop();  // drop the worst
    }
    std::vector<T> out;
    while (!h.empty()) out.push_back(h.pop());  // worst first
    std::reverse(out.begin(), out.end());
    return out;
}
