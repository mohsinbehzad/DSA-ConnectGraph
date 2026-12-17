// Randomized tests: each hand-written structure must agree with a simple, obviously correct reference.
#include <algorithm>
#include <functional>
#include <list>
#include <map>
#include <queue>
#include <random>
#include <set>
#include <string>
#include <unordered_map>

#include "../src/DSU.h"
#include "../src/HashTable.h"
#include "../src/Heap.h"
#include "../src/LRUCache.h"
#include "../src/Text.h"
#include "../src/Trie.h"
#include "check.h"

static std::mt19937 rng(99);

static void testHashMap() {
    HashMap<std::string, int> m;
    std::unordered_map<std::string, int> ref;
    for (int step = 0; step < 50000; ++step) {
        std::string k = "k" + std::to_string(rng() % 500);
        if (rng() % 2) {
            m[k] = step;
            ref[k] = step;
        } else {
            CHECK(m.erase(k) == (ref.erase(k) > 0));
        }
        CHECK(m.size() == ref.size());
        if (step % 500 == 0) {
            for (int i = 0; i < 500; ++i) {
                std::string q = "k" + std::to_string(i);
                const int* v = m.find(q);
                auto it = ref.find(q);
                CHECK((v != nullptr) == (it != ref.end()));
                if (v) CHECK(*v == it->second);
            }
        }
    }
}

static void testHashSet() {
    HashSet<int> s;
    CHECK(s.empty() && !s.count(1) && !s.erase(1) && s.begin() == s.end());
    std::set<int> ref;
    for (int step = 0; step < 50000; ++step) {
        int k = (int)(rng() % 12);  // few keys in a small table: long clusters that wrap around the end
        if (step > 25000) k = (int)(rng() % 3000) - 1500;
        if (rng() % 2) CHECK(s.insert(k) == ref.insert(k).second);
        else CHECK(s.erase(k) == (ref.erase(k) > 0));
        CHECK(s.size() == ref.size());
        CHECK(s.size() * 10 <= s.capacity() * 7);
        if (step < 25000 || step % 500 == 0) {
            std::vector<int> all = s.toVector();
            std::sort(all.begin(), all.end());
            CHECK(all == std::vector<int>(ref.begin(), ref.end()));
            for (int x : ref) CHECK(s.count(x));
        }
    }
    s.clear();
    CHECK(s.empty() && !s.count(1) && s.insert(1) && s.count(1));
}

static void testHeap() {
    Heap<int> h;
    std::priority_queue<int> ref;
    for (int step = 0; step < 20000; ++step) {
        if (ref.empty() || rng() % 3) {
            int x = (int)(rng() % 1000);
            h.push(x);
            ref.push(x);
        } else {
            CHECK(h.pop() == ref.top());
            ref.pop();
        }
        CHECK(h.size() == ref.size());
        if (!ref.empty()) CHECK(h.top() == ref.top());
    }
    for (size_t n : {0, 1, 5, 200})
        for (size_t k : {0, 1, 5, 300}) {
            std::vector<int> v(n);
            for (int& x : v) x = (int)(rng() % 50);
            std::vector<int> sorted = v;
            std::sort(sorted.begin(), sorted.end(), std::greater<int>());
            sorted.resize(std::min(n, k));
            CHECK(topK(v, k, std::greater<int>()) == sorted);
        }
}

static void testLRU() {
    LRUCache<int, int> c(8);
    std::list<std::pair<int, int>> ref;  // most recent first
    for (int step = 0; step < 20000; ++step) {
        int k = (int)(rng() % 20);
        auto it = std::find_if(ref.begin(), ref.end(), [&](const std::pair<int, int>& e) { return e.first == k; });
        if (rng() % 2) {
            int v = 0;
            CHECK(c.get(k, v) == (it != ref.end()));
            if (it != ref.end()) {
                CHECK(v == it->second);
                ref.splice(ref.begin(), ref, it);
            }
        } else {
            c.put(k, step);
            if (it != ref.end()) ref.erase(it);
            ref.push_front({k, step});
            if (ref.size() > 8) ref.pop_back();
        }
        std::vector<int> keys;
        for (auto& e : ref) keys.push_back(e.first);
        CHECK(c.keysMostRecentFirst() == keys && c.size() == ref.size());
    }
}

static void testDSU() {
    const int n = 200;
    DSU d;
    for (int i = 0; i < n; ++i) d.add();
    std::vector<int> group(n);  // reference: relabel the whole group on every union
    for (int i = 0; i < n; ++i) group[i] = i;
    for (int step = 0; step < 300; ++step) {
        int a = (int)(rng() % n), b = (int)(rng() % n);
        CHECK(d.unite(a, b) == (group[a] != group[b]));
        int from = group[b], to = group[a];
        for (int& g : group)
            if (g == from) g = to;
        for (int i = 0; i < n; ++i) {
            CHECK(d.connected(a, i) == (group[a] == group[i]));
            CHECK(d.sizeOf(i) == (int)std::count(group.begin(), group.end(), group[i]));
        }
    }
    d.reset(n);
    CHECK(!d.connected(0, 1) && d.sizeOf(0) == 1);
}

static void testTrie() {
    auto word = [&](int maxLen) {
        std::string w;
        for (int i = 0, len = 1 + (int)(rng() % maxLen); i < len; ++i) w.push_back((char)('a' + rng() % 4));
        return w;
    };
    Trie t;
    std::map<std::string, std::set<int>> ref;
    for (int id = 0; id < 400; ++id) {
        std::string w = word(7);
        t.insert(w, id);
        t.insert(w, id);  // duplicates are ignored
        ref[w].insert(id);
    }
    for (int q = 0; q < 300; ++q) {
        std::string s = word(6);
        std::vector<int> expectIds;
        for (auto& kv : ref)
            if (startsWith(kv.first, s)) expectIds.insert(expectIds.end(), kv.second.begin(), kv.second.end());
        CHECK(t.collectIds(s) == expectIds);  // same ids, alphabetical word order
        CHECK(t.collectIds(s, 3).size() == std::min<size_t>(3, expectIds.size()));
        for (int dist = 0; dist <= 2; ++dist) {
            std::map<std::string, int> expect, got;
            for (auto& kv : ref)
                if (editDistance(s, kv.first) <= dist) expect[kv.first] = editDistance(s, kv.first);
            for (auto& f : t.fuzzy(s, dist)) got[f.word] = f.dist;
            CHECK(got == expect);
        }
    }
    CHECK(editDistance("kitten", "sitting") == 3 && editDistance("", "abc") == 3);
}

int main() {
    testHashMap();
    testHashSet();
    testHeap();
    testLRU();
    testDSU();
    testTrie();
    std::cout << "Structure tests passed (hash map, hash set, heap, top-K, LRU cache, Union-Find, trie).\n";
}
