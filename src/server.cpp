// ConnectGraph web interface: a small local HTTP server around the same Network class the console uses.
//   GET  /api/...   read something, answered as JSON together with the structure used and the time it took
//   POST /api/...   change something, then save
// Everything else is served from the web/ folder.
#include <functional>
#include <iostream>
#include <mutex>
#include <queue>
#include <stdexcept>

#include "../third_party/httplib.h"
#include "Demo.h"
#include "Json.h"
#include "Network.h"
#include "Storage.h"

using HttpRequest = httplib::Request;  // plain "Request" is a friend request (Types.h)
using httplib::Response;
using json::arr;
using json::boolean;
using json::num;
using json::obj;
using json::str;

static const char* kDataFile = "connectgraph_data.txt";

struct ApiError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class Api {
    Network& net_;

    static std::string trace(const std::string& structure, const std::string& what, double us) {
        return obj({{"structure", str(structure)}, {"what", str(what)}, {"us", num(us)}});
    }
    static std::string ids(const std::vector<int>& v) {
        std::vector<std::string> out;
        for (int x : v) out.push_back(num(x));
        return arr(out);
    }
    static int intParam(const HttpRequest& r, const char* name, int lo, int hi) {
        try {
            size_t used = 0;
            std::string s = r.get_param_value(name);
            int v = std::stoi(s, &used);
            if (used == s.size() && v >= lo && v <= hi) return v;
        } catch (const std::logic_error&) {
        }
        throw ApiError(std::string("Bad or missing value: ") + name);
    }
    int userParam(const HttpRequest& r, const char* name) const { return intParam(r, name, 0, (int)net_.userCount() - 1); }
    int postParam(const HttpRequest& r) const { return intParam(r, "post", 0, (int)net_.postCount() - 1); }
    static size_t limitParam(const HttpRequest& r, int def, int max) { return r.has_param("k") ? (size_t)intParam(r, "k", 1, max) : (size_t)def; }

    std::string relation(int me, int id) const {
        if (me == id) return "self";
        if (net_.areFriends(me, id)) return "friend";
        if (net_.blockedBy(me).count(id)) return "blocked";
        if (net_.blockedBy(id).count(me)) return "unavailable";
        if (net_.hasSent(me, id)) return "sent";
        if (net_.hasSent(id, me)) return "received";
        return "none";
    }
    std::string person(int me, int id) const {
        const User& u = net_.user(id);
        std::vector<std::string> interests;
        for (const auto& i : u.interests) interests.push_back(str(i));
        return obj({{"id", num(id)}, {"username", str(u.username)}, {"name", str(u.name)}, {"city", str(u.city)},
                    {"interests", arr(interests)}, {"relation", str(relation(me, id))},
                    {"friends", num(net_.friendsOf(id).size())}, {"mutual", num(me == id ? 0 : net_.mutualCount(me, id))}});
    }
    std::string people(int me, const std::vector<int>& v) const {
        std::vector<std::string> out;
        for (int id : v) out.push_back(person(me, id));
        return arr(out);
    }
    std::string hits(int me, const std::vector<Hit>& v) const {
        std::vector<std::string> out;
        for (const Hit& h : v)
            out.push_back(obj({{"person", person(me, h.id)}, {"score", num(h.score)}, {"mutual", num(h.mutual)},
                               {"shared", num(h.shared)}, {"sameCity", boolean(h.sameCity)}}));
        return arr(out);
    }
    std::string postJson(int me, int id) const {
        const Post& p = net_.post(id);
        std::vector<std::string> comments;
        for (const Comment& c : p.comments)
            comments.push_back(obj({{"author", num(c.author)}, {"name", str(net_.user(c.author).name)}, {"text", str(c.text)}}));
        return obj({{"id", num(id)}, {"author", person(me, p.author)}, {"text", str(p.text)}, {"likes", num(p.likes.size())},
                    {"liked", boolean(p.likes.count(me) > 0)}, {"comments", arr(comments)}});
    }
    std::string postsJson(int me, const std::vector<int>& v) const {
        std::vector<std::string> out;
        for (int id : v) out.push_back(postJson(me, id));
        return arr(out);
    }
    double lengthKm(const std::vector<int>& path) const {
        double km = 0;
        for (size_t i = 1; i < path.size(); ++i) km += net_.edgeKm(path[i - 1], path[i]);
        return km;
    }
    static std::string result(bool ok, const std::string& message, const std::string& extra = "null") {
        return obj({{"ok", boolean(ok)}, {"message", str(message)}, {"post", extra}});
    }

public:
    explicit Api(Network& net) : net_(net) {}

    // ------------------------------------------------------------ reading
    std::string login(const HttpRequest& r) {
        int id = net_.findUser(r.get_param_value("username"));
        if (id < 0) throw ApiError("No user with that username.");
        return obj({{"id", num(id)}});
    }
    std::string cities(const HttpRequest&) {
        std::vector<std::string> out;
        for (const auto& c : geo::cities()) out.push_back(str(c.name));
        return obj({{"cities", arr(out)}});
    }
    std::string me(const HttpRequest& r) {
        int me = userParam(r, "me");
        return obj({{"person", person(me, me)}, {"pending", num(net_.pendingCount(me))}, {"undo", num(net_.undoDepth(me))}});
    }
    std::string search(const HttpRequest& r) {
        int me = userParam(r, "me");
        SearchOutcome o = net_.search(me, r.get_param_value("q"), limitParam(r, 8, 50));
        std::string how = o.cacheHit ? "answered from the cache" : o.correctedTo.empty() ? "prefix walk, then the best results from a bounded heap"
                                                                                       : "no prefix match, so edit distance was run down the trie";
        return obj({{"hits", hits(me, o.hits)}, {"correctedFrom", str(o.correctedFrom)}, {"correctedTo", str(o.correctedTo)},
                    {"trace", trace(o.cacheHit ? "LRU cache" : "Trie + heap", how, o.micros)}});
    }
    std::string directory(const HttpRequest& r) {
        int me = r.has_param("me") ? userParam(r, "me") : -1;
        const AVLTree& d = net_.directory();
        size_t size = limitParam(r, 10, 100), pages = std::max<size_t>(1, (d.size() + size - 1) / size);
        std::string prefix = toLower(trim(r.get_param_value("prefix")));
        Timer t;
        size_t page = r.has_param("page") ? (size_t)intParam(r, "page", 0, 1000000000) : 0, matches = 0;
        if (!prefix.empty()) {
            matches = d.countWithPrefix(prefix);
            page = d.rank(prefix) / size;
        }
        page = std::min(page, pages - 1);
        auto rows = d.page(page * size, size);
        double us = t.micros();
        std::vector<std::string> out;
        for (const auto& row : rows) out.push_back(person(me < 0 ? row.second : me, row.second));
        return obj({{"people", arr(out)}, {"page", num(page)}, {"pages", num(pages)}, {"matches", num(matches)},
                    {"trace", trace("AVL tree", prefix.empty() ? "page found by skipping whole subtrees" : "two rank queries, then one page", us)}});
    }
    std::string suggestions(const HttpRequest& r) {
        int me = userParam(r, "me");
        Timer t;
        auto h = net_.suggestFriends(me, limitParam(r, 5, 50));
        double us = t.micros();
        return obj({{"hits", hits(me, h)}, {"trace", trace("Hash sets + heap", "friends of friends, same city, shared interests; best few kept", us)}});
    }
    std::string inbox(const HttpRequest& r) {
        int me = userParam(r, "me");
        Timer t;
        auto reqs = net_.inboxByPriority(me);
        double us = t.micros();
        std::vector<std::string> out;
        for (const auto& q : reqs) out.push_back(person(me, q.req.from));
        return obj({{"people", arr(out)}, {"trace", trace("Max-heap", "most mutual friends first, then oldest", us)}});
    }
    std::string feed(const HttpRequest& r) {
        int me = userParam(r, "me");
        size_t k = limitParam(r, 10, 1000);
        Timer t;
        auto v = net_.newsFeed(me, k + 1);  // one extra tells us whether there is more
        double us = t.micros();
        bool more = v.size() > k;
        if (more) v.pop_back();
        return obj({{"posts", postsJson(me, v)}, {"more", boolean(more)},
                    {"trace", trace("Max-heap", "k-way merge of you and " + std::to_string(net_.friendsOf(me).size()) + " friend(s)", us)}});
    }
    std::string profile(const HttpRequest& r) {
        int me = userParam(r, "me"), id = userParam(r, "user");
        bool visible = me == id || net_.areFriends(me, id);
        Timer t;
        auto mutual = me == id ? std::vector<int>{} : net_.mutualFriends(me, id);
        double us = t.micros();
        std::vector<int> friends;
        if (visible) {
            friends = net_.friendsOf(id).toVector();
            std::sort(friends.begin(), friends.end(), [&](int a, int b) { return net_.user(a).username < net_.user(b).username; });
        }
        return obj({{"person", person(me, id)}, {"visible", boolean(visible)}, {"mutual", people(me, mutual)}, {"friends", people(me, friends)},
                    {"blocked", me == id ? people(me, net_.blockedBy(me).toVector()) : "[]"},
                    {"posts", visible ? postsJson(me, net_.postsOf(id)) : "[]"},
                    {"trace", me == id ? trace("Hash set", "your friend list", us)
                                       : trace("Hash set", "mutual friends: smaller list looked up in the bigger one", us)}});
    }
    std::string activity(const HttpRequest& r) {
        std::vector<std::string> out;
        Timer t;
        for (const auto& s : net_.feed(userParam(r, "me"))) out.push_back(str(s));
        return obj({{"items", arr(out)}, {"trace", trace("Deque", "latest 15 events, old ones drop off the back", t.micros())}});
    }
    std::string path(const HttpRequest& r) {
        int me = userParam(r, "me"), to = userParam(r, "to");
        Timer t1;
        bool linked = net_.connected(me, to);
        double dsuUs = t1.micros();
        std::vector<std::string> traces = {trace("Union-Find", linked ? "same community" : "different communities, so no search is needed", dsuUs)};
        std::vector<int> hops, km;
        double total = 0;
        if (linked) {
            Timer t2;
            hops = net_.shortestPath(me, to);
            traces.push_back(trace("BFS", "fewest hops", t2.micros()));
            Timer t3;
            km = net_.shortestGeoPath(me, to, total);
            traces.push_back(trace("Dijkstra", "shortest distance", t3.micros()));
        }
        auto route = [&](const std::vector<int>& p) {
            return obj({{"ids", ids(p)}, {"people", people(me, p)}, {"km", num(lengthKm(p))}});
        };
        return obj({{"connected", boolean(linked)}, {"to", person(me, to)}, {"bfs", route(hops)}, {"dijkstra", route(km)}, {"trace", arr(traces)}});
    }
    // At most 200 people are drawn: you first, then outwards by BFS, then everyone else.
    std::string graph(const HttpRequest& r) {
        int me = userParam(r, "me");
        const size_t cap = 200, n = net_.userCount();
        std::vector<char> in(n, 0);
        std::vector<int> order;
        auto visit = [&](int u) {
            if (!in[u] && order.size() < cap) {
                in[u] = 1;
                order.push_back(u);
            }
        };
        visit(me);
        for (size_t i = 0; i < order.size(); ++i)
            for (int v : net_.friendsOf(order[i])) visit(v);
        for (size_t u = 0; u < n; ++u) visit((int)u);
        Timer t;
        auto groups = net_.communities();
        double us = t.micros();
        std::vector<int> group(n, 0);
        for (size_t g = 0; g < groups.size(); ++g)
            for (int u : groups[g]) group[u] = (int)g;
        std::sort(order.begin(), order.end());
        std::vector<std::string> nodes, edges;
        for (int u : order) {
            nodes.push_back(obj({{"id", num(u)}, {"name", str(net_.user(u).name)}, {"city", str(net_.user(u).city)}, {"group", num(group[u])},
                                 {"degree", num(net_.friendsOf(u).size())}}));
            for (int v : net_.friendsOf(u))
                if (u < v && in[v]) edges.push_back("[" + num(u) + "," + num(v) + "]");
        }
        return obj({{"nodes", arr(nodes)}, {"edges", arr(edges)}, {"total", num(n)}, {"communities", num(groups.size())},
                    {"trace", trace("Union-Find", "everyone grouped into communities", us)}});
    }
    std::string stats(const HttpRequest& r) {
        int me = userParam(r, "me");
        NetStats s = net_.stats();
        Timer t;
        auto top = net_.topInfluencers(5);
        double us = t.micros();
        std::vector<std::string> sizes;
        for (const auto& g : net_.communities()) sizes.push_back(obj({{"size", num(g.size())}, {"first", person(me, g.front())}}));
        if (sizes.size() > 10) sizes.resize(10);
        return obj({{"users", num(s.users)}, {"friendships", num(s.edges)}, {"avgFriends", num(s.avgDegree)}, {"posts", num(s.posts)},
                    {"likes", num(s.likes)}, {"comments", num(s.comments)}, {"communities", num(s.components)},
                    {"communityList", arr(sizes)}, {"influencers", people(me, top)}, {"avlHeight", num(net_.directory().height())},
                    {"avlRotations", num(net_.directory().rotations())}, {"trieNodes", num(s.trieNodes)}, {"cacheSize", num(s.cacheSize)},
                    {"cacheHits", num(s.cacheHits)}, {"cacheMisses", num(s.cacheMisses)},
                    {"trace", trace("Bounded heap", "top 5 by number of friends", us)}});
    }

    // ------------------------------------------------------------ changing
    std::string signup(const HttpRequest& r) {
        std::string city = geo::canonical(r.get_param_value("city"));
        if (city.empty()) throw ApiError("Choose a city from the list.");
        if (net_.findUser(r.get_param_value("username")) >= 0) throw ApiError("That username is taken.");
        int id = net_.addUser(r.get_param_value("username"), r.get_param_value("name"), city, split(r.get_param_value("interests"), ','));
        if (id < 0) throw ApiError("Enter a name, and a username without spaces.");
        return obj({{"ok", "true"}, {"id", num(id)}});
    }
    std::string request(const HttpRequest& r) {
        int me = userParam(r, "me"), to = userParam(r, "user");
        const std::string name = net_.user(to).name;
        switch (net_.sendRequest(me, to)) {
            case ReqResult::Sent: return result(true, "Request sent to " + name + ".");
            case ReqResult::AutoAccepted: return result(true, name + " had already asked you. You are now friends.");
            case ReqResult::AlreadyFriends: return result(false, "You are already friends.");
            case ReqResult::AlreadySent: return result(false, "Your request is still pending.");
            case ReqResult::Blocked: return result(false, "You cannot send a request to this person.");
            case ReqResult::Self: break;
        }
        return result(false, "That is you.");
    }
    // accept, reject, remove, block, unblock
    std::string relate(const HttpRequest& r, bool (Network::*action)(int, int), const std::string& done) {
        int me = userParam(r, "me"), other = userParam(r, "user");
        bool ok = (net_.*action)(me, other);
        return result(ok, ok ? done + net_.user(other).name + "." : "Nothing changed. The page may have been out of date.");
    }
    std::string undo(const HttpRequest& r) {
        std::string msg;
        bool ok = net_.undo(userParam(r, "me"), msg);
        return result(ok, msg);
    }
    std::string post(const HttpRequest& r) {
        int me = userParam(r, "me"), id = net_.addPost(me, r.get_param_value("text"));
        return id < 0 ? result(false, "Write something first.") : result(true, "Posted.", postJson(me, id));
    }
    std::string deletePost(const HttpRequest& r) {
        bool ok = net_.deletePost(userParam(r, "me"), postParam(r));
        return result(ok, ok ? "Post deleted." : "You can only delete your own posts.");
    }
    std::string like(const HttpRequest& r) {
        int me = userParam(r, "me"), id = postParam(r);
        bool liked = false;
        if (!net_.toggleLike(me, id, liked)) return result(false, "You can no longer see this post.");
        return result(true, "", postJson(me, id));
    }
    std::string comment(const HttpRequest& r) {
        int me = userParam(r, "me"), id = postParam(r);
        if (!net_.canSee(me, id)) return result(false, "You can no longer see this post.");
        if (!net_.addComment(me, id, r.get_param_value("text"))) return result(false, "Write something first.");
        return result(true, "", postJson(me, id));
    }
};

int main(int argc, char** argv) {
    int port = argc >= 2 ? std::atoi(argv[1]) : 8080;
    if (port < 1 || port > 65535) {
        std::cerr << "Usage: ./connectgraph_web [port]\n";
        return 1;
    }
    Network net;
    Opened opened = openNetwork(net, kDataFile);
    if (opened == Opened::Unreadable) {
        std::cerr << kDataFile << " exists but is not a ConnectGraph file. Move it away first; it was not changed.\n";
        return 1;
    }

    Api api(net);
    std::mutex lock;  // the server uses several threads, Network is made for one: handle one request at a time
    httplib::Server server;
    if (!server.set_mount_point("/", "./web")) {
        std::cerr << "The web/ folder was not found. Start the program from the project folder.\n";
        return 1;
    }
    server.set_file_extension_and_mimetype_mapping("js", "text/javascript; charset=utf-8");
    server.set_default_headers({{"Cache-Control", "no-store"}, {"X-Content-Type-Options", "nosniff"}});
    server.set_payload_max_length(64 * 1024);
    // The library lets several programs share a port. Two servers would overwrite each other's data, so refuse that.
    server.set_socket_options([](socket_t sock) {
        int yes = 1;
#ifndef _WIN32
        setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);  // only: restart without waiting
#else
        setsockopt(sock, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&yes), sizeof yes);
#endif
    });

    // Only answer pages opened from this computer's own address.
    server.set_pre_routing_handler([port](const HttpRequest& req, Response& res) {
        std::string host = req.get_header_value("Host"), p = ":" + std::to_string(port);
        if (host == "localhost" + p || host == "127.0.0.1" + p || (port == 80 && (host == "localhost" || host == "127.0.0.1")))
            return httplib::Server::HandlerResponse::Unhandled;
        res.status = 403;
        return httplib::Server::HandlerResponse::Handled;
    });

    using Handler = std::function<std::string(const HttpRequest&)>;
    auto answer = [&](const HttpRequest& req, Response& res, const Handler& h) {
        try {
            res.set_content(h(req), "application/json; charset=utf-8");
            return true;
        } catch (const ApiError& e) {
            res.status = 400;
            res.set_content(obj({{"error", str(e.what())}}), "application/json; charset=utf-8");
            return false;
        }
    };
    auto get = [&](const std::string& path, Handler h) {
        server.Get("/api/" + path, [&, h](const HttpRequest& req, Response& res) {
            std::lock_guard<std::mutex> guard(lock);
            answer(req, res, h);
        });
    };
    auto post = [&](const std::string& path, Handler h) {
        server.Post("/api/" + path, [&, h](const HttpRequest& req, Response& res) {
            // Other websites cannot add this header to a request, so they cannot make changes here.
            if (!req.has_header("X-ConnectGraph")) {
                res.status = 403;
                return;
            }
            std::lock_guard<std::mutex> guard(lock);
            if (answer(req, res, h) && !Storage::save(net, kDataFile)) {
                std::cerr << "Could not save to " << kDataFile << "\n";
                res.set_header("X-Not-Saved", "1");
            }
        });
    };
    auto bind = [&](std::string (Api::*f)(const HttpRequest&)) { return [&api, f](const HttpRequest& r) { return (api.*f)(r); }; };
    auto relate = [&](bool (Network::*f)(int, int), std::string done) {
        return [&api, f, done](const HttpRequest& r) { return api.relate(r, f, done); };
    };

    get("login", bind(&Api::login));
    get("cities", bind(&Api::cities));
    get("me", bind(&Api::me));
    get("search", bind(&Api::search));
    get("directory", bind(&Api::directory));
    get("suggestions", bind(&Api::suggestions));
    get("inbox", bind(&Api::inbox));
    get("feed", bind(&Api::feed));
    get("profile", bind(&Api::profile));
    get("activity", bind(&Api::activity));
    get("path", bind(&Api::path));
    get("graph", bind(&Api::graph));
    get("stats", bind(&Api::stats));
    post("signup", bind(&Api::signup));
    post("request", bind(&Api::request));
    post("accept", relate(&Network::acceptRequest, "You are now friends with "));
    post("reject", relate(&Network::rejectRequest, "Declined the request from "));
    post("remove", relate(&Network::removeFriend, "You are no longer friends with "));
    post("block", relate(&Network::block, "Blocked "));
    post("unblock", relate(&Network::unblock, "Unblocked "));
    post("undo", bind(&Api::undo));
    post("post", bind(&Api::post));
    post("delete", bind(&Api::deletePost));
    post("like", bind(&Api::like));
    post("comment", bind(&Api::comment));

    if (!server.bind_to_port("127.0.0.1", port)) {
        std::cerr << "Port " << port << " is in use. Try another one: ./connectgraph_web " << (port == 8080 ? 8090 : port + 1) << "\n";
        return 1;
    }
    if (opened == Opened::CreatedDemo) std::cout << "Created demo network (" << net.userCount() << " users). Try logging in as: Mohsin_Behzad\n";
    std::cout << "ConnectGraph is running. Open http://localhost:" << port << "\nEvery change is saved to " << kDataFile
              << ". Press Ctrl+C to stop.\n" << std::flush;
    server.listen_after_bind();
    return 0;
}
