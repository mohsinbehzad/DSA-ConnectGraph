#pragma once
// AVL tree: a self-balancing binary search tree (string key -> int value).
// Every node stores its height AND its subtree size, so besides insert / erase / find the tree answers
// order-statistic questions in O(log n):
//   rank(key)  = how many keys are smaller than key
//   select(k)  = the k-th smallest key
//   page(skip, count) = a window of the sorted order (used for the A-Z directory)
// Balance rule: for every node |height(left) - height(right)| <= 1, restored with single / double rotations.
// insert, erase, find, rank, select: O(log n).  Height is at most ~1.44 * log2(n).
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

class AVLTree {
    struct Node {
        std::string key;
        int value;
        int height = 1;
        int size = 1;
        Node* left = nullptr;
        Node* right = nullptr;
        Node(std::string k, int v) : key(std::move(k)), value(v) {}
    };
    Node* root_ = nullptr;
    size_t rotations_ = 0;

    static int h(const Node* n) { return n ? n->height : 0; }
    static int sz(const Node* n) { return n ? n->size : 0; }
    static void update(Node* n) {
        n->height = 1 + std::max(h(n->left), h(n->right));
        n->size = 1 + sz(n->left) + sz(n->right);
    }

    // Right rotation: y's left child x becomes the subtree root, y becomes x's right child, and x's old
    // right subtree B becomes y's left subtree.   Before: y(x(A,B),C)   After: x(A,y(B,C))
    // The left rotation is the mirror image. Keys keep their sorted order, only the shape changes.
    Node* rotateRight(Node* y) {
        Node* x = y->left;
        y->left = x->right;
        x->right = y;
        update(y);
        update(x);
        ++rotations_;
        return x;
    }
    Node* rotateLeft(Node* x) {
        Node* y = x->right;
        x->right = y->left;
        y->left = x;
        update(x);
        update(y);
        ++rotations_;
        return y;
    }

    // Refresh n, and if it became unbalanced fix it with 1 or 2 rotations.
    Node* rebalance(Node* n) {
        update(n);
        int balance = h(n->left) - h(n->right);
        if (balance > 1) {                                         // left heavy
            if (h(n->left->left) < h(n->left->right))              // left-right case
                n->left = rotateLeft(n->left);
            return rotateRight(n);                                 // left-left case
        }
        if (balance < -1) {                                        // right heavy
            if (h(n->right->right) < h(n->right->left))            // right-left case
                n->right = rotateRight(n->right);
            return rotateLeft(n);                                  // right-right case
        }
        return n;
    }

    Node* insert(Node* n, const std::string& key, int value, bool& added) {
        if (!n) {
            added = true;
            return new Node(key, value);
        }
        if (key < n->key) n->left = insert(n->left, key, value, added);
        else if (key > n->key) n->right = insert(n->right, key, value, added);
        else {
            n->value = value;  // duplicate key: overwrite
            return n;
        }
        return rebalance(n);
    }

    Node* erase(Node* n, const std::string& key, bool& removed) {
        if (!n) return nullptr;
        if (key < n->key) n->left = erase(n->left, key, removed);
        else if (key > n->key) n->right = erase(n->right, key, removed);
        else {
            removed = true;
            if (!n->left || !n->right) {  // 0 or 1 child: splice the node out
                Node* child = n->left ? n->left : n->right;
                delete n;
                return child;
            }
            Node* succ = n->right;  // 2 children: copy the in-order successor, then delete that one
            while (succ->left) succ = succ->left;
            n->key = succ->key;
            n->value = succ->value;
            bool ignored = false;
            std::string succKey = n->key;
            n->right = erase(n->right, succKey, ignored);
        }
        return rebalance(n);
    }

    void pageRec(const Node* n, size_t& skip, size_t& take, std::vector<std::pair<std::string, int>>& out) const {
        if (!n || take == 0) return;
        if (skip >= (size_t)n->size) {  // the whole subtree lies before the window: skip it in O(1)
            skip -= n->size;
            return;
        }
        pageRec(n->left, skip, take, out);
        if (take == 0) return;
        if (skip > 0) --skip;
        else {
            out.push_back({n->key, n->value});
            --take;
        }
        pageRec(n->right, skip, take, out);
    }

    static void freeAll(Node* n) {
        if (!n) return;
        freeAll(n->left);
        freeAll(n->right);
        delete n;
    }

    // Checks every AVL rule: ordering, stored heights/sizes, balance factor.
    bool check(const Node* n, const std::string* lo, const std::string* hi) const {
        if (!n) return true;
        if (lo && !(*lo < n->key)) return false;
        if (hi && !(n->key < *hi)) return false;
        if (n->height != 1 + std::max(h(n->left), h(n->right))) return false;
        if (n->size != 1 + sz(n->left) + sz(n->right)) return false;
        if (std::abs(h(n->left) - h(n->right)) > 1) return false;
        return check(n->left, lo, &n->key) && check(n->right, &n->key, hi);
    }

    void dumpRec(const Node* n, int depth, int maxDepth, std::ostream& os) const {
        if (!n || depth > maxDepth) return;
        dumpRec(n->right, depth + 1, maxDepth, os);
        os << std::string(depth * 6, ' ') << n->key << "  (h" << n->height << ")\n";
        dumpRec(n->left, depth + 1, maxDepth, os);
    }

public:
    AVLTree() = default;
    AVLTree(const AVLTree&) = delete;
    AVLTree& operator=(const AVLTree&) = delete;
    ~AVLTree() { freeAll(root_); }

    size_t size() const { return (size_t)sz(root_); }
    int height() const { return h(root_); }
    size_t rotations() const { return rotations_; }  // total rotations done so far (for demos)

    // Returns true if the key was new.
    bool insert(const std::string& key, int value) {
        bool added = false;
        root_ = insert(root_, key, value, added);
        return added;
    }
    bool erase(const std::string& key) {
        bool removed = false;
        root_ = erase(root_, key, removed);
        return removed;
    }
    // Pointer to the value, or nullptr.
    const int* find(const std::string& key) const {
        const Node* n = root_;
        while (n) {
            if (key < n->key) n = n->left;
            else if (key > n->key) n = n->right;
            else return &n->value;
        }
        return nullptr;
    }
    // Number of keys strictly smaller than key.
    size_t rank(const std::string& key) const {
        size_t r = 0;
        const Node* n = root_;
        while (n) {
            if (key <= n->key) n = n->left;
            else {
                r += sz(n->left) + 1;
                n = n->right;
            }
        }
        return r;
    }
    // k-th smallest key (0-based). Returns false if k is out of range.
    bool select(size_t k, std::string& key, int& value) const {
        if (k >= size()) return false;
        const Node* n = root_;
        while (n) {
            size_t leftSize = (size_t)sz(n->left);
            if (k < leftSize) n = n->left;
            else if (k == leftSize) {
                key = n->key;
                value = n->value;
                return true;
            } else {
                k -= leftSize + 1;
                n = n->right;
            }
        }
        return false;
    }
    // `count` entries of the sorted order starting at position `skip`. O(log n + count).
    std::vector<std::pair<std::string, int>> page(size_t skip, size_t count) const {
        std::vector<std::pair<std::string, int>> out;
        pageRec(root_, skip, count, out);
        return out;
    }
    // How many keys start with `prefix`: two rank queries, O(log n).
    size_t countWithPrefix(const std::string& prefix) const {
        std::string upper = prefix;
        upper.push_back((char)0xFF);  // sorts after every other byte (0xFF never occurs in UTF-8 text)
        return rank(upper) - rank(prefix);
    }
    bool isValid() const { return check(root_, nullptr, nullptr); }
    // Sideways picture of the top levels (root at the left, larger keys on top).
    void dump(int maxDepth, std::ostream& os) const { dumpRec(root_, 0, maxDepth, os); }
};
