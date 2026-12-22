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
#include <cstring>
#include <vector>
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

    // ---- Batch 2A ----
    auto resetAll=[&](){ settings=Settings(); PawnStateRef()=PawnState(); };
    // L9 parser + D6 preservation + duplicate last-wins + overflow
    WriteFile("settings.txt","\xEF\xBB\xBF music = 44\nmusic=55\n# keep me\nfuturekey=hello\nscene=999999999999999999999\n");
    resetAll(); LoadSettings();
    Check(settings.musicVol==55,"2A L9 BOM/spacing/duplicate last-wins");
    Check(settings.scene==3,"2A L9 overflow clamps safely");
    Check(SaveSettings(),"2A D6 save with preserved lines");
    { std::string f=ReadFile("settings.txt"); Check(f.find("# keep me")!=std::string::npos&&f.find("futurekey=hello")!=std::string::npos,"2A D6 unknown/comment preserved"); }
    // merge-on-save (22 Dec 2026): a key we changed wins, a key
    // only the other instance changed is kept, unknown lines
    // follow the disk. (Replaces the 2A D6 snapshot-wins rule.)
    WriteFile("settings.txt","music=10\nexternal=1\n"); resetAll(); LoadSettings();
    WriteFile("settings.txt","music=99\nexternal=2\n"); settings.musicVol=20; SaveSettings();
    { std::string f=ReadFile("settings.txt"); Check(f.find("music=20")!=std::string::npos&&f.find("external=2")!=std::string::npos&&f.find("external=1")==std::string::npos,"merge: our changed key wins, unknown line follows disk"); }
    // two-instance simulation: A loads, B saves sfx+pawnbeat+
    // unknown, A changes music and saves - all three survive
    WriteFile("settings.txt","music=10\nsfx=30\npawnfmt=3\npawnbeat=5\nguideacc=0\n"); resetAll(); LoadSettings();
    WriteFile("settings.txt","music=10\nsfx=77\npawnfmt=3\npawnbeat=9\nguideacc=0\nfuturekey=kept\n");
    settings.musicVol=44; SaveSettings();
    { std::string f=ReadFile("settings.txt");
      Check(f.find("music=44")!=std::string::npos&&f.find("sfx=77")!=std::string::npos,"merge: disjoint changes both survive");
      Check(f.find("pawnbeat=9")!=std::string::npos&&f.find("futurekey=kept")!=std::string::npos,"merge: pawn progress + unknown key from other instance kept");
      { size_t guide=f.find("guideacc=");
        Check(guide!=std::string::npos&&f.rfind("guideacc=")==guide&&guide>f.find("futurekey=kept"),"merge: guideacc exists exactly once and remains last"); } }
    // repeated-save regression (ChatGPT HOLD 22 Dec): A preserved
    // B's sfx=77 above while A's live sfxVol stayed 30. A second,
    // unrelated A save must NOT overwrite B's value - the baseline
    // tracks A's serialized values, not the merged file. A
    // deliberate later A edit to that key still wins.
    settings.musicVol=45; SaveSettings();
    { std::string f=ReadFile("settings.txt");
      Check(f.find("music=45")!=std::string::npos&&f.find("sfx=77")!=std::string::npos&&f.find("pawnbeat=9")!=std::string::npos,"merge: second unrelated save keeps preserved values"); }
    settings.sfxVol=51; SaveSettings();
    { std::string f=ReadFile("settings.txt");
      Check(f.find("sfx=51")!=std::string::npos&&f.find("sfx=77")==std::string::npos,"merge: deliberate later edit to preserved key wins"); }
    // same-key conflict: last saver wins that key
    WriteFile("settings.txt","music=10\n"); resetAll(); LoadSettings();
    WriteFile("settings.txt","music=88\n"); settings.musicVol=33; SaveSettings();
    Check(ReadFile("settings.txt").find("music=33")!=std::string::npos,"merge: same-key conflict, last saver wins");
    // untouched-by-us key the other instance added (absent at load)
    WriteFile("settings.txt","music=10\n"); resetAll(); LoadSettings();
    { std::string b=ReadFile("settings.txt"); }
    WriteFile("settings.txt","music=10\nmusictrack=2\n"); settings.sfxVol=41; SaveSettings();
    { std::string f=ReadFile("settings.txt"); Check(f.find("musictrack=2")!=std::string::npos&&f.find("sfx=41")!=std::string::npos,"merge: key added by other instance kept over our default"); }
    // corrupt disk mid-merge: garbage + oversize never fail the
    // save and never lose our values; file rewrites bounded
    WriteFile("settings.txt","music=10\nsfx=30\n"); resetAll(); LoadSettings();
    { std::string junk="\x01\x02 not settings at all\n"; junk+=std::string(70000,'x'); junk+="\n";
      WriteFile("settings.txt",junk.c_str()); settings.musicVol=55;
      Check(SaveSettings(),"merge: corrupt/oversize disk does not fail save");
      std::string f=ReadFile("settings.txt");
      Check(f.find("music=55")!=std::string::npos&&f.size()<65536,"merge: our values stand, rewrite bounded"); }
    // formatting is not a change: disk reformats, we change sfx
    WriteFile("settings.txt","music=10\nsfx=30\n"); resetAll(); LoadSettings();
    WriteFile("settings.txt","music = 10\nsfx=66\n"); settings.sfxVol=31; SaveSettings();
    { std::string f=ReadFile("settings.txt"); Check(f.find("sfx=31")!=std::string::npos,"merge: reformat alone does not steal a key"); }
    // first-run concurrency (ChatGPT HOLD delta-1, 22 Dec
    // 2026): two instances launched before settings.txt
    // exists both load defaults. A changes music and saves
    // (creating the file); B, still on its defaults baseline,
    // changes sfx and saves - A's music must survive, and
    // vice versa in the opposite save order. Simulated in
    // one process: B's baseline is the one captured by the
    // absent-file LoadSettings; A's save is the file landing
    // on disk between B's load and B's save.
    fs::remove("settings.txt",ec); resetAll(); LoadSettings(); // B: first run, defaults
    WriteFile("settings.txt","music=61\nsfx=30\n");              // A saved first
    settings.sfxVol=72; SaveSettings();                          // B saves second
    { std::string f=ReadFile("settings.txt");
      Check(f.find("music=61")!=std::string::npos&&f.find("sfx=72")!=std::string::npos,
            "merge first-run: disjoint changes both survive (A music, B sfx)"); }
    fs::remove("settings.txt",ec); resetAll(); LoadSettings(); // A: first run, defaults
    WriteFile("settings.txt","music=35\nsfx=72\n");              // B saved first
    settings.musicVol=61; SaveSettings();                        // A saves second
    { std::string f=ReadFile("settings.txt");
      Check(f.find("music=61")!=std::string::npos&&f.find("sfx=72")!=std::string::npos,
            "merge first-run: opposite save order, both survive"); }
    // first-run same-key: B deliberately edits the key A
    // created the file with - B's edit wins that key; a key
    // B never touched keeps A's value.
    fs::remove("settings.txt",ec); resetAll(); LoadSettings();
    WriteFile("settings.txt","music=61\nsfx=66\n");
    settings.musicVol=48; SaveSettings();
    { std::string f=ReadFile("settings.txt");
      Check(f.find("music=48")!=std::string::npos&&f.find("sfx=66")!=std::string::npos,
            "merge first-run: deliberate same-key edit wins, untouched key preserved"); }
    // first-run untouched save (the CompleteSettingsLoad
    // shape: preset keys differ from baseline, the rest do
    // not): A's values survive a save that changed only
    // unrelated keys.
    fs::remove("settings.txt",ec); resetAll(); LoadSettings();
    WriteFile("settings.txt","music=61\nsfx=66\n");
    settings.quality=0; SaveSettings();
    { std::string f=ReadFile("settings.txt");
      Check(f.find("music=61")!=std::string::npos&&f.find("sfx=66")!=std::string::npos&&f.find("quality=0")!=std::string::npos,
            "merge first-run: unrelated save preserves other instance's values"); }
    // overlong smuggle + confmon reject whole
    { std::string big="music=33"; big+=std::string(9000,'x'); big+="\nscene=2\nconfmon="; big+=std::string(600,'m'); big+="\n";
      WriteFile("settings.txt",big.c_str()); resetAll(); LoadSettings();
      Check(settings.musicVol==35&&settings.scene==2,"2A L9 overlong line rejected whole, next line loads");
      Check(settings.confmon.empty(),"2A L9 overlong confmon rejected not truncated");
      SaveSettings(); Check(ReadFile("settings.txt").find(std::string(600,'m'))==std::string::npos,"2A L9 truncated confmon not written back"); }
    // M7 independent overrides
    resetAll(); settings.scene=2; settings.rich=false; DiagnosticSceneRichOverrideBegin(true,true); settings.scene=1; settings.rich=true; SaveSettings();
    { std::string f=ReadFile("settings.txt"); Check(f.find("scene=2")!=std::string::npos&&f.find("rich=0")!=std::string::npos,"2A M7 diagnostic scene/rich not persisted"); }
    settings.scene=3; SceneOverrideClear(); SaveSettings();
    { std::string f=ReadFile("settings.txt"); Check(f.find("scene=3")!=std::string::npos&&f.find("rich=0")!=std::string::npos,"2A M7 explicit scene clears only scene"); }
    settings.rich=true; RichOverrideClear(); SaveSettings();
    Check(ReadFile("settings.txt").find("rich=1")!=std::string::npos,"2A M7 explicit rich clears rich");
    // L10 benchmatrix/perftiming
    WriteFile("settings.txt","bench=0\nbenchmatrix=1\n"); resetAll(); LoadSettings(); Check(settings.benchmatrix==0,"2A L10 lone benchmatrix cleared at load"); SaveSettings(); Check(ReadFile("settings.txt").find("benchmatrix=0")!=std::string::npos,"2A L10 cleared benchmatrix next save");
    WriteFile("settings.txt","bench=1\nbenchmatrix=1\n"); resetAll(); LoadSettings(); Check(settings.benchmatrix==1,"2A L10 bench+matrix preserved");
    WriteFile("settings.txt","perftiming=1\n"); resetAll(); LoadSettings();
    Check(settings.perftiming==1&&ReadFile("settings.txt").find("perftiming=0")!=std::string::npos,"2A D7 perftiming consumed persisted before run");
    resetAll(); LoadSettings(); Check(settings.perftiming==0,"2A D7 perftiming second launch clean");
    WriteFile("settings.txt","perftiming=1\n"); fs::create_directory(SettingsTmpPath(),ec); resetAll(); LoadSettings();
    Check(settings.perftiming==0&&ReadFile("settings.txt").find("perftiming=1")!=std::string::npos,"2A D7 perftiming save failure no run request intact");
    fs::remove_all(SettingsTmpPath(),ec);
    // L7/L8 recovery + foreign tmp untouched
    fs::remove("settings.txt",ec);
    WriteFile("settings.txt.424242.tmp","music=66\nscene=2\npawnfmt=3\nguideacc=0\n");
    WriteFile("settings.txt.111111.tmp","music=11\nscene=1\npawnfmt=3\n"); // incomplete: guideacc not last
    resetAll(); LoadSettings(); Check(settings.musicVol==66,"2A L7 newest complete tmp recovered, incomplete ignored");
    Check(fs::exists("settings.txt.424242.tmp")&&fs::exists("settings.txt.111111.tmp"),"2A D5 foreign PID tmps not removed");
    WriteFile("settings.txt","music=22\n"); resetAll(); LoadSettings(); Check(settings.musicVol==22,"2A L7 primary settings wins over tmp");
    fs::remove("settings.txt.424242.tmp",ec); fs::remove("settings.txt.111111.tmp",ec);
    // Fix L7 recovery: malformed required tails/fields never complete.
    fs::remove("settings.txt",ec);
    WriteFile("settings.txt.222222.tmp","music=77\nscene=2\npawnfmt=3\nguideacc=\n");
    WriteFile("settings.txt.333333.tmp","music=88\nscene=2\npawnfmt=3\nguideacc=not-a-number\n");
    WriteFile("settings.txt.444444.tmp","music=loud\nscene=2\npawnfmt=3\nguideacc=0\n");
    WriteFile("settings.txt.555555.tmp","music=55\nscene=later\npawnfmt=3\nguideacc=0\n");
    resetAll(); settings.musicVol=33; LoadSettings();
    Check(settings.musicVol!=77&&settings.musicVol!=88&&settings.musicVol!=55,"2A-fix L7 empty/malformed guideacc + malformed music/scene candidates rejected");
    fs::remove("settings.txt.222222.tmp",ec); fs::remove("settings.txt.333333.tmp",ec);
    fs::remove("settings.txt.444444.tmp",ec); fs::remove("settings.txt.555555.tmp",ec);
    // Fix L7 tri-state: published-unconfirmed is published, no rollback.
    WriteFile("replace.tmp","new-state\n"); WriteFile("replace.txt","old-state\n");
    gFileReplaceFailDirSyncForTest=true;
    Check(FileReplaceEx("replace.tmp","replace.txt")==FileReplaceResult::PublishedUnconfirmed
          &&ReadFile("replace.txt")=="new-state\n","2A-fix L7 dir-sync failure after rename = published-unconfirmed, new file stands");
    gFileReplaceFailDirSyncForTest=false;
    Check(FileReplaceEx("missing.tmp","replace.txt")==FileReplaceResult::Failed
          &&ReadFile("replace.txt")=="new-state\n","2A-fix L7 pre-publication failure leaves old target");
    resetAll(); settings.musicVol=61; gFileReplaceFailDirSyncForTest=true;
    Check(SaveSettings()&&PersistenceSaveFailed()&&ReadFile("settings.txt").find("music=61")!=std::string::npos,
          "2A-fix L7 SaveSettings published-unconfirmed: stands + warning, not rollback-failure");
    gFileReplaceFailDirSyncForTest=false;
    { PawnPostPayload pp; pp.choice=PCHOICE_SETTINGS; PawnStatusPost(POST_CHOICE_SAVE_FAILED,pp); }
    Check(SaveSettings()&&!PersistenceSaveFailed()&&PawnStatusView()[0]=='\0',
          "2A-fix L6 direct SaveSettings success clears generic persistence post");
    // pawn transaction keys max + guideacc last
    resetAll(); PawnStateRef().langHome=1; PawnStateRef().qualityOwed=2; PawnStateRef().stats=20261212; PawnStateRef().beat=0x7fffffff; PawnStateRef().guide=1|(6<<2)|0xf800; PawnStateRef().guidegfx=1|(1<<2)|(1<<9)|0xf800; PawnStateRef().covered=0x3ff; PawnStateRef().coveredgfx=0x1f;
    SaveSettings(); { std::string f=ReadFile("settings.txt"); size_t a=f.find("pawnlanghome=1"),b=f.find("pawnqualityowed=2"),c=f.find("guideacc=");
      Check(a<b&&b<c&&f.rfind("guideacc=")==c,"2A D2 transaction keys before guideacc last");
      Check(f.size()<4096,"2A D2 max pawn serialization bounded"); }
    resetAll(); LoadSettings(); Check(PawnStateRef().langHome==1&&PawnStateRef().qualityOwed==2,"2A M9/M10 transaction records round-trip");
    // L14 cursor repairs: guide state1 cursor10 no DONE; gfx cursor7
    WriteFile("settings.txt","pawnfmt=3\npawnguide=41\npawnguidegfx=29\nguideacc=0\n"); resetAll(); LoadSettings();
    Check(((PawnStateRef().guide>>2)&0xf)==10&&(PawnStateRef().guide&(1<<10))&&(PawnStateRef().guide&3)==1,"2A L14 cursor==pastEnd no DONE canonical closing");
    Check(((PawnStateRef().guidegfx>>2)&0xf)==5&&(PawnStateRef().guidegfx&(1<<10)),"2A L14 cursor>pastEnd bounded repair");
    WriteFile("settings.txt","pawnfmt=3\npawnguide=1066\nguideacc=0\n"); resetAll(); LoadSettings(); // state2 cursor10 DONE
    Check(PawnStateRef().guide==1066,"2A L14 exact pastEnd+DONE unchanged");
    // L6 save failure status/standing
    fs::create_directory(SettingsTmpPath(),ec); Check(!SaveSettingsOrStatus()&&PersistenceSaveFailed(),"2A L6 save failure surfaced standing");
    fs::remove_all(SettingsTmpPath(),ec); Check(SaveSettingsOrStatus()&&!PersistenceSaveFailed(),"2A L6 later success clears failure");


    // Batch 2B: pure export helpers (this suite has no GLUT
    // init, so the posting SavePGN/ParsePGN paths are covered in
    // the engine suite; here the canonical serialisation and the
    // TimeControl export form are pinned)
    {
        GameState fenState;
        for (int i = 0; i < 64; i++) fenState.b[i] = 0;
        fenState.b[4] = -KING; fenState.b[60] = KING; fenState.b[63] = ROOK; fenState.b[0] = -ROOK;
        fenState.wt = false; fenState.castling = 1 | 8; fenState.ep = -1; fenState.half = 37;
        Check(SerializeFEN(fenState, 4321) == "r3k3/8/8/8/8/8/8/4K2R b Kq - 37 4321",
              "2B D2 settings: FEN serialisation canonical (Kq order, counters exact)");
        int keepTc = activeTc;
        activeTc = 0;
        Check(BuildPGN().find("[TimeControl \"600+0\"]") != string::npos,
              "2B D7 settings: BuildPGN exports 600+0 for the 10+0 preset");
        activeTc = 5;
        Check(BuildPGN().find("[TimeControl \"-\"]") != string::npos,
              "2B D7 settings: BuildPGN exports - for no clock");
        activeTc = keepTc;
    }

    // ---- AUDITFIX-A: settings file size bound (audit
    // 2026-12-22 Part B finding 5). The loader is in
    // main.cpp (another workstream); the patch spec is
    // /tmp/auditfix-A-settings-spec.md. These checks FAIL
    // until that spec is applied - 9 of the 16, listed in
    // the spec - and must all pass after it. Caps: total
    // 65536 raw bytes, per-line 8192 (existing), preserved
    // 256 lines / 32768 bytes.
    {
        auto padTo = [](std::string& s, size_t target) {
            while (s.size() + 65 <= target)
                s += "#" + std::string(63, 'x') + "\n";
            size_t rem = target - s.size();
            if (rem == 1) s += "\n";
            else if (rem >= 2) s += "#" + std::string(rem - 2, 'x') + "\n";
        };
        // 1. total cap: known key before the flood loads,
        // key after the cap does not, save is bounded.
        { std::string big = "music=44\n";
          for (int i = 0; i < 6000; i++) big += "futurekey=hello\n";
          big += "scene=2\n";
          WriteFile("settings.txt", big.c_str()); resetAll(); LoadSettings();
          Check(settings.musicVol == 44, "AUDITFIX-A bound: key before oversize flood loads");
          Check(settings.scene == 0, "AUDITFIX-A bound: key past total cap ignored");
          SaveSettings();
          Check(ReadFile("settings.txt").size() < 65536, "AUDITFIX-A bound: save after oversize load is bounded"); }
        // 2. boundary: line ending exactly at the cap
        // loads; line straddling it is discarded whole.
        { std::string exact = "music=44\n"; padTo(exact, 65528);
          exact += "scene=2\n";
          Check(exact.size() == 65536, "AUDITFIX-A bound: boundary fixture is exactly cap-sized");
          WriteFile("settings.txt", exact.c_str()); resetAll(); LoadSettings();
          Check(settings.scene == 2, "AUDITFIX-A bound: line ending exactly at cap loads");
          std::string straddle = "music=44\n"; padTo(straddle, 65530);
          straddle += "scene=2\n";
          WriteFile("settings.txt", straddle.c_str()); resetAll(); LoadSettings();
          Check(settings.musicVol == 44 && settings.scene == 0,
                "AUDITFIX-A bound: line straddling cap discarded whole"); }
        // 3. preserved-lines count cap: first 256 kept.
        { std::string many = "music=44\n";
          for (int i = 0; i < 300; i++)
              many += "future" + std::to_string(i) + "=x\n";
          WriteFile("settings.txt", many.c_str()); resetAll(); LoadSettings();
          SaveSettings();
          std::string f = ReadFile("settings.txt");
          Check(f.find("future255=x") != std::string::npos, "AUDITFIX-A bound: 256th preserved line kept");
          Check(f.find("future256=x") == std::string::npos, "AUDITFIX-A bound: 257th preserved line dropped");
          Check(f.find("future299=x") == std::string::npos, "AUDITFIX-A bound: preserved flood tail dropped"); }
        // 4. preserved-bytes cap: 100 lines x 500 bytes;
        // 65 fit in 32768 (65*501=32565), the 66th does not.
        { std::string wide = "music=44\n";
          for (int i = 0; i < 100; i++) {
              std::string tag = "f" + std::string(i < 10 ? "00" : "0") +
                                std::to_string(i) + "=";
              wide += tag + std::string(500 - tag.size(), 'x') + "\n";
          }
          WriteFile("settings.txt", wide.c_str()); resetAll(); LoadSettings();
          SaveSettings();
          std::string f = ReadFile("settings.txt");
          Check(f.find("f064=") != std::string::npos, "AUDITFIX-A bound: preserved line inside byte cap kept");
          Check(f.find("f065=") == std::string::npos, "AUDITFIX-A bound: preserved line past byte cap dropped");
          Check(f.find("f099=") == std::string::npos, "AUDITFIX-A bound: preserved byte flood tail dropped");
          Check(f.size() < 40000, "AUDITFIX-A bound: save bounded by preserved byte cap"); }
        // 5. huge single line pin (passes pre-spec too;
        // post-spec it is also allocation-bounded). 30 KB:
        // overlong, but inside the total cap so the next
        // line is still reachable.
        { std::string huge = "music=33" + std::string(30000, 'x') +
                             "\nscene=2\n";
          WriteFile("settings.txt", huge.c_str()); resetAll(); LoadSettings();
          Check(settings.musicVol == 35, "AUDITFIX-A bound: huge line rejected whole");
          Check(settings.scene == 2, "AUDITFIX-A bound: line after huge line loads"); }
        // 6. oversize recovery candidate is not recovered:
        // completeness must verify within the bound.
        { fs::remove("settings.txt", ec);
          std::string cand = "music=66\nscene=2\npawnfmt=3\n";
          for (int i = 0; i < 6000; i++) cand += "futurekey=hello\n";
          cand += "guideacc=0\n";
          WriteFile("settings.txt.777777.tmp", cand.c_str());
          resetAll(); LoadSettings();
          Check(settings.musicVol == 35, "AUDITFIX-A bound: oversize recovery candidate not recovered");
          fs::remove("settings.txt.777777.tmp", ec); }
    }

    // ---- Audit-fix integration (22 Dec 2026): mapsize clamp
    // + corrupt BMP/OBJ fixtures. This suite links render.cpp
    // (harness recipe: settings = whole game), so the real
    // LoadBmpTexture / ParseObjFast run here. Corrupt BMPs
    // must reject to 0 BEFORE any GL upload (no context in
    // this suite - a rejection that reached GL would be the
    // bug); a valid BMP is therefore not loaded here.
    {
        // mapsize: exact ladder values preserved, corrupt
        // values round DOWN, beyond-ladder falls to default
        const struct { int in, want; } kMap[] = {
            {3000, 2048}, {4096, 4096}, {99999, 2048},
            {700, 512}, {1500, 1024}, {512, 512},
        };
        for (size_t i = 0; i < sizeof(kMap) / sizeof(kMap[0]); i++) {
            WriteFile("settings.txt",
                      ("mapsize=" + std::to_string(kMap[i].in) + "\n").c_str());
            resetAll(); LoadSettings();
            char name[96];
            snprintf(name, sizeof name, "auditfix mapsize: %d -> %d",
                     kMap[i].in, kMap[i].want);
            Check(settings.mapsize == kMap[i].want, name);
        }
    }
    {
        auto writeBmp = [](const char* path, int w, int h, int bpp,
                           int compression, int dataOff, int dibSize,
                           bool badMagic, size_t pixelBytes) {
            unsigned char hdr[54] = {0};
            hdr[0] = badMagic ? 'X' : 'B'; hdr[1] = 'M';
            memcpy(hdr + 10, &dataOff, 4);
            memcpy(hdr + 14, &dibSize, 4);
            memcpy(hdr + 18, &w, 4);
            memcpy(hdr + 22, &h, 4);
            short planes = 1, b = (short)bpp;
            memcpy(hdr + 26, &planes, 2);
            memcpy(hdr + 28, &b, 2);
            memcpy(hdr + 30, &compression, 4);
            FILE* f = fopen(path, "wb");
            fwrite(hdr, 1, 54, f);
            for (size_t i = 0; i < pixelBytes; i++) fputc(0, f);
            fclose(f);
        };
        // the audit case: 54-byte file claiming 16384x16384
        writeBmp("corrupt.bmp", 16384, 16384, 24, 0, 54, 40, false, 0);
        Check(LoadBmpTexture("corrupt.bmp") == 0,
              "auditfix bmp: huge claimed dims in tiny file rejected");
        // within caps but pixels absent: proven by file size
        // before allocating for 4096x4096
        writeBmp("corrupt.bmp", 4096, 4096, 24, 0, 54, 40, false, 0);
        Check(LoadBmpTexture("corrupt.bmp") == 0,
              "auditfix bmp: truncated pixel data rejected pre-allocation");
        writeBmp("corrupt.bmp", 4, 4, 24, 0, 54, 40, true, 64);
        Check(LoadBmpTexture("corrupt.bmp") == 0,
              "auditfix bmp: bad magic rejected");
        writeBmp("corrupt.bmp", 4, 4, 32, 0, 54, 40, false, 64);
        Check(LoadBmpTexture("corrupt.bmp") == 0,
              "auditfix bmp: 32bpp rejected");
        writeBmp("corrupt.bmp", 4, 4, 24, 1, 54, 40, false, 64);
        Check(LoadBmpTexture("corrupt.bmp") == 0,
              "auditfix bmp: compressed rejected");
        writeBmp("corrupt.bmp", 4, 4, 24, 0, 20, 40, false, 64);
        Check(LoadBmpTexture("corrupt.bmp") == 0,
              "auditfix bmp: data offset inside header rejected");
        writeBmp("corrupt.bmp", 4, 4, 24, 0, 54, 12, false, 64);
        Check(LoadBmpTexture("corrupt.bmp") == 0,
              "auditfix bmp: pre-40 DIB rejected");
        writeBmp("corrupt.bmp", 0, 4, 24, 0, 54, 40, false, 64);
        Check(LoadBmpTexture("corrupt.bmp") == 0,
              "auditfix bmp: zero width rejected");
        writeBmp("corrupt.bmp", 4, -2147483647 - 1, 24, 0, 54, 40, false, 64);
        Check(LoadBmpTexture("corrupt.bmp") == 0,
              "auditfix bmp: INT_MIN height rejected");
        WriteFile("corrupt.bmp", "BM tiny");
        Check(LoadBmpTexture("corrupt.bmp") == 0,
              "auditfix bmp: sub-header file rejected");
        Check(LoadBmpTexture("no_such_texture.bmp") == 0,
              "auditfix bmp: absent file is fallback 0");
    }
    {
        std::vector<ObjCorner> corners;
        auto objOk = [&](const char* text) {
            WriteFile("fixture.obj", text);
            corners.clear();
            return ParseObjFast("fixture.obj", corners);
        };
        auto objBad = [&](const char* text) {
            WriteFile("fixture.obj", text);
            corners.assign(1, ObjCorner());
            return !ParseObjFast("fixture.obj", corners) && corners.empty();
        };
        const char* kTri =
            "v 0 0 0\nv 1 0 0\nv 0 1 0\n"
            "vt 0 0\nvt 1 0\nvt 0 1\nvn 0 0 1\n"
            "f 1/1/1 2/2/1 3/3/1\n";
        Check(objOk(kTri) && corners.size() == 3 &&
              corners[1].px == 1.0f && corners[2].py == 1.0f,
              "auditfix obj: valid triangle loads whole");
        Check(objOk("v 0 0 0\nv 1 0 0\nv 0 1 0\nf -3 -2 -1\n") &&
              corners.size() == 3 && corners[0].px == 0.0f,
              "auditfix obj: relative indices resolve");
        Check(objOk("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 3 4\n") &&
              corners.size() == 6,
              "auditfix obj: quad fan-triangulates");
        Check(objOk("v 2 2 2 2\nv 0 0 0\nv 0 1 0\nf 1 2 3\n") &&
              corners[0].px == 1.0f,
              "auditfix obj: homogeneous w divides through");
        Check(objBad("v 1000000 0 0 0.000001\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"),
              "auditfix obj: homogeneous w quotient past bound refused");
        Check(objOk("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3") &&
              corners.size() == 3,
              "auditfix obj: complete final line w/o newline accepted");
        Check(objBad("v nan 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"),
              "auditfix obj: NaN vertex refused, out cleared");
        Check(objBad("v 1e999 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"),
              "auditfix obj: overflowing coordinate refused");
        Check(objBad("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 99\n"),
              "auditfix obj: out-of-range index refused");
        Check(objBad("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 0 1 2\n"),
              "auditfix obj: zero index refused");
        Check(objBad("f 1 2 3\nv 0 0 0\nv 1 0 0\nv 0 1 0\n"),
              "auditfix obj: forward reference refused");
        Check(objBad("v 0 0 0\nv 1 0 0\nv 0 1 0\nf -4 -2 -1\n"),
              "auditfix obj: relative index before start refused");
        Check(objBad("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2"),
              "auditfix obj: truncated final face refused");
        Check(objBad("v 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"),
              "auditfix obj: short vertex line refused");
        Check(objBad("v 0 0 abc\nv 1 0 0\nv 0 1 0\nf 1 2 3\n"),
              "auditfix obj: garbage coordinate refused");
        Check(objBad("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2\n"),
              "auditfix obj: two-corner face refused");
        Check(objBad("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1/ 2 3\n"),
              "auditfix obj: dangling slash refused");
        Check(objBad(""),
              "auditfix obj: empty file refused");
        corners.assign(1, ObjCorner());
        Check(!ParseObjFast("no_such_model.obj", corners) && corners.empty(),
              "auditfix obj: absent file refused, out cleared");
    }

    printf("----\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures;
}
