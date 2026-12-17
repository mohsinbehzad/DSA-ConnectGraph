// ConnectGraph - social network with smart search and friend recommendation, built to show off data structures & algorithms.
#include <iomanip>
#include <iostream>
#include <random>

#include "Benchmark.h"
#include "Network.h"

static const char* kDataFile = "connectgraph_data.txt";
static bool g_eof = false;

// ---------------------------------------------------------------- input helpers
static std::string ask(const std::string& prompt) {
    std::cout << prompt << std::flush;
    std::string s;
    if (!std::getline(std::cin, s)) {
        g_eof = true;
        return "";
    }
    return trim(s);
}
static int askInt(const std::string& prompt, int def = -1) {
    std::string s = ask(prompt);
    if (s.empty()) return def;
    try {
        return std::stoi(s);
    } catch (...) {
        return def;
    }
}

// ---------------------------------------------------------------- output helpers
static std::string label(const Network& net, int id) {
    const User& u = net.user(id);
    return u.name + " (@" + u.username + ", " + u.city + ")";
}
static void cost(const std::string& what, double micros) {
    std::cout << "   [" << what << " | " << std::fixed << std::setprecision(3) << micros / 1000.0 << " ms]\n";
}
static std::string reasons(const Hit& h) {
    std::vector<std::string> r;
    if (h.isFriend) r.push_back("friend");
    if (h.mutual) r.push_back(std::to_string(h.mutual) + " mutual friend" + (h.mutual > 1 ? "s" : ""));
    if (h.sameCity) r.push_back("same city");
    if (h.shared) r.push_back(std::to_string(h.shared) + " shared interest" + (h.shared > 1 ? "s" : ""));
    return r.empty() ? "no connection yet" : join(r, " · ");
}
static void printHits(const Network& net, const std::vector<Hit>& hits) {
    for (size_t i = 0; i < hits.size(); ++i)
        std::cout << "  " << i + 1 << ". " << label(net, hits[i].id) << "\n       " << reasons(hits[i]) << "\n";
}
static void printPath(const Network& net, int me, const std::vector<int>& path) {
    for (size_t i = 0; i < path.size(); ++i) {
        std::cout << (i ? " -> " : "  ") << (path[i] == me ? "You" : net.user(path[i]).name);
    }
    std::cout << "\n";
}

// Resolves a typed username; on a miss, shows search-style suggestions.
static int askUser(Network& net, int me, const std::string& prompt) {
    std::string name = ask(prompt);
    if (name.empty()) return -1;
    int id = net.findUser(name);
    if (id >= 0) return id;
    auto r = net.search(me, name, 3);
    std::cout << "  No user @" << name << ".";
    if (!r.hits.empty()) {
        std::cout << " Did you mean:\n";
        printHits(net, r.hits);
    } else {
        std::cout << "\n";
    }
    return -1;
}

static void sendRequestUI(Network& net, int me, int to) {
    switch (net.sendRequest(me, to)) {
        case ReqResult::Sent: std::cout << "  Request sent to " << net.user(to).name << ".\n"; break;
        case ReqResult::AutoAccepted: std::cout << "  " << net.user(to).name << " had already asked you - you are now friends!\n"; break;
        case ReqResult::AlreadyFriends: std::cout << "  You are already friends.\n"; break;
        case ReqResult::AlreadySent: std::cout << "  Request already pending.\n"; break;
        case ReqResult::Blocked: std::cout << "  Not possible (one of you blocked the other).\n"; break;
        case ReqResult::Self: std::cout << "  That's you.\n"; break;
    }
}
static void offerRequest(Network& net, int me, const std::vector<Hit>& hits) {
    if (hits.empty()) return;
    int n = askInt("  Send a friend request? Enter result number (or press Enter to skip): ");
    if (n >= 1 && n <= (int)hits.size()) sendRequestUI(net, me, hits[n - 1].id);
}

// ---------------------------------------------------------------- features
static void searchPeople(Network& net, int me) {
    std::string q = ask("Search people: ");
    if (q.empty()) return;
    SearchOutcome r = net.search(me, q, 5);
    if (!r.correctedTo.empty())
        std::cout << "  No match for \"" << r.correctedFrom << "\". Did you mean \"" << r.correctedTo << "\"? Showing results for it.\n";
    if (r.hits.empty()) std::cout << "  No people found.\n";
    printHits(net, r.hits);
    cost(r.cacheHit ? "LRU cache hit" : "trie + heap top-K, edit-distance DP if typo", r.micros);
    offerRequest(net, me, r.hits);
}

static void autocompleteDemo(Network& net, int me) {
    std::string q = ask("Type a name; I'll show suggestions after every keystroke: ");
    for (size_t len = 1; len <= q.size(); ++len) {
        std::string prefix = trim(q.substr(0, len));
        if (prefix.empty()) continue;
        SearchOutcome r = net.search(me, prefix, 3);
        std::cout << "  " << std::left << std::setw(16) << ("\"" + prefix + "\"") << " -> ";
        if (r.hits.empty()) std::cout << "(nothing)";
        for (size_t i = 0; i < r.hits.size(); ++i) std::cout << (i ? ", " : "") << net.user(r.hits[i].id).name;
        if (!r.correctedTo.empty()) std::cout << "   [did you mean \"" << r.correctedTo << "\"?]";
        std::cout << "   (" << std::fixed << std::setprecision(1) << r.micros << " us" << (r.cacheHit ? ", cached" : "") << ")\n";
    }
}

static void showFriends(Network& net, int me) {
    std::vector<int> fr(net.friendsOf(me).begin(), net.friendsOf(me).end());
    std::sort(fr.begin(), fr.end(), [&](int a, int b) { return net.user(a).name < net.user(b).name; });
    std::cout << "  You have " << fr.size() << " friend(s):\n";
    for (int f : fr) std::cout << "   - " << label(net, f) << "\n";
}

static void showSuggestions(Network& net, int me) {
    Timer t;
    auto hits = net.suggestFriends(me, 5);
    double us = t.micros();
    if (hits.empty()) std::cout << "  No suggestions right now.\n";
    printHits(net, hits);
    cost("friends-of-friends + city/interest indexes, bounded heap", us);
    offerRequest(net, me, hits);
}

static void inbox(Network& net, int me) {
    Timer t;
    auto reqs = net.inboxByPriority(me);
    double us = t.micros();
    if (reqs.empty()) {
        std::cout << "  No pending requests.\n";
        return;
    }
    std::cout << "  Requests ordered by priority (most mutual friends first):\n";
    for (size_t i = 0; i < reqs.size(); ++i)
        std::cout << "  " << i + 1 << ". " << label(net, reqs[i].req.from) << " - " << reqs[i].mutual << " mutual friend(s)\n";
    cost("max-heap", us);
    std::string cmd = ask("  'a N' accept, 'r N' reject (Enter to skip): ");
    auto p = split(cmd, ' ');
    if (p.size() == 2) {
        int n = 0;
        try { n = std::stoi(p[1]); } catch (...) {}
        if (n >= 1 && n <= (int)reqs.size()) {
            int from = reqs[n - 1].req.from;
            if (p[0] == "a" && net.acceptRequest(me, from)) std::cout << "  You and " << net.user(from).name << " are now friends.\n";
            else if (p[0] == "r" && net.rejectRequest(me, from)) std::cout << "  Request rejected.\n";
        }
    }
}

static void removeFriendUI(Network& net, int me) {
    int id = askUser(net, me, "Remove which friend (username): ");
    if (id < 0) return;
    std::cout << (net.removeFriend(me, id) ? "  Removed. (You can undo this.)\n" : "  Not your friend.\n");
}

static void blockUI(Network& net, int me) {
    std::cout << "  Blocked: ";
    if (net.blockedBy(me).empty()) std::cout << "(nobody)";
    for (int b : net.blockedBy(me)) std::cout << "@" << net.user(b).username << " ";
    std::cout << "\n";
    int c = askInt("  1) Block  2) Unblock : ");
    if (c != 1 && c != 2) return;
    int id = askUser(net, me, "  Username: ");
    if (id < 0) return;
    bool ok = c == 1 ? net.block(me, id) : net.unblock(me, id);
    std::cout << (ok ? "  Done. (You can undo this.)\n" : "  Nothing changed.\n");
}

static void undoUI(Network& net, int me) {
    std::string msg;
    net.undo(me, msg);
    std::cout << "  " << msg << "\n";
}

static void mutualUI(Network& net, int me) {
    int id = askUser(net, me, "Mutual friends with (username): ");
    if (id < 0) return;
    Timer t;
    auto m = net.mutualFriends(me, id);
    double us = t.micros();
    std::cout << "  " << m.size() << " mutual friend(s) with " << net.user(id).name << ":\n";
    for (int x : m) std::cout << "   - " << label(net, x) << "\n";
    cost("hash-set intersection", us);
}

static void pathUI(Network& net, int me) {
    int id = askUser(net, me, "Path to (username): ");
    if (id < 0) return;
    Timer t;
    if (!net.connected(me, id)) {
        std::cout << "  No connection at all between you and " << net.user(id).name << " (Union-Find says different communities).\n";
        cost("Union-Find, BFS skipped", t.micros());
        return;
    }
    auto path = net.shortestPath(me, id);
    double us = t.micros();
    std::cout << "  " << path.size() - 1 << " degree(s) of separation:\n";
    printPath(net, me, path);
    cost("BFS", us);
}

static void geoPathUI(Network& net, int me) {
    int id = askUser(net, me, "Shortest-distance chain to (username): ");
    if (id < 0) return;
    Timer t;
    double km = 0;
    auto path = net.shortestGeoPath(me, id, km);
    double us = t.micros();
    if (path.empty()) {
        std::cout << "  Not connected.\n";
        return;
    }
    std::cout << "  Shortest chain by distance: " << std::fixed << std::setprecision(0) << km << " km over " << path.size() - 1 << " hop(s):\n";
    printPath(net, me, path);
    cost("Dijkstra + binary heap", us);
}

static void communityUI(Network& net, int me) {
    Timer t;
    auto mine = net.communityOf(me);
    auto all = net.communities();
    double us = t.micros();
    std::cout << "  Your community has " << mine.size() << " people (" << all.size() << " communities in the network):\n";
    int shown = 0;
    for (int id : mine) {
        if (id == me) continue;
        std::cout << "   - " << label(net, id) << "\n";
        if (++shown >= 15) {
            std::cout << "   ... and " << mine.size() - 1 - shown << " more\n";
            break;
        }
    }
    cost("Union-Find", us);
}

static void feedUI(Network& net, int me) {
    const auto& f = net.feed(me);
    if (f.empty()) std::cout << "  Nothing yet.\n";
    for (const auto& s : f) std::cout << "   * " << s << "\n";
}

static void influencersUI(Network& net) {
    Timer t;
    auto top = net.topInfluencers(5);
    double us = t.micros();
    for (size_t i = 0; i < top.size(); ++i)
        std::cout << "  " << i + 1 << ". " << label(net, top[i]) << " - " << net.friendsOf(top[i]).size() << " friends\n";
    cost("bounded heap on degree", us);
}

static void recentUI(Network& net, int me) {
    auto r = net.recentSearches(me, 5);
    if (r.empty()) std::cout << "  No recent searches.\n";
    for (const auto& s : r) std::cout << "   - " << s << "\n";
}

static void printPost(const Network& net, int me, int postId, int shownNo) {
    const Post& p = net.post(postId);
    std::cout << "  [" << shownNo << "] " << net.user(p.author).name << (p.author == me ? " (you)" : "") << "\n"
              << "      " << p.text << "\n"
              << "      " << p.likes.size() << " like(s)" << (p.likes.count(me) ? " (you liked this)" : "") << " · "
              << p.comments.size() << " comment(s)\n";
    size_t from = p.comments.size() > 3 ? p.comments.size() - 3 : 0;
    if (from) std::cout << "        ... " << from << " earlier comment(s)\n";
    for (size_t i = from; i < p.comments.size(); ++i)
        std::cout << "        - " << net.user(p.comments[i].author).name << ": " << p.comments[i].text << "\n";
}

// Shows posts and lets the user like / unlike ('l N'), comment ('c N') or delete their own post ('d N') until Enter.
static void postBrowser(Network& net, int me, std::vector<int> ids) {
    if (ids.empty()) {
        std::cout << "  No posts yet.\n";
        return;
    }
    while (!g_eof) {
        for (size_t i = 0; i < ids.size(); ++i) printPost(net, me, ids[i], (int)i + 1);
        auto cmd = split(ask("  'l N' like/unlike, 'c N' comment, 'd N' delete your post (Enter to go back): "), ' ');
        if (cmd.size() != 2) return;
        int n = 0;
        try { n = std::stoi(cmd[1]); } catch (...) {}
        if (n < 1 || n > (int)ids.size()) continue;
        int pid = ids[n - 1];
        if (cmd[0] == "l") {
            bool liked = false;
            if (net.toggleLike(me, pid, liked)) std::cout << (liked ? "  Liked.\n" : "  Like removed.\n");
            else std::cout << "  You can only react to posts of you and your friends.\n";
        } else if (cmd[0] == "c") {
            std::string text = ask("  Your comment: ");
            if (!net.addComment(me, pid, text)) std::cout << "  Comment not added.\n";
        } else if (cmd[0] == "d") {
            if (net.post(pid).author != me) {
                std::cout << "  You can only delete your own posts.\n";
            } else if (ask("  Delete this post permanently? (y/n): ") == "y" && net.deletePost(me, pid)) {
                std::cout << "  Post deleted.\n";
                ids.erase(ids.begin() + (n - 1));
                if (ids.empty()) {
                    std::cout << "  No posts left.\n";
                    return;
                }
            }
        }
    }
}

static void createPostUI(Network& net, int me) {
    std::string text = ask("What's on your mind? ");
    if (text.empty()) return;
    std::cout << (net.addPost(me, text) >= 0 ? "  Posted! Your friends will see it in their news feed.\n" : "  Post not created.\n");
}

static void newsFeedUI(Network& net, int me) {
    Timer t;
    auto ids = net.newsFeed(me, 10);
    double us = t.micros();
    std::cout << "  News feed (newest first, merged from you and " << net.friendsOf(me).size() << " friend(s)):\n";
    cost("k-way merge with max-heap", us);
    postBrowser(net, me, ids);
}

static void userPostsUI(Network& net, int me) {
    std::string who = ask("Whose posts (username, Enter = yours): ");
    int id = me;
    if (!who.empty()) {
        id = net.findUser(who);
        if (id < 0) {
            std::cout << "  No such user.\n";
            return;
        }
    }
    if (id != me && (!net.areFriends(me, id) || net.isBlockedEither(me, id))) {
        std::cout << "  Only friends can see " << net.user(id).name << "'s posts.\n";
        return;
    }
    auto ids = net.postsOf(id);
    if (ids.size() > 10) ids.resize(10);
    std::cout << "  " << (id == me ? "Your" : net.user(id).name + "'s") << " latest posts:\n";
    postBrowser(net, me, ids);
}

// Browse everyone A-Z, 5 per page. Every page is found with subtree sizes in the AVL tree: O(log n + page size).
static void directoryUI(Network& net) {
    const AVLTree& d = net.directory();
    const size_t PAGE = 5;
    size_t pages = (d.size() + PAGE - 1) / PAGE, pageNo = 0;
    while (!g_eof) {
        Timer t;
        auto rows = d.page(pageNo * PAGE, PAGE);
        double us = t.micros();
        std::cout << "  People A-Z, page " << pageNo + 1 << " of " << pages << ":\n";
        for (const auto& r : rows) std::cout << "   - " << label(net, r.second) << "\n";
        cost("AVL page: skips whole subtrees by size", us);
        std::string cmd = ask("  [n]ext  [p]rev  [f]ind <text>  [t]ree shape  (Enter to go back): ");
        if (cmd.empty()) return;
        if (cmd[0] == 'n' && pageNo + 1 < pages) {
            ++pageNo;
        } else if (cmd[0] == 'p' && pageNo > 0) {
            --pageNo;
        } else if (cmd[0] == 'f') {
            std::string q = toLower(trim(cmd.substr(1)));
            if (q.empty()) continue;
            pageNo = std::min(d.rank(q) / PAGE, pages - 1);  // rank = how many usernames come before q
            std::cout << "  " << d.countWithPrefix(q) << " username(s) start with \"" << q << "\" (two rank queries). Jumping there.\n";
        } else if (cmd[0] == 't') {
            d.dump(2, std::cout);
            std::cout << "  Height " << d.height() << " for " << d.size() << " users (a plain BST fed sorted names would be much taller); "
                      << d.rotations() << " rotations so far.\n";
        }
    }
}

static void statsUI(const Network& net) {
    NetStats s = net.stats();
    std::cout << "  Users: " << s.users << "   Friendships: " << s.edges << "   Avg friends/user: " << std::fixed << std::setprecision(1) << s.avgDegree << "\n"
              << "  Communities: " << s.components << " (largest: " << s.largestComponent << ")   Pending requests: " << s.pendingRequests
              << "   Blocks: " << s.blockedPairs << "\n"
              << "  Posts: " << s.posts << "   Likes: " << s.likes << "   Comments: " << s.comments << "\n"
              << "  Directory AVL: height " << net.directory().height() << " for " << net.directory().size() << " users, balanced: "
              << (net.directory().isValid() ? "yes" : "NO") << ", " << net.directory().rotations() << " rotations\n"
              << "  Trie nodes: " << s.trieNodes << "   Search cache: " << s.cacheSize << "/64 entries, " << s.cacheHits << " hits, " << s.cacheMisses << " misses\n";
}

// ---------------------------------------------------------------- demo data
static void seedDemo(Network& net) {
    struct Row { const char *user, *name, *city, *interests; };
    const Row rows[] = {
        // cluster A: Islamabad / Rawalpindi / Abbottabad (0-9)
        {"hamza_khan", "Hamza Khan", "Islamabad", "cricket,coding,gaming"}, {"hassan_raza", "Hassan Raza", "Rawalpindi", "coding,music,football"},
        {"hira_malik", "Hira Malik", "Islamabad", "books,art,coding"}, {"haris_ali", "Haris Ali", "Islamabad", "football,gaming"},
        {"ali_ahmed", "Ali Ahmed", "Rawalpindi", "cricket,music"}, {"sana_tariq", "Sana Tariq", "Islamabad", "art,travel"},
        {"usman_javed", "Usman Javed", "Abbottabad", "travel,hiking,coding"}, {"ayesha_noor", "Ayesha Noor", "Islamabad", "books,music,cooking"},
        {"bilal_hussain", "Bilal Hussain", "Rawalpindi", "gaming,football"}, {"zainab_fatima", "Zainab Fatima", "Islamabad", "cooking,art,books"},
        // cluster B: Lahore / Sialkot / Gujranwala / Faisalabad (10-19)
        {"hanan_ahmed", "Hanan Ahmed", "Lahore", "cricket,coding,music"}, {"hiba_noor", "Hiba Noor", "Lahore", "art,books"},
        {"maryam_najeeb", "Maryam Najeeb", "Sialkot", "books,travel,cooking"}, {"talha_gujjar", "Talha Gujjar", "Gujranwala", "football,gaming"},
        {"eshal_khan", "Eshal Khan", "Lahore", "music,art,coding"}, {"dawood_saeed", "Dawood Saeed", "Faisalabad", "cricket,hiking"},
        {"anas_ali", "Anas Ali", "Lahore", "coding,gaming,cricket"}, {"asra_malik", "Asra Malik", "Sialkot", "books,music"},
        {"manahil_shah", "Manahil Shah", "Lahore", "art,cooking,travel"}, {"soban_raza", "Soban Raza", "Gujranwala", "football,coding"},
        // cluster C: Karachi / Hyderabad (20-27)
        {"ali_hamdani", "Ali Hamdani", "Karachi", "cricket,music,gaming"}, {"hania_siddiqui", "Hania Siddiqui", "Karachi", "art,travel,books"},
        {"farhan_qureshi", "Farhan Qureshi", "Karachi", "coding,football"}, {"inshirah_sheikh", "Inshirah Sheikh", "Hyderabad", "cooking,books"},
        {"abbas_mirza", "Abbas Mirza", "Karachi", "gaming,cricket"}, {"alveena_rizvi", "Alveena Rizvi", "Hyderabad", "music,art"},
        {"emaan_butt", "Emaan Butt", "Karachi", "travel,cooking"}, {"kamran_baig", "Kamran Baig", "Karachi", "coding,gaming"},
        // loners
        {"maria_kakar", "Maria Kakar", "Quetta", "hiking,books"}, {"waqar_yousafzai", "Waqar Yousafzai", "Peshawar", "cricket,hiking,travel"}};
    for (const Row& r : rows) net.addUser(r.user, r.name, r.city, split(r.interests, ','));

    std::mt19937 rng(7);
    auto cluster = [&](int lo, int hi) {
        int n = hi - lo;
        for (int i = lo; i < hi; ++i) {                      // ring keeps the cluster connected
            net.addFriendship(i, lo + (i - lo + 1) % n, false);
            for (int k = 0; k < 2; ++k) net.addFriendship(i, lo + (int)(rng() % n), false);  // random chords
        }
    };
    cluster(0, 10);
    cluster(10, 20);
    cluster(20, 28);
    net.addFriendship(net.findUser("hamza_khan"), net.findUser("hanan_ahmed"), false);  // bridge A <-> B

    int me = net.findUser("hamza_khan");
    int sent = 0;
    for (int from = 1; from < (int)net.userCount() && sent < 6; ++from)
        if (!net.areFriends(me, from) && net.sendRequest(from, me) == ReqResult::Sent) ++sent;

    // a few posts, likes and comments so the news feed is not empty
    struct PostRow { const char *user, *text; };
    const PostRow posts[] = {
        {"hanan_ahmed", "Just finished my data structures assignment - tries are underrated!"},
        {"hassan_raza", "Anyone up for cricket this weekend?"},
        {"hira_malik", "Finished a great book on algorithms today."},
        {"sana_tariq", "Sunday sketching session at the park."},
        {"ayesha_noor", "Tried a new biryani recipe and it turned out amazing!"},
        {"zainab_fatima", "Exam week survival kit: tea, notes and a good playlist."},
        {"hamza_khan", "Working on my DSA project - graphs everywhere!"},
        {"hanan_ahmed", "Lahore weather is perfect today."},
        {"hassan_raza", "New coding playlist is on repeat."},
        {"ali_hamdani", "Karachi sea breeze beats everything."}};
    for (const PostRow& p : posts) net.addPost(net.findUser(p.user), p.text);
    for (int id = 0; id < (int)net.postCount(); ++id) {
        std::vector<int> fr(net.friendsOf(net.post(id).author).begin(), net.friendsOf(net.post(id).author).end());
        fr.erase(std::remove(fr.begin(), fr.end(), me), fr.end());  // leave the demo user's own reactions to you
        std::sort(fr.begin(), fr.end());
        bool liked = false;
        for (size_t i = 0; i < fr.size(); ++i)
            if (rng() % 2) net.toggleLike(fr[i], id, liked);
        if (!fr.empty() && id % 2 == 0) net.addComment(fr[0], id, id % 4 == 0 ? "Nice one!" : "Totally agree :)");
    }
}

// ---------------------------------------------------------------- menus
static void userMenu(Network& net, int me) {
    while (!g_eof) {
        std::cout << "\n=== " << net.user(me).name << " (@" << net.user(me).username << ") ===";
        if (net.pendingCount(me)) std::cout << "   [" << net.pendingCount(me) << " pending request(s)]";
        std::cout << "\n"
                  << " 1) Search people            2) Autocomplete demo       3) My friends\n"
                  << " 4) Friend suggestions       5) Request inbox           6) Remove friend\n"
                  << " 7) Block / unblock          8) Undo last action        9) Mutual friends\n"
                  << "10) Degrees of separation   11) Shortest-distance path 12) My community\n"
                  << "13) Activity feed           14) Top influencers        15) Recent searches\n"
                  << "16) Network stats           20) Browse people A-Z (AVL)\n"
                  << "17) Create post            18) News feed              19) View a user's posts\n"
                  << " 0) Log out\n";
        int c = askInt("Choose: ");
        if (g_eof) break;
        switch (c) {
            case 1: searchPeople(net, me); break;
            case 2: autocompleteDemo(net, me); break;
            case 3: showFriends(net, me); break;
            case 4: showSuggestions(net, me); break;
            case 5: inbox(net, me); break;
            case 6: removeFriendUI(net, me); break;
            case 7: blockUI(net, me); break;
            case 8: undoUI(net, me); break;
            case 9: mutualUI(net, me); break;
            case 10: pathUI(net, me); break;
            case 11: geoPathUI(net, me); break;
            case 12: communityUI(net, me); break;
            case 13: feedUI(net, me); break;
            case 14: influencersUI(net); break;
            case 15: recentUI(net, me); break;
            case 16: statsUI(net); break;
            case 17: createPostUI(net, me); break;
            case 18: newsFeedUI(net, me); break;
            case 19: userPostsUI(net, me); break;
            case 20: directoryUI(net); break;
            case 0: return;
            default: std::cout << "  Invalid choice.\n";
        }
    }
}

static void signUp(Network& net) {
    std::string username = ask("Choose a username: ");
    if (username.empty()) return;
    if (net.findUser(username) >= 0) {
        std::cout << "  That username is taken.\n";
        return;
    }
    std::string name = ask("Full name: ");
    std::cout << "Cities: ";
    for (const auto& c : geo::cities()) std::cout << c.name << "  ";
    std::cout << "\n";
    std::string city = geo::canonical(ask("City: "));
    if (city.empty()) {
        std::cout << "  City not in the list.\n";
        return;
    }
    std::string interests = ask("Interests (comma separated): ");
    int id = net.addUser(username, name, city, split(interests, ','));
    if (id < 0) {
        std::cout << "  Could not create the account (check username / name).\n";
        return;
    }
    std::cout << "  Welcome, " << net.user(id).name << "!\n";
    userMenu(net, id);
}

int main(int argc, char** argv) {
    if (argc >= 2 && std::string(argv[1]) == "--bench") {
        size_t n = argc >= 3 ? (size_t)std::stoul(argv[2]) : 5000;
        bench::run(n);
        return 0;
    }

    Network net;
    if (!net.load(kDataFile)) {
        seedDemo(net);
        std::cout << "Created demo network (" << net.userCount() << " users). Try logging in as: hamza_khan\n";
    }

    while (!g_eof) {
        std::cout << "\n===== ConnectGraph =====\n   Social Network with Posts, Likes, Comments, Smart Search and Friend Recommendation\n"
                  << " 1) Log in    2) Sign up    3) Benchmark (naive vs optimized)    4) Network stats    0) Save & exit\n";
        int c = askInt("Choose: ");
        if (g_eof) break;
        if (c == 1) {
            int id = net.findUser(ask("Username: "));
            if (id < 0) std::cout << "  No such user.\n";
            else userMenu(net, id);
        } else if (c == 2) {
            signUp(net);
        } else if (c == 3) {
            int n = askInt("Number of users [5000]: ", 5000);
            bench::run((size_t)std::max(100, n));
        } else if (c == 4) {
            statsUI(net);
        } else if (c == 0) {
            break;
        }
    }
    std::cout << (net.save(kDataFile) ? "Saved to " : "Could not save to ") << kDataFile << ". Bye!\n";
    return 0;
}
