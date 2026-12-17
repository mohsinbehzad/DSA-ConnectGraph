#pragma once
// Union-Find (disjoint set union) with path halving + union by size.
// find/unite are O(alpha(n)), effectively constant.
#include <utility>
#include <vector>

class DSU {
    std::vector<int> parent_, size_;

public:
    int add() {
        int id = (int)parent_.size();
        parent_.push_back(id);
        size_.push_back(1);
        return id;
    }
    void reset(size_t n) {
        parent_.resize(n);
        size_.assign(n, 1);
        for (size_t i = 0; i < n; ++i) parent_[i] = (int)i;
    }
    int find(int x) {
        while (parent_[x] != x) {
            parent_[x] = parent_[parent_[x]];
            x = parent_[x];
        }
        return x;
    }
    bool unite(int a, int b) {
        a = find(a);
        b = find(b);
        if (a == b) return false;
        if (size_[a] < size_[b]) std::swap(a, b);
        parent_[b] = a;
        size_[a] += size_[b];
        return true;
    }
    bool connected(int a, int b) { return find(a) == find(b); }
    int sizeOf(int x) { return size_[find(x)]; }
};
