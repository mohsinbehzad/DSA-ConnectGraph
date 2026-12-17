#pragma once
// Posts, likes and comments. Who may see a post is decided in Network.h; this class only stores and merges.
#include <algorithm>
#include <string>
#include <utility>
#include <vector>

#include "Heap.h"
#include "Types.h"

class PostStore {
    std::vector<Post> posts_;                  // posts_[id]
    std::vector<std::vector<int>> userPosts_;  // post ids per author, oldest first
    size_t live_ = 0;                          // posts that are not deleted

public:
    void addUser() { userPosts_.emplace_back(); }
    size_t slots() const { return posts_.size(); }  // includes deleted posts
    size_t liveCount() const { return live_; }
    bool exists(int id) const { return id >= 0 && id < (int)posts_.size() && !posts_[id].deleted; }
    const Post& get(int id) const { return posts_[id]; }
    const std::vector<Post>& all() const { return posts_; }

    // O(1) amortized.
    int add(int author, std::string text) {
        Post p;
        p.id = (int)posts_.size();
        p.author = author;
        p.text = std::move(text);
        posts_.push_back(std::move(p));
        userPosts_[author].push_back(posts_.back().id);
        ++live_;
        return posts_.back().id;
    }

    // The id is kept as a tombstone (so other ids never shift) and the content is freed. It also leaves the
    // author's id list, so feeds never see it again. O(log m) find + O(m) shift, m = posts of that author.
    void remove(int id) {
        Post& p = posts_[id];
        auto& v = userPosts_[p.author];
        v.erase(std::lower_bound(v.begin(), v.end(), id));
        p.deleted = true;
        p.text.clear();
        p.likes.clear();
        p.comments.clear();
        --live_;
    }

    // Like <-> unlike. Returns true if the post is liked afterwards. O(1) average.
    bool toggleLike(int viewer, int id) {
        if (posts_[id].likes.erase(viewer)) return false;
        posts_[id].likes.insert(viewer);
        return true;
    }
    void like(int viewer, int id) { posts_[id].likes.insert(viewer); }
    void comment(int author, int id, std::string text) { posts_[id].comments.push_back({author, std::move(text)}); }

    // A user's own posts, newest first.
    std::vector<int> postsOf(int uid) const { return std::vector<int>(userPosts_[uid].rbegin(), userPosts_[uid].rend()); }

    // Newest k posts among the viewer and `friends`.
    // Every user's post list is already sorted by time, so this is a k-way merge:
    // a max-heap holds each source's newest unread post; pop one, push that source's next.
    // With F sources: O(F) pushes to seed (O(F log F) worst case) + O(k log F) to take k posts.
    std::vector<int> newest(int viewer, const HashSet<int>& friends, size_t k) const {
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
        for (int f : friends) seed(f);
        std::vector<int> out;
        while (!h.empty() && out.size() < k) {
            Cursor c = h.pop();
            out.push_back(c.postId);
            if (c.idx > 0) h.push({userPosts_[c.user][c.idx - 1], c.user, c.idx - 1});
        }
        return out;
    }
};
