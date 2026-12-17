#pragma once
// Undirected friendship graph (adjacency list of hash sets) and the algorithms on it.
// It only knows node ids: users, names and blocking live in Network.h.
//
//   add / remove / has edge     hash set                        O(1) average
//   Mutual friends              hash-set intersection           O(min(deg a, deg b)) average
//   Shortest path (hops)        BFS with queue + parent array   O(V+E)
//   Shortest path (weighted)    Dijkstra with binary heap       O((V+E) log V)
//   Communities                 Union-Find                      ~O(1) per query, O(V+E) rebuild after a removal
#include <algorithm>
#include <limits>
#include <queue>
#include <utility>
#include <vector>

#include "DSU.h"
#include "HashTable.h"
#include "Heap.h"

class SocialGraph {
    std::vector<HashSet<int>> adj_;
    size_t edges_ = 0;
    mutable DSU dsu_;
    mutable bool dsuDirty_ = false;

    // Union-Find cannot delete edges, so after a removal it is rebuilt on the next query.
    void ensureDSU() const {
        if (!dsuDirty_) return;
        dsu_.reset(adj_.size());
        for (int u = 0; u < (int)adj_.size(); ++u)
            for (int v : adj_[u])
                if (u < v) dsu_.unite(u, v);
        dsuDirty_ = false;
    }

    static std::vector<int> buildPath(const std::vector<int>& parent, int t) {
        std::vector<int> path;
        for (int v = t; v != -1; v = parent[v]) path.push_back(v);
        std::reverse(path.begin(), path.end());
        return path;
    }

public:
    void addNode() {
        adj_.emplace_back();
        dsu_.add();
    }
    size_t nodeCount() const { return adj_.size(); }
    size_t edgeCount() const { return edges_; }
    const HashSet<int>& neighbors(int u) const { return adj_[u]; }
    bool hasEdge(int a, int b) const { return adj_[a].count(b) > 0; }

    bool addEdge(int a, int b) {
        if (a == b || !adj_[a].insert(b)) return false;
        adj_[b].insert(a);
        ++edges_;
        if (!dsuDirty_) dsu_.unite(a, b);
        return true;
    }
    bool removeEdge(int a, int b) {
        if (!adj_[a].erase(b)) return false;
        adj_[b].erase(a);
        --edges_;
        dsuDirty_ = true;
        return true;
    }

    // Walk the smaller set, look each element up in the bigger one.
    std::vector<int> mutual(int a, int b) const {
        if (adj_[a].size() > adj_[b].size()) std::swap(a, b);
        std::vector<int> out;
        for (int x : adj_[a])
            if (adj_[b].count(x)) out.push_back(x);
        std::sort(out.begin(), out.end());
        return out;
    }
    int mutualCount(int a, int b) const {
        if (adj_[a].size() > adj_[b].size()) std::swap(a, b);
        int c = 0;
        for (int x : adj_[a]) c += (int)adj_[b].count(x);
        return c;
    }

    // BFS: fewest hops from s to t. Empty result = not connected.
    std::vector<int> shortestPath(int s, int t) const {
        if (s == t) return {s};
        std::vector<int> parent(adj_.size(), -1);
        std::vector<char> seen(adj_.size(), 0);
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
                if (v == t) return buildPath(parent, t);
                q.push(v);
            }
        }
        return {};
    }

    // Dijkstra. weight(u, v) must be >= 0. Empty result = not connected.
    template <typename Weight>
    std::vector<int> cheapestPath(int s, int t, Weight weight, double& total) const {
        const double INF = std::numeric_limits<double>::infinity();
        std::vector<double> dist(adj_.size(), INF);
        std::vector<int> parent(adj_.size(), -1);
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
            if (cur.first > dist[u]) continue;  // stale entry: a shorter way to u was found later
            if (u == t) break;
            for (int v : adj_[u]) {
                double nd = dist[u] + weight(u, v);
                if (nd < dist[v]) {
                    dist[v] = nd;
                    parent[v] = u;
                    pq.push({nd, v});
                }
            }
        }
        if (dist[t] == INF) return {};
        total = dist[t];
        return buildPath(parent, t);
    }

    bool connected(int a, int b) const {
        ensureDSU();
        return dsu_.connected(a, b);
    }
    // All components, largest first.
    std::vector<std::vector<int>> communities() const {
        ensureDSU();
        std::vector<std::vector<int>> groups(adj_.size()), out;  // groups[root] = members
        for (int i = 0; i < (int)adj_.size(); ++i) groups[dsu_.find(i)].push_back(i);
        for (auto& g : groups)
            if (!g.empty()) out.push_back(std::move(g));
        std::sort(out.begin(), out.end(), [](const std::vector<int>& a, const std::vector<int>& b) {
            return a.size() != b.size() ? a.size() > b.size() : a.front() < b.front();
        });
        return out;
    }
    std::vector<int> communityOf(int u) const {
        ensureDSU();
        std::vector<int> out;
        for (int i = 0; i < (int)adj_.size(); ++i)
            if (dsu_.connected(i, u)) out.push_back(i);
        return out;
    }

    // Most-connected nodes: bounded heap on degree, O(n log k).
    std::vector<int> topByDegree(size_t k) const {
        std::vector<int> ids(adj_.size());
        for (size_t i = 0; i < ids.size(); ++i) ids[i] = (int)i;
        return topK(ids, k, [this](int a, int b) {
            if (adj_[a].size() != adj_[b].size()) return adj_[a].size() > adj_[b].size();
            return a < b;
        });
    }
};
