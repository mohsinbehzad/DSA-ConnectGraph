#pragma once
// The social network: ties users, friendships, requests, blocking, search and posts together.
// The pieces it is built from live in their own files:
//   SocialGraph.h  friendship graph: BFS, Dijkstra, Union-Find, mutual friends
//   PostStore.h    posts, likes, comments, news feed merge
//   Trie.h / AVL.h / Heap.h / LRUCache.h / HashTable.h / DSU.h   the data structures
//   Storage.h      save / load
#include <algorithm>
#include <cstdint>
#include <deque>
#include <functional>
#include <stack>
#include <string>
#include <vector>

#include "AVL.h"
#include "Geo.h"
#include "HashTable.h"
#include "Heap.h"
#include "LRUCache.h"
#include "PostStore.h"
#include "SocialGraph.h"
#include "Text.h"
#include "Trie.h"
#include "Types.h"

class Network {
    friend struct Storage;

public:
    static constexpr size_t kFeedCap = 15;

    Network() : cache_(64) {}

    // ------------------------------------------------------------ users
    size_t userCount() const { return users_.size(); }
    const User& user(int id) const { return users_[id]; }
    const std::vector<User>& users() const { return users_; }
    const Trie& trie() const { return trie_; }
    const AVLTree& directory() const { return directory_; }  // usernames in sorted order
    const HashSet<int>& friendsOf(int id) const { return graph_.neighbors(id); }
    const HashSet<int>& blockedBy(int id) const { return blocked_[id]; }
    bool areFriends(int a, int b) const { return graph_.hasEdge(a, b); }
    bool isBlockedEither(int a, int b) const { return blocked_[a].count(b) || blocked_[b].count(a); }

    int findUser(const std::string& username) const {
        std::string key = toLower(trim(username));
        if (!key.empty() && key[0] == '@') key.erase(0, 1);
        const int* id = byUsername_.find(key);
        return id ? *id : -1;
    }

    // Returns the new id, or -1 if the username is empty / has spaces / is taken.
    int addUser(std::string username, std::string name, std::string city, std::vector<std::string> interests) {
        username = toLower(sanitize(username));
        if (!username.empty() && username[0] == '@') username.erase(0, 1);  // findUser ignores a leading @ too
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
        graph_.addNode();
        blocked_.emplace_back();
        inbox_.emplace_back();
        feeds_.emplace_back();
        undo_.emplace_back();
        posts_.addUser();
        cityIndex_[u.cityKey].push_back(u.id);
        for (const auto& i : u.interests) interestIndex_[i].push_back(u.id);
        for (const auto& k : u.keys) trie_.insert(k, u.id);
        ++version_;
        return u.id;
    }

    // ------------------------------------------------------------ friendship primitives
    bool addFriendship(int a, int b, bool log = true) {
        if (!graph_.addEdge(a, b)) return false;
        ++version_;
        if (log) logFriendship(a, b);
        return true;
    }
    bool removeFriendship(int a, int b) {
        if (!graph_.removeEdge(a, b)) return false;
        ++version_;
        return true;
    }
    size_t edgeCount() const { return graph_.edgeCount(); }

    // ------------------------------------------------------------ friend requests (priority inbox)
    bool hasSent(int from, int to) const { return sent_.count(key(from, to)) > 0; }
    bool hasPending(int a, int b) const { return hasSent(a, b) || hasSent(b, a); }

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
        bool was = severTies(actor, target);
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

    // Pops the user's last action and applies its inverse. The world may have changed since the action (the
    // other person can block, unfriend or send requests too), so the inverse must never break the rule
    // "a blocked pair is not friends and has no pending request".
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
                if (!removeFriendship(a.a, a.b)) {
                    msg = "Nothing to undo: you and " + other + " are no longer friends.";
                    return false;
                }
                msg = "Undid: friendship with " + other + " removed.";
                break;
            case Action::RemoveFriend:
                if (!restoreFriendship(a.a, a.b)) {
                    msg = "Cannot restore friendship with " + other + " (blocked).";
                    return false;
                }
                msg = "Undid: friendship with " + other + " restored.";
                break;
            case Action::Block:
                blocked_[a.a].erase(a.b);
                ++version_;
                msg = "Undid: " + other + " unblocked";
                if (!a.wasFriend) msg += ".";
                else if (restoreFriendship(a.a, a.b)) msg += " and friendship restored.";
                else msg += ", but the friendship cannot be restored (blocked).";
                break;
            case Action::Unblock:
                severTies(a.a, a.b);  // they may have become friends after the unblock
                blocked_[a.a].insert(a.b);
                ++version_;
                msg = "Undid: " + other + " blocked again.";
                break;
        }
        return true;
    }
    size_t undoDepth(int uid) const { return undo_[uid].size(); }

    // ------------------------------------------------------------ graph algorithms
    int mutualCount(int a, int b) const { return graph_.mutualCount(a, b); }
    std::vector<int> mutualFriends(int a, int b) const { return graph_.mutual(a, b); }
    int sharedInterests(int a, int b) const {
        int c = 0;
        for (const auto& i : users_[a].interests)
            if (std::find(users_[b].interests.begin(), users_[b].interests.end(), i) != users_[b].interests.end()) ++c;
        return c;
    }

    std::vector<int> shortestPath(int s, int t) const { return graph_.shortestPath(s, t); }
    // Friendship edges weighted by city-to-city distance.
    std::vector<int> shortestGeoPath(int s, int t, double& totalKm) const {
        return graph_.cheapestPath(s, t, [this](int a, int b) { return edgeKm(a, b); }, totalKm);
    }
    double edgeKm(int a, int b) const { return std::max(1.0, geo::distanceKm(users_[a].city, users_[b].city)); }

    bool connected(int a, int b) const { return graph_.connected(a, b); }
    std::vector<std::vector<int>> communities() const { return graph_.communities(); }
    std::vector<int> communityOf(int u) const { return graph_.communityOf(u); }
    std::vector<int> topInfluencers(size_t k) const { return graph_.topByDegree(k); }

    // ------------------------------------------------------------ friend suggestions
    std::vector<Hit> suggestFriends(int me, size_t k) const {
        HashSet<int> cand;
        for (int f : friendsOf(me)) cand.insertAll(friendsOf(f));  // friends of friends
        if (const auto* sameCity = cityIndex_.find(users_[me].cityKey)) cand.insertAll(*sameCity);
        for (const auto& i : users_[me].interests)
            if (const auto* sameInterest = interestIndex_.find(i)) cand.insertAll(*sameInterest);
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
    size_t postCount() const { return posts_.slots(); }  // id slots, including deleted posts
    size_t livePostCount() const { return posts_.liveCount(); }
    const Post& post(int id) const { return posts_.get(id); }
    std::vector<int> postsOf(int uid) const { return posts_.postsOf(uid); }
    std::vector<int> newsFeed(int viewer, size_t k) const { return posts_.newest(viewer, friendsOf(viewer), k); }

    // Only the author and the author's friends can see (and like / comment on) a post.
    bool canSee(int viewer, int postId) const {
        if (!posts_.exists(postId)) return false;
        int a = posts_.get(postId).author;
        return viewer == a || areFriends(viewer, a);
    }

    // Returns the new post id, or -1 for empty text.
    int addPost(int author, const std::string& text) {
        std::string clean = sanitizeText(text);
        return clean.empty() ? -1 : posts_.add(author, clean);
    }
    // Only the author can delete.
    bool deletePost(int actor, int postId) {
        if (!posts_.exists(postId) || posts_.get(postId).author != actor) return false;
        posts_.remove(postId);
        return true;
    }
    // Like <-> unlike. Returns false when the viewer cannot see the post.
    bool toggleLike(int viewer, int postId, bool& liked) {
        if (!canSee(viewer, postId)) return false;
        liked = posts_.toggleLike(viewer, postId);
        if (liked) notifyAuthor(viewer, postId, " liked your post");
        return true;
    }
    bool addComment(int viewer, int postId, const std::string& text) {
        std::string clean = sanitizeText(text);
        if (clean.empty() || !canSee(viewer, postId)) return false;
        posts_.comment(viewer, postId, clean);
        notifyAuthor(viewer, postId, " commented on your post");
        return true;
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
        s.posts = posts_.liveCount();
        for (const Post& p : posts_.all()) {
            s.likes += p.likes.size();
            s.comments += p.comments.size();
        }
        s.cacheSize = cache_.size();
        s.cacheHits = cacheHits_;
        s.cacheMisses = cacheMisses_;
        s.avgDegree = users_.empty() ? 0 : 2.0 * s.edges / users_.size();
        return s;
    }

private:
    struct CachedSearch {
        unsigned long long version = 0;
        SearchOutcome outcome;
    };

    std::vector<User> users_;
    HashMap<std::string, int> byUsername_;
    SocialGraph graph_;                    // friendships
    PostStore posts_;
    std::vector<HashSet<int>> blocked_;    // blocked_[a] = users a blocked
    std::vector<std::vector<Request>> inbox_;
    HashSet<uint64_t> sent_;               // pending (from,to) pairs
    std::vector<std::stack<Action>> undo_;
    std::vector<std::deque<std::string>> feeds_;
    HashMap<std::string, std::vector<int>> cityIndex_, interestIndex_;  // inverted indexes
    Trie trie_;
    AVLTree directory_;  // ordered index: username -> id (A-Z browsing, rank queries)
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

    // Removes the friendship and any pending request between two users. Returns true if they were friends.
    bool severTies(int a, int b) {
        dropRequest(a, b);
        dropRequest(b, a);
        return removeFriendship(a, b);
    }
    // For undo: fails if either side has blocked the other.
    bool restoreFriendship(int a, int b) {
        if (isBlockedEither(a, b)) return false;
        dropRequest(a, b);
        dropRequest(b, a);
        addFriendship(a, b, false);
        return true;
    }

    void pushFeed(int uid, const std::string& msg) {
        auto& d = feeds_[uid];
        d.push_front(msg);
        if (d.size() > kFeedCap) d.pop_back();
    }
    void notifyAuthor(int who, int postId, const std::string& what) {
        int author = posts_.get(postId).author;
        if (author != who) pushFeed(author, users_[who].name + what);
    }
    // Tells both users and all their friends: O(deg a + deg b) pushes of O(1) each.
    void logFriendship(int a, int b) {
        std::string msg = users_[a].name + " and " + users_[b].name + " became friends";
        HashSet<int> audience;
        audience.insert(a);
        audience.insert(b);
        audience.insertAll(friendsOf(a));
        audience.insertAll(friendsOf(b));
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
