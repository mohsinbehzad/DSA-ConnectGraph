#pragma once
// Saves / loads a Network as plain text. Loading rebuilds every structure through the normal insert code.
// Not saved: activity feeds, undo history and the search cache.
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include "Network.h"

struct Storage {
    static bool save(const Network& net, const std::string& path) {
        const std::string tmp = path + ".tmp";  // write a new file, then swap: a crash cannot leave half a file
        std::ofstream f(tmp);
        if (!f) return false;
        auto name = [&](int id) -> const std::string& { return net.user(id).username; };
        f << "CONNECTGRAPH 1\n";
        for (const User& u : net.users()) f << "U|" << u.username << '|' << u.name << '|' << u.city << '|' << join(u.interests, ",") << '\n';
        for (const User& u : net.users())
            for (int v : net.friendsOf(u.id))
                if (u.id < v) f << "F|" << u.username << '|' << name(v) << '\n';
        for (const User& u : net.users())
            for (int v : net.blockedBy(u.id)) f << "B|" << u.username << '|' << name(v) << '\n';
        const std::vector<Post>& posts = net.posts_.all();
        std::vector<int> newId(posts.size(), -1);  // deleted posts are dropped, so ids are renumbered on save
        int next = 0;
        for (const Post& p : posts) {
            if (p.deleted) continue;
            newId[p.id] = next++;
            f << "P|" << name(p.author) << '|' << p.text << '\n';
        }
        for (const Post& p : posts)  // deleted posts have no likes / comments left
            for (int u : p.likes) f << "L|" << newId[p.id] << '|' << name(u) << '\n';
        for (const Post& p : posts)
            for (const Comment& c : p.comments) f << "C|" << newId[p.id] << '|' << name(c.author) << '|' << c.text << '\n';
        for (const auto& box : net.inbox_)
            for (const Request& r : box) f << "R|" << name(r.from) << '|' << name(r.to) << '\n';
        f.close();
        if (!f) return false;
        std::error_code err;
        std::filesystem::rename(tmp, path, err);
        return !err;
    }

    static bool load(Network& net, const std::string& path) {
        std::ifstream f(path);
        if (!f) return false;
        std::string line;
        if (!std::getline(f, line) || (line != "CONNECTGRAPH 1" && line != "MINIBOOK 1")) return false;  // old header still accepted
        while (std::getline(f, line)) {
            auto p = split(line, '|', false);
            if (p.size() < 3) continue;
            if (p[0] == "U" && p.size() >= 5) {
                net.addUser(p[1], p[2], p[3], split(p[4], ','));
            } else if (p[0] == "P") {
                int a = net.findUser(p[1]);
                if (a >= 0) net.addPost(a, p[2]);
            } else if (p[0] == "L") {
                int pid = std::atoi(p[1].c_str()), u = net.findUser(p[2]);
                if (net.posts_.exists(pid) && u >= 0) net.posts_.like(u, pid);
            } else if (p[0] == "C" && p.size() >= 4) {
                int pid = std::atoi(p[1].c_str()), u = net.findUser(p[2]);
                if (net.posts_.exists(pid) && u >= 0) net.posts_.comment(u, pid, p[3]);
            } else {
                int a = net.findUser(p[1]), b = net.findUser(p[2]);
                if (a < 0 || b < 0 || a == b) continue;
                if (p[0] == "F") {
                    net.addFriendship(a, b, false);
                } else if (p[0] == "B") {
                    net.severTies(a, b);  // files saved by older versions could contain a blocked friendship
                    net.blocked_[a].insert(b);
                } else if (p[0] == "R") {
                    net.sendRequest(a, b);
                }
            }
        }
        ++net.version_;
        return true;
    }
};
