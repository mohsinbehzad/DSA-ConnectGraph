// Tests for the graph algorithms and the social rules (requests, blocking, undo, posts, search, saving).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <functional>
#include <random>
#include <string>

#include "../src/Network.h"
#include "../src/Storage.h"
#include "check.h"

static std::mt19937 rng(4242);

// BFS, Dijkstra, Union-Find and mutual friends against Floyd-Warshall / brute force, with edges added and removed.
static void testGraph() {
    for (int round = 0; round < 40; ++round) {
        const int n = 25;
        SocialGraph g;
        for (int i = 0; i < n; ++i) g.addNode();
        std::vector<std::vector<char>> m(n, std::vector<char>(n, 0));
        auto weight = [](int a, int b) { return 1.0 + (a * 7 + b * 7) % 13 + std::abs(a - b); };  // symmetric
        for (int step = 0; step < 15 + round * 2; ++step) {
            int a = (int)(rng() % n), b = (int)(rng() % n);
            bool add = rng() % 4 != 0;
            if (add) CHECK(g.addEdge(a, b) == (a != b && !m[a][b]));
            else CHECK(g.removeEdge(a, b) == (bool)m[a][b]);
            if (a != b) m[a][b] = m[b][a] = add;
        }
        const double INF = 1e18;
        std::vector<std::vector<double>> hop(n, std::vector<double>(n, INF)), km = hop;
        size_t edges = 0;
        for (int i = 0; i < n; ++i) {
            hop[i][i] = km[i][i] = 0;
            for (int j = 0; j < n; ++j)
                if (m[i][j]) {
                    hop[i][j] = 1;
                    km[i][j] = weight(i, j);
                    edges += i < j;
                }
        }
        CHECK(g.edgeCount() == edges);
        for (int k = 0; k < n; ++k)
            for (int i = 0; i < n; ++i)
                for (int j = 0; j < n; ++j) {
                    hop[i][j] = std::min(hop[i][j], hop[i][k] + hop[k][j]);
                    km[i][j] = std::min(km[i][j], km[i][k] + km[k][j]);
                }
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) {
                bool reach = hop[i][j] < INF;
                CHECK(g.connected(i, j) == reach);
                auto p = g.shortestPath(i, j);
                double total = 0;
                auto w = g.cheapestPath(i, j, weight, total);
                CHECK(p.empty() == !reach && w.empty() == !reach);
                if (reach) {
                    CHECK((double)p.size() - 1 == hop[i][j]);
                    CHECK(std::fabs(total - km[i][j]) < 1e-9);
                    for (auto* path : {&p, &w}) {
                        CHECK(path->front() == i && path->back() == j);
                        for (size_t x = 1; x < path->size(); ++x) CHECK(m[(*path)[x - 1]][(*path)[x]]);
                    }
                }
                std::vector<int> common;
                for (int x = 0; x < n; ++x)
                    if (m[i][x] && m[j][x]) common.push_back(x);
                CHECK(g.mutual(i, j) == common && g.mutualCount(i, j) == (int)common.size());
            }
        size_t members = 0;
        for (auto& c : g.communities()) {
            members += c.size();
            CHECK(g.communityOf(c[0]) == c);
        }
        CHECK(members == (size_t)n);
    }
}

struct Trio {
    Network net;
    int a, b, c;
    std::string msg;
    Trio() {
        a = net.addUser("ann", "Ann One", "Lahore", {"coding"});
        b = net.addUser("bob", "Bob Two", "Lahore", {"coding"});
        c = net.addUser("cat", "Cat Three", "Karachi", {});
    }
};

static void testUndo() {
    {   // both sides block: undoing one block must not restore the friendship
        Trio t;
        t.net.addFriendship(t.a, t.b);
        CHECK(t.net.block(t.a, t.b) && t.net.block(t.b, t.a));
        CHECK(t.net.undo(t.a, t.msg));
        CHECK(!t.net.areFriends(t.a, t.b) && t.net.blockedBy(t.a).empty() && t.net.blockedBy(t.b).count(t.a));
    }
    {   // plain block + undo restores the friendship
        Trio t;
        t.net.addFriendship(t.a, t.b);
        t.net.block(t.a, t.b);
        CHECK(!t.net.areFriends(t.a, t.b));
        CHECK(t.net.undo(t.a, t.msg) && t.net.areFriends(t.a, t.b) && !t.net.isBlockedEither(t.a, t.b));
    }
    {   // friends again after an unblock: undoing the unblock must end the friendship
        Trio t;
        t.net.block(t.a, t.b);
        t.net.unblock(t.a, t.b);
        t.net.addFriendship(t.a, t.b);
        CHECK(t.net.undo(t.a, t.msg) && t.net.isBlockedEither(t.a, t.b) && !t.net.areFriends(t.a, t.b));
    }
    {   // a request sent after the removal disappears when the friendship is restored
        Trio t;
        t.net.addFriendship(t.a, t.b);
        t.net.removeFriend(t.a, t.b);
        CHECK(t.net.sendRequest(t.b, t.a) == ReqResult::Sent);
        CHECK(t.net.undo(t.a, t.msg) && t.net.areFriends(t.a, t.b));
        CHECK(!t.net.hasPending(t.a, t.b) && t.net.pendingCount(t.a) == 0);
    }
    {   // undo of an accepted request; nothing left afterwards
        Trio t;
        t.net.sendRequest(t.b, t.a);
        CHECK(t.net.acceptRequest(t.a, t.b) && t.net.areFriends(t.a, t.b));
        CHECK(t.net.undo(t.a, t.msg) && !t.net.areFriends(t.a, t.b));
        CHECK(!t.net.undo(t.a, t.msg));
    }
}

// Random actions by several users: the social rules must hold after every single step.
static void testInvariants() {
    Network net;
    const int n = 6;
    for (int i = 0; i < n; ++i) net.addUser("u" + std::to_string(i), "User " + std::to_string(i), "Lahore", {});
    std::string msg;
    for (int step = 0; step < 30000; ++step) {
        int a = (int)(rng() % n), b = (int)(rng() % n);
        switch (rng() % 7) {
            case 0: net.sendRequest(a, b); break;
            case 1: net.acceptRequest(a, b); break;
            case 2: net.rejectRequest(a, b); break;
            case 3: net.removeFriend(a, b); break;
            case 4: net.block(a, b); break;
            case 5: net.unblock(a, b); break;
            case 6: net.undo(a, msg); break;
        }
        for (int x = 0; x < n; ++x) {
            CHECK(!net.areFriends(x, x));
            for (int y = 0; y < n; ++y) {
                CHECK(net.areFriends(x, y) == net.areFriends(y, x));
                if (net.isBlockedEither(x, y)) CHECK(!net.areFriends(x, y) && !net.hasPending(x, y));
                if (net.areFriends(x, y)) CHECK(!net.hasPending(x, y));
            }
        }
    }
}

static void testInboxAndSuggestions() {
    Network net;
    for (int i = 0; i < 6; ++i) net.addUser("u" + std::to_string(i), "User " + std::to_string(i), "Lahore", {});
    net.addFriendship(0, 1);
    net.addFriendship(1, 2);
    net.sendRequest(3, 0);  // no mutual friends, oldest
    net.sendRequest(4, 0);  // no mutual friends
    net.sendRequest(2, 0);  // one mutual friend (1)
    auto r = net.inboxByPriority(0);
    CHECK(r.size() == 3 && r[0].req.from == 2 && r[0].mutual == 1 && r[1].req.from == 3 && r[2].req.from == 4);
    net.rejectRequest(0, 2);
    auto s = net.suggestFriends(0, 10);  // not friends (1) and not pending (3, 4)
    CHECK(s.size() == 2 && s[0].id == 2 && s[0].mutual == 1 && s[1].id == 5);
    net.block(5, 0);
    CHECK(net.suggestFriends(0, 10).size() == 1);
}

static void testSearch() {
    Trio t;
    auto r = t.net.search(t.a, "BO");
    CHECK(r.hits.size() == 1 && r.hits[0].id == t.b && !r.cacheHit);
    CHECK(t.net.search(t.a, "bo").cacheHit);
    t.net.addFriendship(t.a, t.b);  // must invalidate the cached answer
    r = t.net.search(t.a, "bo");
    CHECK(!r.cacheHit && r.hits[0].isFriend);
    r = t.net.search(t.a, "thrre");
    CHECK(r.correctedTo == "three" && r.hits.size() == 1 && r.hits[0].id == t.c);
    t.net.block(t.b, t.a);  // a blocked user is hidden and never offered as a "correction"
    r = t.net.search(t.a, "bob");
    CHECK(r.hits.empty() && r.correctedTo.empty());
    CHECK(t.net.recentSearches(t.a, 1)[0] == "bob");
}

static void testUsers() {
    Network net;
    CHECK(net.addUser("@Dan", "Dan", "Lahore", {}) == 0);  // the @ is not part of the name
    CHECK(net.findUser("dan") == 0 && net.findUser(" @DAN ") == 0);
    CHECK(net.addUser("dan", "Other", "Lahore", {}) == -1 && net.addUser("@", "X", "Lahore", {}) == -1);
    CHECK(net.addUser("two words", "X", "Lahore", {}) == -1 && net.userCount() == 1);
    net.addUser("dan\xC3\xA9", "Accent", "Lahore", {});
    CHECK(net.directory().countWithPrefix("dan") == 2);  // non-ASCII usernames are counted too
}

static void testPosts() {
    Trio t;
    t.net.addFriendship(t.a, t.b);
    int p = t.net.addPost(t.a, "hello | world");
    bool liked = false;
    CHECK(t.net.addPost(t.a, "   ") == -1);
    CHECK(t.net.canSee(t.b, p) && !t.net.canSee(t.c, p));
    CHECK(!t.net.toggleLike(t.c, p, liked) && !t.net.addComment(t.c, p, "hi"));
    CHECK(t.net.toggleLike(t.b, p, liked) && liked && t.net.post(p).likes.size() == 1);
    CHECK(t.net.toggleLike(t.b, p, liked) && !liked && t.net.post(p).likes.empty());
    CHECK(!t.net.deletePost(t.b, p) && t.net.deletePost(t.a, p) && !t.net.deletePost(t.a, p));
    CHECK(!t.net.canSee(t.a, p) && t.net.livePostCount() == 0);

    Network net;  // feed merge against collect-and-sort
    const int n = 12;
    for (int i = 0; i < n; ++i) net.addUser("u" + std::to_string(i), "U", "Lahore", {});
    for (int i = 0; i < 25; ++i) net.addFriendship((int)(rng() % n), (int)(rng() % n));
    for (int i = 0; i < 300; ++i) net.addPost((int)(rng() % n), "x");
    for (int i = 0; i < 100; ++i) {
        int id = (int)(rng() % net.postCount());
        net.deletePost(net.post(id).author, id);
    }
    for (int u = 0; u < n; ++u)
        for (size_t k : {0, 1, 10, 1000}) {
            std::vector<int> expect;
            for (int id = 0; id < (int)net.postCount(); ++id)
                if (net.canSee(u, id)) expect.push_back(id);
            std::sort(expect.begin(), expect.end(), std::greater<int>());
            if (expect.size() > k) expect.resize(k);
            CHECK(net.newsFeed(u, k) == expect);
        }
}

static void testStorage() {
    const std::string path = "network_test_tmp.txt";
    Trio t;
    t.net.addFriendship(t.a, t.b);
    t.net.block(t.c, t.b);
    t.net.sendRequest(t.c, t.a);
    int gone = t.net.addPost(t.a, "deleted");
    int kept = t.net.addPost(t.a, "kept, with comma");
    bool liked;
    t.net.toggleLike(t.b, kept, liked);
    t.net.addComment(t.b, kept, "nice");
    t.net.deletePost(t.a, gone);
    CHECK(Storage::save(t.net, path));
    Network n;
    CHECK(Storage::load(n, path));
    CHECK(n.userCount() == 3 && n.edgeCount() == 1 && n.areFriends(t.a, t.b) && n.blockedBy(t.c).count(t.b));
    CHECK(n.pendingCount(t.a) == 1 && n.user(t.a).interests == std::vector<std::string>{"coding"});
    CHECK(n.postCount() == 1 && n.post(0).text == "kept, with comma" && n.post(0).likes.count(t.b) && n.post(0).comments.size() == 1);
    {   // a file written by the old undo bug: blocked friends are repaired on load
        std::ofstream f(path);
        f << "CONNECTGRAPH 1\nU|x|X|Lahore|\nU|y|Y|Lahore|\nF|x|y\nB|y|x\n";
    }
    Network old;
    CHECK(Storage::load(old, path) && old.isBlockedEither(0, 1) && !old.areFriends(0, 1));
    std::remove(path.c_str());
    Network none;
    CHECK(!Storage::load(none, path));
}

int main() {
    testGraph();
    testUndo();
    testInvariants();
    testInboxAndSuggestions();
    testSearch();
    testUsers();
    testPosts();
    testStorage();
    std::cout << "Network tests passed (graph algorithms, undo, social rules, inbox, search, posts, storage).\n";
}
