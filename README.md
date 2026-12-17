# ConnectGraph - Social Network with Posts, Likes, Comments, Smart Search and Friend Recommendation (C++17, DSA project)

Console social network where **every feature is built on a different data structure / algorithm**.
All core structures are hand-written (Trie, Heap, LRU cache with its own doubly linked list, Union-Find).
STL is used only for plain containers (`unordered_map/set`, `vector`, `queue`, `stack`, `deque`).

## Build & run
```
make            # or: g++ -std=c++17 -O2 src/main.cpp -o connectgraph
./connectgraph      # demo data is created on first run -> log in as: hamza_khan
./connectgraph --bench 5000     # naive-vs-optimized benchmark (also in the main menu)
make test       # AVL randomized test (20,000 random inserts/deletes, validated after every step)
```
Data is saved to `connectgraph_data.txt` on exit (delete it to reset the demo).

## Feature -> data structure map
| Feature | Structure / algorithm | File | Complexity |
|---|---|---|---|
| Social graph | Adjacency list `vector<unordered_set<int>>` | Network.h | add/remove/has edge O(1) |
| Name search + autocomplete | **Trie** (name tokens + usernames), alphabetical DFS | Trie.h | O(L + matches) |
| Ranked results / suggestions | **Bounded binary heap** (top-K) | Heap.h | O(n log k) |
| Typo correction ("Did you mean") | **Edit distance DP** carried down the trie, pruned | Trie.h | far less than O(V*L^2) |
| Repeat searches, recent searches | **LRU cache** = hash map + doubly linked list | LRUCache.h | O(1) |
| Mutual friends | Hash-set intersection (smaller set drives) | Network.h | O(min(da,db)) |
| Degrees of separation | **BFS** (queue + parent array) | Network.h | O(V+E) |
| Shortest chain by km | **Dijkstra** + heap, haversine edge weights | Network.h, Geo.h | O((V+E) log V) |
| Friend suggestions | Friends-of-friends + inverted city/interest indexes, heap top-K | Network.h | O(C log k) |
| Communities / "are we connected?" | **Union-Find** (path halving, union by size) | DSU.h | ~O(1) |
| Friend-request inbox | **Max-heap** by mutual friends, then oldest | Heap.h | O(log n) per pop |
| Undo (add/remove friend, block/unblock) | **Stack** of inverse actions (per user) | Network.h | O(1) |
| Activity feed | Bounded **deque** | Network.h | O(1) |
| Top influencers | Bounded heap on degree | Network.h | O(n log k) |
| Posts, likes, comments | Post store `vector<Post>` + per-author id lists; likes = hash set (like/unlike O(1)); comments = vector | Network.h | O(1) |
| Delete post | Author-only; id kept as a tombstone, removed from the author's sorted id list (binary search) | Network.h | O(log m) find + O(m) shift |
| News feed | **k-way merge** of friends' post lists with a max-heap (newest first) | Network.h | O(F + k log F) |
| Post privacy | Only the author and friends can see / like / comment (friend check = hash lookup) | Network.h | O(1) |
| A-Z directory, rank queries | **AVL tree** (height + subtree size): insert/erase with 4 rotation cases, rank, select, page, prefix count | AVL.h | O(log n) |
| Persistence | Plain text file (rebuilds every structure on load) | Network.h | O(V+E) |

## Design notes
- **Search ranking** = 10*mutual friends + 3*shared interests + 4 same city + 8 already-friend + 6 exact word match.
- **Cache correctness:** each cache entry stores a `version`; any change that can alter results (new user, friend/block change)
  bumps the global version, so stale entries are ignored instead of served.
- **Union-Find can't delete edges**, so removing a friendship marks it dirty and it is rebuilt lazily on the next query.
- **Typo correction** runs only when no one has a word with that prefix (so a blocked user never triggers a misleading suggestion).
- **News feed** needs no sorting of all posts: every author's posts are already in time order (ids grow with time), so a heap
  merges them lazily and stops after k posts.
- **Deleting a post** keeps its id reserved (tombstone) so no other post id changes; it is removed from the author's id list,
  so the feed merge never touches it. On save, deleted posts are dropped and ids renumbered.
- Likes and comments notify the post's author in their activity feed.
- **AVL tree:** keyed by username. Each node stores height *and* subtree size, so rank(key), select(k) and page(skip, n) are O(log n).
  Menu 20 browses everyone A-Z; `f ha` jumps to the first match and counts usernames with that prefix using two rank queries.
  A plain BST fed sorted names degenerates into a list (height n); the AVL stays within ~1.44 log2 n. Erase (with its rotations)
  is covered by the randomized test.
- Blocked users disappear from each other's search, suggestions and requests; blocking removes the friendship (undo restores it).
- Benchmark is honest: with ~30 friends per user a plain double loop beats hashing for mutual friends; hashing wins for
  popular users (thousands of friends). Both rows are shown.

## Layout
```
src/Text.h       string helpers, edit distance, timer
src/Heap.h       binary heap + topK
src/Trie.h       trie, prefix collect, fuzzy search
src/LRUCache.h   LRU cache (hash map + own doubly linked list)
src/DSU.h        Union-Find
src/AVL.h        AVL tree (self-balancing BST with order statistics)
src/Geo.h        city coordinates + haversine
src/Network.h    graph + all algorithms + persistence
src/Benchmark.h  naive vs optimized comparison
src/main.cpp     console menus + demo data
tests/avl_test.cpp  randomized AVL test against std::map (make test)
```
