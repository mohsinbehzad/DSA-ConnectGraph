#pragma once
// Trie used for name/username autocomplete and typo-tolerant search.
//  - insert:        O(L)
//  - collectIds:    O(L + size of the subtree under the prefix)
//  - fuzzy:         trie DFS carrying one Levenshtein DP row per node, pruned
//                   as soon as a whole row exceeds maxDist
#include <algorithm>
#include <map>
#include <string>
#include <unordered_set>
#include <vector>

class Trie {
    struct Node {
        std::map<char, int> next;  // ordered => suggestions come out alphabetically
        std::vector<int> ids;      // users whose word ends here
        bool isWord = false;
    };
    std::vector<Node> nodes_{1};

    void dfsIds(int node, size_t limit, std::vector<int>& out, std::unordered_set<int>& seen) const {
        if (out.size() >= limit) return;
        for (int id : nodes_[node].ids) {
            if (seen.insert(id).second) {
                out.push_back(id);
                if (out.size() >= limit) return;
            }
        }
        for (const auto& kv : nodes_[node].next) {
            dfsIds(kv.second, limit, out, seen);
            if (out.size() >= limit) return;
        }
    }

public:
    struct FuzzyWord {
        std::string word;
        int dist;
    };

    size_t nodeCount() const { return nodes_.size(); }

    void insert(const std::string& word, int id) {
        if (word.empty()) return;
        int cur = 0;
        for (char c : word) {
            auto it = nodes_[cur].next.find(c);
            if (it == nodes_[cur].next.end()) {
                nodes_.emplace_back();
                int nid = (int)nodes_.size() - 1;
                nodes_[cur].next[c] = nid;
                cur = nid;
            } else {
                cur = it->second;
            }
        }
        Node& n = nodes_[cur];
        n.isWord = true;
        if (std::find(n.ids.begin(), n.ids.end(), id) == n.ids.end()) n.ids.push_back(id);
    }

    // Ids of every user having a word that starts with prefix (alphabetical word order).
    std::vector<int> collectIds(const std::string& prefix, size_t limit = (size_t)-1) const {
        int cur = 0;
        for (char c : prefix) {
            auto it = nodes_[cur].next.find(c);
            if (it == nodes_[cur].next.end()) return {};
            cur = it->second;
        }
        std::vector<int> out;
        std::unordered_set<int> seen;
        dfsIds(cur, limit, out, seen);
        return out;
    }

    // All stored words within maxDist edits of target, nearest first.
    std::vector<FuzzyWord> fuzzy(const std::string& target, int maxDist) const {
        std::vector<int> row0(target.size() + 1);
        for (size_t j = 0; j < row0.size(); ++j) row0[j] = (int)j;
        std::vector<FuzzyWord> out;
        std::string cur;
        for (const auto& kv : nodes_[0].next) fuzzyDfs(kv.second, kv.first, target, row0, maxDist, cur, out);
        std::sort(out.begin(), out.end(), [](const FuzzyWord& a, const FuzzyWord& b) {
            return a.dist != b.dist ? a.dist < b.dist : a.word < b.word;
        });
        return out;
    }

private:
    void fuzzyDfs(int node, char ch, const std::string& target, const std::vector<int>& prev, int maxDist,
                  std::string& cur, std::vector<FuzzyWord>& out) const {
        cur.push_back(ch);
        std::vector<int> row(prev.size());
        row[0] = prev[0] + 1;
        for (size_t j = 1; j < prev.size(); ++j) {
            int cost = target[j - 1] == ch ? 0 : 1;
            row[j] = std::min({prev[j] + 1, row[j - 1] + 1, prev[j - 1] + cost});
        }
        if (nodes_[node].isWord && row.back() <= maxDist) out.push_back({cur, row.back()});
        if (*std::min_element(row.begin(), row.end()) <= maxDist)
            for (const auto& kv : nodes_[node].next) fuzzyDfs(kv.second, kv.first, target, row, maxDist, cur, out);
        cur.pop_back();
    }
};
