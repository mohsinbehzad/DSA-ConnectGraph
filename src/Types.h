#pragma once
// Plain records shared by the network, the storage code and the user interface.
#include <string>
#include <vector>

#include "HashTable.h"

struct User {
    int id = -1;
    std::string username, name, city, cityKey;
    std::vector<std::string> interests;  // lowercase
    std::vector<std::string> keys;       // lowercase searchable words: name tokens + username
};

struct Request {
    int from = -1, to = -1;
    long long seq = 0;  // arrival order
};

struct RankedRequest {
    Request req;
    int mutual = 0;
};

struct Comment {
    int author = -1;
    std::string text;
};

struct Post {
    int id = -1;  // ids grow with time, so a bigger id means a newer post
    int author = -1;
    std::string text;
    HashSet<int> likes;
    std::vector<Comment> comments;
    bool deleted = false;  // tombstone: the id stays reserved so no other id shifts
};

struct Action {
    enum Type { AddFriend, RemoveFriend, Block, Unblock } type;
    int a, b;        // a = the user who performed it
    bool wasFriend;  // only used by Block
};

struct Hit {
    int id = 0;
    double score = 0;
    int mutual = 0, shared = 0;
    bool sameCity = false, isFriend = false;
};

struct SearchOutcome {
    std::vector<Hit> hits;
    std::string correctedFrom, correctedTo;  // set when typo correction kicked in
    bool cacheHit = false;
    double micros = 0;
};

struct NetStats {
    size_t users = 0, edges = 0, blockedPairs = 0, pendingRequests = 0, components = 0, largestComponent = 0;
    size_t trieNodes = 0, cacheSize = 0, cacheHits = 0, cacheMisses = 0;
    size_t posts = 0, likes = 0, comments = 0;
    double avgDegree = 0;
};

enum class ReqResult { Sent, AutoAccepted, AlreadyFriends, AlreadySent, Blocked, Self };
