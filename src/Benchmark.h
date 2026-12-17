#pragma once
// "Naive vs optimized" benchmark on a large random network (separate from your real data).
#include <iomanip>
#include <iostream>
#include <random>
#include <set>

#include "Network.h"

namespace bench {

inline const std::vector<std::string>& firstNames() {
    static const std::vector<std::string> v = {
        "Ali", "Ahmed", "Hamza", "Hassan", "Hanan", "Haris", "Hira", "Hiba", "Usman", "Umar", "Ayesha", "Asra",
        "Anas", "Bilal", "Zainab", "Sana", "Maryam", "Manahil", "Talha", "Eshal", "Dawood", "Soban", "Farhan",
        "Kamran", "Fatima", "Noor", "Saad", "Zara", "Imran", "Omar", "Laiba", "Areeba", "Rabia", "Iqra", "Waqar"};
    return v;
}
inline const std::vector<std::string>& lastNames() {
    static const std::vector<std::string> v = {"Khan", "Ahmed", "Raza", "Malik", "Ali", "Noor", "Shah", "Butt",
                                               "Sheikh", "Mirza", "Qureshi", "Baig", "Siddiqui", "Javed", "Hussain"};
    return v;
}

inline void fill(Network& net, size_t n, std::mt19937& rng) {
    const char* hobbies[] = {"cricket", "coding", "gaming", "music", "books", "art", "travel", "football", "cooking", "hiking"};
    const auto& cs = geo::cities();
    for (size_t i = 0; i < n; ++i) {
        const std::string& f = firstNames()[rng() % firstNames().size()];
        const std::string& l = lastNames()[rng() % lastNames().size()];
        std::vector<std::string> in = {hobbies[rng() % 10], hobbies[rng() % 10], hobbies[rng() % 10]};
        net.addUser(toLower(f) + "_" + toLower(l) + std::to_string(i), f + " " + l, cs[rng() % cs.size()].name, in);
    }
    for (size_t i = 0; i < n * 15; ++i) {  // ~30 friends per user on average
        int a = (int)(rng() % n), b = (int)(rng() % n);
        net.addFriendship(a, b, false);
    }
}

inline void row(const std::string& op, double naive, double fast, const std::string& cx) {
    std::cout << std::left << std::setw(34) << op << std::right << std::setw(12) << std::fixed << std::setprecision(2)
              << naive << std::setw(12) << std::setprecision(fast < 0.1 ? 4 : 2) << fast << std::setw(9) << std::setprecision(1)
              << (fast > 0 ? naive / fast : 0) << "x   " << cx << "\n";
}

inline void run(size_t n) {
    std::mt19937 rng(2026);
    Network net;
    std::cout << "Building random network of " << n << " users...\n";
    fill(net, n, rng);
    const auto& U = net.users();
    std::cout << "Users: " << net.userCount() << "   Friendships: " << net.edgeCount()
              << "   Trie nodes: " << net.trie().nodeCount() << "\n\n";
    std::cout << std::left << std::setw(34) << "Operation (avg time per call)" << std::right << std::setw(12)
              << "Naive(us)" << std::setw(12) << "Ours(us)" << std::setw(10) << "Speed-up" << "   Complexity (naive -> ours)\n";
    std::cout << std::string(100, '-') << "\n";
    volatile size_t sink = 0;
    bool allMatch = true;

    // 1. prefix search: scan every user vs trie
    {
        const int Q = 300;
        std::vector<std::string> qs;
        for (int i = 0; i < Q; ++i) qs.push_back(toLower(firstNames()[rng() % firstNames().size()]).substr(0, 3 + rng() % 2));
        size_t c1 = 0, c2 = 0;
        Timer t1;
        for (const auto& q : qs)
            for (const User& u : U)
                for (const auto& k : u.keys)
                    if (startsWith(k, q)) { ++c1; break; }
        double naive = t1.micros() / Q;
        Timer t2;
        for (const auto& q : qs) c2 += net.trie().collectIds(q).size();
        double fast = t2.micros() / Q;
        allMatch &= (c1 == c2);
        sink += c1 + c2;
        row("Prefix search / autocomplete", naive, fast, "O(N*L) scan -> O(L + matches) trie");
    }
    // 2. mutual friends: nested loops vs hash-set intersection
    {
        std::vector<std::vector<int>> adjVec(U.size());
        for (size_t i = 0; i < U.size(); ++i) adjVec[i].assign(net.friendsOf((int)i).begin(), net.friendsOf((int)i).end());
        const int P = 20000;
        std::vector<std::pair<int, int>> pairs;
        for (int i = 0; i < P; ++i) pairs.push_back({(int)(rng() % n), (int)(rng() % n)});
        size_t c1 = 0, c2 = 0;
        Timer t1;
        for (auto& p : pairs)
            for (int x : adjVec[p.first])
                for (int y : adjVec[p.second])
                    if (x == y) ++c1;
        double naive = t1.micros() / P;
        Timer t2;
        for (auto& p : pairs) c2 += net.mutualCount(p.first, p.second);
        double fast = t2.micros() / P;
        allMatch &= (c1 == c2);
        sink += c1 + c2;
        row("Mutual friends (~30 friends each)", naive, fast, "O(da*db) -> O(min(da,db))");
    }
    // 3. friends-of-friends: vector contains() vs hash set
    {
        const int S = 300;
        std::vector<int> sample;
        for (int i = 0; i < S; ++i) sample.push_back((int)(rng() % n));
        size_t c1 = 0, c2 = 0;
        Timer t1;
        for (int u : sample) {
            std::vector<int> fr(net.friendsOf(u).begin(), net.friendsOf(u).end()), res;
            for (int f : fr)
                for (int g : net.friendsOf(f))
                    if (g != u && std::find(fr.begin(), fr.end(), g) == fr.end() && std::find(res.begin(), res.end(), g) == res.end())
                        res.push_back(g);
            c1 += res.size();
        }
        double naive = t1.micros() / S;
        Timer t2;
        for (int u : sample) {
            std::unordered_set<int> res;
            for (int f : net.friendsOf(u))
                for (int g : net.friendsOf(f))
                    if (g != u && !net.areFriends(u, g)) res.insert(g);
            c2 += res.size();
        }
        double fast = t2.micros() / S;
        allMatch &= (c1 == c2);
        sink += c1 + c2;
        row("Friends-of-friends candidates", naive, fast, "O(c*d) list.contains -> O(c) hash set");
    }
    // 4. typo correction: edit distance against the whole vocabulary vs trie-pruned DP
    {
        std::set<std::string> vocab;
        for (const User& u : U) vocab.insert(u.keys.begin(), u.keys.end());
        const int Q = 150;
        std::vector<std::string> qs;
        for (int i = 0; i < Q; ++i) {
            std::string w = toLower(firstNames()[rng() % firstNames().size()]);
            w[rng() % w.size()] = 'z';
            qs.push_back(w);
        }
        size_t c1 = 0, c2 = 0;
        Timer t1;
        for (const auto& q : qs)
            for (const auto& w : vocab)
                if (editDistance(q, w) <= 2) ++c1;
        double naive = t1.micros() / Q;
        Timer t2;
        for (const auto& q : qs) c2 += net.trie().fuzzy(q, 2).size();
        double fast = t2.micros() / Q;
        allMatch &= (c1 == c2);
        sink += c1 + c2;
        row("Typo correction (distance <= 2)", naive, fast, "O(V*L^2) -> pruned trie DP");
    }
    // 5. top-K: full sort vs bounded heap
    {
        const int R = 200;
        std::vector<std::pair<int, int>> items;
        for (size_t i = 0; i < n; ++i) items.push_back({(int)(rng() % 100000), (int)i});
        auto better = [](const std::pair<int, int>& a, const std::pair<int, int>& b) { return a > b; };
        size_t c1 = 0, c2 = 0;
        Timer t1;
        for (int r = 0; r < R; ++r) {
            auto v = items;
            std::sort(v.begin(), v.end(), better);
            c1 += v[0].first;
        }
        double naive = t1.micros() / R;
        Timer t2;
        for (int r = 0; r < R; ++r) c2 += topK(items, 5, better)[0].first;
        double fast = t2.micros() / R;
        allMatch &= (c1 == c2);
        sink += c1 + c2;
        row("Top-5 of all users by score", naive, fast, "O(n log n) sort -> O(n log k) heap");
    }
    // 6. connectivity: BFS vs Union-Find
    double bfsUs = 0, hops = 0;
    size_t bfsFound = 0;
    const int bfsPairs = 300;
    {
        const int P = 300;
        std::vector<std::pair<int, int>> pairs;
        for (int i = 0; i < P; ++i) pairs.push_back({(int)(rng() % n), (int)(rng() % n)});
        size_t found = 0, c2 = 0;
        Timer t1;
        for (auto& p : pairs) {
            auto path = net.shortestPath(p.first, p.second);
            if (!path.empty()) { ++found; hops += (double)path.size() - 1; }
        }
        bfsUs = t1.micros() / P;
        net.connected(0, 0);  // build once
        Timer t2;
        for (int r = 0; r < 20; ++r)
            for (auto& p : pairs) c2 += net.connected(p.first, p.second);
        double fast = t2.micros() / (20.0 * P);
        sink += found + c2;
        row("Are two users connected?", bfsUs, fast, "BFS O(V+E) -> Union-Find ~O(1)");
        bfsFound = found;
    }
    // 7. news feed: collect-all-and-sort vs k-way heap merge
    {
        for (size_t u = 0; u < n; ++u) {
            int c = (int)(rng() % 16);
            for (int i = 0; i < c; ++i) net.addPost((int)u, "post");
        }
        const int S = 300;
        std::vector<int> sample;
        for (int i = 0; i < S; ++i) sample.push_back((int)(rng() % n));
        std::vector<std::vector<int>> r1, r2;
        Timer t1;
        for (int u : sample) {
            std::vector<int> all = net.postsOf(u);
            for (int f : net.friendsOf(u)) {
                auto p = net.postsOf(f);
                all.insert(all.end(), p.begin(), p.end());
            }
            std::sort(all.begin(), all.end(), std::greater<int>());
            if (all.size() > 10) all.resize(10);
            r1.push_back(all);
        }
        double naive = t1.micros() / S;
        Timer t2;
        for (int u : sample) r2.push_back(net.newsFeed(u, 10));
        double fast = t2.micros() / S;
        allMatch &= (r1 == r2);
        sink += r1.size() + r2.size();
        row("News feed (latest 10 of friends)", naive, fast, "O(P log P) sort all -> O(F + k log F) merge");
    }
    // 8. A-Z directory (AVL with subtree sizes): sorted page and prefix count
    {
        std::vector<std::string> names;
        for (const User& u : U) names.push_back(u.username);
        const int R = 50;
        size_t start = n / 2;
        std::vector<std::string> p1, p2;
        Timer t1;
        for (int r = 0; r < R; ++r) {
            auto v = names;
            std::sort(v.begin(), v.end());
            p1.assign(v.begin() + start, v.begin() + start + 10);
        }
        double naive = t1.micros() / R;
        Timer t2;
        for (int r = 0; r < R; ++r) {
            p2.clear();
            for (auto& kv : net.directory().page(start, 10)) p2.push_back(kv.first);
        }
        double fast = t2.micros() / R;
        allMatch &= (p1 == p2);
        row("A-Z directory: one page of 10", naive, fast, "O(n log n) sort all -> O(log n + page) AVL");

        const int Q = 300;
        std::vector<std::string> qs;
        for (int i = 0; i < Q; ++i) qs.push_back(toLower(firstNames()[rng() % firstNames().size()]).substr(0, 3));
        size_t c1 = 0, c2 = 0;
        Timer t3;
        for (const auto& q : qs)
            for (const User& u : U) c1 += startsWith(u.username, q) ? 1 : 0;
        double naive2 = t3.micros() / Q;
        Timer t4;
        for (const auto& q : qs) c2 += net.directory().countWithPrefix(q);
        double fast2 = t4.micros() / Q;
        allMatch &= (c1 == c2) && net.directory().isValid();
        sink += c1 + c2;
        row("Count usernames with a prefix", naive2, fast2, "O(N) scan -> O(log n) two rank queries");
    }
    // 9. mutual friends between two POPULAR users (hubs): this is where hashing pays off
    {
        const int HUB = 2000;
        for (int i = 0; i < HUB; ++i) {
            net.addFriendship(0, (int)(2 + rng() % (n - 2)), false);
            net.addFriendship(1, (int)(2 + rng() % (n - 2)), false);
        }
        std::vector<int> a(net.friendsOf(0).begin(), net.friendsOf(0).end());
        std::vector<int> b(net.friendsOf(1).begin(), net.friendsOf(1).end());
        const int R = 50;
        size_t c1 = 0, c2 = 0;
        Timer t1;
        for (int r = 0; r < R; ++r)
            for (int x : a)
                for (int y : b)
                    if (x == y) ++c1;
        double naive = t1.micros() / R;
        Timer t2;
        for (int r = 0; r < R; ++r) c2 += net.mutualCount(0, 1);
        double fast = t2.micros() / R;
        allMatch &= (c1 == c2);
        sink += c1 + c2;
        row("Mutual friends (2 users, ~2000 each)", naive, fast, "O(da*db) -> O(min(da,db))");
        std::cout << std::string(100, '-') << "\n";
        std::cout << "BFS shortest path: avg " << std::setprecision(1) << bfsUs << " us, avg "
                  << (bfsFound ? hops / bfsFound : 0) << " hops over " << bfsFound << "/" << bfsPairs << " connected pairs.\n";
        std::cout << "Note: with ~30 friends a plain double loop is cache-friendly and can beat hashing; hash intersection\n"
                     "wins once users have hundreds or thousands of friends (as real popular accounts do).\n";
    }
    {
        // why a BALANCED tree: feed a plain BST the usernames in sorted order and it becomes a linked list
        std::vector<std::string> sorted;
        for (const User& u : U) sorted.push_back(u.username);
        std::sort(sorted.begin(), sorted.end());
        std::vector<int> L(sorted.size(), -1), Rt(sorted.size(), -1);
        int plainHeight = 0;
        for (size_t i = 1; i < sorted.size(); ++i) {
            int cur = 0, depth = 1;
            while (true) {
                int& next = sorted[i] < sorted[cur] ? L[cur] : Rt[cur];
                ++depth;
                if (next == -1) { next = (int)i; break; }
                cur = next;
            }
            plainHeight = std::max(plainHeight, depth);
        }
        std::cout << "Directory AVL: " << net.directory().size() << " users, height " << net.directory().height() << " ("
                  << net.directory().rotations() << " rotations). The same usernames inserted in sorted order into a plain BST: height "
                  << plainHeight << ".\n";
    }
    std::cout << (allMatch ? "Correctness check: naive and optimized versions returned identical results.\n"
                           : "WARNING: naive and optimized results differ!\n");
    (void)sink;
}

}  // namespace bench
