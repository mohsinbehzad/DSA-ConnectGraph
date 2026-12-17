// Randomized test: AVLTree must behave exactly like std::map and stay balanced after every operation.
#include <cassert>
#include <cstdio>
#include <iostream>
#include <map>
#include <random>
#include "../src/AVL.h"

int main() {
    std::mt19937 rng(12345);
    AVLTree t;
    std::map<std::string, int> ref;
    auto randKey = [&]() { return "u" + std::to_string(rng() % 400); };
    for (int step = 0; step < 20000; ++step) {
        std::string k = randKey();
        int op = (int)(rng() % 3);
        if (op < 2) {  // insert (2/3 of the time)
            bool added = t.insert(k, step);
            assert(added == (ref.count(k) == 0));
            ref[k] = step;
        } else {
            bool removed = t.erase(k);
            assert(removed == (ref.erase(k) > 0));
        }
        assert(t.size() == ref.size());
        assert(t.isValid());
        if (step % 200 == 0) {
            size_t i = 0;
            for (auto& kv : ref) {  // rank / select / find agree with the reference
                std::string key;
                int val;
                assert(t.rank(kv.first) == i);
                assert(t.select(i, key, val) && key == kv.first && val == kv.second);
                assert(t.find(kv.first) && *t.find(kv.first) == kv.second);
                ++i;
            }
            auto pg = t.page(ref.size() / 3, 7);  // a window in the middle
            auto it = ref.begin();
            std::advance(it, ref.size() / 3);
            for (auto& e : pg) {
                assert(it != ref.end() && e.first == it->first);
                ++it;
            }
        }
    }
    // sorted inserts: a plain BST would degenerate into a list of height n
    AVLTree s;
    for (int i = 0; i < 100000; ++i) {
        char buf[16];
        std::snprintf(buf, sizeof buf, "%08d", i);
        s.insert(buf, i);
    }
    assert(s.isValid());
    assert(s.height() <= 24);  // 1.44*log2(100000) ~ 24
    std::cout << "AVL tests passed. 100000 sorted inserts -> height " << s.height() << " (plain BST would be 100000)\n";
}
