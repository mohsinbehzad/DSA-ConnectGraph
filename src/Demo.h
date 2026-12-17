#pragma once
// Opening the saved network, and the demo data used when there is none. Shared by the console and the web server.
#include <algorithm>
#include <fstream>
#include <random>
#include <string>
#include <vector>

#include "Network.h"
#include "Storage.h"

inline void seedDemo(Network& net) {
    struct Row { const char *user, *name, *city, *interests; };
    const Row rows[] = {
        // cluster A: Islamabad / Rawalpindi / Abbottabad (0-9)
        {"mohsin_behzad", "Mohsin Behzad", "Islamabad", "cricket,coding,gaming"}, {"hassan_raza", "Hassan Raza", "Rawalpindi", "coding,music,football"},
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
    net.addFriendship(net.findUser("mohsin_behzad"), net.findUser("hanan_ahmed"), false);  // bridge A <-> B

    int me = net.findUser("mohsin_behzad");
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
        {"mohsin_behzad", "Working on my DSA project - graphs everywhere!"},
        {"hanan_ahmed", "Lahore weather is perfect today."},
        {"hassan_raza", "New coding playlist is on repeat."},
        {"ali_hamdani", "Karachi sea breeze beats everything."}};
    for (const PostRow& p : posts) net.addPost(net.findUser(p.user), p.text);
    for (int id = 0; id < (int)net.postCount(); ++id) {
        std::vector<int> fr = net.friendsOf(net.post(id).author).toVector();
        fr.erase(std::remove(fr.begin(), fr.end(), me), fr.end());  // leave the demo user's own reactions to you
        std::sort(fr.begin(), fr.end());
        bool liked = false;
        for (size_t i = 0; i < fr.size(); ++i)
            if (rng() % 2) net.toggleLike(fr[i], id, liked);
        if (!fr.empty() && id % 2 == 0) net.addComment(fr[0], id, id % 4 == 0 ? "Nice one!" : "Totally agree :)");
    }
}

enum class Opened { Loaded, CreatedDemo, Unreadable };

// A file that exists but cannot be read is reported, never replaced by demo data.
inline Opened openNetwork(Network& net, const std::string& path) {
    if (Storage::load(net, path)) return Opened::Loaded;
    if (std::ifstream(path)) return Opened::Unreadable;
    seedDemo(net);
    return Opened::CreatedDemo;
}
