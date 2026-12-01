// Staunton - pawn_tests.cpp (Pawn the Guider, Phase 1)
// The Pawn's headless suite: consent lifecycle, onboarding flow
// and recovery, the toggle and reset (incl. both save-failure
// paths), duck envelope maths, blip synthesis, the line table,
// and the layout overlap validation against the real shell
// layout. It includes ui.cpp and pawn.cpp (the units under test,
// for their statics) and links the rest of the game with the
// game's own main renamed out of the way - the settings_tests /
// ui_tests shape. It is deliberately NOT a unit in Staunton.cbp.
//
//   Linux:  g++ -O2 -std=c++17 -Dmain=StauntonGameMain -c main.cpp -o st_main.o
//           g++ -O2 -std=c++17 pawn_tests.cpp ui_text.cpp engine.cpp audio.cpp
//               rich.cpp render.cpp scenes.cpp st_main.o -o pawn_tests
//               -lGL -lglut -lm && ./pawn_tests        (needs a display: Xvfb)
//   MinGW:  same shape, with -lfreeglut -lopengl32 -lglu32
//
// Exit code is the number of failed checks (0 = all pass).
#include "Staunton.h"
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string>
#include <filesystem>

#include "ui.cpp"   // the layout + settings-row unit (statics included)
#include "pawn.cpp" // the unit under test (statics included)

static int g_checks = 0, g_failures = 0;
static void Check(bool ok, const char* name) {
    g_checks++;
    if (!ok) { g_failures++; printf("FAIL: %s\n", name); }
}
static void CheckNear(float got, float want, float tol, const char* name) {
    g_checks++;
    if (fabsf(got - want) > tol) { g_failures++; printf("FAIL: %s (got %.3f, want %.3f)\n", name, got, want); }
}

namespace fs = std::filesystem;

// Full runtime + state reset between chapters (the file on disk
// is each chapter's own business).
static void ResetPawnWorld() {
    g_Pawn = PawnState();
    PawnRuntimeClear();
    PawnDialogueStop();
    g_DuckGain = 1.0f; g_DuckPushed = 1.0f; g_DuckPrevMs = -1; g_DeliveryEndMs = -1;
    g_DuckRetryMs = 0; g_BlipDuckStartMs = 0; g_BlipDuckUntilMs = -1;
    g_DuckApply = MusicApplyVolume; g_BlipSubmit = PlaySfxGenerated; // the seams back to the real submissions
    g_WasOnMain = false; g_Visit = 0; g_OffBackPending = false;
    g_ResetConfirmUntilMs = 0; g_BubShownValid = false; g_ChipCount = 0;
    g_LastLineEndMs = -100000; g_LastInputMs = 0; g_MainSinceMs = 0;
    ui = UI_MENU; menuPage = MenuPage::Main;
    settings.uianim = true;
}

// A controllable double for the duck's live-volume application:
// counts its calls and accepts or refuses on the chapter's word.
static int g_ApplyCalls = 0;
static bool g_ApplyOk = true;
static bool TestDuckApply() { g_ApplyCalls++; return g_ApplyOk; }

// A counting blip submission: a re-delivered line would blip
// again, so the no-repeat chapter counts submissions.
static int g_BlipCount = 0;
static bool CountingBlipSubmit(const short*, unsigned long) { g_BlipCount++; return true; }

static void Tick(int nowMs) { PawnTick(nowMs); }
static void TickRange(int from, int to, int step) { for (int t = from; t <= to; t += step) PawnTick(t); }

// Clicks go through the real PawnClickAt, at the real drawn rects.
static void DrawOnce() { PawnDrawPass(); }
static bool ClickBubble() {
    DrawOnce();
    if (!g_BubShownValid) return false;
    return PawnClickAt((g_BubShown[0] + g_BubShown[2]) / 2, (g_BubShown[1] + g_BubShown[3]) / 2);
}
static bool ClickChip(int id) {
    DrawOnce();
    for (int i = 0; i < g_ChipCount; i++)
        if (g_Chips[i].id == id)
            return PawnClickAt((g_Chips[i].x0 + g_Chips[i].x1) / 2, (g_Chips[i].y0 + g_Chips[i].y1) / 2);
    return false;
}
static bool ClickPawn() {
    PawnLayout L = ComputePawnLayout(winW, winH);
    return PawnClickAt((L.cellX0 + L.cellX1) / 2, (L.cellY0 + L.cellY1) / 2);
}
static const char* DlgId() { return g_Dlg.active && g_Dlg.line ? g_Dlg.line->id : ""; }
// two clicks: complete the line, then dismiss it
static void DismissViaClicks() { ClickBubble(); ClickBubble(); }
// dismiss the current flow line, then tick twice: the first tick
// processes the dismissal-advance, the second speaks the next
// step's line - the next step is left with its line up
static void DismissAndAdvance(int t) { DismissViaClicks(); Tick(t); Tick(t + 40); }

static bool FileContains(const char* needle) {
    FILE* f = fopen("settings.txt", "r");
    if (!f) return false;
    char buf[8192];
    size_t n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = 0;
    return strstr(buf, needle) != nullptr;
}

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    glutInit(&argc, argv);
    {
        std::error_code ec;
        fs::remove_all("pawn_test_scratch", ec);
        fs::create_directories("pawn_test_scratch/sounds");
        fs::create_directory_symlink("../fonts", "pawn_test_scratch/fonts", ec);
        if (ec) {
            // no symlink privilege (Windows): copy the two faces
            // instead - the suite must run under the game's real
            // text backend, not the GLUT fallback, or every
            // measured width in it is the wrong font's
            ec.clear();
            fs::create_directories("pawn_test_scratch/fonts");
            fs::copy_file("fonts/Manrope-Regular.ttf", "pawn_test_scratch/fonts/Manrope-Regular.ttf", ec);
            fs::copy_file("fonts/Manrope-SemiBold.ttf", "pawn_test_scratch/fonts/Manrope-SemiBold.ttf", ec);
        }
        fs::current_path("pawn_test_scratch");
    }
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH);
    glutCreateWindow("pawn_tests");
    winW = 700; winH = 700;
    gQuad = gluNewQuadric();
    UITextInit();
    ui = UI_MENU; menuPage = MenuPage::Main;

    // ---------- persistence: defaults, parse, round-trip ----------
    {
        ResetPawnWorld();
        std::error_code ec; fs::remove("settings.txt", ec);
        LoadSettings(); // no file at all: the pawn keys are absent
        Check(g_Pawn.consent == 0 && g_Pawn.enabled == 1 && g_Pawn.defer == 0 && g_Pawn.lang == -1
              && g_Pawn.tour == 0 && g_Pawn.beat == 0 && g_Pawn.resetArmed == 0,
              "persist: a missing file yields the brief's defaults (Unasked, lang unset)");
        // an old file with none of his keys: the loader starts
        // from the initial state (as at process start) and the
        // absent keys simply never overwrite it - the codebase's
        // rule for every setting
        FILE* f = fopen("settings.txt", "w");
        fputs("music=50\nsfx=30\n", f);
        fclose(f);
        g_Pawn = PawnState();
        LoadSettings();
        Check(settings.musicVol == 50 && g_Pawn.consent == 0 && g_Pawn.lang == -1,
              "persist: an old file without pawn keys loads Unasked defaults, other keys intact");
        // parse: recognition + clamps
        Check(PawnSettingsParse("pawnconsent=2") && g_Pawn.consent == 2, "parse: pawnconsent recognised");
        Check(PawnSettingsParse("pawnconsent=9") && g_Pawn.consent == 2, "parse: consent clamps to Declined");
        Check(PawnSettingsParse("pawnlang=7") && g_Pawn.lang == 0, "parse: lang clamps to the one existing locale");
        Check(PawnSettingsParse("pawnlang=-1") && g_Pawn.lang == -1, "parse: lang -1 is representable (unset)");
        Check(!PawnSettingsParse("music=50"), "parse: a foreign key is not his");
        // round-trip through the real checked save
        g_Pawn = PawnState();
        g_Pawn.consent = 1; g_Pawn.enabled = 0; g_Pawn.lang = 0;
        Check(SaveSettings(), "persist: the checked save succeeds in the scratch dir");
        Check(FileContains("pawnconsent=1") && FileContains("pawnenabled=0") && FileContains("pawnlang=0")
              && FileContains("pawndefer=0") && FileContains("pawntour=0") && FileContains("pawnbeat=0")
              && FileContains("pawnreset=0"), "persist: all seven pawn keys are written");
        g_Pawn = PawnState();
        LoadSettings();
        Check(g_Pawn.consent == 1 && g_Pawn.enabled == 0 && g_Pawn.lang == 0, "persist: the round-trip restores the state");
    }

    // ---------- the line table ----------
    {
        bool allResolve = true, allAscii = true;
        for (int i = 0; i < PawnLineCount(); i++) {
            const char* t = PawnLineText(PawnLineIdAt(i));
            if (!t || !t[0]) allResolve = false;
            if (t) for (const unsigned char* p = (const unsigned char*)t; *p; p++) if (*p >= 128) allAscii = false;
        }
        Check(allResolve, "lines: every Phase 1 line ID resolves in the English table");
        Check(allAscii, "lines: every line is ASCII-safe");
        Check(PawnLineText("no_such_line") == nullptr, "lines: a missing line resolves to nullptr, never a crash");
        ResetPawnWorld();
        Check(!PawnSpeak("no_such_line", PRIO_ONBOARD, 1000) && !g_Dlg.active, "lines: speaking a missing line is a no-op");
        // the bubble wrap fits every line, and the chip lines fit with their chips
        bool wrapOk = true, chipFit = true;
        for (int i = 0; i < PawnLineCount(); i++) {
            string out[4];
            int n = PawnWrapLine(PawnLineText(PawnLineIdAt(i)), 700, 700, out);
            if (n > 4) wrapOk = false;
            const char* id = PawnLineIdAt(i);
            if (strcmp(id, "greet_language") == 0 || strcmp(id, "optin_ask") == 0) {
                // the draw's own invariant: however many lines the
                // active backend wraps to, the lowest text line
                // stays clear of the chip row inside the clamped
                // bubble (baselines at top-22s, pitch 16s, chips
                // occupying the bottom 32s)
                PawnLayout L = ComputePawnLayout(700, 700);
                float maxH = L.bubY1 - L.bubY0;
                float hgt = 10 + n * 16 + 32 + 8;
                if (hgt > maxH) hgt = maxH;
                if (n > 0 && hgt - 22 - (n - 1) * 16 - 3 < 32) chipFit = false;
            }
        }
        Check(wrapOk, "lines: every line wraps into the bubble's four lines at 700x700");
        Check(chipFit, "lines: the two chip lines fit the bubble WITH their chips at 700x700");
    }

    // ---------- onboarding: the decline lifecycle ----------
    {
        ResetPawnWorld();
        std::error_code ec; fs::remove("settings.txt", ec);
        Tick(1000);
        Check(PawnFlowStep() == FLOW_GREET && strcmp(DlgId(), "greet_first") == 0, "flow: the first Main visit opens with greet_first");
        Check(PawnPresent(), "flow: he is present while asking");
        DismissAndAdvance(1100);
        Check(PawnFlowStep() == FLOW_LANGUAGE && PawnChipsVisible() && strcmp(DlgId(), "greet_language") == 0,
              "flow: dismissal advances to the language step, chips up");
        DismissViaClicks(); Tick(1200);
        Check(PawnFlowStep() == FLOW_LANGUAGE && g_Pawn.lang == -1, "flow: dismissing the language line is not a pick");
        Check(ClickChip(1), "flow: the greyed Arabic chip consumes its click");
        Check(PawnFlowStep() == FLOW_LANGUAGE && g_Pawn.lang == -1, "flow: Arabic is a promise, not a pick (still unset)");
        Check(ClickChip(0), "flow: the English chip is clickable");
        Check(g_Pawn.lang == 0 && PawnFlowStep() == FLOW_AFTER_PICK, "flow: English stores lang 0 and advances");
        Check(FileContains("pawnlang=0"), "flow: the language pick is persisted at the answer");
        Tick(1300); // greet_after_pick speaks
        DismissAndAdvance(1400);
        Check(PawnFlowStep() == FLOW_NAME_JOKE && strcmp(DlgId(), "greet_name_joke") == 0, "flow: after_pick dismisses into the name joke");
        DismissAndAdvance(1500);
        Check(PawnFlowStep() == FLOW_OPTIN && strcmp(DlgId(), "optin_ask") == 0, "flow: the name joke dismisses into the opt-in ask");
        DismissViaClicks(); Tick(1600);
        Check(PawnFlowStep() == FLOW_OPTIN && g_Pawn.consent == 0, "flow: dismissing optin_ask is NOT an answer (still Unasked, chips live)");
        Check(PawnChipsVisible(), "flow: the Yes/No chips stay independently available");
        Check(ClickChip(3), "flow: the No chip is clickable");
        Tick(1700); // optin_no speaks
        Check(g_Pawn.consent == 2 && PawnFlowStep() == FLOW_NO && strcmp(DlgId(), "optin_no") == 0,
              "flow: No saves Declined and optin_no is the final line");
        Check(PawnPresent(), "flow: he stays until optin_no has been delivered");
        DismissViaClicks(); Tick(1800);
        Check(PawnFlowStep() == FLOW_NONE && !PawnPresent(), "flow: after optin_no he is gone - permanently");
        TickRange(2000, 60000, 1000);
        Check(!g_Dlg.active && PawnDuckGain() == 1.0f, "flow: a declined pawn never speaks or ducks again");
        PawnSettingsRowAdjust(6, 1); // an enable attempt after Declined
        Check(g_Pawn.consent == 2 && !PawnPresent() && !PawnSettingsRowAdjustable(6),
              "flow: an enable attempt after Declined changes nothing (toggle locked)");
    }

    // ---------- onboarding: accept, tour honesty, toggle, off_back ----------
    {
        ResetPawnWorld();
        Check(PawnRequestReset() == PAWN_RESET_DONE, "reset: arm + consume succeeds on a healthy save");
        Check(g_Pawn.consent == 0 && g_Pawn.lang == -1 && g_Pawn.resetArmed == 0, "reset: state is back to initial, flag consumed");
        Tick(1000);
        Check(PawnFlowStep() == FLOW_GREET, "reset: onboarding resumes at the next safe Main-menu visit");
        DismissAndAdvance(1100);
        ClickChip(0); Tick(1200); // greet_after_pick speaks
        DismissAndAdvance(1300);
        DismissAndAdvance(1400);
        Check(PawnFlowStep() == FLOW_OPTIN, "accept: the flow reaches the opt-in");
        Check(ClickChip(2), "accept: the Yes chip is clickable");
        Tick(1500); // optin_yes speaks
        Check(g_Pawn.consent == 1 && PawnFlowStep() == FLOW_YES && strcmp(DlgId(), "optin_yes") == 0, "accept: Yes saves Accepted");
        Check(g_Pawn.tour == 0, "tour: acceptance does not mark the tour In Progress");
        DismissAndAdvance(1600);
        Check(PawnFlowStep() == FLOW_TOUR && strcmp(DlgId(), "tour_coming") == 0, "accept: the tour-coming line follows");
        Check(g_Pawn.tour == 0 && g_Pawn.defer == 0, "tour: still Not started, defer still pending (Phase 2's question)");
        DismissViaClicks(); Tick(1700);
        Check(PawnFlowStep() == FLOW_NONE && PawnPresent() && g_Pawn.tour == 0, "accept: normal presence after onboarding");
        // toggle lifecycle
        PawnSettingsRowAdjust(6, 1);
        Check(g_Pawn.enabled == 0 && !PawnPresent(), "toggle: off is immediate total disappearance");
        TickRange(2000, 5000, 100);
        Check(!g_Dlg.active, "toggle: while off he never speaks");
        PawnSettingsRowAdjust(6, 1);
        Check(g_Pawn.enabled == 1 && PawnPresent(), "toggle: back on restores presence");
        ui = UI_SETTINGS; Tick(6000); // the re-enable happened in Settings: no line over that screen
        Check(!g_Dlg.active, "toggle: re-enabling never starts an interaction over Settings");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(6100);
        Check(strcmp(DlgId(), "off_back") == 0, "toggle: off_back is delivered at the next safe Main-menu visit");
    }

    // ---------- onboarding recovery: resume at the question ----------
    {
        ResetPawnWorld();
        // a previous session picked English, then closed before answering
        PawnSettingsParse("pawnlang=0");
        Check(g_Pawn.consent == 0 && g_Pawn.lang == 0, "recovery: the fixture state is Unasked with a saved language");
        Tick(1000);
        Check(PawnFlowStep() == FLOW_OPTIN && strcmp(DlgId(), "optin_ask") == 0,
              "recovery: onboarding resumes AT the question, never a replayed greeting");
    }

    // ---------- pokes ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        Tick(1000);
        g_LastPokeMs = -100000;
        Check(ClickPawn() && strcmp(DlgId(), "poke_1") == 0, "poke: the first click speaks poke_1");
        DismissViaClicks();
        g_LastPokeMs = -100000;
        Check(ClickPawn() && strcmp(DlgId(), "poke_2") == 0, "poke: the cycle advances to poke_2");
        DismissViaClicks();
        g_LastPokeMs = -100000;
        Check(ClickPawn() && strcmp(DlgId(), "poke_3") == 0, "poke: the cycle advances to poke_3");
        DismissViaClicks();
        g_LastPokeMs = -100000;
        Check(ClickPawn() && strcmp(DlgId(), "poke_1") == 0, "poke: the cycle wraps");
        // the two-click rule on the pawn himself
        Check(g_Dlg.active && !g_Dlg.complete, "poke: a fresh line starts uncompleted");
        ClickPawn();
        Check(g_Dlg.active && g_Dlg.complete, "two-click: the first click on him completes the line");
        ClickPawn();
        Check(!g_Dlg.active, "two-click: the second click dismisses it");
    }

    // ---------- the long-idle speech reaction ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        Tick(1000); // arrival: the idle clock starts here
        Tick(1000 + 46000);
        Check(strcmp(DlgId(), "menu_idle_long") == 0, "idle: menu_idle_long fires after the long idle");
        PawnCompleteLine(47000); PawnDismissLine(47000);
        Tick(47000 + 46000);
        Check(!g_Dlg.active, "idle: once per visit - it does not fire twice in one visit");
        ui = UI_GAME; Tick(94000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(94100); // a new visit; the cooldown still holds
        Tick(94100 + 46000);
        Check(!g_Dlg.active, "idle: the cooldown outlives the visit change");
        Tick(94100 + 121000);
        Check(strcmp(DlgId(), "menu_idle_long") == 0, "idle: after the cooldown, a new visit may fire it again");
    }

    // ---------- animations off: instant text ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        settings.uianim = false;
        Check(PawnSpeak("poke_1", PRIO_POKE, 5000) && g_Dlg.complete && g_Dlg.revealed == g_Dlg.totalChars,
              "uianim off: the text is instant (and delivery - the duck's window - is already over)");
        settings.uianim = true;
    }

    // ---------- duck envelope maths ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        int savedVol = settings.musicVol;
        settings.musicVol = 80;
        PawnNoteInput(10000);
        Check(PawnSpeak("greet_first", PRIO_ONBOARD, 10000), "duck: the long line starts");
        TickRange(10000, 10160, 10);
        CheckNear(PawnDuckGain(), PAWN_DUCK_DEPTH, 0.02f, "duck: the gain reaches the depth over the down-envelope");
        TickRange(10170, 11000, 10);
        CheckNear(PawnDuckGain(), PAWN_DUCK_DEPTH, 0.02f, "duck: the gain holds at depth while delivery runs");
        PawnCompleteLine(11000); // delivery ends; the bubble may linger - the duck must not
        TickRange(11010, 11240, 10);
        CheckNear(PawnDuckGain(), PAWN_DUCK_DEPTH, 0.02f, "duck: the hold window keeps the depth briefly");
        TickRange(11250, 11750, 10);
        CheckNear(PawnDuckGain(), 1.0f, 0.02f, "duck: the gain releases over the up-envelope after the hold");
        Check(settings.musicVol == 80, "duck: settings.musicVol is never written");
        // interrupt: leaving the Main menu releases smoothly and stops delivery
        PawnDismissLine(11750); // the first line still lingers, completed - under the stricter arbitration an equal-priority line may no longer replace it, so dismiss it first, as a player would
        Check(PawnSpeak("greet_first", PRIO_ONBOARD, 20000), "duck: a second line starts");
        TickRange(20000, 20200, 10);
        CheckNear(PawnDuckGain(), PAWN_DUCK_DEPTH, 0.02f, "duck: ducked again on the new line");
        ui = UI_GAME; Tick(20210);
        Check(!g_Dlg.active, "duck: leaving the Main menu stops the dialogue");
        TickRange(20220, 20750, 10);
        CheckNear(PawnDuckGain(), 1.0f, 0.02f, "duck: menu exit releases the duck smoothly");
        ui = UI_MENU; menuPage = MenuPage::Main;
        settings.musicVol = savedVol;
    }

    // ---------- disabled: total suppression ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 0;
        Check(!PawnPresent(), "disabled: not present");
        Check(!ClickPawn(), "disabled: his cell takes no clicks");
        TickRange(1000, 60000, 1000);
        Check(!g_Dlg.active && PawnDuckGain() == 1.0f, "disabled: no speech, no duck, ever");
    }

    // ---------- reset: failure paths + player settings untouched ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.lang = 0;
        settings.musicVol = 37; settings.sfxVol = 41; settings.musicTrack = 2;
        // (a) the arm save fails: a directory squats on the temp name
        std::error_code ec;
        fs::create_directory("settings.txt.tmp", ec);
        Check(PawnRequestReset() == PAWN_RESET_ARM_FAILED, "reset fail: a failed arm save reports the ARM outcome");
        Check(g_Pawn.consent == 1 && g_Pawn.resetArmed == 0, "reset fail: a failed arm begins no reset (state intact, flag disarmed)");
        fs::remove_all("settings.txt.tmp", ec);
        // (b) armed and persisted, then the clear save fails: the flag stays recoverable
        g_Pawn.resetArmed = 1;
        Check(SaveSettings() && FileContains("pawnreset=1"), "reset fail: the armed flag persists");
        fs::create_directory("settings.txt.tmp", ec);
        Check(!PawnResetConsume(), "reset fail: a failed clear save reports failure");
        Check(g_Pawn.consent == 0 && g_Pawn.lang == -1, "reset fail: the in-memory reset still ran (idempotent)");
        Check(FileContains("pawnreset=1"), "reset fail: the file still holds the armed flag - startup can recover it");
        fs::remove_all("settings.txt.tmp", ec);
        // the startup retry: a fresh load re-reads the file's
        // pre-reset state (the failed save never replaced it),
        // flag still armed - the startup consumer then lands it
        g_Pawn = PawnState();
        LoadSettings();
        Check(g_Pawn.resetArmed == 1 && g_Pawn.consent == 1, "reset fail: the reload restores the armed flag and the pre-reset state");
        PawnResetConsumeAtStartup();
        Check(g_Pawn.consent == 0 && g_Pawn.lang == -1 && g_Pawn.resetArmed == 0, "reset fail: the startup consumption lands the reset");
        Check(FileContains("pawnreset=0"), "reset fail: the cleared flag is verified in the file");
        Check(!PawnResetConsume(), "reset fail: consuming twice is a no-op (idempotent)");
        Check(settings.musicVol == 37 && settings.sfxVol == 41 && settings.musicTrack == 2,
              "reset: the player's own settings are never touched");
        // (c) the same-session hole: after a failed clear save the
        // request stays armed in memory, and an ordinary save made
        // later in the session must not erase it from the file
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.lang = 0; g_Pawn.resetArmed = 1;
        Check(SaveSettings() && FileContains("pawnreset=1"), "reset fail: (c) the armed fixture persists");
        fs::create_directory("settings.txt.tmp", ec);
        Check(!PawnResetConsume(), "reset fail: (c) the clear save fails under obstruction");
        Check(g_Pawn.resetArmed == 1, "reset fail: (c) the request stays armed in memory after the failed clear");
        fs::remove_all("settings.txt.tmp", ec);
        Check(SaveSettings() && FileContains("pawnreset=1"), "reset fail: (c) a later ordinary save does not erase the pending reset");
        Check(PawnResetConsume() && FileContains("pawnreset=0"), "reset fail: (c) the pending reset still lands once saves work again");
        // (d) an arm save that fails while a request is already armed
        // (e.g. left by a recovery) must preserve the armed state
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.resetArmed = 1;
        Check(SaveSettings() && FileContains("pawnreset=1"), "reset fail: (d) the pre-armed fixture persists");
        fs::create_directory("settings.txt.tmp", ec);
        Check(PawnRequestReset() == PAWN_RESET_ARM_FAILED, "reset fail: (d) the failed arm reports the ARM outcome");
        Check(g_Pawn.resetArmed == 1 && g_Pawn.consent == 1, "reset fail: (d) the already-armed request survives the failed arm");
        fs::remove_all("settings.txt.tmp", ec);
    }

    // ---------- blips: synthesis + the submission contract ----------
    {
        static short buf[4096];
        bool shapes = true, decays = true, directions = true;
        for (int mood = 0; mood < 3; mood++) {
            int n = PawnSynthBlip(mood, 0, buf, 4096);
            if (n <= 0 || n > 4096) shapes = false;
            int peak = 0;
            double rmsFirst = 0, rmsLast = 0;
            int crossFirst = 0, crossLast = 0;
            for (int i = 0; i < n; i++) {
                int a = buf[i] < 0 ? -buf[i] : buf[i];
                if (a > peak) peak = a;
                if (i < n / 4) rmsFirst += (double)buf[i] * buf[i];
                if (i >= 3 * n / 4) rmsLast += (double)buf[i] * buf[i];
                if (i > 0 && (buf[i - 1] < 0) != (buf[i] < 0)) {
                    if (i < n / 2) crossFirst++; else crossLast++;
                }
            }
            if (peak < 1000 || peak > 32767) shapes = false;
            if (!(rmsLast < rmsFirst)) decays = false; // the envelope decays
            if (mood == MOOD_SMUG && !(crossLast > crossFirst)) directions = false;   // smug sweeps up
            if (mood == MOOD_WOUNDED && !(crossLast < crossFirst)) directions = false; // wounded sweeps down
        }
        Check(shapes, "blip: every mood synthesises audible, in-range PCM");
        Check(decays, "blip: the envelope decays (attack/decay shape)");
        Check(directions, "blip: smug sweeps up, wounded sweeps down");
        Check(PawnSynthBlip(MOOD_FLAT, 0, buf, 16) == 0, "blip: a too-small buffer is refused, never overrun");
        // the submission path: off Windows waveOut does not
        // exist, so the contract there is silence + safety; on
        // Windows the result is the device's own business - what
        // matters is that it never falls back and never crashes
        int n = PawnSynthBlip(MOOD_FLAT, 0, buf, 4096);
#ifndef _WIN32
        Check(!PlaySfxGenerated(buf, (unsigned long)n), "blip: the generated submission fails silent off Windows (no fallback)");
#else
        (void)PlaySfxGenerated(buf, (unsigned long)n);
#endif
        for (int i = 0; i < 20; i++) PlaySfxGenerated(buf, (unsigned long)n); // pool-exhaustion pressure: no crash, no state corruption
        StopSfxGenerated();
        Check(true, "blip: repeated submission + stop are safe");
        int savedSfx = settings.sfxVol;
        settings.sfxVol = 0;
        Check(!PlaySfxGenerated(buf, (unsigned long)n), "blip: effects volume 0 is silence");
        settings.sfxVol = savedSfx;
    }

    // ---------- Settings rows ----------
    {
        Check(SETTINGS_ROWS == 10, "settings: the page has ten rows");
        Check(SettingsRowLabel(9) == "Back", "settings: Back stays last");
        ResetPawnWorld();
        Check(SettingsRowLabel(6) == "Guider - not set up yet" && !PawnSettingsRowAdjustable(6),
              "settings: Unasked - the Guider row is non-interactive");
        g_Pawn.consent = 2;
        Check(SettingsRowLabel(6) == "Guider - declined" && !PawnSettingsRowAdjustable(6),
              "settings: Declined - the Guider row is locked");
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        Check(SettingsRowLabel(6) == "Guider: On" && PawnSettingsRowAdjustable(6), "settings: Accepted - a normal On/Off row");
        Check(SettingsRowLabel(7) == "Reset the Guider" && !PawnSettingsRowAdjustable(7), "settings: Reset is a momentary action row");
        Check(SettingsRowLabel(8) == "Guider's tour - Coming soon" && !PawnSettingsRowAdjustable(8),
              "settings: the tour row honestly reads Coming soon and is inert");
        Check(strcmp(PawnSettingsRowDesc(6),
              "The Guider. When off, he disappears completely - no comments, no tutorial, no appearances - until you turn him back on. His progress and memory are kept.") == 0,
              "settings: the Guider description is the brief's text (em dashes as the game's ASCII ' - ')");
        string dl[2];
        Check(WrapDescLines(PawnSettingsRowDesc(6), 700, 700, dl) <= 2, "settings: the description fits its two-line help area at 700x700");
        // the reset's quick confirmation, through the row action
        ResetPawnWorld();
        g_Pawn.consent = 1;
        Tick(1000); // g_LastTickMs: the row action's clock
        PawnSettingsRowActivate(7);
        Check(g_Pawn.consent == 1 && menuStatus.find("activate again") != string::npos, "settings: the first activation only asks");
        PawnSettingsRowActivate(7);
        Check(g_Pawn.consent == 0 && g_Pawn.lang == -1, "settings: the second activation runs the reset");
        menuStatus.clear();
    }

    // ---------- checked saves: language / consent / toggle roll back ----------
    {
        ResetPawnWorld();
        std::error_code ec;
        Tick(1000);
        DismissAndAdvance(1100);
        Check(PawnFlowStep() == FLOW_LANGUAGE && PawnChipsVisible(), "savefail: at the language step, chips up");
        fs::create_directory("settings.txt.tmp", ec); // the suite's save-failure seam: the temp name is squatted
        Check(ClickChip(0), "savefail: the English chip still takes its click");
        Check(g_Pawn.lang == -1 && PawnFlowStep() == FLOW_LANGUAGE && PawnChipsVisible(),
              "savefail: a failed language save records nothing and does not advance");
        fs::remove_all("settings.txt.tmp", ec);
        Check(ClickChip(0) && g_Pawn.lang == 0 && PawnFlowStep() == FLOW_AFTER_PICK,
              "savefail: once saves work again, the same chip answers normally");
        Tick(1200); // greet_after_pick speaks
        DismissAndAdvance(1300);
        DismissAndAdvance(1400);
        Check(PawnFlowStep() == FLOW_OPTIN, "savefail: the flow reaches the opt-in");
        fs::create_directory("settings.txt.tmp", ec);
        Check(ClickChip(3), "savefail: the No chip still takes its click");
        Check(g_Pawn.consent == 0 && PawnFlowStep() == FLOW_OPTIN && PawnChipsVisible(),
              "savefail: a failed decline save records neither decline nor acceptance");
        Check(ClickChip(2), "savefail: the Yes chip still takes its click");
        Check(g_Pawn.consent == 0 && PawnFlowStep() == FLOW_OPTIN,
              "savefail: a failed accept save records nothing either");
        fs::remove_all("settings.txt.tmp", ec);
        Check(ClickChip(3) && g_Pawn.consent == 2 && PawnFlowStep() == FLOW_NO,
              "savefail: with saves restored, No declines for real");
        // the toggle: a failed save reverts the value and says so
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        fs::create_directory("settings.txt.tmp", ec);
        PawnSettingsRowAdjust(6, 1);
        Check(g_Pawn.enabled == 1 && menuStatus == "the Guider choice could not be saved",
              "savefail: a failed toggle save reverts the value and reports it on the status line");
        fs::remove_all("settings.txt.tmp", ec);
        PawnSettingsRowAdjust(6, 1);
        Check(g_Pawn.enabled == 0 && menuStatus != "the Guider choice could not be saved",
              "savefail: the next good toggle lands and clears the row's own note");
        menuStatus.clear();
    }

    // ---------- arbitration: strictly-greater priority only ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        Check(PawnSpeak("poke_1", PRIO_POKE, 1000), "prio: a first line speaks");
        Check(!PawnSpeak("menu_idle_long", PRIO_IDLE, 1010), "prio: lower priority cannot interrupt a delivering line");
        Check(!PawnSpeak("poke_2", PRIO_POKE, 1020), "prio: equal priority cannot interrupt a delivering line");
        PawnCompleteLine(1030); // the line is now completed and lingering
        Check(!PawnSpeak("menu_idle_long", PRIO_IDLE, 1040), "prio: lower priority cannot replace a completed line");
        Check(!PawnSpeak("poke_2", PRIO_POKE, 1050), "prio: equal priority cannot replace a completed line");
        Check(PawnSpeak("off_back", PRIO_OFFBACK, 1060) && strcmp(DlgId(), "off_back") == 0,
              "prio: strictly higher priority replaces a completed line");
        Check(!PawnSpeak("poke_1", PRIO_POKE, 1070), "prio: the replacement itself outranks lower priorities while delivering");
        PawnDismissLine(1080);
    }

    // ---------- animations off: the opening blip carries a duck ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        settings.uianim = false;
        // a succeeding submission stands in for the device: off
        // Windows the real one is silence by contract, so the
        // suite supplies the success the duck rule keys on
        g_BlipSubmit = [](const short*, unsigned long) { return true; };
        Check(PawnSpeak("poke_1", PRIO_POKE, 5000) && g_Dlg.complete, "instant duck: the line completes instantly");
        TickRange(5000, 5200, 2);
        Check(PawnDuckGain() <= PAWN_DUCK_DEPTH + 0.02f, "instant duck: the opening blip's window ducks to the depth");
        TickRange(5210, 6000, 10);
        CheckNear(PawnDuckGain(), 1.0f, 0.02f, "instant duck: the gain releases after the blip window plus the hold");
        // a refused submission is silence, and silence ducks nothing
        PawnDismissLine(6000);
        g_BlipSubmit = [](const short*, unsigned long) { return false; };
        Check(PawnSpeak("poke_2", PRIO_POKE, 7000), "instant duck: a second instant line speaks");
        TickRange(7000, 7600, 10);
        Check(PawnDuckGain() == 1.0f, "instant duck: a failed blip submission ducks nothing");
        g_BlipSubmit = PlaySfxGenerated;
        settings.uianim = true;
    }

    // ---------- animations off: the blip duck at real tick cadences ----------
    {
        // One run per cadence: speak an instant line at t=5000,
        // then tick through the step sequence and record the
        // lowest gain seen. The envelope is a function of elapsed
        // time, so EVERY cadence - the real ~16-17 ms loop,
        // irregular frames, and the fine 2 ms cadence of the
        // chapter above - must reach the specified depth inside
        // (or at the end of) the blip's window. The round-1 test
        // used only 2 ms ticks, which masked the cadence bug.
        auto runCadence = [](const int* steps, int nSteps) {
            ResetPawnWorld();
            g_Pawn.consent = 1; g_Pawn.enabled = 1;
            settings.uianim = false;
            g_BlipSubmit = [](const short*, unsigned long) { return true; };
            PawnSpeak("poke_1", PRIO_POKE, 5000);
            float minGain = 1.0f;
            int t = 5000;
            PawnTick(t);
            for (int i = 0; i < nSteps; i++) {
                t += steps[i];
                PawnTick(t);
                if (PawnDuckGain() < minGain) minGain = PawnDuckGain();
            }
            g_BlipSubmit = PlaySfxGenerated;
            settings.uianim = true;
            return minGain;
        };
        const int cad16[] = { 16, 16, 16, 16, 16, 16 };
        float min16 = runCadence(cad16, 6);
        Check(min16 <= PAWN_DUCK_DEPTH + 0.01f, "instant duck cadence: 16 ms ticks reach the depth");
        const int cad17[] = { 17, 17, 17, 17, 17, 17 };
        float min17 = runCadence(cad17, 6);
        Check(min17 <= PAWN_DUCK_DEPTH + 0.01f, "instant duck cadence: 17 ms ticks reach the depth");
        const int cadIrreg[] = { 7, 23, 16, 31, 12, 40 };
        float minIrreg = runCadence(cadIrreg, 6);
        Check(minIrreg <= PAWN_DUCK_DEPTH + 0.01f, "instant duck cadence: irregular ticks (7/23/16/31) reach the depth");
        int cad2[60]; // 120 ms of ticks: the wounded opening blip's window is 85 ms, so the run must cross it
        for (int i = 0; i < 60; i++) cad2[i] = 2;
        float min2 = runCadence(cad2, 60);
        Check(min2 <= PAWN_DUCK_DEPTH + 0.01f, "instant duck cadence: 2 ms ticks (the fine cadence) reach the depth");
        printf("[pawn-duck-cadence] min gain by cadence: 16 ms %.3f, 17 ms %.3f, irregular %.3f, 2 ms %.3f (depth %.3f)\n",
               min16, min17, minIrreg, min2, PAWN_DUCK_DEPTH);
    }

    // ---------- duck bookkeeping: a refusal is not an application ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        g_ApplyCalls = 0; g_ApplyOk = false;
        g_DuckApply = TestDuckApply;
        Check(PawnSpeak("greet_first", PRIO_ONBOARD, 10000), "duckfail: the line starts");
        TickRange(10000, 10300, 10);
        Check(PawnDuckGain() < 1.0f, "duckfail: the envelope itself still runs");
        Check(g_DuckPushed == 1.0f, "duckfail: a refused application is NOT recorded as applied");
        Check(g_ApplyCalls > 0 && g_ApplyCalls <= 5, "duckfail: retries are bounded, not one per frame");
        g_ApplyOk = true;
        TickRange(10310, 10400, 10);
        Check(g_DuckPushed == PawnDuckGain() && g_DuckPushed < 1.0f, "duckfail: once the device accepts, the pushed gain catches up");
        g_DuckApply = MusicApplyVolume;
        PawnDismissLine(10400);
    }

    // ---------- reset: verification, distinct outcomes, follow-through ----------
    {
        ResetPawnWorld();
        std::error_code ec;
        // the readback verifier itself: every key must be FOUND at its reset value
        fs::remove("settings.txt", ec);
        Check(!PawnResetVerifySaved(), "reset verify: no file does not verify");
        FILE* f = fopen("settings.txt", "w");
        fputs("pawnconsent=0\npawnenabled=1\npawndefer=0\npawnlang=-1\npawntour=0\npawnbeat=0\n", f); // pawnreset missing entirely
        fclose(f);
        Check(!PawnResetVerifySaved(), "reset verify: a file MISSING pawnreset does not verify");
        f = fopen("settings.txt", "w");
        fputs("pawnconsent=0\npawnenabled=1\npawndefer=0\npawnlang=-1\npawntour=0\npawnbeat=0\npawnreset=0\n", f);
        fclose(f);
        Check(PawnResetVerifySaved(), "reset verify: the complete reset state verifies");
        f = fopen("settings.txt", "w");
        fputs("pawnconsent=1\npawnenabled=1\npawndefer=0\npawnlang=-1\npawntour=0\npawnbeat=0\npawnreset=0\n", f);
        fclose(f);
        Check(!PawnResetVerifySaved(), "reset verify: a wrong value does not verify");
        f = fopen("settings.txt", "w");
        fputs("pawnconsent=0\npawnenabled=1\npawndefer=0\n", f); // the file simply ends early
        fclose(f);
        Check(!PawnResetVerifySaved(), "reset verify: a file that ends early does not verify");
        f = fopen("settings.txt", "w");
        fputs("pawnconsent=0\npawnenabled=1\npawndefer=0\npawnlang=-", f); // truncated mid-line, no newline
        fclose(f);
        Check(!PawnResetVerifySaved(), "reset verify: a file truncated mid-keys does not verify");
        fs::remove("settings.txt", ec);
        // the distinct outcomes: arm failure vs clear-save failure
        g_Pawn.consent = 1; g_Pawn.lang = 0;
        fs::create_directory("settings.txt.tmp", ec);
        Check(PawnRequestReset() == PAWN_RESET_ARM_FAILED, "reset outcome: a failed arm reports the ARM outcome");
        Check(g_Pawn.consent == 1 && g_Pawn.resetArmed == 0, "reset outcome: after an arm failure, nothing changed");
        fs::remove_all("settings.txt.tmp", ec);
        g_Pawn.resetArmed = 1;
        Check(SaveSettings(), "reset outcome: the armed flag saves");
        fs::create_directory("settings.txt.tmp", ec);
        Check(PawnResetConsumeRun() == 1, "reset outcome: a failed clear save is its own outcome (save failure)");
        Check(g_Pawn.consent == 0 && g_Pawn.lang == -1, "reset outcome: the in-memory reset still ran");
        Check(FileContains("pawnreset=1"), "reset outcome: the armed flag remains in the file for startup recovery");
        fs::remove_all("settings.txt.tmp", ec);
        // follow-through (round-3 semantics): a later ordinary save
        // retains the still-armed request - it neither completes the
        // reset nor erases it; the reset lands through the consume
        // path, and only then does the complete reset state verify
        Check(SaveSettings(), "reset follow-through: an ordinary save succeeds again");
        Check(FileContains("pawnreset=1"), "reset follow-through: the ordinary save retains the pending request");
        Check(PawnResetConsumeRun() == 0 && PawnResetVerifySaved(), "reset follow-through: the pending reset lands and the complete reset state verifies");
        // recovery after a verification failure, exercised
        // directly at the helper (ChatGPT round 2: no artificial
        // end-to-end corruption seam is required - what must be
        // proven is the recovery behaviour itself)
        g_Pawn = PawnState(); // as the consume run leaves him: reset state, flag consumed
        Check(PawnResetVerifyFailureRecovery() == 3 && g_Pawn.resetArmed == 1,
              "reset recovery: a verification failure re-arms the request and persists it");
        Check(FileContains("pawnreset=1"), "reset recovery: the re-armed flag is in the file - startup will retry");
        g_Pawn.resetArmed = 0;
        fs::create_directory("settings.txt.tmp", ec);
        Check(PawnResetVerifyFailureRecovery() == 4 && g_Pawn.resetArmed == 1,
              "reset recovery: a failed re-arm save reports the uncertain outcome (the flag stays armed in memory)");
        fs::remove_all("settings.txt.tmp", ec);
    }

    // ---------- GL state: selected invariants survive the pass ----------
    // Scope, stated precisely (ChatGPT round 2): these checks
    // verify the SELECTED GL state invariants the pass is
    // responsible for - viewport, scissor, texture enable +
    // binding, depth enable + func, lighting enable, blend
    // enable + func, current colour, matrix mode. They do not
    // compare every individual GL attribute, nor the projection
    // or modelview matrix contents.
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        Check(PawnSpeak("poke_1", PRIO_POKE, 1000), "gl invariant: a line is up, so the bubble draws as well as the figure");
        // a deliberately unusual entry state
        GLuint texId = 0;
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_2D, texId);
        glViewport(10, 20, 300, 200);
        glScissor(5, 6, 50, 60);
        glEnable(GL_SCISSOR_TEST);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        glDisable(GL_LIGHTING);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glColor4f(0.2f, 0.3f, 0.4f, 0.5f);
        glMatrixMode(GL_PROJECTION);
        PawnDrawPass();
        GLint vp[4]; glGetIntegerv(GL_VIEWPORT, vp);
        Check(vp[0] == 10 && vp[1] == 20 && vp[2] == 300 && vp[3] == 200, "gl invariant: viewport restored");
        GLint sb[4]; glGetIntegerv(GL_SCISSOR_BOX, sb);
        Check(glIsEnabled(GL_SCISSOR_TEST) && sb[0] == 5 && sb[1] == 6 && sb[2] == 50 && sb[3] == 60, "gl invariant: scissor box + enable restored");
        GLint texb = 0; glGetIntegerv(GL_TEXTURE_BINDING_2D, &texb);
        Check(glIsEnabled(GL_TEXTURE_2D) && texb == (GLint)texId, "gl invariant: texture enable + binding restored");
        GLint df = 0; glGetIntegerv(GL_DEPTH_FUNC, &df);
        Check(glIsEnabled(GL_DEPTH_TEST) && df == GL_LEQUAL, "gl invariant: depth enable + func restored");
        Check(!glIsEnabled(GL_LIGHTING), "gl invariant: lighting enable restored (it was off)");
        GLint bs = 0, bd = 0; glGetIntegerv(GL_BLEND_SRC, &bs); glGetIntegerv(GL_BLEND_DST, &bd);
        Check(glIsEnabled(GL_BLEND) && bs == GL_ONE && bd == GL_ONE, "gl invariant: blend enable + func restored");
        GLfloat cc[4]; glGetFloatv(GL_CURRENT_COLOR, cc);
        Check(fabsf(cc[0] - 0.2f) < 0.01f && fabsf(cc[1] - 0.3f) < 0.01f && fabsf(cc[2] - 0.4f) < 0.01f && fabsf(cc[3] - 0.5f) < 0.01f,
              "gl invariant: current colour restored");
        GLint mm = 0; glGetIntegerv(GL_MATRIX_MODE, &mm);
        Check(mm == GL_PROJECTION, "gl invariant: matrix mode restored");
        // hand the context back in the menu's ordinary state
        glViewport(0, 0, winW, winH);
        glDisable(GL_SCISSOR_TEST);
        glBindTexture(GL_TEXTURE_2D, 0);
        glDeleteTextures(1, &texId);
        glDepthFunc(GL_LESS);
        glEnable(GL_LIGHTING);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(1, 1, 1, 1);
        glMatrixMode(GL_MODELVIEW);
        PawnDismissLine(1000);
    }

    // ---------- layout: his geometry vs every menu target ----------
    {
        auto overlap = [](float ax0, float ay0, float ax1, float ay1, float bx0, float by0, float bx1, float by1) {
            return ax0 < bx1 && bx0 < ax1 && ay0 < by1 && by0 < ay1;
        };
        const int sizes[3][2] = { {700, 700}, {1280, 720}, {1536, 864} };
        bool clear = true, mirrorOk = true;
        for (int si = 0; si < 3; si++) {
            int w = sizes[si][0], h = sizes[si][1];
            ShellLayout SL = ComputeShellLayout(w, h, 0);
            PawnLayout PL = ComputePawnLayout(w, h);
            float s = PL.s;
            // his two rects: the pawn cell and the bubble's maximum
            const float rects[2][4] = {
                { PL.cellX0, PL.cellY0, PL.cellX1, PL.cellY1 },
                { PL.bubX0, PL.bubY0, PL.bubX1, PL.bubY1 },
            };
            // every interactive target on the Main page
            float targets[12][4];
            int nt = 0;
            targets[nt][0] = SL.musX0 - 8 * s; targets[nt][1] = SL.musBot - 2 * s; targets[nt][2] = SL.musX1 + 8 * s; targets[nt][3] = SL.musTop + 4 * s; nt++; // the music switcher plate
            targets[nt][0] = SL.cardX[0]; targets[nt][1] = SL.cardBot; targets[nt][2] = SL.cardX[1] + 196 * s; targets[nt][3] = SL.cardTop; nt++; // the Look cards
            for (int stop = 1; stop < MAIN_STOPS; stop++) { // the menu rows' hit tiles (ShellStopAt's own geometry)
                targets[nt][0] = SL.px0 + 28 * s; targets[nt][1] = SL.rowBase[stop] + 6 * s - 18 * s;
                targets[nt][2] = SL.px1 - 28 * s; targets[nt][3] = SL.rowBase[stop] + 6 * s + 18 * s; nt++;
            }
            {   // the status/hint line and the version line (centred text, measured)
                const char* hint = "Arrows + Enter, or the mouse  -  M: music on/off";
                float hw = UITextWidth(hint, 12, 0);
                targets[nt][0] = w / 2.0f - hw / 2; targets[nt][1] = SL.hintBase; targets[nt][2] = w / 2.0f + hw / 2; targets[nt][3] = SL.hintBase + 12 * s; nt++;
                float vw2 = UITextWidth("Staunton " STAUNTON_VERSION, 12, 0);
                targets[nt][0] = w / 2.0f - vw2 / 2; targets[nt][1] = SL.verBase; targets[nt][2] = w / 2.0f + vw2 / 2; targets[nt][3] = SL.verBase + 12 * s; nt++;
            }
            for (int r = 0; r < 2; r++)
                for (int t = 0; t < nt; t++)
                    if (overlap(rects[r][0], rects[r][1], rects[r][2], rects[r][3], targets[t][0], targets[t][1], targets[t][2], targets[t][3])) {
                        clear = false;
                        printf("  overlap at %dx%d: pawn rect %d vs target %d [%.0f,%.0f]-[%.0f,%.0f]\n", w, h, r, t,
                               targets[t][0], targets[t][1], targets[t][2], targets[t][3]);
                    }
            // the bubble's left edge clears the switcher's real right edge
            if (!(PL.bubX0 > SL.musX1 + 8 * s)) mirrorOk = false;
            if (si == 0)
                printf("[pawn-layout] 700x700 measured: cell [%.0f,%.0f]-[%.0f,%.0f], bubble [%.0f,%.0f]-[%.0f,%.0f], music right edge %.0f, %d targets tested\n",
                       PL.cellX0, PL.cellY0, PL.cellX1, PL.cellY1, PL.bubX0, PL.bubY0, PL.bubX1, PL.bubY1, SL.musX1, nt);
        }
        Check(clear, "layout: the pawn footprint + bubble rectangle overlap NO interactive menu target (3 sizes)");
        Check(mirrorOk, "layout: the bubble clears the music switcher's real right edge at all sizes");
    }

    // ---------- feel: the figure stands beside the tail ----------
    {
        // The draw shifts the figure's viewport by
        // (PAWN_SIL_LEFT_S - PAWN_FIG_LEFT_S) inside the cell;
        // these are the placement relations that shift must
        // satisfy - the unshifted centre placement failed the
        // first by ~34 s-units at every size.
        const int sizes[3][2] = { {700, 700}, {1280, 720}, {1536, 864} };
        bool gapOk = true, insideOk = true, clearOk = true;
        for (int si = 0; si < 3; si++) {
            PawnLayout PL = ComputePawnLayout(sizes[si][0], sizes[si][1]);
            float s = PL.s;
            float tailTipX = PL.bubX1 + 12.0f * s;
            float figLeft = PL.cellX0 + PAWN_FIG_LEFT_S * s;
            float figRight = figLeft + (PAWN_SIL_RIGHT_S - PAWN_SIL_LEFT_S) * s;
            float gap = figLeft - tailTipX;
            if (gap < 2.0f * s || gap > 10.0f * s) gapOk = false; // immediately beside the tail, never on it
            if (figRight > PL.cellX1) insideOk = false;           // he stays inside his cell
            if (figLeft < PL.bubX1 + 14.0f * s) clearOk = false;  // and clear of the bubble plate
        }
        Check(gapOk, "feel: the figure's left edge stands 2-10 s-units right of the tail tip (3 sizes)");
        Check(insideOk, "feel: the shifted figure stays inside his cell (3 sizes)");
        Check(clearOk, "feel: the shifted figure stays clear of the bubble plate (3 sizes)");
    }

    // ---------- feel: chip labels centred in their pills ----------
    {
        const char* labels[4] = { "English", "Arabic - coming soon", "Yes", "No" };
        const float ss[3] = { 1.0f, 1.2343f, 1.5429f };
        bool centred = true;
        for (int li = 0; li < 4; li++) {
            // the ink box PawnChipBaseline centres: the cap
            // height, plus the descender depth when the label
            // has a descender letter
            float capH = 0.5271f * 13.0f;
            bool desc = strpbrk(labels[li], "gjpqy") != nullptr;
            float descH = desc ? 0.1867f * 13.0f : 0.0f;
            for (int si = 0; si < 3; si++) {
                float s = ss[si];
                float cy0 = 8.0f * s;
                float base = PawnChipBaseline(cy0, s, labels[li]);
                float inkCentre = base + (capH - descH) * s * 0.5f;
                if (fabsf(inkCentre - (cy0 + 12.0f * s)) > 0.6f) centred = false;
            }
        }
        Check(centred, "feel: every chip label's ink box is centred in its pill (4 labels, 3 scales)");
        // the drawn chip rect is the measured label plus the two
        // equal pads - the horizontal centring invariant, read off
        // the real draw's own recorded rects
        ResetPawnWorld();
        std::error_code ec; fs::remove("settings.txt", ec);
        Tick(1000);
        DismissAndAdvance(1100); // at the language step, chips up
        DrawOnce();
        bool rectOk = g_ChipCount == 2;
        for (int i = 0; i < g_ChipCount && i < 2; i++) {
            float tw = UITextWidth(labels[i], 13, 0);
            if (fabsf((g_Chips[i].x1 - g_Chips[i].x0) - (tw + 22.0f)) > 0.75f) rectOk = false;
        }
        Check(rectOk, "feel: each drawn chip rect is its label's measured width plus the equal pads");
    }

    // ---------- no-repeat: a completed line is never re-delivered ----------
    {
        ResetPawnWorld();
        std::error_code ec; fs::remove("settings.txt", ec);
        g_BlipCount = 0;
        g_BlipSubmit = CountingBlipSubmit;
        Tick(1000); // greet_first starts
        Check(PawnFlowStep() == FLOW_GREET && strcmp(DlgId(), "greet_first") == 0, "norepeat: the greeting starts on the first visit");
        TickRange(1000, 6400, 40); // the typewriter runs to completion
        Check(g_Dlg.active && g_Dlg.complete, "norepeat: the greeting completes delivery");
        int blipsAtComplete = g_BlipCount;
        Check(blipsAtComplete > 0, "norepeat: the first delivery blipped (the counter is live)");
        // into Settings and straight back, with nothing new to say
        ui = UI_SETTINGS; Tick(7000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(7100);
        Check(g_Dlg.active && g_Dlg.complete && g_Dlg.revealed == g_Dlg.totalChars && strcmp(DlgId(), "greet_first") == 0,
              "norepeat: a completed line returns as a finished bubble, not a re-delivery");
        Check(g_BlipCount == blipsAtComplete, "norepeat: the return fires no new blips (no second delivery)");
        // and the restored line still dismisses and advances
        DismissAndAdvance(7200);
        Check(PawnFlowStep() == FLOW_LANGUAGE && strcmp(DlgId(), "greet_language") == 0, "norepeat: dismissal of the restored line advances the flow");
        g_BlipSubmit = PlaySfxGenerated;
    }

    // ---------- no-repeat: an interrupted line may still complete ----------
    {
        ResetPawnWorld();
        Tick(1000); // greet_first starts
        Tick(1000 + 5 * PAWN_TYPE_MS); // a few characters in
        Check(g_Dlg.active && !g_Dlg.complete && g_Dlg.revealed < g_Dlg.totalChars, "norepeat: the greeting is mid-delivery");
        ui = UI_SETTINGS; Tick(2000); // cut off mid-delivery
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(2100);
        Check(g_Dlg.active && !g_Dlg.complete && strcmp(DlgId(), "greet_first") == 0,
              "norepeat: a line cut mid-delivery is spoken again on return (interrupted, not completed)");
        TickRange(2100, 2100 + 240 * PAWN_TYPE_MS, 40);
        Check(g_Dlg.complete, "norepeat: the resumed line can complete");
    }

    // ---------- no-repeat: a dismissed choice question stays dismissed ----------
    {
        ResetPawnWorld();
        std::error_code ec; fs::remove("settings.txt", ec);
        Tick(1000); // greet_first starts
        TickRange(1000, 1000 + 240 * PAWN_TYPE_MS, 40);
        Check(g_Dlg.complete, "norepeat choice: the greeting completes");
        DismissAndAdvance(8300); // -> FLOW_LANGUAGE, greet_language up
        Check(PawnFlowStep() == FLOW_LANGUAGE && strcmp(DlgId(), "greet_language") == 0, "norepeat choice: the language question is up");
        TickRange(8400, 8400 + 240 * PAWN_TYPE_MS, 40);
        Check(g_Dlg.active && g_Dlg.complete, "norepeat choice: the language question completes delivery");
        // leave for Settings with the completed question undismissed, then return
        ui = UI_SETTINGS; Tick(16000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(16100);
        Check(g_Dlg.active && g_Dlg.complete && strcmp(DlgId(), "greet_language") == 0, "norepeat choice: the completed question returns as a finished bubble");
        Check(PawnChipsVisible(), "norepeat choice: the chips are live on the restored question");
        // dismiss the restored question: it must stay dismissed
        DismissViaClicks(); Tick(16200); Tick(16240);
        Check(!g_Dlg.active && PawnFlowStep() == FLOW_LANGUAGE, "norepeat choice: the dismissed language question stays dismissed (no resurrection)");
        Check(PawnChipsVisible(), "norepeat choice: the chips remain visible after the dismissal");
        // leave and return again: still no restoration
        ui = UI_SETTINGS; Tick(17000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(17100);
        Check(!g_Dlg.active && PawnChipsVisible(), "norepeat choice: leaving and returning does not restore the dismissed question");
        // and the chips still answer
        Check(ClickChip(0), "norepeat choice: the English chip still answers after all that");
        Check(g_Pawn.lang == 0 && PawnFlowStep() == FLOW_AFTER_PICK, "norepeat choice: the answer lands (English, flow advances)");
    }

    // ---------- no-repeat: the same for the opt-in question ----------
    {
        ResetPawnWorld();
        std::error_code ec; fs::remove("settings.txt", ec);
        Tick(1000);
        DismissAndAdvance(1100); // -> FLOW_LANGUAGE
        Check(ClickChip(0), "norepeat optin: English answers");
        Tick(1300); // greet_after_pick speaks
        DismissAndAdvance(1400); // -> FLOW_NAME_JOKE
        DismissAndAdvance(1500); // -> FLOW_OPTIN, optin_ask up
        Check(PawnFlowStep() == FLOW_OPTIN && strcmp(DlgId(), "optin_ask") == 0, "norepeat optin: the opt-in question is up");
        TickRange(1600, 1600 + 240 * PAWN_TYPE_MS, 40);
        Check(g_Dlg.active && g_Dlg.complete, "norepeat optin: the opt-in question completes delivery");
        ui = UI_SETTINGS; Tick(9000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(9100);
        Check(g_Dlg.active && g_Dlg.complete && strcmp(DlgId(), "optin_ask") == 0, "norepeat optin: the completed question returns as a finished bubble");
        Check(PawnChipsVisible(), "norepeat optin: the chips are live on the restored question");
        DismissViaClicks(); Tick(9200); Tick(9240);
        Check(!g_Dlg.active && PawnFlowStep() == FLOW_OPTIN, "norepeat optin: the dismissed opt-in question stays dismissed (no resurrection)");
        Check(PawnChipsVisible(), "norepeat optin: the chips remain visible after the dismissal");
        ui = UI_SETTINGS; Tick(10000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(10100);
        Check(!g_Dlg.active && PawnChipsVisible(), "norepeat optin: leaving and returning does not restore the dismissed question");
        Check(ClickChip(2), "norepeat optin: the Yes chip still answers after all that");
        Tick(10200);
        Check(g_Pawn.consent == 1 && PawnFlowStep() == FLOW_YES, "norepeat optin: the answer lands (Accepted, flow advances)");
    }

    // ---------- no-repeat: pokes rotate, never back-to-back ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        Tick(1000);
        const char* seen[7];
        bool spoke = true;
        for (int k = 0; k < 7; k++) {
            g_LastPokeMs = -100000; // the cooldown is not what this chapter tests
            if (!ClickPawn()) spoke = false;
            seen[k] = g_Dlg.line ? g_Dlg.line->id : "";
            DismissViaClicks();
        }
        bool noBackToBack = true, allThree = false;
        for (int k = 1; k < 7; k++) if (strcmp(seen[k], seen[k - 1]) == 0) noBackToBack = false;
        allThree = strcmp(seen[0], "poke_1") == 0 && strcmp(seen[1], "poke_2") == 0 && strcmp(seen[2], "poke_3") == 0;
        Check(spoke, "poke rotation: every click on the pawn speaks");
        Check(noBackToBack, "poke rotation: never the same poke line twice in a row (7 pokes)");
        Check(allThree, "poke rotation: the full poke set rotates");
    }

    printf("----\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures;
}
