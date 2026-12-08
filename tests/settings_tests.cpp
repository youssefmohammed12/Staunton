// Staunton - settings_tests.cpp (v1.91: musictrack persistence coverage)
//
// The audio suite asserts the switch moves settings.musicTrack
// in memory; this target asserts the choice survives the actual
// file: SaveSettings writes it, LoadSettings reads it back,
// older files without the key keep the default, and out-of-range
// values clamp to the track table. LoadSettings is the v1.82
// phase-1 loader - parse and validate only, no GL - so it can
// run headless against a scratch directory.
//
// It links the whole game with the game's own main renamed out
// of the way (main.cpp is the settings code's home). It is
// deliberately NOT a unit in Staunton.cbp. Build and run by hand:
//
//   Linux:  g++ -O2 -std=c++17 -Dmain=StauntonGameMain -c main.cpp -o st_main.o
//           g++ -O2 -std=c++17 -I. tests/settings_tests.cpp ui.cpp ui_text.cpp engine.cpp
//               audio.cpp rich.cpp render.cpp scenes.cpp st_main.o
//               -o settings_tests -lGL -lglut -lm && ./settings_tests
//   MinGW:  same shape, with -lfreeglut -lopengl32 -lglu32
//
// Exit code is the number of failed checks (0 = all pass).
#include "Staunton.h"
#include <cstdio>
#include <string>
#include <filesystem>

static int g_checks = 0, g_failures = 0;
static void Check(bool ok, const char* name) {
    g_checks++;
    if (!ok) { g_failures++; printf("FAIL: %s\n", name); }
}
static std::string ReadFile(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return "";
    std::string out;
    char buf[512];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n);
    fclose(f);
    return out;
}
static void WriteFile(const char* path, const char* text) {
    FILE* f = fopen(path, "wb");
    fputs(text, f);
    fclose(f);
}

int main(int, char**) { // Staunton.h declares the game's main with this signature
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::remove_all("settings_test_scratch", ec);
    fs::create_directories("settings_test_scratch");
    fs::current_path("settings_test_scratch");

    // round-trip: a chosen track survives save -> reset -> load
    settings = Settings();
    settings.musicTrack = 3;
    settings.musicVol = 42;
    Check(SaveSettings(), "persist: save succeeds");
    Check(ReadFile("settings.txt").find("musictrack=3") != std::string::npos, "persist: the file carries musictrack=3");
    settings = Settings();
    LoadSettings();
    Check(settings.musicTrack == 3, "persist: round-trip restores the track");
    Check(settings.musicVol == 42, "persist: round-trip restores the volume");

    // a legacy file (written before v1.91) has no musictrack key:
    // the struct default stands, and the keys it does have load
    WriteFile("settings.txt", "music=37\nsfx=25\n");
    settings = Settings();
    LoadSettings();
    Check(settings.musicTrack == 0, "persist: legacy file leaves the default track");
    Check(settings.musicVol == 37, "persist: legacy keys still load");

    // out-of-range values clamp to the track table at load
    WriteFile("settings.txt", "musictrack=99\n");
    settings = Settings();
    LoadSettings();
    Check(settings.musicTrack == MusicTrackCount() - 1, "persist: too-large track clamps to the last");
    WriteFile("settings.txt", "musictrack=-2\n");
    settings = Settings();
    LoadSettings();
    Check(settings.musicTrack == 0, "persist: negative track clamps to the first");

    // no file at all (first run): defaults stand
    fs::remove("settings.txt", ec);
    settings = Settings();
    LoadSettings();
    Check(settings.musicTrack == 0, "persist: absent file leaves the defaults");

    // auto-play: on by default, persists, and a legacy file
    // without the key keeps the default
    settings = Settings();
    Check(settings.musicAuto, "persist: auto-play defaults to on");
    settings.musicAuto = false;
    Check(SaveSettings(), "persist: save with auto-play off succeeds");
    Check(ReadFile("settings.txt").find("musicauto=0") != std::string::npos, "persist: the file carries musicauto=0");
    settings = Settings();
    LoadSettings();
    Check(!settings.musicAuto, "persist: round-trip restores auto-play off");
    WriteFile("settings.txt", "music=37\n");
    settings = Settings();
    LoadSettings();
    Check(settings.musicAuto, "persist: legacy file leaves auto-play on");

    printf("----\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures;
}
