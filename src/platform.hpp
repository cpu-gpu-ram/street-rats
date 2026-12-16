// What differs between Linux, Windows and Android: where files live, and the app lifecycle.
#pragma once
#include <string>

bool isAndroid();
std::string platformDataDir();    // writable folder for settings and records, ends in '/'
std::string platformAssetRoot();  // prefix for assetPath()
void platformInit();              // after InitWindow
bool platformInBackground();      // Android: the app lost focus (home button, call...)
void makeDir(const std::string &d);  // create one folder (no error if it exists)
