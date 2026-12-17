#pragma once
// The social network: graph + every algorithm that works on it.
//
//   Graph (adjacency list)      vector<unordered_set<int>>      add/remove/has edge O(1)
//   Mutual friends              hash-set intersection           O(min(deg a, deg b))
//   Shortest path (hops)        BFS with queue + parent array   O(V+E)
//   Shortest path (km)          Dijkstra with binary heap       O((V+E) log V)
//   Friend suggestions          candidate pool + bounded heap   O(C log k)
//   Search / autocomplete       trie + heap top-K + LRU cache   O(L + M log k)
//   Typo correction             trie DFS with Levenshtein rows  pruned DP
//   Communities                 Union-Find                      ~O(alpha(n)) per op
//   Request inbox               max-heap by mutual friends      O(log n) per pop
//   Undo                        stack of inverse actions        O(1)
//   Activity feed               bounded deque                   O(1)
//   A-Z directory               AVL tree (rank / select / page) O(log n)
//   News feed (posts)           k-way merge with a max-heap     O(F + k log F)
//   Likes / comments            hash set / vector per post      O(1) like, O(1) comment
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <functional>
#include <limits>
#include <queue>
#include <sstream>
#include <stack>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "AVL.h"
#include "DSU.h"
#include "Geo.h"
#include "Heap.h"
#include "LRUCache.h"
#include "Text.h"
#include "Trie.h"

struct User {
    int id = -1;
    std::string username, name, city, cityKey;
    std::vector<std::string> interests;  // lowercase
    std::vector<std::string> keys;       // lowercase searchable words: name tokens + username
};

struct Request {
    int from = -1, to = -1;
    long long seq = 0;  // arrival order
};

struct Comment {
    int author = -1;
    std::string text;
};

struct Post {
    int id = -1;  // ids grow with time, so a bigger id means a newer post
    int author = -1;
    std::string text;
    std::unordered_set<int> likes;
    std::vector<Comment> comments;
    bool deleted = false;  // tombstone: the id stays reserved so no other id shifts
};

struct RankedRequest {
    Request req;
    int mutual = 0;
};

struct Action {
    enum Type { AddFriend, RemoveFriend, Block, Unblock } type;
    int a, b;         // a = the user who performed it
    bool wasFriend;   // only used by Block
};

struct Hit {
    int id = 0;
    double score = 0;
    int mutual = 0, shared = 0;
    bool sameCity = false, isFriend = false;
};

struct SearchOutcome {
    std::vector<Hit> hits;
    std::string correctedFrom, correctedTo;  // set when typo correction kicked in
    bool cacheHit = false;
    double micros = 0;
};

struct NetStats {
    size_t users = 0, edges = 0, blockedPairs = 0, pendingRequests = 0, components = 0, largestComponent = 0;
    size_t trieNodes = 0, cacheSize = 0, cacheHits = 0, cacheMisses = 0;
    size_t posts = 0, likes = 0, comments = 0;
    double avgDegree = 0;
};

enum class ReqResult { Sent, AutoAccepted, AlreadyFriends, AlreadySent, Blocked, Self };

class Network {
public:
    static constexpr size_t kFeedCap = 15;

    Network() : cache_(64) {}

    // ------------------------------------------------------------ users
    size_t userCount() const { return users_.size(); }
    const User& user(int id) const { return users_[id]; }
    const std::vector<User>& users() const { return users_; }
    const Trie& trie() const { return trie_; }
    const AVLTree& directory() const { return directory_; }  // usernames in sorted order
    const std::unordered_set<int>& friendsOf(int id) const { return adj_[id]; }
    const std::unordered_set<int>& blockedBy(int id) const { return blocked_[id]; }
    bool areFriends(int a, int b) const { return adj_[a].count(b) > 0; }
    bool isBlockedEither(int a, int b) const { return blocked_[a].count(b) || blocked_[b].count(a); }

    int findUser(const std::string& username) const {
        std::string key = toLower(trim(username));
        if (!key.empty() && key[0] == '@') key.erase(0, 1);
        auto it = byUsername_.find(key);
        return it == byUsername_.end() ? -1 : it->second;
    }

    // Returns the new id, or -1 if the username is empty / has spaces / is taken.
    int addUser(std::string username, std::string name, std::string city, std::vector<std::string> interests) {
        username = toLower(sanitize(username));
        name = sanitize(name);
        city = sanitize(city);
        if (username.empty() || name.empty() || username.find(' ') != std::string::npos || byUsername_.count(username))
            return -1;
        User u;
        u.id = (int)users_.size();
        u.username = username;
        u.name = name;
        u.city = city;
        u.cityKey = toLower(city);
        for (auto& i : interests) {
            i = toLower(sanitize(i));
            if (!i.empty() && std::find(u.interests.begin(), u.interests.end(), i) == u.interests.end())
                u.interests.push_back(i);
        }
        for (const auto& t : split(toLower(name), ' ')) u.keys.push_back(t);
        u.keys.push_back(username);

        users_.push_back(u);
        byUsername_[username] = u.id;
        directory_.insert(username, u.id);
        adj_.emplace_back();
        blocked_.emplace_back();
        inbox_.emplace_back();
        feeds_.emplace_back();
        undo_.emplace_back();
        userPosts_.emplace_back();
        dsu_.add();
        cityIndex_[u.cityKey].push_back(u.id);
        for (const auto& i : u.interests) interestIndex_[i].push_back(u.id);
        for (const auto& k : u.keys) trie_.insert(k, u.id);
        ++version_;
        return u.id;
    }

    // ------------------------------------------------------------ friendship primitives
    bool addFriendship(int a, int b, bool log = true) {
        if (a == b || adj_[a].count(b)) return false;
        adj_[a].insert(b);
        adj_[b].insert(a);
        if (!dsuDirty_) dsu_.unite(a, b);
        ++version_;
        if (log) logFriendship(a, b);
        return true;
    }
    bool removeFriendship(int a, int b) {
        if (!adj_[a].erase(b)) return false;
        adj_[b].erase(a);
        dsuDirty_ = true;  // Union-Find cannot delete edges: rebuild lazily
        ++version_;
        return true;
    }
    size_t edgeCount() const {
        size_t s = 0;
        for (const auto& s2 : adj_) s += s2.size();
        return s / 2;
    }

    // ------------------------------------------------------------ friend requests (priority inbox)
    bool hasPending(int a, int b) const { return sent_.count(key(a, b)) || sent_.count(key(b, a)); }

    ReqResult sendRequest(int from, int to) {
        if (from == to) return ReqResult::Self;
        if (areFriends(from, to)) return ReqResult::AlreadyFriends;
        if (isBlockedEither(from, to)) return ReqResult::Blocked;
        if (sent_.count(key(to, from))) {  // they already asked me -> just accept
            acceptRequest(from, to);
            return ReqResult::AutoAccepted;
        }
        if (sent_.count(key(from, to))) return ReqResult::AlreadySent;
        inbox_[to].push_back({from, to, seq_++});
        sent_.insert(key(from, to));
        return ReqResult::Sent;
    }

    // Requests waiting for uid, most useful first: more mutual friends first, then oldest first.
    std::vector<RankedRequest> inboxByPriority(int uid) const {
        auto less = [](const RankedRequest& a, const RankedRequest& b) {
            if (a.mutual != b.mutual) return a.mutual < b.mutual;
            return a.req.seq > b.req.seq;
        };
        Heap<RankedRequest, decltype(less)> h(less);
        for (const Request& r : inbox_[uid]) h.push({r, mutualCount(uid, r.from)});
        std::vector<RankedRequest> out;
        while (!h.empty()) out.push_back(h.pop());
        return out;
    }
    size_t pendingCount(int uid) const { return inbox_[uid].size(); }

    bool acceptRequest(int uid, int from) {
        if (!dropRequest(from, uid)) return false;
        if (!addFriendship(uid, from)) return false;
        undo_[uid].push({Action::AddFriend, uid, from, false});
        return true;
    }
    bool rejectRequest(int uid, int from) { return dropRequest(from, uid); }

    bool removeFriend(int actor, int other) {
        if (!removeFriendship(actor, other)) return false;
        undo_[actor].push({Action::RemoveFriend, actor, other, false});
        return true;
    }
    bool block(int actor, int target) {
        if (actor == target || blocked_[actor].count(target)) return false;
        bool was = areFriends(actor, target);
        if (was) removeFriendship(actor, target);
        dropRequest(actor, target);
        dropRequest(target, actor);
        blocked_[actor].insert(target);
        ++version_;
        undo_[actor].push({Action::Block, actor, target, was});
        return true;
    }
    bool unblock(int actor, int target) {
        if (!blocked_[actor].erase(target)) return false;
        ++version_;
        undo_[actor].push({Action::Unblock, actor, target, false});
        return true;
    }

    // Pops the user's last action and applies its inverse.
    bool undo(int uid, std::string& msg) {
        if (undo_[uid].empty()) {
            msg = "Nothing to undo.";
            return false;
        }
        Action a = undo_[uid].top();
        undo_[uid].pop();
        const std::string other = "@" + users_[a.b].username;
        switch (a.type) {
            case Action::AddFriend:
                removeFriendship(a.a, a.b);
                msg = "Undid: friendship with " + other + " removed.";
                break;
            case Action::RemoveFriend:
                if (isBlockedEither(a.a, a.b)) {
                    msg = "Cannot restore friendship with " + other + " (blocked).";
                    return false;
                }
                addFriendship(a.a, a.b, false);
                msg = "Undid: friendship with " + other + " restored.";
                break;
            case Action::Block:
                blocked_[a.a].erase(a.b);
                if (a.wasFriend) addFriendship(a.a, a.b, false);
                ++version_;
                msg = "Undid: " + other + " unblocked" + (a.wasFriend ? " and friendship restored." : ".");
                break;
            case Action::Unblock:
                blocked_[a.a].insert(a.b);
                ++version_;
                msg = "Undid: " + other + " blocked again.";
                break;
        }
        return true;
    }
    size_t undoDepth(int uid) const { return undo_[uid].size(); }

    // ------------------------------------------------------------ graph algorithms
    int mutualCount(int a, int b) const {
        const auto& A = adj_[a];
        const auto& B = adj_[b];
        const auto& small = A.size() <= B.size() ? A : B;
        const auto& big = A.size() <= B.size() ? B : A;
        int c = 0;
        for (int x : small) c += big.count(x) ? 1 : 0;
        return c;
    }
    std::vector<int> mutualFriends(int a, int b) const {
        const auto& A = adj_[a];
        const auto& B = adj_[b];
        const auto& small = A.size() <= B.size() ? A : B;
        const auto& big = A.size() <= B.size() ? B : A;
        std::vector<int> out;
        for (int x : small)
            if (big.count(x)) out.push_back(x);
        std::sort(out.begin(), out.end());
        return out;
    }
    int sharedInterests(int a, int b) const {
        int c = 0;
        for (const auto& i : users_[a].interests)
            if (std::find(users_[b].interests.begin(), users_[b].interests.end(), i) != users_[b].interests.end()) ++c;
        return c;
    }

    // BFS: fewest hops from s to t. Empty result = not connected. O(V+E).
    std::vector<int> shortestPath(int s, int t) const {
        if (s == t) return {s};
        std::vector<int> parent(users_.size(), -1);
        std::vector<char> seen(users_.size(), 0);
        std::queue<int> q;
        seen[s] = 1;
        q.push(s);
        while (!q.empty()) {
            int u = q.front();
            q.pop();
            for (int v : adj_[u]) {
                if (seen[v]) continue;
                seen[v] = 1;
                parent[v] = u;
                if (v == t) return buildPath(parent, s, t);
                q.push(v);
            }
        }
        return {};
    }

    // Dijkstra on friendship edges weighted by city-to-city distance. O((V+E) log V).
    std::vector<int> shortestGeoPath(int s, int t, double& totalKm) const {
        const double INF = std::numeric_limits<double>::infinity();
        std::vector<double> dist(users_.size(), INF);
        std::vector<int> parent(users_.size(), -1);
        using P = std::pair<double, int>;
        struct MinFirst {
            bool operator()(const P& a, const P& b) const { return a.first > b.first; }
        };
        Heap<P, MinFirst> pq;
        dist[s] = 0;
        pq.push({0.0, s});
        while (!pq.empty()) {
            P cur = pq.pop();
            int u = cur.second;
            if (cur.first > dist[u]) continue;  // stale entry
            if (u == t) break;
            for (int v : adj_[u]) {
                double nd = dist[u] + edgeKm(u, v);
                if (nd < dist[v]) {
                    dist[v] = nd;
                    parent[v] = u;
                    pq.push({nd, v});
                }
            }
        }
        if (dist[t] == INF) return {};
        totalKm = dist[t];
        return buildPath(parent, s, t);
    }
    double edgeKm(int a, int b) const { return std::max(1.0, geo::distanceKm(users_[a].city, users_[b].city)); }

    // ------------------------------------------------------------ communities (Union-Find)
    bool connected(int a, int b) const {
        ensureDSU();
        return dsu_.connected(a, b);
    }
    std::vector<std::vector<int>> communities() const {
        ensureDSU();
        std::unordered_map<int, std::vector<int>> groups;
        for (size_t i = 0; i < users_.size(); ++i) groups[dsu_.find((int)i)].push_back((int)i);
        std::vector<std::vector<int>> out;
        for (auto& kv : groups) out.push_back(std::move(kv.second));
        std::sort(out.begin(), out.end(), [](const std::vector<int>& a, const std::vector<int>& b) {
            return a.size() != b.size() ? a.size() > b.size() : a.front() < b.front();
        });
        return out;
    }
    std::vector<int> communityOf(int u) const {
        ensureDSU();
        int root = dsu_.find(u);
        std::vector<int> out;
        for (size_t i = 0; i < users_.size(); ++i)
            if (dsu_.find((int)i) == root) out.push_back((int)i);
        return out;
    }

    // Most-connected users: bounded heap on degree, O(n log k).
    std::vector<int> topInfluencers(size_t k) const {
        std::vector<int> ids(users_.size());
        for (size_t i = 0; i < ids.size(); ++i) ids[i] = (int)i;
        return topK(ids, k, [this](int a, int b) {
            if (adj_[a].size() != adj_[b].size()) return adj_[a].size() > adj_[b].size();
            return a < b;
        });
    }

    // ------------------------------------------------------------ friend suggestions
    std::vector<Hit> suggestFriends(int me, size_t k) const {
        std::unordered_set<int> cand;
        for (int f : adj_[me])
            for (int g : adj_[f]) cand.insert(g);  // friends of friends
        auto c = cityIndex_.find(users_[me].cityKey);
        if (c != cityIndex_.end()) cand.insert(c->second.begin(), c->second.end());  // same city
        for (const auto& i : users_[me].interests) {
            auto it = interestIndex_.find(i);
            if (it != interestIndex_.end()) cand.insert(it->second.begin(), it->second.end());  // same interest
        }
        std::vector<Hit> hits;
        for (int id : cand) {
            if (id == me || areFriends(me, id) || isBlockedEither(me, id) || hasPending(me, id)) continue;
            Hit h = makeHit(me, id);
            if (h.score > 0) hits.push_back(h);
        }
        return topK(hits, k, hitBetter());
    }

    // ------------------------------------------------------------ search + autocomplete
    SearchOutcome search(int me, const std::string& rawQuery, size_t k = 5) {
        Timer t;
        std::string q = join(split(toLower(rawQuery), ' '), " ");
        SearchOutcome out;
        if (q.empty()) return out;

        const std::string cacheKey = std::to_string(me) + "|" + q;
        CachedSearch cs;
        if (cache_.get(cacheKey, cs) && cs.version == version_) {
            ++cacheHits_;
            out = cs.outcome;
            out.cacheHit = true;
            out.micros = t.micros();
            return out;
        }
        ++cacheMisses_;

        std::vector<std::string> tokens = split(q, ' ');
        out.hits = rank(me, tokens, k);
        // Typo correction only when NOBODY has a word starting with this text. If matches exist but are
        // hidden (blocked / extra tokens), suggesting a different name would be misleading.
        if (out.hits.empty() && trie_.collectIds(tokens[0], 1).empty()) {
            int maxDist = tokens[0].size() <= 4 ? 1 : 2;
            for (const auto& fw : trie_.fuzzy(tokens[0], maxDist)) {
                std::vector<std::string> fixed = tokens;
                fixed[0] = fw.word;
                auto h = rank(me, fixed, k);
                if (!h.empty()) {
                    out.hits = std::move(h);
                    out.correctedFrom = tokens[0];
                    out.correctedTo = fw.word;
                    break;
                }
            }
        }
        cache_.put(cacheKey, CachedSearch{version_, out});
        out.micros = t.micros();
        return out;
    }

    std::vector<std::string> recentSearches(int me, size_t k) const {
        std::vector<std::string> out;
        const std::string prefix = std::to_string(me) + "|";
        for (const auto& key : cache_.keysMostRecentFirst()) {
            if (startsWith(key, prefix)) out.push_back(key.substr(prefix.size()));
            if (out.size() >= k) break;
        }
        return out;
    }

    // ------------------------------------------------------------ posts, likes, comments
    size_t postCount() const { return posts_.size(); }  // id slots, including deleted posts
    size_t livePostCount() const { return livePosts_; }
    const Post& post(int id) const { return posts_[id]; }

    // Only the author and the author's friends can see (and like / comment on) a post.
    bool canSee(int viewer, int postId) const {
        if (postId < 0 || postId >= (int)posts_.size() || posts_[postId].deleted) return false;
        int a = posts_[postId].author;
        return viewer == a || (areFriends(viewer, a) && !isBlockedEither(viewer, a));
    }

    // Returns the new post id, or -1 for empty text.
    int addPost(int author, std::string text) {
        text = sanitizeText(text);
        if (text.empty()) return -1;
        Post p;
        p.id = (int)posts_.size();
        p.author = author;
        p.text = text;
        posts_.push_back(p);
        userPosts_[author].push_back(p.id);
        ++livePosts_;
        return p.id;
    }

    // Only the author can delete. The id is kept as a tombstone (so other ids never shift) and the content is freed.
    // The id is removed from the author's sorted id list, so the news feed and "my posts" never see it again.
    bool deletePost(int actor, int postId) {
        if (postId < 0 || postId >= (int)posts_.size()) return false;
        Post& p = posts_[postId];
        if (p.deleted || p.author != actor) return false;
        auto& v = userPosts_[actor];
        v.erase(std::lower_bound(v.begin(), v.end(), postId));  // ids are sorted: O(log m) find + O(m) shift
        p.deleted = true;
        p.text.clear();
        p.likes.clear();
        p.comments.clear();
        --livePosts_;
        return true;
    }

    // Like <-> unlike. Returns false when the viewer cannot see the post. O(1).
    bool toggleLike(int viewer, int postId, bool& liked) {
        if (!canSee(viewer, postId)) return false;
        Post& p = posts_[postId];
        if (p.likes.erase(viewer)) {
            liked = false;
        } else {
            p.likes.insert(viewer);
            liked = true;
            if (p.author != viewer) pushFeed(p.author, users_[viewer].name + " liked your post");
        }
        return true;
    }

    bool addComment(int viewer, int postId, std::string text) {
        text = sanitizeText(text);
        if (text.empty() || !canSee(viewer, postId)) return false;
        Post& p = posts_[postId];
        p.comments.push_back({viewer, text});
        if (p.author != viewer) pushFeed(p.author, users_[viewer].name + " commented on your post");
        return true;
    }

    // A user's own posts, newest first.
    std::vector<int> postsOf(int uid) const { return std::vector<int>(userPosts_[uid].rbegin(), userPosts_[uid].rend()); }

    // News feed = newest k posts among the viewer and the viewer's friends.
    // Every user's post list is already sorted by time, so this is a k-way merge:
    // a max-heap holds each source's newest unread post; pop one, push that source's next.
    // O(F + k log F) instead of collecting every post and sorting (O(P log P)).
    std::vector<int> newsFeed(int viewer, size_t k) const {
        struct Cursor {
            int postId, user, idx;  // idx = position inside userPosts_[user]
        };
        auto older = [](const Cursor& a, const Cursor& b) { return a.postId < b.postId; };  // top = newest
        Heap<Cursor, decltype(older)> h(older);
        auto seed = [&](int u) {
            const auto& v = userPosts_[u];
            if (!v.empty()) h.push({v.back(), u, (int)v.size() - 1});
        };
        seed(viewer);
        for (int f : adj_[viewer]) seed(f);
        std::vector<int> out;
        while (!h.empty() && out.size() < k) {
            Cursor c = h.pop();
            out.push_back(c.postId);
            if (c.idx > 0) h.push({userPosts_[c.user][c.idx - 1], c.user, c.idx - 1});
        }
        return out;
    }

    // ------------------------------------------------------------ activity feed
    const std::deque<std::string>& feed(int uid) const { return feeds_[uid]; }

    // ------------------------------------------------------------ stats
    NetStats stats() const {
        NetStats s;
        s.users = users_.size();
        s.edges = edgeCount();
        for (const auto& b : blocked_) s.blockedPairs += b.size();
        for (const auto& i : inbox_) s.pendingRequests += i.size();
        auto comps = communities();
        s.components = comps.size();
        s.largestComponent = comps.empty() ? 0 : comps.front().size();
        s.trieNodes = trie_.nodeCount();
        s.posts = livePosts_;
        for (const Post& p : posts_) {
            s.likes += p.likes.size();
            s.comments += p.comments.size();
        }
        s.cacheSize = cache_.size();
        s.cacheHits = cacheHits_;
        s.cacheMisses = cacheMisses_;
        s.avgDegree = users_.empty() ? 0 : 2.0 * s.edges / users_.size();
        return s;
    }

    // ------------------------------------------------------------ persistence (plain text)
    bool save(const std::string& path) const {
        std::ofstream f(path);
        if (!f) return false;
        f << "CONNECTGRAPH 1\n";
        for (const User& u : users_) f << "U|" << u.username << '|' << u.name << '|' << u.city << '|' << join(u.interests, ",") << '\n';
        for (const User& u : users_)
            for (int v : adj_[u.id])
                if (u.id < v) f << "F|" << u.username << '|' << users_[v].username << '\n';
        for (const User& u : users_)
            for (int v : blocked_[u.id]) f << "B|" << u.username << '|' << users_[v].username << '\n';
        std::vector<int> newId(posts_.size(), -1);  // deleted posts are dropped, so ids are renumbered on save
        int next = 0;
        for (const Post& p : posts_)
            if (!p.deleted) newId[p.id] = next++;
        for (const Post& p : posts_)
            if (!p.deleted) f << "P|" << users_[p.author].username << '|' << p.text << '\n';
        for (const Post& p : posts_)
            if (!p.deleted)
                for (int u : p.likes) f << "L|" << newId[p.id] << '|' << users_[u].username << '\n';
        for (const Post& p : posts_)
            if (!p.deleted)
                for (const Comment& c : p.comments) f << "C|" << newId[p.id] << '|' << users_[c.author].username << '|' << c.text << '\n';
        for (const auto& box : inbox_)
            for (const Request& r : box) f << "R|" << users_[r.from].username << '|' << users_[r.to].username << '\n';
        return true;
    }

    bool load(const std::string& path) {
        std::ifstream f(path);
        if (!f) return false;
        std::string line;
        if (!std::getline(f, line) || (line != "CONNECTGRAPH 1" && line != "MINIBOOK 1")) return false;  // old header still accepted
        while (std::getline(f, line)) {
            auto p = split(line, '|', false);
            if (p.empty()) continue;
            if (p[0] == "U" && p.size() >= 5) {
                addUser(p[1], p[2], p[3], split(p[4], ','));
            } else if (p[0] == "P" && p.size() >= 3) {
                int a = findUser(p[1]);
                if (a >= 0) addPost(a, p[2]);
            } else if (p[0] == "L" && p.size() >= 3) {
                int pid = std::atoi(p[1].c_str()), u = findUser(p[2]);
                if (pid >= 0 && pid < (int)posts_.size() && u >= 0) posts_[pid].likes.insert(u);
            } else if (p[0] == "C" && p.size() >= 4) {
                int pid = std::atoi(p[1].c_str()), u = findUser(p[2]);
                if (pid >= 0 && pid < (int)posts_.size() && u >= 0) posts_[pid].comments.push_back({u, p[3]});
            } else if (p.size() >= 3) {
                int a = findUser(p[1]), b = findUser(p[2]);
                if (a < 0 || b < 0) continue;
                if (p[0] == "F") addFriendship(a, b, false);
                else if (p[0] == "B") blocked_[a].insert(b);
                else if (p[0] == "R" && !sent_.count(key(a, b))) {
                    inbox_[b].push_back({a, b, seq_++});
                    sent_.insert(key(a, b));
                }
            }
        }
        ++version_;
        return true;
    }

private:
    struct CachedSearch {
        unsigned long long version = 0;
        SearchOutcome outcome;
    };

    std::vector<User> users_;
    std::unordered_map<std::string, int> byUsername_;
    std::vector<std::unordered_set<int>> adj_;      // friendships
    std::vector<std::unordered_set<int>> blocked_;  // blocked_[a] = users a blocked
    std::vector<std::vector<Request>> inbox_;
    std::unordered_set<uint64_t> sent_;             // pending (from,to) pairs
    std::vector<std::stack<Action>> undo_;
    std::vector<std::deque<std::string>> feeds_;
    std::vector<Post> posts_;                  // posts_[id]
    size_t livePosts_ = 0;                     // posts that are not deleted
    std::vector<std::vector<int>> userPosts_;  // post ids per author, oldest first
    std::unordered_map<std::string, std::vector<int>> cityIndex_, interestIndex_;  // inverted indexes
    Trie trie_;
    AVLTree directory_;  // ordered index: username -> id (A-Z browsing, rank queries)
    mutable DSU dsu_;
    mutable bool dsuDirty_ = false;
    LRUCache<std::string, CachedSearch> cache_;
    unsigned long long version_ = 1;  // bumped on every change that can alter search results
    long long seq_ = 0;
    size_t cacheHits_ = 0, cacheMisses_ = 0;

    static uint64_t key(int from, int to) { return ((uint64_t)(uint32_t)from << 32) | (uint32_t)to; }

    bool dropRequest(int from, int to) {
        if (!sent_.erase(key(from, to))) return false;
        auto& box = inbox_[to];
        box.erase(std::remove_if(box.begin(), box.end(), [&](const Request& r) { return r.from == from; }), box.end());
        return true;
    }

    void ensureDSU() const {
        if (!dsuDirty_) return;
        dsu_.reset(users_.size());
        for (size_t u = 0; u < users_.size(); ++u)
            for (int v : adj_[u])
                if ((int)u < v) dsu_.unite((int)u, v);
        dsuDirty_ = false;
    }

    static std::vector<int> buildPath(const std::vector<int>& parent, int s, int t) {
        std::vector<int> path;
        for (int v = t; v != -1; v = parent[v]) path.push_back(v);
        std::reverse(path.begin(), path.end());
        return path.front() == s ? path : std::vector<int>{};
    }

    void pushFeed(int uid, const std::string& msg) {
        auto& d = feeds_[uid];
        d.push_front(msg);
        if (d.size() > kFeedCap) d.pop_back();
    }
    void logFriendship(int a, int b) {
        std::string msg = users_[a].name + " and " + users_[b].name + " became friends";
        std::unordered_set<int> audience = {a, b};
        audience.insert(adj_[a].begin(), adj_[a].end());
        audience.insert(adj_[b].begin(), adj_[b].end());
        for (int id : audience) pushFeed(id, msg);
    }

    Hit makeHit(int me, int other) const {
        Hit h;
        h.id = other;
        h.isFriend = areFriends(me, other);
        h.mutual = mutualCount(me, other);
        h.sameCity = users_[me].cityKey == users_[other].cityKey;
        h.shared = sharedInterests(me, other);
        h.score = 10.0 * h.mutual + 3.0 * h.shared + (h.sameCity ? 4 : 0) + (h.isFriend ? 8 : 0);
        return h;
    }

    // Higher score first; ties broken by name, then id.
    std::function<bool(const Hit&, const Hit&)> hitBetter() const {
        return [this](const Hit& a, const Hit& b) {
            if (a.score != b.score) return a.score > b.score;
            if (users_[a.id].name != users_[b.id].name) return users_[a.id].name < users_[b.id].name;
            return a.id < b.id;
        };
    }

    static bool tokenMatches(const User& u, const std::string& tok) {
        for (const auto& k : u.keys)
            if (startsWith(k, tok)) return true;
        return false;
    }

    // Trie gives the candidates for the first token; the rest of the tokens filter them.
    std::vector<Hit> rank(int me, const std::vector<std::string>& tokens, size_t k) const {
        std::vector<Hit> hits;
        for (int id : trie_.collectIds(tokens[0])) {
            if (id == me || isBlockedEither(me, id)) continue;
            bool ok = true;
            for (const auto& t : tokens) ok = ok && tokenMatches(users_[id], t);
            if (!ok) continue;
            Hit h = makeHit(me, id);
            if (std::find(users_[id].keys.begin(), users_[id].keys.end(), tokens[0]) != users_[id].keys.end())
                h.score += 6;  // exact word beats mere prefix
            hits.push_back(h);
        }
        return topK(hits, k, hitBetter());
    }
};
