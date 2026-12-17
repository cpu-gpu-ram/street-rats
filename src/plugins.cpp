// Plugin loader. See plugins.hpp and docs/MODDING.md.
#include "plugins.hpp"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <deque>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

#include "game.hpp"

static std::vector<PluginInfo> gPlugins;
static std::vector<std::string> gDirs;
static std::string gOffFile;
static std::deque<std::string> gStrings;  // plugin text that the tables point at; a deque never moves its items

std::vector<PluginInfo> &plugins() { return gPlugins; }
const std::vector<std::string> &pluginDirs() { return gDirs; }

static const char *keep(const std::string &s) {
    gStrings.push_back(s);
    return gStrings.back().c_str();
}

static std::string trim(const std::string &s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
static std::string upper(std::string s) {
    for (auto &c : s) c = (char)toupper((unsigned char)c);
    return s;
}
static std::string lower(std::string s) {
    for (auto &c : s) c = (char)tolower((unsigned char)c);
    return s;
}
static bool isDir(const std::string &p) {
    struct stat st;
    return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
static std::vector<std::string> listDir(const std::string &dir) {
    std::vector<std::string> out;
    if (DIR *d = opendir(dir.c_str())) {
        while (dirent *e = readdir(d)) {
            std::string n = e->d_name;
            if (n.empty() || n[0] == '.') continue;
            out.push_back(n);
        }
        closedir(d);
    }
    std::sort(out.begin(), out.end());
    return out;
}

// ------------------------------------------------------------------ the text format
// Lines are "key = value". "[section]" starts a new thing. '#' starts a comment.
struct Section {
    std::string kind, file;
    int line = 0;
    std::vector<std::pair<std::string, std::string>> kv;
    std::map<std::string, int> lineOf;
};

static std::vector<Section> parseFile(const std::string &path, const std::string &shown, std::vector<std::string> &errors) {
    std::vector<Section> out;
    std::ifstream f(path);
    if (!f) { errors.push_back(shown + ": can't be read"); return out; }
    std::string raw;
    int ln = 0;
    Section *cur = nullptr;
    Section loose;  // keys before the first [section] belong to [plugin] in plugin.txt
    loose.kind = "";
    loose.file = shown;
    while (std::getline(f, raw)) {
        ln++;
        size_t hash = raw.find('#');
        std::string line = trim(hash == std::string::npos ? raw : raw.substr(0, hash));
        if (line.empty()) continue;
        if (line.front() == '[') {
            if (line.back() != ']') { errors.push_back(shown + " line " + std::to_string(ln) + ": a section needs a closing ]"); continue; }
            Section s;
            s.kind = lower(trim(line.substr(1, line.size() - 2)));
            s.file = shown;
            s.line = ln;
            out.push_back(s);
            cur = &out.back();
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) { errors.push_back(shown + " line " + std::to_string(ln) + ": expected key = value"); continue; }
        std::string k = lower(trim(line.substr(0, eq))), v = trim(line.substr(eq + 1));
        Section &s = cur ? *cur : loose;
        s.kv.push_back({k, v});
        s.lineOf[k] = ln;
    }
    if (!loose.kv.empty()) { loose.kind = "plugin"; loose.line = 1; out.insert(out.begin(), loose); }
    return out;
}

// Reads typed values from one section and remembers which keys were used, so unknown keys can be reported.
struct Reader {
    const Section &s;
    PluginInfo &pi;
    std::set<std::string> used;
    bool bad = false;
    std::string why;
    Reader(const Section &sec, PluginInfo &info) : s(sec), pi(info) {}

    std::string where() const { return s.file + " [" + s.kind + "] line " + std::to_string(s.line); }
    bool has(const std::string &k) const {
        for (auto &p : s.kv) if (p.first == k) return true;
        return false;
    }
    std::string str(const std::string &k, const std::string &def = "") {
        used.insert(k);
        std::string v = def;
        for (auto &p : s.kv) if (p.first == k) v = p.second;  // the last one wins
        return v;
    }
    float num(const std::string &k, float def, float lo, float hi) {
        if (!has(k)) { used.insert(k); return def; }
        std::string v = str(k);
        char *end = nullptr;
        float f = strtof(v.c_str(), &end);
        if (end == v.c_str() || !std::isfinite(f)) {
            pi.warnings.push_back(where() + ": " + k + " = \"" + v + "\" is not a number, using " + fmt(def));
            return def;
        }
        if (f < lo || f > hi) {
            float c = std::max(lo, std::min(hi, f));
            pi.warnings.push_back(where() + ": " + k + " = " + v + " is outside " + fmt(lo) + " to " + fmt(hi) + ", using " + fmt(c));
            return c;
        }
        return f;
    }
    // one word from a list; returns def (and warns) when it isn't one of them
    int pick(const std::string &k, const std::vector<std::string> &names, int def) {
        if (!has(k)) { used.insert(k); return def; }
        std::string v = upper(str(k));
        for (size_t i = 0; i < names.size(); i++) if (names[i] == v) return (int)i;
        std::string all;
        for (auto &n : names) all += (all.empty() ? "" : ", ") + n;
        pi.warnings.push_back(where() + ": " + k + " = " + v + " is not one of " + all + ", using " + names[def]);
        return def;
    }
    void fail(const std::string &msg) { if (!bad) { bad = true; why = msg; } }
    void unknownKeys() {
        for (auto &p : s.kv)
            if (!used.count(p.first)) pi.warnings.push_back(where() + ": unknown key \"" + p.first + "\" was ignored");
    }
    static std::string fmt(float f) {
        char b[32];
        snprintf(b, sizeof b, "%g", f);
        return b;
    }
};

static const std::vector<std::string> MODEL_NAMES = {"RED", "GREEN", "YELLOW", "PURPLE", "BIKE", "KAZE", "TAIYO", "KITSUNE", "HACHI", "RONIN",
                                                     "MOCHI", "STURM", "STURM_RS", "OBSIDIAN", "HALO", "SEDAN", "VAN", "TAXI", "PICKUP"};
static const std::vector<std::string> DRIVE_NAMES = {"RWD", "AWD", "FWD"};
static const std::vector<std::string> ENGINE_NAMES = {"V8", "I4", "I4T", "I6T", "ROTARY", "FLAT6", "V12", "EV", "BIKE"};
static const std::vector<std::string> THEME_NAMES = {"DUSK", "CITY", "TOUGE", "DESERT", "SNOW"};

static int builtinCarByName(const std::string &n) {
    std::string u = upper(n);
    for (int i = 0; i < BUILTIN_CARS; i++) if (upper(CARS[i].name) == u) return i;
    return -1;
}
static bool nameTaken(const std::string &n) {
    std::string u = upper(n);
    for (auto &c : CARS) if (upper(c.name) == u) return true;
    return false;
}
static bool trackNameTaken(const std::string &n) {
    std::string u = upper(n);
    for (auto &t : TRACKS) if (upper(t.name) == u) return true;
    return false;
}

// ------------------------------------------------------------------ [car]
static void addCar(const Section &s, PluginInfo &pi) {
    Reader r(s, pi);
    std::string name = upper(r.str("name"));
    if (name.empty()) r.fail("needs a name");
    else if (name.size() > 16) r.fail("name \"" + name + "\" is longer than 16 letters");
    else if (nameTaken(name)) r.fail("a car called " + name + " already exists");
    if (numCars() >= 64) r.fail("the game already has 64 cars");

    int base = 0;
    if (r.has("base")) {
        base = builtinCarByName(r.str("base"));
        if (base < 0) { pi.warnings.push_back(r.where() + ": base = " + r.str("base") + " is not a built-in car, using RAT ROD"); base = 0; }
    }
    CarSpec c = CARS[base];
    c.voice = base;
    if (r.has("model")) {
        int byCar = builtinCarByName(r.str("model"));
        c.model = byCar >= 0 ? CARS[byCar].model : r.pick("model", MODEL_NAMES, c.model);
        r.used.insert("model");
    }
    c.accel = r.num("accel", c.accel, 8, 30);
    c.top = r.num("top_speed", c.top, 18, 45);
    c.grip = r.num("grip", c.grip, 5, 15);
    c.driftGrip = r.num("drift_grip", c.driftGrip, 1.2f, 3.5f);
    c.steer = r.num("handling", c.steer, 1.8f, 3.2f);
    c.brake = r.num("brakes", c.brake, 24, 45);
    c.mass = r.num("weight", c.mass, 0.4f, 2.5f);
    c.nitroPow = r.num("nitro", c.nitroPow, 0.5f, 1.6f);
    c.drive = r.pick("drive", DRIVE_NAMES, c.drive);
    c.engine = r.pick("engine", ENGINE_NAMES, c.engine);
    if (r.has("voice")) {
        int v = builtinCarByName(r.str("voice"));
        if (v >= 0) c.voice = v;
        else pi.warnings.push_back(r.where() + ": voice = " + r.str("voice") + " is not a built-in car, keeping " + CARS[c.voice].name);
    }
    std::string fam = upper(r.str("class_family", c.family));
    std::string blurb = r.str("blurb", "A plugin car from " + (pi.name.empty() ? pi.id : pi.name) + ".");
    if (blurb.size() > 60) { pi.warnings.push_back(r.where() + ": blurb is cut to 60 characters"); blurb = blurb.substr(0, 60); }
    r.unknownKeys();
    if (r.bad) { pi.errors.push_back(r.where() + ": car skipped, " + r.why); return; }
    c.name = keep(name);
    c.blurb = keep(blurb);
    c.family = keep(fam.substr(0, 8));
    CARS.push_back(c);
    pi.cars++;
}

// ------------------------------------------------------------------ [track]
// The moves are one letter per road tile: N, E, S or W. The loop has to come back to where it
// started, may not cross itself, and must start and end on a straight (the finish line sits on tile 0).
static std::string checkMoves(const std::string &m) {
    if (m.size() < 16) return "the moves are too short (at least 16 tiles)";
    if (m.size() > 120) return "the moves are too long (at most 120 tiles)";
    std::set<std::pair<int, int>> seen;
    int x = 0, z = 0;
    for (size_t i = 0; i < m.size(); i++) {
        char c = m[i];
        if (c != 'N' && c != 'E' && c != 'S' && c != 'W') return std::string("move ") + std::to_string(i + 1) + " is '" + c + "', use only N E S W";
        if (!seen.insert({x, z}).second) return "the road crosses itself at tile " + std::to_string(i + 1);
        if (i > 0) {
            char p = m[i - 1];
            if ((p == 'N' && c == 'S') || (p == 'S' && c == 'N') || (p == 'E' && c == 'W') || (p == 'W' && c == 'E'))
                return "move " + std::to_string(i + 1) + " turns straight back";
        }
        x += c == 'E' ? 1 : c == 'W' ? -1 : 0;
        z += c == 'N' ? 1 : c == 'S' ? -1 : 0;
    }
    if (x != 0 || z != 0) return "the loop does not come back to the start (it ends " + std::to_string(x) + " east, " + std::to_string(z) + " north of it)";
    if (m.front() != m.back()) return "the first and last moves must be the same letter, so the start line is on a straight";
    return "";
}

static void addTrack(const Section &s, PluginInfo &pi) {
    Reader r(s, pi);
    std::string name = upper(r.str("name"));
    if (name.empty()) r.fail("needs a name");
    else if (name.size() > 20) r.fail("name \"" + name + "\" is longer than 20 letters");
    else if (trackNameTaken(name)) r.fail("a track called " + name + " already exists");
    if (numTracks() >= MAX_TRACKS) r.fail("the game already has " + std::to_string(MAX_TRACKS) + " tracks");
    std::string moves = upper(r.str("moves"));
    moves.erase(std::remove_if(moves.begin(), moves.end(), [](char c) { return c == ' ' || c == ','; }), moves.end());
    std::string bad = checkMoves(moves);
    if (!bad.empty()) r.fail(bad);
    TrackDef d{};
    d.sx = 0; d.sz = 0;
    d.seed = (unsigned)r.num("scenery_seed", 1, 0, 1e6f);
    d.theme = r.pick("theme", THEME_NAMES, 0);
    d.grip = r.num("grip", 1.0f, 0.6f, 1.1f);
    d.traffic = (int)r.num("traffic", 1, 0, 2);
    std::string blurb = r.str("blurb", "A plugin track from " + (pi.name.empty() ? pi.id : pi.name) + ".");
    std::string cond = upper(r.str("conditions", THEME_NAMES[d.theme]));
    if (blurb.size() > 70) { pi.warnings.push_back(r.where() + ": blurb is cut to 70 characters"); blurb = blurb.substr(0, 70); }
    r.unknownKeys();
    if (r.bad) { pi.errors.push_back(r.where() + ": track skipped, " + r.why); return; }
    d.name = keep(name);
    d.blurb = keep(blurb);
    d.conditions = keep(cond.substr(0, 24));
    d.moves = keep(moves);
    TRACKS.push_back(d);
    pi.tracks++;
}

// ------------------------------------------------------------------ [difficulty]
static void addDifficulty(const Section &s, PluginInfo &pi) {
    Reader r(s, pi);
    std::string name = upper(r.str("name"));
    if (name.empty()) r.fail("needs a name");
    else if (name.size() > 20) r.fail("name \"" + name + "\" is longer than 20 letters");
    for (auto &d : DIFFS) if (upper(d.name) == name) r.fail("a difficulty called " + name + " already exists");
    if (numDiffs() >= 16) r.fail("the game already has 16 difficulty levels");
    DiffInfo d = DIFFS[DIFF_DEFAULT];
    std::string desc = r.str("description", "A plugin difficulty level.");
    if (desc.size() > 90) { pi.warnings.push_back(r.where() + ": description is cut to 90 characters"); desc = desc.substr(0, 90); }
    d.col = {(unsigned char)r.num("color_r", 200, 0, 255), (unsigned char)r.num("color_g", 200, 0, 255), (unsigned char)r.num("color_b", 200, 0, 255), 255};
    d.skillAdd = r.num("rival_skill", d.skillAdd, -0.5f, 0.5f);
    d.trafficAdd = (int)lroundf(r.num("extra_traffic", (float)d.trafficAdd, -6, 10));
    d.yield = r.num("traffic_gives_way", d.yield, 0, 1);
    d.heatMul = r.num("police_heat", d.heatMul, 0.2f, 3);
    d.spotSpeed = r.num("chase_speed", d.spotSpeed, 10, 45);
    d.bustTime = r.num("bust_time", d.bustTime, 0.5f, 10);
    d.evadeTime = r.num("escape_time", d.evadeTime, 1, 15);
    d.leadersWait = r.num("leaders_wait", d.leadersWait ? 1.f : 0.f, 0, 1) > 0.5f;
    r.unknownKeys();
    if (r.bad) { pi.errors.push_back(r.where() + ": difficulty skipped, " + r.why); return; }
    d.name = keep(name);
    d.desc = keep(desc);
    DIFFS.push_back(d);
    pi.diffs++;
}

// ------------------------------------------------------------------ [rivals]
static void setRivals(const Section &s, PluginInfo &pi) {
    Reader r(s, pi);
    std::vector<std::string> names;
    std::stringstream ss(r.str("names"));
    std::string n;
    while (std::getline(ss, n, ',')) {
        n = upper(trim(n));
        if (n.empty()) continue;
        if (n.size() > 10) { pi.warnings.push_back(r.where() + ": rival name " + n + " is cut to 10 letters"); n = n.substr(0, 10); }
        names.push_back(n);
    }
    if (names.size() < 5) r.fail("needs at least 5 names, separated by commas");
    r.unknownKeys();
    if (r.bad) { pi.errors.push_back(r.where() + ": rival names skipped, " + r.why); return; }
    RIVAL_NAMES = names;
    pi.rivals = (int)names.size();
}

// ------------------------------------------------------------------ loading
static std::set<std::string> readOff(const std::string &file) {
    std::set<std::string> off;
    std::ifstream f(file);
    std::string l;
    while (std::getline(f, l)) if (!trim(l).empty()) off.insert(trim(l));
    return off;
}

static void loadOne(PluginInfo &pi) {
    std::vector<std::string> errs;
    std::vector<Section> all;
    if (FILE *f = fopen((pi.dir + "plugin.txt").c_str(), "r")) fclose(f);
    else { pi.errors.push_back("plugin.txt is missing, so the folder was skipped"); return; }
    // plugin.txt first, then any other .txt files in the folder in alphabetical order
    std::vector<std::string> files = {"plugin.txt"};
    for (auto &n : listDir(pi.dir))
        if (n != "plugin.txt" && n.size() > 4 && lower(n.substr(n.size() - 4)) == ".txt" && lower(n) != "readme.txt") files.push_back(n);
    for (auto &fn : files) {
        auto secs = parseFile(pi.dir + fn, fn, pi.errors);
        all.insert(all.end(), secs.begin(), secs.end());
    }
    bool header = false;
    for (auto &s : all) {
        if (s.kind != "plugin") continue;
        if (s.file != "plugin.txt") { pi.warnings.push_back(s.file + ": [plugin] belongs in plugin.txt, ignored"); continue; }
        Reader r(s, pi);
        pi.name = r.str("name", pi.id).substr(0, 32);
        pi.author = r.str("author", "unknown").substr(0, 32);
        pi.version = r.str("version", "1.0").substr(0, 12);
        pi.description = r.str("description").substr(0, 200);
        pi.game = r.str("game_version");
        r.unknownKeys();
        header = true;
    }
    if (!header) pi.name = pi.id;
    pi.loaded = true;
    if (!pi.enabled) return;
    for (auto &s : all) {
        if (s.kind == "plugin") continue;
        else if (s.kind == "car") addCar(s, pi);
        else if (s.kind == "track") addTrack(s, pi);
        else if (s.kind == "difficulty") addDifficulty(s, pi);
        else if (s.kind == "rivals") setRivals(s, pi);
        else pi.errors.push_back(s.file + " line " + std::to_string(s.line) + ": unknown section [" + s.kind + "], use [car], [track], [difficulty] or [rivals]");
    }
}

void loadPlugins(const std::vector<std::string> &dirs, const std::string &offFile) {
    gDirs = dirs;
    gOffFile = offFile;
    auto off = offFile.empty() ? std::set<std::string>() : readOff(offFile);
    std::set<std::string> seenIds;
    for (auto &d : dirs) {
        if (!isDir(d)) continue;
        for (auto &n : listDir(d)) {
            std::string path = d + n + "/";
            if (!isDir(path) || seenIds.count(n)) continue;
            seenIds.insert(n);
            PluginInfo pi;
            pi.id = n;
            pi.dir = path;
            pi.enabled = !off.count(n);
            loadOne(pi);
            gPlugins.push_back(pi);
        }
    }
}

void setPluginEnabled(const std::string &id, bool on) {
    for (auto &p : gPlugins) if (p.id == id) p.enabled = on;
    if (gOffFile.empty()) return;
    std::ofstream f(gOffFile);
    for (auto &p : gPlugins) if (!p.enabled) f << p.id << "\n";
}

int printPluginReport() {
    int errors = 0;
    printf("plugin folders:");
    for (auto &d : gDirs) printf(" %s%s", d.c_str(), isDir(d) ? "" : " (missing)");
    printf("\n");
    if (gPlugins.empty()) printf("no plugins found\n");
    for (auto &p : gPlugins) {
        printf("%s %s (%s) v%s by %s: %d cars, %d tracks, %d difficulty levels, %d rival names\n", p.enabled ? "[on] " : "[off]", p.name.c_str(),
               p.id.c_str(), p.version.c_str(), p.author.c_str(), p.cars, p.tracks, p.diffs, p.rivals);
        for (auto &e : p.errors) printf("   ERROR %s\n", e.c_str());
        for (auto &w : p.warnings) printf("   warning %s\n", w.c_str());
        errors += (int)p.errors.size();
    }
    printf("totals: %d cars, %d tracks, %d difficulty levels\n", numCars(), numTracks(), numDiffs());
    return errors;
}
