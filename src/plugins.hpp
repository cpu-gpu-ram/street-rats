// Plugins: folders of plain text files that add cars, tracks, difficulty levels and rival names.
// The file format is described in docs/MODDING.md. A bad file never stops the game: the section is
// skipped and the reason is shown on the Plugins screen and by --check-plugins.
#pragma once
#include <string>
#include <vector>

struct PluginInfo {
    std::string id;           // the folder name
    std::string dir;          // full path, ends in '/'
    std::string name, author, version, description, game;
    bool enabled = true;      // false: switched off on the Plugins screen
    bool loaded = false;      // true when at least its plugin.txt was read
    int cars = 0, tracks = 0, diffs = 0, rivals = 0;
    std::vector<std::string> errors;    // sections that were skipped, and why
    std::vector<std::string> warnings;  // values that were clamped or keys that were ignored
};

// Reads every plugin folder in these directories (each ends in '/'), in alphabetical order, and adds
// what they define to CARS, TRACKS, DIFFS and RIVAL_NAMES. offFile lists the plugins switched off,
// one folder name per line. Call once, before the settings are loaded.
void loadPlugins(const std::vector<std::string> &dirs, const std::string &offFile);

std::vector<PluginInfo> &plugins();
const std::vector<std::string> &pluginDirs();   // where the game looked, for the Plugins screen
void setPluginEnabled(const std::string &id, bool on);  // saves offFile; takes effect on the next start

// Prints what was loaded, with every error and warning. Returns the number of errors.
int printPluginReport();
