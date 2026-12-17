# ConnectGraph

A social network in C++17 where each feature runs on the data structure that suits it. Search for people, see how you are connected,
get friend suggestions, and share posts, in the browser or in the terminal.

The hash table, trie, AVL tree, binary heap, LRU cache and Union-Find are written by hand. The STL is used only for plain containers
(`vector`, `queue`, `stack`, `deque`, and `map` for the ordered child links of a trie node).

## Features
- **Search** by name with autocomplete and typo correction
- **Connections:** an interactive friendship graph that compares the route with the fewest steps (BFS) and the shortest distance (Dijkstra)
- **Friend suggestions** based on mutual friends, city and interests
- **Friend requests**, blocking and undo
- **News feed** with posts, likes and comments, visible to friends only
- **See the structures at work:** every web page shows which data structures it used and how long they took
- **Benchmark** that times each main operation against a simple version and checks that the results match

## Getting started
You need `make` and a C++17 compiler, on macOS or Linux.

**Web version**
```
make web
```
Open http://localhost:8080 and log in as `Mohsin_Behzad`. To use another port, run `./connectgraph_web 8090`. Press Ctrl+C to stop.

**Console version**
```
make
./connectgraph
```

**Benchmark and tests**
```
make bench      # simple vs optimized, 5,000 users
make test       # randomized tests of the structures, graph algorithms and social rules
```

The first run creates a demo network of 30 people.

### Good to know
- Data is saved to `connectgraph_data.txt`: after every change in the web version, on exit in the console version. Delete the file to
  get the demo network back. Both versions use it, so do not run them at the same time.
- There are no passwords. The web server only accepts connections from your own computer.
- Each browser tab has its own login, so you can open two tabs to act as two people.

## Data structures and complexity
Hash operations are O(1) **on average** (O(n) worst case). d = number of friends, V = users, E = friendships.

| Feature | Structure / algorithm | File | Complexity |
|---|---|---|---|
| All hash lookups | **Hash table**: open addressing, linear probing, backward-shift deletion | HashTable.h | O(1) average, amortized insert |
| Social graph | Adjacency list `vector<HashSet<int>>` | SocialGraph.h | add/remove/has edge O(1) average |
| Name search + autocomplete | **Trie** (name tokens + usernames), alphabetical DFS, then heap top-K | Trie.h | O(L + S) to collect, S = trie nodes + ids under the prefix; then each of M matches is scored in O(d) and ranked in O(log k) |
| Ranked results / suggestions | **Bounded binary heap** (top-K) | Heap.h | O(n log k) |
| Typo correction ("Did you mean") | **Edit distance DP** carried down the trie, pruned | Trie.h | O(L) per visited node; pruning visits far fewer nodes than the whole vocabulary |
| Repeat searches | **LRU cache** = hash map + doubly linked list | LRUCache.h | O(1) average get / put |
| Recent searches | Walk of the LRU list | LRUCache.h | O(cache size), at most 64 |
| Mutual friends | Hash-set intersection (smaller set drives) | SocialGraph.h | O(min(da,db)) average; listing them adds a sort |
| Degrees of separation | **BFS** (queue + parent array) | SocialGraph.h | O(V+E) |
| Shortest chain by km | **Dijkstra** + heap, haversine edge weights | SocialGraph.h, Geo.h | O((V+E) log V) |
| Friend suggestions | Friends-of-friends + inverted city/interest indexes, heap top-K | Network.h | gather the candidates, then O(C * (d + log k)) for C candidates |
| Communities / "are we connected?" | **Union-Find** (path halving, union by size) | DSU.h | ~O(1) per query; first query after a removal rebuilds in O(V+E) |
| Friend-request inbox | **Max-heap** by mutual friends, then oldest | Heap.h | r requests: O(r * (d + log r)) to score and order |
| Undo (add/remove friend, block/unblock) | **Stack** of inverse actions (per user) | Network.h | O(1) average, + O(r) if a pending request must be dropped |
| Activity feed | Bounded **deque** (15 entries) | Network.h | O(1) per push; a new friendship notifies all friends of both: O(da+db) pushes |
| Top influencers | Bounded heap on degree | SocialGraph.h | O(V log k) |
| Posts, likes, comments | Post store `vector<Post>` + per-author id lists; likes = hash set; comments = vector | PostStore.h | O(1) average / amortized |
| Delete post | Author-only; id kept as a tombstone, removed from the author's sorted id list (binary search) | PostStore.h | O(log m) find + O(m) shift, + freeing its likes and comments |
| News feed | **k-way merge** of friends' post lists with a max-heap (newest first) | PostStore.h | O(F log F) worst-case seeding (typically near O(F)) + O(k log F) |
| Post privacy | Only the author and friends can see / like / comment (friend check = hash lookup) | Network.h | O(1) average |
| A-Z directory, rank queries | **AVL tree** (height + subtree size): insert/erase with 4 rotation cases, rank, select, page, prefix count | AVL.h | O(log n); a page adds O(page size) |
| Persistence | Plain text file (rebuilds every structure on load) | Storage.h | linear in the file size, + O(log V) per user for the AVL tree |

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
- **AVL tree:** keyed by username. Each node stores height *and* subtree size, so rank(key) and select(k) are O(log n)
  and page(skip, n) is O(log n + n).
  The A-Z list uses `page`, and counts the usernames with a given prefix using two rank queries.
  A plain BST fed sorted names degenerates into a list (height n); the AVL stays within ~1.44 log2 n. Erase (with its rotations)
  is covered by the randomized test.
- Blocked users disappear from each other's search, suggestions and requests; blocking removes the friendship (undo restores it,
  unless the other person has blocked you too).
- **Undo is checked, not blind:** the other user may have acted since, so every inverse action keeps the rule "a blocked pair is
  not friends and has no pending request". `tests/network_test.cpp` checks this after each of 30,000 random actions.
- **Hash table deletion:** linear probing cannot just empty a slot (it would cut a probe sequence in two), so the rest of the
  cluster is shifted back. No tombstones build up.
- **Hashing is not always faster:** with ~30 friends per user a plain double loop is about as fast as hashing for mutual friends; hashing wins for
  popular users (thousands of friends). The benchmark shows both cases.

## Project layout
```
src/HashTable.h    hash table: HashMap and HashSet
src/Heap.h         binary heap + topK
src/Trie.h         trie, prefix collect, fuzzy search
src/LRUCache.h     LRU cache (hash map + own doubly linked list)
src/DSU.h          Union-Find
src/AVL.h          AVL tree (self-balancing BST with order statistics)
src/SocialGraph.h  friendship graph: BFS, Dijkstra, communities, mutual friends
src/PostStore.h    posts, likes, comments, news feed merge
src/Network.h      users, requests, blocking, undo, search, suggestions (uses everything above)
src/Storage.h      save / load
src/Types.h        plain records (User, Post, ...)
src/Text.h         string helpers, edit distance, timer
src/Geo.h          city coordinates + haversine
src/Benchmark.h    naive vs optimized comparison
src/Demo.h         demo data, opening the saved network
src/main.cpp       console menus
src/server.cpp     web server: turns /api/... requests into Network calls, answers in JSON
src/Json.h         JSON output
web/               the web page (app.js = pages, graph.js = graph drawing, style.css)
third_party/       cpp-httplib 0.18.3 (MIT licence): handles the HTTP protocol, the only external code
tests/             randomized tests (make test)
```
