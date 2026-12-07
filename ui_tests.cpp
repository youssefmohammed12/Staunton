// Staunton v1.91 - shell hit-test checks.
//
// The review's caption-band finding is about classification
// logic inside ui.cpp (MusicControlAt is static there), so this
// target includes ui.cpp and links the rest of the game - the
// same shape as settings_tests.cpp, which links the whole game
// for the persistence entry points. Only layout + hit-test
// code runs: no window is created, nothing is drawn.
//
// The distinction under test: the music control's arrow zones
// live only in the track-name row's band. A click on the
// CAPTION row at the left arrow's X is the auto-play toggle
// zone (3), never the previous-track arrow (0).

#include "Staunton.h"
#include <cstdio>
#include <cstdint>
#include <filesystem>

#include "ui.cpp" // the unit under test (statics included)

static int g_checks = 0, g_failures = 0;
static void Check(bool ok, const char* what) {
    g_checks++;
    if (!ok) { g_failures++; printf("FAIL: %s\n", what); }
}

// The smallest file the music parser accepts (PCM, 22050 Hz,
// mono, 16-bit) - the dispatch checks below start real playback
// on Windows, so the scratch CWD needs a sounds/ folder with
// all five tracks present, like the game's own folder.
static void WriteSilentWav(const char* path) {
    const int samples = 5512; // 0.25 s
    FILE* f = fopen(path, "wb");
    if (!f) return;
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
    fwrite("RIFF", 1, 4, f); u32(36 + samples * 2); fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f); u32(16); u16(1); u16(1); u32(22050); u32(44100); u16(2); u16(16);
    fwrite("data", 1, 4, f); u32((uint32_t)samples * 2);
    for (int i = 0; i < samples; i++) u16(0);
    fclose(f);
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0); // unbuffered: if a check ever crashes the run, the prints up to it survive
    // small text is measured through the GLUT bitmap fallback,
    // which aborts without glutInit (the game inits it at boot)
    glutInit(&argc, argv);
    // The phase-4 uianim audit (ValidateUianimPersistence) round-trips
    // the real loader on a pawn-less test file inside its temp dir.
    // That load's post-parse normalization must never reach the live
    // Pawn state: the record below is exactly the shape the legacy
    // migration rewrites (a Settings guide in progress at its last
    // stop, its covered record standing, a Graphics record standing),
    // and every field must come through the audit untouched. This
    // block must stay the suite's ONLY call to the audit - it runs
    // once per process by design.
    {
        PawnStateRef() = PawnState();
        PawnState& P = PawnStateRef();
        P.consent = 1; P.enabled = 1; P.defer = 1; P.lang = 0;
        P.tour = 3; P.beat = 2053; P.guide = 101; // the Settings guide: state 1, cursor 9, the offer answered
        P.stats = 20261206; P.covered = 731; P.guideacc = 2;
        P.guidegfx = 13; P.coveredgfx = 21; // the Graphics guide: state 1, cursor 3
        PawnState before = P;
        ValidateUianimPersistence();
        const PawnState& A = PawnStateRef();
        Check(A.consent == before.consent && A.enabled == before.enabled && A.defer == before.defer && A.lang == before.lang
           && A.tour == before.tour && A.beat == before.beat && A.resetArmed == before.resetArmed && A.guide == before.guide
           && A.stats == before.stats && A.covered == before.covered && A.guideacc == before.guideacc
           && A.guidegfx == before.guidegfx && A.coveredgfx == before.coveredgfx,
           "phase4 audit: the uianim persistence check leaves the Pawn state exactly as it found it");
        PawnStateRef() = PawnState();
    }
    ShellLayout L = ComputeShellLayout(700, 700, 0);
    float splitY = L.musNameBase - 10 * L.s;      // the band boundary the hit test uses
    float capMidY = (L.musBot + splitY) / 2;      // the middle of the caption row
    float nameY = L.musNameBase;                  // the track name's baseline

    Check(MusicControlAt(L, L.musLeftCx, capMidY) == 3, "hit: caption row at the left arrow's X is the auto toggle, not the arrow");
    Check(MusicControlAt(L, L.musRightCx, capMidY) == 3, "hit: caption row at the right arrow's X is the auto toggle, not the arrow");
    Check(MusicControlAt(L, L.musLeftCx, nameY) == 0, "hit: name row at the left arrow's X is the previous-track arrow");
    Check(MusicControlAt(L, L.musRightCx, nameY) == 1, "hit: name row at the right arrow's X is the next-track arrow");
    Check(MusicControlAt(L, (L.musNameL + L.musNameR) / 2, nameY) == 2, "hit: the track name itself advances");
    Check(MusicControlAt(L, L.musX0 - 5, nameY) == -1, "hit: left of the control is outside");
    Check(MusicControlAt(L, L.musLeftCx, L.musTop + 5) == -1, "hit: above the control is outside");
    Check(MusicControlAt(L, L.musLeftCx, L.musBot - 5) == -1, "hit: below the control is outside");

    // --- the caption ACTION through the real handlers ---
    // Classification alone does not prove the wiring: these
    // drive OnMouse / OnKeyboard themselves. A window makes
    // every GLUT call in the handlers well-formed, and a
    // scratch CWD gives the run a sounds/ folder (real loads
    // on Windows) and a harmless place for the real
    // SaveSettings to write.
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::remove_all("ui_test_scratch", ec);
        fs::create_directories("ui_test_scratch/sounds");
        fs::current_path("ui_test_scratch");
        WriteSilentWav("sounds/music.wav");
        WriteSilentWav("sounds/music2.wav");
        WriteSilentWav("sounds/music3.wav");
        WriteSilentWav("sounds/music4.wav");
        WriteSilentWav("sounds/music5.wav");
    }
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutCreateWindow("ui_tests");
    ui = UI_MENU; menuPage = MenuPage::Main;
    winW = 700; winH = 700;
    settings.musicAuto = true; settings.musicTrack = 0; musicOn = true;
    MusicStart();
#ifdef _WIN32
    Sleep(1250); // past the stream-age guard's window (1000 ms) with margin: the synthetic clock below compresses minutes into milliseconds, and the rotation at the end must find the started stream old enough to release
#endif
    int before = MusicActiveTrack();
    int capX = (int)(L.musLeftCx + 0.5f);
    int capY = 700 - (int)(capMidY + 0.5f); // OnMouse takes top-down y
    OnMouse(GLUT_LEFT_BUTTON, GLUT_DOWN, capX, capY);
    OnMouse(GLUT_LEFT_BUTTON, GLUT_UP, capX, capY);
    Check(!settings.musicAuto && MusicActiveTrack() == before, "dispatch: a caption click toggles auto-play and does not step the track");
    mainMenuSel = MAIN_MUSIC_STOP;
    OnKeyboard('a', 0, 0);
    Check(settings.musicAuto && MusicActiveTrack() == before, "dispatch: A with the music stop focused toggles auto-play");
    mainMenuSel = 0;
    OnKeyboard('a', 0, 0);
    Check(settings.musicAuto, "dispatch: A with another stop focused does nothing");
    menuPage = MenuPage::NewGame; mainMenuSel = MAIN_MUSIC_STOP;
    OnKeyboard('a', 0, 0);
    Check(settings.musicAuto, "dispatch: A on the New Game page does nothing");
    menuPage = MenuPage::Main;
    // The toggle re-arms the rotation, through the real poll:
    // off and on again with no poll in between, then a poll
    // past the old deadline must not fire.
    MusicAutoPoll(5000); // arm -> due 185000
    MusicAutoToggle();   // off (re-arms itself)
    MusicAutoToggle();   // on again (re-arms itself)
    MusicAutoPoll(200000);
    Check(MusicActiveTrack() == before, "dispatch: toggling auto-play re-arms - no late fire past the old deadline");
    MusicAutoPoll(200000 + 180000);
    Check(MusicActiveTrack() == before + 1, "dispatch: a full interval after the toggle fires");
    // The Guider's start marker rings the real New Game band:
    // it resolves on the Main page and nowhere else.
    {
        ui = UI_MENU; menuPage = MenuPage::Main;
        float bx0, by0, bx1, by1;
        Check(MainMenuNewGameBand(bx0, by0, bx1, by1) && bx1 > bx0 && by1 > by0, "marker band: the New Game band resolves on the Main page");
        menuPage = MenuPage::NewGame;
        Check(!MainMenuNewGameBand(bx0, by0, bx1, by1), "marker band: no band on the New Game page itself");
        menuPage = MenuPage::Main;
    }

    AudioShutdown(); // the game shuts its stream down at exit, and so does this test - returning with a stream still playing races the driver's thread against process teardown (an exit crash on Windows taught this)

    printf("----\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures;
}
