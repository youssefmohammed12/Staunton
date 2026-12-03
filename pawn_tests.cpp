// Staunton - pawn_tests.cpp (Pawn the Guider, Phases 1-2)
// The Pawn's headless suite: consent lifecycle, onboarding flow
// and recovery, the toggle and reset (incl. both save-failure
// paths), duck envelope maths, blip synthesis, the line table,
// and the layout overlap validation against the real shell
// layout. Phase 2 adds the tour chapters: the defer flow and
// its crash-safety, the packed beat record, the beat sequence
// behind the note seam (incl. the AI/PGN exclusions), the music
// accident in both directions plus the device-refusal skip,
// the floating beats, wandering/resume, the strict in-game
// gate, and the completion transaction. It includes ui.cpp and
// pawn.cpp (the units under test, for their statics) and links
// the rest of the game with the game's own main renamed out of
// the way - the settings_tests / ui_tests shape. It is
// deliberately NOT a unit in Staunton.cbp.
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

static int g_ToggleCalls = 0; // the tour accident's toggle double counts its calls (defined with the doubles below)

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
    // Phase 2 world state: no game running, music playing, the
    // accident's toggle seam back to the real MusicToggle
    gameOver = false; paused = false; reviewing = false;
    musicOn = true; g_TourToggleHook = nullptr; g_ToggleCalls = 0;
    menuStatus.clear();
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

// The tour accident's toggle doubles, injected through pawn.cpp's
// g_TourToggleHook seam: a faithful one flips the music state
// exactly as MusicToggle does; a refusing one changes nothing,
// as a dead device leaves musicOn untouched.
static bool TestTourToggle() { g_ToggleCalls++; musicOn = !musicOn; return true; }
static bool RefusingTourToggle() { g_ToggleCalls++; return false; }

static void Tick(int nowMs) { PawnTick(nowMs); }
static void TickRange(int from, int to, int step) { for (int t = from; t <= to; t += step) PawnTick(t); }

// Clicks go through the real PawnClickAt, at the real drawn rects.
static void DrawOnce() { PawnDrawPass(); }
static bool ClickBubble() {
    DrawOnce();
    if (!g_BubShownValid) return false;
    // v1.97: the bubble is FITTED to its text (section 6.4), so its
    // centre can land on the chips row at the bottom - a centre
    // click would answer a chip instead of dismissing. Click the
    // top strip of the bubble, which is always text area.
    return PawnClickAt((g_BubShown[0] + g_BubShown[2]) / 2, g_BubShown[3] - 8.0f);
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
static bool ClickPawnGame() {
    PawnLayout L = ComputePawnLayoutGame(winW, winH);
    return PawnClickAt((L.cellX0 + L.cellX1) / 2, (L.cellY0 + L.cellY1) / 2);
}
// A Phase 2 fixture: an accepted player who has answered the
// defer question, with the tour in progress at the given beat
// cursor (one-shot flags clear), persisted through the real save.
static void TourFixture(int cursor) {
    ResetPawnWorld();
    g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
    g_Pawn.tour = 1; g_Pawn.beat = cursor & PAWN_BEAT_CURSOR_MASK;
    SaveSettings();
}
// A Phase 3 guide fixture: an accepted player whose guide is
// In progress at the given chapter cursor (offer answered Now,
// joke flags clear), persisted through the real save.
static void GuideFixture(int cursor) {
    ResetPawnWorld();
    g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
    g_Pawn.guide = (1 << PAWN_GUIDE_OFFER_SHIFT);
    PawnGuideWrite(1, cursor, true);
    SaveSettings();
}
// A Phase 3 Stage 3 fixture: an accepted, enabled player who
// has answered the defer question, with the guide's offer
// suppressed (answered, never to present) and the guide not
// started - the Stage 3 reactions' habitat is the guide's
// absence. The day-stamp override is cleared; chapters that
// test the stamp set it themselves.
static void Stage3Fixture() {
    ResetPawnWorld();
    g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
    g_Pawn.guide = (3 << PAWN_GUIDE_OFFER_SHIFT);
    g_PawnTodayOverride = 0;
    SaveSettings();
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
              && FileContains("pawnreset=0") && FileContains("pawnguide=0") && FileContains("pawnstats=0"), "persist: all nine pawn keys are written");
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
            if (strcmp(id, "greet_language") == 0 || strcmp(id, "optin_ask") == 0 || strcmp(id, "defer_ask") == 0) {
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
        Check(chipFit, "lines: the three chip lines fit the bubble WITH their chips at 700x700");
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

    // ---------- onboarding: accept, the defer question, toggle, off_back ----------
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
        // Phase 2 semantics (the Phase 1 chapter asserted the
        // retired FLOW_TOUR placeholder here): the defer question
        // follows the welcome, with its Now/Later chips
        Check(PawnFlowStep() == FLOW_DEFER && strcmp(DlgId(), "defer_ask") == 0 && PawnChipsVisible(),
              "defer: the tour question follows the welcome, chips up");
        Check(g_Pawn.tour == 0 && g_Pawn.defer == 0, "defer: the question is up and unanswered (tour Not started, defer pending)");
        DismissViaClicks(); Tick(1650);
        Check(PawnFlowStep() == FLOW_DEFER && g_Pawn.defer == 0 && PawnChipsVisible(),
              "defer: dismissing the question is NOT an answer (still pending, chips live)");
        Check(ClickChip(5), "defer: the Later chip is clickable");
        Tick(1700); // defer_later speaks
        Check(g_Pawn.defer == 1 && PawnFlowStep() == FLOW_DEFER_LATER && strcmp(DlgId(), "defer_later") == 0,
              "defer: Later records the answer behind its save and defer_later follows");
        Check(FileContains("pawndefer=1") && g_Pawn.tour == 0, "defer: the answer is persisted; the tour itself has not started");
        DismissViaClicks(); Tick(1800);
        Check(PawnFlowStep() == FLOW_NONE && PawnPresent() && g_Pawn.tour == 0, "accept: normal presence after onboarding");
        g_Pawn.guide = (3 << PAWN_GUIDE_OFFER_SHIFT); // the guide's offer is a designed Settings presence of its own (Stage 2's chapters test it): this chapter is about the toggle, so the fixture resolves the offer as suppressed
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
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; // Phase 2 fixture: an accepted player who has answered the tour question - with it pending, his question would (correctly) open before this chapter's own dialogue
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
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; // Phase 2 fixture: an accepted player who has answered the tour question - with it pending, his question would (correctly) open before this chapter's own dialogue
        Tick(1000); // arrival: the idle clock starts here
        Tick(1000 + 46000);
        Check(strcmp(DlgId(), "menu_idle_long") == 0, "idle: menu_idle_long fires after the long idle");
        PawnCompleteLine(47000); PawnDismissLine(47000);
        Tick(47000 + 46000);
        Check(!g_Dlg.active, "idle: once per visit - it does not fire twice in one visit");
        ui = UI_GAME; Tick(94000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(94100); // a new visit
        Tick(94100 + 46000);
        Check(strcmp(DlgId(), "menu_idle_long_2") == 0, "idle v1.97: the second DELIVERED idle line rotates to menu_idle_long_2 (section 3.8 - rotation keys on deliveries, not observations)");
        PawnCompleteLine(140100); PawnDismissLine(140100);
        ui = UI_GAME; Tick(141000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(141100); // another new visit
        Tick(141100 + 46000);
        Check(strcmp(DlgId(), "menu_idle_long_3") == 0, "idle v1.97: the third delivered idle line rotates to menu_idle_long_3");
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
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; // Phase 2 fixture: an accepted player who has answered the tour question - with it pending, his question would (correctly) open before this chapter's own dialogue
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
        Check(SETTINGS_ROWS == 11, "settings: the page has eleven rows (the guide row joined in Phase 3)");
        Check(SettingsRowLabel(10) == "Back", "settings: Back stays last");
        ResetPawnWorld();
        Check(SettingsRowLabel(6) == "Guider - not set up yet" && !PawnSettingsRowAdjustable(6),
              "settings: Unasked - the Guider row is non-interactive");
        g_Pawn.consent = 2;
        Check(SettingsRowLabel(6) == "Guider - declined" && !PawnSettingsRowAdjustable(6),
              "settings: Declined - the Guider row is locked");
        g_Pawn.consent = 1; g_Pawn.enabled = 1;
        Check(SettingsRowLabel(6) == "Guider: On" && PawnSettingsRowAdjustable(6), "settings: Accepted - a normal On/Off row");
        Check(SettingsRowLabel(7) == "Reset the Guider" && !PawnSettingsRowAdjustable(7), "settings: Reset is a momentary action row");
        Check(SettingsRowLabel(8) == "Guider's tour: answer him at the Main menu" && !PawnSettingsRowAdjustable(8),
              "settings: with the defer question pending, the tour row points at the Main menu and is inert (no Settings bypass)");
        Check(strcmp(PawnSettingsRowDesc(6),
              "The Guider. When off, he disappears completely - no comments, no tutorial, no appearances - until you turn him back on. His progress and memory are kept.") == 0,
              "settings: the Guider description is the brief's text (em dashes as the game's ASCII ' - ')");
        string dl[2];
        Check(WrapDescLines(PawnSettingsRowDesc(6), 700, 700, dl) <= 2, "settings: the description fits its two-line help area at 700x700");
        Check(WrapDescLines(PawnSettingsRowDesc(8), 700, 700, dl) <= 2, "settings: the tour description fits its two-line help area at 700x700");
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
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; // Phase 2 fixture: an accepted player who has answered the tour question - with it pending, his question would (correctly) open before this chapter's own dialogue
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
            g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; // Phase 2 fixture: an accepted player who has answered the tour question - with it pending, his question would (correctly) open before this chapter's own dialogue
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
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; // Phase 2 fixture: an accepted player who has answered the tour question - with it pending, his question would (correctly) open before this chapter's own dialogue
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
        fputs("pawnconsent=0\npawnenabled=1\npawndefer=0\npawnlang=-1\npawntour=0\npawnbeat=0\npawnreset=0\npawnguide=0\npawnstats=0\n", f);
        fclose(f);
        Check(PawnResetVerifySaved(), "reset verify: the complete reset state verifies");
        f = fopen("settings.txt", "w");
        fputs("pawnconsent=0\npawnenabled=1\npawndefer=0\npawnlang=-1\npawntour=0\npawnbeat=0\npawnreset=0\npawnstats=0\n", f); // pawnguide missing (Phase 3)
        fclose(f);
        Check(!PawnResetVerifySaved(), "reset verify: a file MISSING pawnguide does not verify - Reset covers the new records");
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
        const char* labels[6] = { "English", "Arabic - coming soon", "Yes", "No", "Now", "Later" };
        const float ss[3] = { 1.0f, 1.2343f, 1.5429f };
        bool centred = true;
        for (int li = 0; li < 6; li++) {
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
        Check(centred, "feel: every chip label's ink box is centred in its pill (6 labels, 3 scales)");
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
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; // Phase 2 fixture: an accepted player who has answered the tour question - with it pending, his question would (correctly) open before this chapter's own dialogue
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

    // ================= Phase 2: the tour =================

    // ---------- defer: Now is crash-safe, beat 0 follows ----------
    {
        ResetPawnWorld();
        std::error_code ec; fs::remove("settings.txt", ec);
        Tick(1000);
        DismissAndAdvance(1100); // -> language
        Check(ClickChip(0), "tour now: English answers");
        Tick(1200);
        DismissAndAdvance(1300); // -> name joke
        DismissAndAdvance(1400); // -> opt-in
        Check(ClickChip(2), "tour now: Yes answers");
        Tick(1500);
        DismissAndAdvance(1600); // -> the defer question
        Check(PawnFlowStep() == FLOW_DEFER && PawnChipsVisible(), "tour now: the defer question is up");
        Check(ClickChip(4), "tour now: the Now chip is clickable");
        // the crash-safety contract: the FULL start record is
        // already on disk before defer_now is even spoken - a
        // close at any moment from here resumes at beat 0
        Check(g_Pawn.defer == 1 && g_Pawn.tour == 1 && PawnBeatCursor() == 0,
              "tour now: Now records defer answered + tour In progress + beat record at its start");
        Check(FileContains("pawndefer=1") && FileContains("pawntour=1") && FileContains("pawnbeat=0"),
              "tour now: the complete start record is persisted before the narration");
        Tick(1700); // defer_now speaks
        Check(PawnFlowStep() == FLOW_DEFER_NOW && strcmp(DlgId(), "defer_now") == 0, "tour now: defer_now follows the answer");
        Tick(1750);
        Check(strcmp(DlgId(), "defer_now") == 0 && PawnBeatCursor() == 0,
              "tour now: beat 0 is NOT offered until defer_now is dismissed");
        DismissViaClicks(); Tick(1800); Tick(1840);
        Check(PawnFlowStep() == FLOW_NONE && strcmp(DlgId(), "tut_start_game") == 0,
              "tour now: once defer_now is dismissed, the first beat is offered at the Main menu");
        DismissViaClicks(); Tick(1900);
        Check(PawnBeatCursor() == 0, "tour now: dismissing the beat's line does not complete the beat - the event does");
        PawnNoteGameStarted();
        Check(PawnBeatCursor() == 1 && FileContains("pawnbeat=1"), "tour now: starting a game completes beat 0, persisted");
    }

    // ---------- defer: asked at the next safe visit; off waits ----------
    {
        ResetPawnWorld();
        // a player who accepted under Phase 1: consent saved, the
        // question never asked (defer still pending)
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.lang = 0; g_Pawn.defer = 0;
        Tick(1000);
        Check(PawnFlowStep() == FLOW_DEFER && strcmp(DlgId(), "defer_ask") == 0,
              "defer entry: an already-accepted player is asked at the next safe Main visit");
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 0; g_Pawn.lang = 0; g_Pawn.defer = 0;
        Tick(1000);
        Check(PawnFlowStep() == FLOW_NONE && !g_Dlg.active, "defer entry: while he is switched off, the question waits");
    }

    // ---------- defer: a failed save rolls the whole answer back ----------
    {
        ResetPawnWorld();
        std::error_code ec;
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.lang = 0;
        PawnFlowSetStep(FLOW_DEFER);
        Tick(1000);
        Check(strcmp(DlgId(), "defer_ask") == 0 && PawnChipsVisible(), "defer fail: the question is up");
        fs::create_directory("settings.txt.tmp", ec);
        Check(ClickChip(4), "defer fail: the Now chip still takes its click");
        Check(g_Pawn.defer == 0 && g_Pawn.tour == 0 && PawnBeatCursor() == 0 && PawnFlowStep() == FLOW_DEFER && PawnChipsVisible(),
              "defer fail: a failed Now save rolls back defer, tour AND beat - the question stays up");
        fs::remove_all("settings.txt.tmp", ec);
        Check(ClickChip(5) && g_Pawn.defer == 1 && PawnFlowStep() == FLOW_DEFER_LATER,
              "defer fail: once saves work again, Later answers normally");
    }

    // ---------- Settings Start: no bypass around the question ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 0; g_Pawn.tour = 0;
        PawnSettingsRowActivate(8);
        Check(g_Pawn.tour == 0 && menuStatus.find("Main menu") != string::npos,
              "tour start: with the question unanswered, Start is unavailable - the row points at the Main menu");
        g_Pawn.consent = 2; g_Pawn.defer = 1;
        PawnSettingsRowActivate(8);
        Check(g_Pawn.tour == 0, "tour start: Declined keeps the row inert");
        g_Pawn.consent = 1; g_Pawn.defer = 1;
        PawnSettingsRowActivate(8);
        Check(g_Pawn.tour == 1 && PawnBeatCursor() == 0 && FileContains("pawntour=1"),
              "tour start: Start begins the tour at beat 0, persisted");
        Check(SettingsRowLabel(8) == "Guider's tour: Start" && PawnSettingsRowAdjustable(8),
              "tour start: an armed-but-unbegun tour still reads Start (owner's catch: Resume from the first second was a lie), and its arrows arm");
        g_Pawn.beat = 1; // the first beat is done: now there is something to resume
        Check(SettingsRowLabel(8) == "Guider's tour: Resume", "tour start: from beat 1 on, Resume is the honest word");
        g_Pawn.beat = 0;
        // the armed End action outranks the state word at BOTH
        // beats: the label names what Activate will do
        PawnSettingsRowAdjust(8, 1);
        Check(SettingsRowLabel(8) == "Guider's tour: End tour", "tour start: at beat 0 with End armed, the label says End tour - not Start");
        PawnSettingsRowAdjust(8, 1);
        Check(SettingsRowLabel(8) == "Guider's tour: Start", "tour start: disarmed again, beat 0 reads Start");
        g_Pawn.beat = 1;
        PawnSettingsRowAdjust(8, 1);
        Check(SettingsRowLabel(8) == "Guider's tour: End tour", "tour start: at beat 1 with End armed, the label says End tour");
        PawnSettingsRowAdjust(8, 1);
        Check(SettingsRowLabel(8) == "Guider's tour: Resume", "tour start: disarmed at beat 1, Resume returns");
        g_Pawn.beat = 0;
        menuStatus.clear();
    }

    // ---------- the packed beat record ----------
    {
        ResetPawnWorld();
        Check(PawnSettingsParse("pawnbeat=0") && PawnBeatCursor() == 0 && !PawnBeatFlag(PAWN_BEAT_FLAG_PROMO)
              && !PawnBeatFlag(PAWN_BEAT_FLAG_CHECK) && !PawnBeatFlag(PAWN_BEAT_FLAG_RESUME),
              "beat pack: a Phase 1 pawnbeat=0 decodes as cursor 0, no flags");
        g_Pawn.beat = PAWN_BEAT_FLAG_RESUME | PAWN_BEAT_FLAG_CHECK | PAWN_BEAT_FLAG_PROMO | 4;
        Check(PawnBeatCursor() == 4 && PawnBeatFlag(PAWN_BEAT_FLAG_PROMO) && PawnBeatFlag(PAWN_BEAT_FLAG_CHECK) && PawnBeatFlag(PAWN_BEAT_FLAG_RESUME),
              "beat pack: cursor and all three one-shot flags decode independently");
        Check(SaveSettings() && FileContains("pawnbeat=1796"), "beat pack: the packed value persists verbatim (1024+512+256+4)");
        g_Pawn.beat = 0;
        LoadSettings();
        Check(PawnBeatCursor() == 4 && PawnBeatFlag(PAWN_BEAT_FLAG_RESUME), "beat pack: the round-trip restores cursor and flags");
        g_Pawn.beat = PAWN_BEAT_FLAG_DONE | 5;
        Check(PawnBeatCursor() == 5 && PawnBeatFlag(PAWN_BEAT_FLAG_DONE) && !PawnBeatFlag(PAWN_BEAT_FLAG_PROMO),
              "beat pack: the tut_done flag (bit 11) decodes independently of the cursor and the other flags");
        Check(SaveSettings() && FileContains("pawnbeat=2053"), "beat pack: the tut_done flag persists verbatim (2048+5)");
    }

    // ---------- the strict in-game gate: all seven conditions ----------
    {
        TourFixture(1);
        ui = UI_GAME;
        Check(PawnTourGate(), "gate: consent + enabled + tour + game page + unpaused + live + not reviewing = he is there");
        paused = true; Check(!PawnTourGate(), "gate: paused closes it"); paused = false;
        gameOver = true; Check(!PawnTourGate(), "gate: game over closes it"); gameOver = false;
        reviewing = true; Check(!PawnTourGate(), "gate: reviewing closes it"); reviewing = false;
        g_Pawn.tour = 2; Check(!PawnTourGate(), "gate: a completed tour closes it"); g_Pawn.tour = 1;
        g_Pawn.enabled = 0; Check(!PawnTourGate(), "gate: switched off closes it"); g_Pawn.enabled = 1;
        g_Pawn.consent = 2; Check(!PawnTourGate(), "gate: Declined closes it"); g_Pawn.consent = 1;
        ui = UI_MENU; Check(!PawnTourGate(), "gate: the menus are not the game page");
    }

    // ---------- the beat walk, seam by seam ----------
    {
        TourFixture(0);
        ui = UI_GAME;
        Tick(1000);
        Check(PawnBeatCursor() == 0 && !g_Dlg.active,
              "beat 0: in a game with no StartGame note, nothing completes it and its menu line is not offered (the loaded-game exclusion)");
        PawnNoteGameStarted();
        Check(PawnBeatCursor() == 1, "beat 0: the StartGame note completes it");
        Tick(1100);
        Check(strcmp(DlgId(), "tut_first_move") == 0, "beat 1: its line is offered in the tour game");
        PawnNoteMove(PAWN_SRC_SYSTEM, false, false);
        Check(PawnBeatCursor() == 1, "beat 1: an AI (system) move never completes it");
        PawnNoteMove(PAWN_SRC_PLAYER, false, false);
        Check(PawnBeatCursor() == 2 && FileContains("pawnbeat=2"), "beat 1: the player's first live move completes it, persisted");
        DismissViaClicks(); // the completed beat's line dismisses normally - only an OWED instruction refuses dismissal (the nudge chapters below)
        // beat 2: the accident (music playing -> he mutes it)
        g_TourToggleHook = TestTourToggle; musicOn = true; g_ToggleCalls = 0;
        Tick(1200);
        Check(g_ToggleCalls == 1 && !musicOn && strcmp(DlgId(), "tut_mute_accident") == 0,
              "beat 2: the offer performs the accident first (his toggle, Tutorial) and the line describes the muted state");
        ui = UI_MENU; // no tick: the note alone is under test
        PawnNoteMusicToggled(PAWN_SRC_PLAYER);
        Check(PawnBeatCursor() == 2, "beat 2: a MENU toggle never completes it");
        ui = UI_GAME;
        PawnNoteMusicToggled(PAWN_SRC_TUTORIAL);
        Check(PawnBeatCursor() == 2, "beat 2: a non-player toggle never completes it");
        PawnNoteMusicToggled(PAWN_SRC_PLAYER);
        Check(PawnBeatCursor() == 3, "beat 2: the player's in-game toggle back completes it");
        DismissViaClicks(); // the accident line is still up - the completion line delivers once it is dismissed
        Tick(1300);
        Check(strcmp(DlgId(), "tut_unmute") == 0, "beat 2: the completion line follows (he muted, so unmuting is the fix)");
        DismissViaClicks();
        // beat 3: the scene key
        Tick(1400);
        Check(strcmp(DlgId(), "tut_scene_key") == 0, "beat 3: its line is offered");
        ui = UI_MENU;
        PawnNoteSceneChanged();
        Check(PawnBeatCursor() == 3, "beat 3: a scene note outside the game page does not count (review-mode B never reaches the note)");
        ui = UI_GAME;
        PawnNoteSceneChanged();
        Check(PawnBeatCursor() == 4, "beat 3: the in-game scene change completes it");
        DismissViaClicks();
        // his comment on the new room comes before the next lesson
        Tick(1500);
        Check(strcmp(DlgId(), "tut_scene_done") == 0, "beat 3: his comment on the new room follows the keypress (the every-key ruling)");
        DismissViaClicks();
        // beat 4: only a DISPLAYED hint completes it
        Tick(1550);
        Check(strcmp(DlgId(), "tut_hint") == 0, "beat 4: its line is offered");
        TickRange(1600, 3000, 100);
        Check(PawnBeatCursor() == 4, "beat 4: time and keypresses alone never complete it - only the displayed-hint note does");
        gameOver = true;
        PawnNoteHintDisplayed();
        Check(PawnBeatCursor() == 4, "beat 4: a hint note on a finished game does not complete it");
        gameOver = false;
        PawnNoteHintDisplayed();
        Check(PawnBeatCursor() == 5 && g_Pawn.beat == 773 && FileContains("pawnbeat=773") && FileContains("pawntour=1"),
              "completion: the hint note runs steps 1-2 as one saved transaction (cursor 5, floating beats retired, tour still In progress)");
        DismissViaClicks(); // the hint instruction, its beat complete, dismisses normally
        Tick(3100);
        Check(strcmp(DlgId(), "tut_hint_done") == 0, "completion: his comment on the hint is spoken before the farewell (the every-key ruling)");
        DismissViaClicks();
        Tick(3150);
        Check(strcmp(DlgId(), "tut_done") == 0 && FileContains("pawntour=1"),
              "completion: tut_done is delivered (step 3) and the tour is STILL not Completed before its dismissal");
        DismissViaClicks(); Tick(3200);
        Check(g_Pawn.tour == 2 && FileContains("pawntour=2") && !PawnTourGate(),
              "completion: dismissing tut_done records Completed (step 4) and his in-game presence ends");
        Check((g_Pawn.beat & (1 << 15)) != 0 && PawnTourNaturalEver(),
              "completion: the same transaction sets the natural_ever history bit (Phase 3)");
    }

    // ---------- the DoMove seam: check is read off the right king ----------
    {
        // a bare board through the REAL DoMove: White Ke1 Qd1,
        // Black Ke8, White to move. The seam's check fact must
        // describe the OPPONENT's king after the move - testing
        // the mover's own king would leave tut_check un-fireable
        bool prevAnim = settings.anim; int prevSfx = settings.sfxVol;
        auto bareBoard = [&]() {
            memset(state.b, 0, sizeof(state.b));
            state.b[4] = -KING; state.b[59] = QUEEN; state.b[60] = KING; // e8, d1, e1 (index = rank-from-8 * 8 + file)
            state.wt = true; state.castling = 0; state.ep = -1; state.half = 0; state.wc = state.bc = 0;
            gameOver = false; aiEnabled = false; clocksOn = false; settings.anim = false; settings.sfxVol = 0;
        };
        bareBoard();
        Move checkMove{}, quietMove{};
        bool haveCheck = false, haveQuiet = false;
        for (const Move& m : LegalMoves(state, true)) {
            GameState s2 = state; Apply(s2, m);
            if (InCheck(s2, false)) { checkMove = m; haveCheck = true; }
            else if (!haveQuiet) { quietMove = m; haveQuiet = true; }
        }
        Check(haveCheck && haveQuiet, "domove seam: the fixture position offers both a checking and a quiet legal move");
        TourFixture(3); ui = UI_GAME; PawnNoteGameStarted(); bareBoard();
        DoMove(checkMove, false, PAWN_SRC_PLAYER);
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_CHECK) && (g_TourOwedMask & PAWN_BEAT_FLAG_CHECK) && g_TourOneShotCount == 1 && g_TourOneShotQueue[0] && strcmp(g_TourOneShotQueue[0], "tut_check") == 0,
              "domove seam v1.97: a real checking move through DoMove QUEUES tut_check in the one-shot FIFO (owed mask set, persisted heard-bit still unset - section 4.2)");
        Tick(1000);
        Check(strcmp(DlgId(), "tut_check") == 0 && PawnBeatFlag(PAWN_BEAT_FLAG_CHECK) && g_TourOneShotCount == 0 && !(g_TourOwedMask & PAWN_BEAT_FLAG_CHECK), "domove seam v1.97: the check line presents in the tour game and its heard-bit sets AT PRESENTATION");
        DismissViaClicks();
        TourFixture(3); ui = UI_GAME; PawnNoteGameStarted(); bareBoard();
        DoMove(quietMove, false, PAWN_SRC_PLAYER);
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_CHECK) && g_TourOneShotCount == 0 && g_TourOwedMask == 0,
              "domove seam: a quiet move through DoMove fires nothing");
        TourFixture(3); ui = UI_GAME; PawnNoteGameStarted(); bareBoard();
        DoMove(checkMove, false, PAWN_SRC_SYSTEM);
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_CHECK) && g_TourOneShotCount == 0 && g_TourOwedMask == 0,
              "domove seam: the same checking move as an AI (system) move never fires the player's line");
        settings.anim = prevAnim; settings.sfxVol = prevSfx;
    }

    // ---------- the accident, inverted; and the device refusal ----------
    {
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = false; g_ToggleCalls = 0; // the player had muted it themselves
        Tick(1000);
        Check(g_ToggleCalls == 1 && musicOn && strcmp(DlgId(), "tut_mute_accident_on") == 0,
              "accident on: already muted, so he UNMUTES it - and the inverted line says so");
        PawnNoteMusicToggled(PAWN_SRC_PLAYER);
        Check(PawnBeatCursor() == 3, "accident on: the player's toggle back (muting it again) completes the beat");
        DismissViaClicks();
        Tick(1100);
        Check(strcmp(DlgId(), "tut_remute") == 0, "accident on: the remute completion line follows");
        // the refusal: a dead device skips the beat entirely
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = RefusingTourToggle; musicOn = true; g_ToggleCalls = 0;
        Tick(1000);
        Check(g_ToggleCalls == 1 && musicOn && PawnBeatCursor() == 3 && !g_Dlg.active && FileContains("pawnbeat=3"),
              "accident refusal: the toggle is refused, the beat is skipped silently, the tour advances");
    }

    // ---------- the floating beats ----------
    {
        TourFixture(3);
        ui = UI_GAME;
        PawnNoteGameStarted();
        PawnNoteMove(PAWN_SRC_SYSTEM, true, true);
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_PROMO) && !PawnBeatFlag(PAWN_BEAT_FLAG_CHECK),
              "floating: AI moves never fire them (flags stay clear)");
        Tick(1000); // tut_scene_key offers
        Check(strcmp(DlgId(), "tut_scene_key") == 0, "floating: the core line is up");
        PawnNoteMove(PAWN_SRC_PLAYER, false, true); // check given WHILE the core line delivers
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_CHECK) && (g_TourOwedMask & PAWN_BEAT_FLAG_CHECK) && g_TourOneShotCount == 1 && strcmp(g_TourOneShotQueue[0], "tut_check") == 0, "floating v1.97: a check during a core line is QUEUED, not consumed - owed mask set, heard-bit unset until presentation (section 4.2)");
        PawnNoteSceneChanged(); // finish the core beat its instruction asked for (an owed instruction cannot be clicked away)
        DismissViaClicks(); // the completed instruction dismisses
        Tick(1100);
        Check(strcmp(DlgId(), "tut_check") == 0 && PawnBeatFlag(PAWN_BEAT_FLAG_CHECK) && g_TourOneShotCount == 0, "floating v1.97: the QUEUE HEAD presents before the room comment (section 4.2.3 order) - and only at presentation does its heard-bit set");
        DismissViaClicks();
        Tick(1200);
        Check(strcmp(DlgId(), "tut_scene_done") == 0, "floating v1.97: the room comment follows the queued one-shot");
        DismissViaClicks();
        Tick(1250);
        Check(strcmp(DlgId(), "tut_hint") == 0, "floating v1.97: after the room comment, the next lesson follows");
        // a promotion on a free stage: a tour game whose core
        // has not started (a loaded game) offers nothing in-game,
        // so the stage is his alone
        TourFixture(0);
        ui = UI_GAME;
        PawnNoteMove(PAWN_SRC_PLAYER, true, false);
        Tick(2100);
        Check(strcmp(DlgId(), "tut_promotion") == 0, "floating: a promotion on a free stage fires its line");
        DismissViaClicks();
        PawnNoteMove(PAWN_SRC_PLAYER, true, false);
        Tick(2200);
        Check(!g_Dlg.active, "floating: each fires once ever - the second promotion is silent");
        // retirement at core completion
        TourFixture(4);
        ui = UI_GAME;
        PawnNoteHintDisplayed();
        Check(PawnBeatFlag(PAWN_BEAT_FLAG_PROMO) && PawnBeatFlag(PAWN_BEAT_FLAG_CHECK) && g_TourOneShotCount == 0 && g_TourOwedMask == 0,
              "floating: completing the core retires both - later events cannot fire them");
    }

    // ---------- the accident's payoff: protected, in its own slot ----------
    {
        // (a) a floating line already holds the one-shot slot
        // when the player toggles back: the payoff is recorded
        // anyway, and presents FIRST
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = true;
        Tick(1000); // the accident is performed, its line is up
        // free the stage without completing the beat: poke him -
        // the nudge speaks, and between its dismissal and the
        // accident line's return the stage is empty
        ClickPawnGame(); // complete the reveal
        ClickPawnGame(); // the poke: the nudge is owed
        Tick(1100);
        Check(strcmp(DlgId(), "tut_nudge_unmute") == 0, "payoff: setup - the poke earns the nudge first");
        DismissViaClicks(); // the nudge dismisses; the stage is free until the next tick
        PawnNoteMove(PAWN_SRC_PLAYER, true, false); // a promotion lands in that window: it queues as a one-shot
        Check(g_TourOneShotCount == 1 && g_TourOneShotQueue[0] && strcmp(g_TourOneShotQueue[0], "tut_promotion") == 0 && !PawnBeatFlag(PAWN_BEAT_FLAG_PROMO),
              "payoff: setup v1.97 - the promotion is queued in the one-shot FIFO, its heard-bit unset");
        PawnNoteMusicToggled(PAWN_SRC_PLAYER);
        Check(PawnBeatCursor() == 3 && g_TourPayoffLine && strcmp(g_TourPayoffLine, "tut_unmute") == 0,
              "payoff: the beat completes and its payoff is recorded in its own slot, not dropped behind the floating line");
        Tick(1200);
        Check(strcmp(DlgId(), "tut_promotion") == 0 && PawnBeatFlag(PAWN_BEAT_FLAG_PROMO), "payoff v1.97: the QUEUE HEAD presents before the payoff (section 4.2.3 order: one-shot queue, then payoff, then tut_done)");
        DismissViaClicks(); Tick(1300);
        Check(strcmp(DlgId(), "tut_unmute") == 0, "payoff v1.97: the payoff follows the queued one-shot");
        DismissViaClicks();
        // (b) the player leaves the game before the payoff is
        // presented: a floating line would die at the departure;
        // the payoff is owed and survives it
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = true;
        Tick(2000); // the accident line is up
        PawnNoteMusicToggled(PAWN_SRC_PLAYER); // the player toggles back while the line is still on screen
        Check(PawnBeatCursor() == 3 && g_TourPayoffLine != nullptr, "payoff: owed while its predecessor is still on screen");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(2100); // the departure
        Check(g_TourPayoffLine != nullptr, "payoff: the departure does NOT drop it");
        PawnNoteGameStarted();
        ui = UI_GAME; Tick(2200);
        Check(strcmp(DlgId(), "tut_resume") == 0, "payoff: the return is acknowledged first (the resume debt)");
        DismissViaClicks(); Tick(2300);
        Check(strcmp(DlgId(), "tut_unmute") == 0, "payoff: then the owed payoff presents in the new tour game");
        DismissViaClicks();
    }

    // ---------- the payoff across a restart: owed, seen, settled ----------
    {
        // the completion transaction rolls back whole on a failed save
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = true;
        Tick(1000);
        std::error_code ec;
        fs::create_directory("settings.txt.tmp", ec);
        PawnNoteMusicToggled(PAWN_SRC_PLAYER);
        Check(PawnBeatCursor() == 2 && g_AccidentOut && g_TourPayoffLine == nullptr,
              "payoff persist: a failed completion save rolls the whole record back - the accident stays outstanding");
        fs::remove_all("settings.txt.tmp", ec);
        PawnNoteMusicToggled(PAWN_SRC_PLAYER);
        Check(PawnBeatCursor() == 3 && FileContains("pawnbeat=4099"),
              "payoff persist: the next in-game toggle retries and lands the transaction (cursor 3 + the owed flag, one save)");
        // the process dies here, before the payoff is presented:
        // a fresh runtime must reconstitute it from the file alone
        ResetPawnWorld();
        LoadSettings();
        Check(g_TourPayoffLine == nullptr && PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF) && PawnTourPayoffOwed() && strcmp(PawnTourPayoffOwed(), "tut_unmute") == 0,
              "payoff persist: the record alone reconstitutes the owed payoff, direction included");
        ui = UI_GAME;
        PawnNoteGameStarted();
        Tick(1100);
        Check(strcmp(DlgId(), "tut_unmute") == 0 && !g_Dlg.complete,
              "payoff persist: the owed payoff is delivered fresh in the next session's tour game");
        Check(FileContains("pawnbeat=20483"),
              "payoff persist: its presentation marker was saved before the delivery (4099 + 16384)");
        // the process dies DURING the payoff
        ResetPawnWorld();
        LoadSettings();
        ui = UI_GAME;
        PawnNoteGameStarted();
        Tick(1200);
        Check(strcmp(DlgId(), "tut_unmute") == 0 && g_Dlg.complete && g_Dlg.revealed == g_Dlg.totalChars,
              "payoff persist: an interrupted payoff returns as a finished bubble, never a second delivery");
        DismissViaClicks(); Tick(1300);
        Check(FileContains("pawnbeat=3") && !PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF),
              "payoff persist: its dismissal settles the record - cursor 3, nothing owed");
    }

    // ---------- switching off settles the payoff debt, on disk ----------
    {
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = true;
        Tick(1000);
        PawnNoteMusicToggled(PAWN_SRC_PLAYER); // a payoff is now owed, and persisted
        Check(PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF) && FileContains("pawnbeat=4099"),
              "off persist: setup - a payoff is owed and on disk");
        ui = UI_SETTINGS;
        PawnSettingsRowAdjust(6, 1); // switch him off
        Check(g_Pawn.enabled == 0 && !PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF) && FileContains("pawnbeat=3"),
              "off persist: the off transaction itself clears the payoff bits in the saved record");
        ResetPawnWorld(); // a fresh process reads the file
        LoadSettings();
        Check(g_Pawn.enabled == 0 && PawnTourPayoffOwed() == nullptr,
              "off persist: the reloaded record owes nothing");
        ui = UI_SETTINGS;
        PawnSettingsRowAdjust(6, 1); // switch him back on
        Check(g_Pawn.enabled == 1, "off persist: he re-enables cleanly");
        ui = UI_GAME;
        PawnNoteGameStarted();
        Tick(1100);
        Check(strcmp(DlgId(), "tut_scene_key") == 0,
              "off persist: the abandoned payoff does not return - the tour simply offers its pending beat");
    }

    // ---------- the refusal, with a failing save behind it ----------
    {
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = RefusingTourToggle; musicOn = true;
        std::error_code ec;
        fs::create_directory("settings.txt.tmp", ec); // every save now fails
        Tick(1000);
        Check(PawnBeatCursor() == 3 && !FileContains("pawnbeat=3"),
              "refusal+savefail: the skip advances in memory even though its save failed (no player event could retry the beat)");
        fs::remove_all("settings.txt.tmp", ec);
        PawnNoteSceneChanged(); // the next state-changing note saves the record as it stands
        Check(FileContains("pawnbeat=4"), "refusal+savefail: the next successful save persists the record, skipped-to cursor included");
    }

    // ---------- poking an owed instruction: the nudge, never a dismissal ----------
    {
        // (owner's playtest ruling, 2 Dec) a beat line whose
        // action is still owed cannot be clicked away: the
        // poke completes a typing line, then earns the nudge -
        // he comments, repeats the key, and the instruction
        // returns when the nudge is dismissed
        TourFixture(3);
        ui = UI_GAME;
        PawnNoteGameStarted();
        Tick(1000);
        Check(strcmp(DlgId(), "tut_scene_key") == 0, "nudge: beat 3's instruction is up");
        ClickPawnGame(); // still typing: the click completes the reveal, the line stays
        Check(g_Dlg.active && g_Dlg.complete && strcmp(DlgId(), "tut_scene_key") == 0,
              "nudge: a click on a typing instruction completes it, never dismisses it");
        ClickPawnGame(); // the poke itself
        Check(!g_Dlg.active, "nudge: the poke takes the instruction down - for the nudge, not for good");
        Tick(1300);
        Check(strcmp(DlgId(), "tut_nudge_scene") == 0, "nudge: he comments and repeats the key (B)");
        DismissViaClicks();
        Tick(1400);
        Check(strcmp(DlgId(), "tut_scene_key") == 0, "nudge: dismissing the nudge brings the instruction back");
        // acting while the nudge is up still lands: poke again,
        // then press the key behind his comment
        ClickPawnGame(); // the re-offered line is typing again: the click completes it
        ClickPawnGame(); // the poke: the nudge returns
        Tick(1700);
        Check(strcmp(DlgId(), "tut_nudge_scene") == 0, "nudge: a second poke earns the nudge again");
        PawnNoteSceneChanged();
        Check(PawnBeatCursor() == 4, "nudge: the keypress lands even while he is mid-comment");
        Tick(1800); // no click: the fulfilled nudge retires itself and the tour carries on
        Check(strcmp(DlgId(), "tut_scene_done") == 0, "nudge: after the nudge, his room comment - not the old instruction - is what follows");
        DismissViaClicks();
        Tick(1900);
        Check(strcmp(DlgId(), "tut_hint") == 0, "nudge: and then the tour carries on to the next key");
    }

    // ---------- the move beat nudges too ----------
    {
        TourFixture(1);
        ui = UI_GAME;
        PawnNoteGameStarted();
        Tick(1000);
        Check(strcmp(DlgId(), "tut_first_move") == 0, "nudge: beat 1's instruction is up");
        ClickPawnGame();
        ClickPawnGame();
        Tick(1300);
        Check(strcmp(DlgId(), "tut_nudge_move") == 0, "nudge: poking him at the move beat repeats the assignment, not a key");
        DismissViaClicks();
        Tick(1400);
        Check(strcmp(DlgId(), "tut_first_move") == 0, "nudge: the move instruction returns after its nudge");
    }

    // ---------- the nudge follows the accident's direction ----------
    {
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = true; g_ToggleCalls = 0;
        Tick(1000); // the accident: he mutes, his line is up
        Check(strcmp(DlgId(), "tut_mute_accident") == 0, "nudge: the accident line is up (he muted)");
        ClickPawnGame(); // complete the reveal
        ClickPawnGame(); // the poke
        Tick(1300);
        Check(strcmp(DlgId(), "tut_nudge_unmute") == 0, "nudge: he muted it, so the nudge repeats M as the way back to music");
        DismissViaClicks();
        Tick(1400);
        Check(strcmp(DlgId(), "tut_mute_accident") == 0, "nudge: the accident line itself returns after the nudge");
        Check(g_ToggleCalls == 1, "nudge: the re-offer never re-performs the accident");
        // the inverted accident nudges the other way
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        musicOn = false;
        Tick(2000);
        Check(strcmp(DlgId(), "tut_mute_accident_on") == 0, "nudge: the inverted accident line is up (he unmuted)");
        ClickPawnGame();
        ClickPawnGame();
        Tick(2300);
        Check(strcmp(DlgId(), "tut_nudge_mute") == 0, "nudge: he unmuted it, so the nudge repeats M as the way back to quiet");
    }

    // ---------- completion-slot collisions: comments that overlap in one session ----------
    {
        // (review regressions, v1.93.1) the payoff slot holds
        // ONE pending comment; a comment on stage has already
        // consumed it. Dismissing the staged line must never
        // erase a comment that arrived while it was showing,
        // and the persisted music payoff outranks the slot
        // (a) H lands while the scene comment is showing
        TourFixture(3);
        ui = UI_GAME;
        PawnNoteGameStarted();
        Tick(1000); // tut_scene_key
        PawnNoteSceneChanged(); // beat 3 completes; the comment is owed
        DismissViaClicks(); // the completed instruction dismisses
        Tick(1100);
        Check(strcmp(DlgId(), "tut_scene_done") == 0, "collide: the scene comment is on stage");
        PawnNoteHintDisplayed(); // H lands behind his comment: beat 4 completes, the hint comment is owed
        Check(PawnBeatCursor() == 5 && g_TourPayoffLine && strcmp(g_TourPayoffLine, "tut_hint_done") == 0,
              "collide: the hint comment waits in the slot while the scene comment shows");
        DismissViaClicks(); // dismiss the SCENE comment
        Tick(1200);
        Check(strcmp(DlgId(), "tut_hint_done") == 0, "collide: dismissing the older comment does not erase the newer one");
        DismissViaClicks();
        Tick(1300);
        Check(strcmp(DlgId(), "tut_done") == 0, "collide: the farewell follows both comments, in order");
        DismissViaClicks(); Tick(1400);
        Check(g_Pawn.tour == 2, "collide: the tour completes after the full sequence");
        // (b) B lands while the music payoff is showing
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = true; g_ToggleCalls = 0;
        Tick(2000); // the accident
        PawnNoteMusicToggled(PAWN_SRC_PLAYER); // the payoff is owed
        DismissViaClicks(); // the completed accident line dismisses
        Tick(2100);
        Check(strcmp(DlgId(), "tut_unmute") == 0, "collide: the music payoff is on stage");
        PawnNoteSceneChanged(); // B lands behind it: beat 3 completes, the scene comment is owed
        Check(PawnBeatCursor() == 4 && g_TourPayoffLine && strcmp(g_TourPayoffLine, "tut_scene_done") == 0,
              "collide: the scene comment waits in the slot while the payoff shows");
        DismissViaClicks(); // dismiss the music payoff - its record settles on the next tick
        Tick(2200);
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF) && strcmp(DlgId(), "tut_scene_done") == 0,
              "collide: settling the payoff leaves the waiting scene comment untouched - it presents next");
        DismissViaClicks();
        Tick(2300);
        Check(strcmp(DlgId(), "tut_hint") == 0, "collide: and the tour carries on");
        // (c) a restart owes the music payoff with an empty
        // runtime slot; B lands before the service presents it
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = true; g_ToggleCalls = 0;
        Tick(3000);
        PawnNoteMusicToggled(PAWN_SRC_PLAYER); // pawnbeat=4099 on disk
        Check(FileContains("pawnbeat=4099"), "collide: setup - the owed payoff is persisted");
        ResetPawnWorld();
        LoadSettings(); // the fresh runtime: the record owes, the slot is empty
        ui = UI_GAME;
        PawnNoteGameStarted();
        PawnNoteSceneChanged(); // B in the first frame: the scene comment parks in the slot
        Check(PawnBeatCursor() == 4 && g_TourPayoffLine && strcmp(g_TourPayoffLine, "tut_scene_done") == 0,
              "collide: the scene comment is parked, the record still owes the music payoff");
        Tick(3100);
        Check(strcmp(DlgId(), "tut_unmute") == 0 && FileContains("pawnbeat=20484"),
              "collide: the persisted payoff wins - presented as itself, its marker saved over the advanced cursor (4100 + 16384, not shadowed by the slot)");
        DismissViaClicks();
        Tick(3200);
        Check(strcmp(DlgId(), "tut_scene_done") == 0, "collide: the parked scene comment follows it");
        // (d) H completes while a music payoff shows AND a
        // scene comment is pending: first-owed, first-shown -
        // the hint comment yields rather than overwriting
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = true; g_ToggleCalls = 0;
        Tick(4000);
        PawnNoteMusicToggled(PAWN_SRC_PLAYER);
        DismissViaClicks();
        Tick(4100);
        Check(strcmp(DlgId(), "tut_unmute") == 0, "collide: the music payoff is on stage again");
        PawnNoteSceneChanged(); // the scene comment takes the slot
        PawnNoteHintDisplayed(); // H completes the core behind both
        Check(PawnBeatCursor() == 5 && g_TourPayoffLine && strcmp(g_TourPayoffLine, "tut_scene_done") == 0,
              "collide: the pending scene comment is NOT overwritten by the hint comment (first-owed, first-shown)");
        DismissViaClicks(); // the payoff settles
        Tick(4200);
        Check(strcmp(DlgId(), "tut_scene_done") == 0, "collide: the scene comment still gets its moment");
        DismissViaClicks();
        Tick(4300);
        Check(strcmp(DlgId(), "tut_done") == 0, "collide: then the farewell - the yielded hint comment is gone by policy, not by accident");
    }

    // ---------- the scene beat's gate: a finished game cannot advance it ----------
    {
        TourFixture(3);
        ui = UI_GAME;
        gameOver = true;
        PawnNoteSceneChanged();
        Check(PawnBeatCursor() == 3, "gate B: a scene change on the game-over screen never completes the beat");
        gameOver = false; paused = true;
        PawnNoteSceneChanged();
        Check(PawnBeatCursor() == 3, "gate B: nor while paused");
        paused = false; reviewing = true;
        PawnNoteSceneChanged();
        Check(PawnBeatCursor() == 3, "gate B: nor while reviewing");
        reviewing = false;
        PawnNoteSceneChanged();
        Check(PawnBeatCursor() == 4, "gate B: the live game's scene change still completes it");
    }

    // ---------- slot ownership: line ids compare by value, never by address ----------
    {
        // (review regression, v1.93.1 round 2) two equal ids in
        // different buffers must be the same line to the
        // ownership checks - string-literal pooling is the
        // compiler's choice, not a guarantee, so the mirror is
        // deliberately carried in a buffer no pooling can share
        static char mirrorBuf[16];
        TourFixture(2);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = true; g_ToggleCalls = 0;
        Tick(1000); // the accident
        PawnNoteMusicToggled(PAWN_SRC_PLAYER); // the payoff is owed (record + slot mirror)
        DismissViaClicks();
        strcpy(mirrorBuf, "tut_unmute");
        g_TourPayoffLine = mirrorBuf; // the same id, from a foreign buffer
        Tick(1100);
        Check(strcmp(DlgId(), "tut_unmute") == 0, "value ids: the owed payoff presents");
        Check(g_TourPayoffLine == nullptr, "value ids: presenting the record retires its mirror even from a foreign buffer");
        DismissViaClicks();
        Tick(1200);
        Check(strcmp(DlgId(), "tut_scene_key") == 0, "value ids: the settled payoff never replays as a session comment - the tour carries on");
        // and the completion transaction recognises a
        // foreign-buffer mirror the same way
        TourFixture(4);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_Pawn.beat |= PAWN_BEAT_FLAG_PAYOFF; // a music payoff somehow still owed at the last beat; its runtime mirror is the foreign buffer
        strcpy(mirrorBuf, "tut_unmute");
        g_TourPayoffLine = mirrorBuf;
        PawnNoteHintDisplayed();
        Check(g_TourPayoffLine && strcmp(g_TourPayoffLine, "tut_hint_done") == 0,
              "value ids: the completion retires a foreign-buffer mirror and takes the slot for the hint comment");
    }

    // ---------- the hint beat nudges too ----------
    {
        // (the review's one non-blocking gap: beats 1-3 and
        // both accident directions had nudge chapters; beat 4
        // was the untested fifth)
        TourFixture(4);
        ui = UI_GAME;
        PawnNoteGameStarted();
        Tick(1000);
        Check(strcmp(DlgId(), "tut_hint") == 0, "nudge: beat 4's instruction is up");
        ClickPawnGame(); // complete the reveal
        ClickPawnGame(); // the poke
        Tick(1100);
        Check(strcmp(DlgId(), "tut_nudge_hint") == 0, "nudge: poking him at the hint beat repeats the key (H)");
        PawnNoteHintDisplayed(); // the hint lands while he is mid-comment
        Check(PawnBeatCursor() == 5, "nudge: the displayed hint completes the core behind the nudge");
        Tick(1200); // no click: the fulfilled nudge retires itself and the tour carries on
        Check(strcmp(DlgId(), "tut_hint_done") == 0, "nudge: what follows is his hint comment - the old instruction does not return");
        DismissViaClicks();
        Tick(1300);
        Check(strcmp(DlgId(), "tut_done") == 0, "nudge: then the farewell");
    }

    // ---------- carry-on: a fulfilled instruction retires itself ----------
    {
        // (owner's ruling, 2 Dec) the whole tour walks on
        // keypresses alone - once the button he asked for is
        // pressed, no click on him is needed to move on
        TourFixture(1);
        ui = UI_GAME;
        PawnNoteGameStarted();
        g_TourToggleHook = TestTourToggle; musicOn = true; g_ToggleCalls = 0;
        Tick(1000);
        Check(strcmp(DlgId(), "tut_first_move") == 0, "carry-on: the move instruction is up");
        Check(!g_Dlg.complete, "carry-on: it is still typing when the move lands (the fast-action contract: acting is the acknowledgement)");
        PawnNoteMove(PAWN_SRC_PLAYER, false, false); // the move lands - no click follows
        Tick(1100);
        Check(strcmp(DlgId(), "tut_mute_accident") == 0, "carry-on: the move instruction retired itself and the accident speaks");
        PawnNoteMusicToggled(PAWN_SRC_PLAYER); // M is pressed - no click follows
        Tick(1200);
        Check(strcmp(DlgId(), "tut_unmute") == 0, "carry-on: the accident line retired itself and his comment speaks");
        DismissViaClicks(); // a comment still dismisses by click - it waits for no action
        Tick(1300);
        Check(strcmp(DlgId(), "tut_scene_key") == 0, "carry-on: the next instruction follows the comment's dismissal");
        PawnNoteSceneChanged(); // B is pressed - no click follows
        Tick(1400);
        Check(strcmp(DlgId(), "tut_scene_done") == 0, "carry-on: the scene instruction retired itself and his room comment speaks");
        DismissViaClicks();
        Tick(1500);
        Check(strcmp(DlgId(), "tut_hint") == 0, "carry-on: the hint instruction follows");
        PawnNoteHintDisplayed(); // H is pressed - no click follows
        Tick(1600);
        Check(strcmp(DlgId(), "tut_hint_done") == 0, "carry-on: the hint instruction retired itself and his comment speaks");
        DismissViaClicks();
        Tick(1700);
        Check(strcmp(DlgId(), "tut_done") == 0, "carry-on: and the farewell closes the walk");
    }

    // ---------- the stale nudge: a poke outrun by its own keypress ----------
    {
        // (ChatGPT's v1.93.2 review) the poke and the keypress
        // land inside one service gap: the nudge must never be
        // presented for a beat that is no longer owed
        TourFixture(3);
        ui = UI_GAME;
        Tick(3600);
        Check(strcmp(DlgId(), "tut_scene_key") == 0, "stale nudge: the scene instruction is up");
        ClickPawnGame(); // completes the reveal
        Check(g_Dlg.active && g_Dlg.complete, "stale nudge: the instruction stands revealed");
        ClickPawnGame(); // the poke: the instruction comes down, a nudge is owed...
        Check(!g_Dlg.active, "stale nudge: the poke took the instruction down");
        PawnNoteSceneChanged(); // ...but B lands BEFORE the service processes the dismissal
        Check(PawnBeatCursor() == 4, "stale nudge: the keypress still completes the beat");
        Tick(6100);
        Check(strcmp(DlgId(), "tut_scene_done") == 0, "stale nudge: no nudge for a fulfilled beat - his room comment speaks instead");
        Check(g_TourShow != TSHOW_NUDGE, "stale nudge: the nudge was discarded, never presented");
    }

    // ---------- beat-0 detours: ignored, he comments - per destination ----------
    {
        // (owner's addition, 2 Dec) he asks for a new game; the
        // player goes somewhere else instead. Each destination
        // earns its own comment on the return to Main, once per
        // tour run - and the New Game row wears his marker the
        // whole time (draw-side; its band is asserted in ui_tests)
        TourFixture(0);
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(1000);
        Check(strcmp(DlgId(), "tut_start_game") == 0, "detour: the start line is up");
        ui = UI_SETTINGS; // the player rearranges the furniture instead
        Tick(1100);
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(1200);
        Check(strcmp(DlgId(), "tut_detour_settings") == 0, "detour: Settings earns its own comment on the return");
        DismissViaClicks();
        Tick(1300);
        Check(strcmp(DlgId(), "tut_start_game") == 0, "detour: after the comment, he asks again");
        ui = UI_SETTINGS; // a second trip to the same place
        Tick(1400);
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(1500);
        Check(strcmp(DlgId(), "tut_start_game") == 0, "detour: the same destination never comments twice in a run");
        ui = UI_GRAPHICS;
        Tick(1600);
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(1700);
        Check(strcmp(DlgId(), "tut_detour_graphics") == 0, "detour: Graphics earns a different comment");
        DismissViaClicks();
        Tick(1800);
        ui = UI_CONTROLS;
        Tick(1900);
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(2000);
        Check(strcmp(DlgId(), "tut_detour_controls") == 0, "detour: and Controls gets his job joke");
        DismissViaClicks();
        Tick(2100);
        // past beat 0 the machinery is silent: the same trip at
        // beat 1 earns nothing
        g_Pawn.beat = 1;
        ui = UI_SETTINGS;
        Tick(2200);
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(2300);
        Check(strcmp(DlgId(), "tut_detour_settings") != 0 && g_TourDetourLine == nullptr, "detour: at beat 1 a Settings trip is just a Settings trip");
    }

    // ---------- the queued detour: a busy stage cannot spend it ----------
    {
        // (ChatGPT's v1.93.3 review) the note's stated guarantee:
        // a detour queued while the player flashes through Main
        // undelivered stays queued for the next arrival
        TourFixture(0);
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(3000);
        Check(strcmp(DlgId(), "tut_start_game") == 0, "queued detour: the start line is up");
        ui = UI_SETTINGS;
        Tick(3100); // the detour queues - behind the crossroads question the Settings entry itself now triggers (section 5.3)
        Check(strcmp(DlgId(), "crossroads_tour") == 0 && g_TourDetourLine != nullptr, "queued detour v1.97: the crossroads question owns the Settings stage; the detour comment queues behind it, unspoken");
        DismissViaClicks(); Tick(3150); // dismissing the question is decline-for-visit: the stage frees, the detour stays queued for Main
        ui = UI_MENU; menuPage = MenuPage::Main;
        PawnSpeak("tut_promotion", PRIO_TOUR, 3200); // a protected line holds the stage as he returns
        Tick(3250);
        Check(strcmp(DlgId(), "tut_promotion") == 0 && g_TourDetourLine != nullptr, "queued detour: a busy stage leaves the comment queued, unspoken");
        ui = UI_SETTINGS;
        Tick(3300); // he leaves again, the comment still undelivered
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(3400);
        Check(strcmp(DlgId(), "tut_detour_settings") == 0, "queued detour: on the next free arrival it is delivered");
        DismissViaClicks();
        Tick(3500);
        Check(strcmp(DlgId(), "tut_start_game") == 0, "queued detour: and only then does he ask again - delivered once, in order");
    }

    // ---------- wandering off, and the resume ----------
    {
        TourFixture(1);
        ui = UI_GAME;
        PawnNoteGameStarted();
        Tick(1000);
        Check(strcmp(DlgId(), "tut_first_move") == 0, "wander: the tour is running in the game");
        ui = UI_SETTINGS; Tick(1100); // a pause trip to Settings and back is NOT wandering
        ui = UI_GAME; Tick(1200);
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_RESUME), "wander: the pause-Settings round trip records no departure");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1300); // arriving at Main ends the game context
        Check(PawnBeatFlag(PAWN_BEAT_FLAG_RESUME) && strcmp(DlgId(), "tut_wandered_off") == 0,
              "wander: the Main arrival speaks tut_wandered_off once and records the resume debt");
        DismissViaClicks(); Tick(1400);
        Check(!g_Dlg.active, "wander: the wandered line does not repeat in the same visit");
        PawnNoteGameStarted();
        ui = UI_GAME; Tick(1500);
        Check(strcmp(DlgId(), "tut_resume") == 0 && !PawnBeatFlag(PAWN_BEAT_FLAG_RESUME),
              "wander: the next tour game opens with tut_resume and the debt is paid");
    }

    // ---------- game over cuts presence at once ----------
    {
        TourFixture(1);
        ui = UI_GAME;
        PawnNoteGameStarted();
        Tick(1000);
        Check(strcmp(DlgId(), "tut_first_move") == 0, "gameover: a beat line is up in the live game");
        gameOver = true; Tick(1100);
        Check(!g_Dlg.active && !PawnTourGate(), "gameover: the line dies with the game and the gate closes the same tick");
        DrawOnce();
        Check(!g_BubShownValid && !ClickPawnGame(), "gameover: nothing of his is drawn or clickable on the finished game");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1200);
        Check(strcmp(DlgId(), "tut_game_finished") == 0, "gameover v1.97: reaching the menus after a FINISHED game is a departure with tut_game_finished, not the wandered line (section 3.6)");
    }

    // ---------- tut_done: the persisted presentation marker + static restoration ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        g_Pawn.tour = 1; g_Pawn.beat = 773; // core complete, floating retired, tut_done not yet presented
        SaveSettings();
        std::error_code ec0;
        fs::create_directory("settings.txt.tmp", ec0); // every save now fails
        Tick(1000); Tick(1100);
        Check(!g_Dlg.active && !PawnBeatFlag(PAWN_BEAT_FLAG_DONE),
              "done checked: with the marker's save obstructed, tut_done is NOT delivered and the flag rolls back - the service retries instead");
        fs::remove_all("settings.txt.tmp", ec0);
        Tick(1200);
        Check(strcmp(DlgId(), "tut_done") == 0 && !g_Dlg.complete,
              "done persist: the first presentation is a real delivery (the typewriter runs), not a restoration");
        Check(FileContains("pawnbeat=2821"),
              "done persist: the presentation is recorded in the packed record (773 + the DONE flag) behind its save, before the line is dismissed");
        // the process dies during the delivery. A fresh process
        // starts here: every runtime flag is rebuilt from the
        // file alone - nothing is set by hand
        ResetPawnWorld();
        LoadSettings();
        Check(g_Pawn.tour == 1 && PawnBeatCursor() == 5 && PawnBeatFlag(PAWN_BEAT_FLAG_DONE) && !g_TutDonePresented,
              "done persist: the fresh runtime has presented nothing, but the record remembers the presentation");
        Tick(1300);
        Check(strcmp(DlgId(), "tut_done") == 0 && g_Dlg.complete && g_Dlg.revealed == g_Dlg.totalChars,
              "done restore: an interrupted tut_done returns as a finished bubble, never a second delivery");
        std::error_code ec;
        fs::create_directory("settings.txt.tmp", ec);
        DismissViaClicks(); Tick(1400);
        Check(g_Pawn.tour == 1 && strcmp(DlgId(), "tut_done") == 0,
              "done restore: a failed final save leaves the tour In progress and re-presents tut_done for its retry");
        fs::remove_all("settings.txt.tmp", ec);
        DismissViaClicks(); Tick(1500);
        Check(g_Pawn.tour == 2 && FileContains("pawntour=2"), "done restore: the retried dismissal records Completed");
    }

    // ---------- the Settings tour row: Resume / End / Replay ----------
    {
        TourFixture(2);
        ui = UI_SETTINGS; settingsReturn = 1; // opened over a paused game
        PawnSettingsRowActivate(8); // Resume presented by default
        Check(ui == UI_GAME && g_Pawn.tour == 1, "row resume: Resume returns to the game it was opened over, tour untouched");
        ui = UI_SETTINGS;
        PawnSettingsRowAdjust(8, 1);
        Check(SettingsRowLabel(8) == "Guider's tour: End tour", "row end: the arrows flip the presented action to End tour");
        PawnSettingsRowActivate(8);
        Check(g_Pawn.tour == 3 && menuStatus == "the tour has ended" && SettingsRowLabel(8) == "Guider's tour: Start"
              && !PawnSettingsRowAdjustable(8),
              "row end: End tour ends quietly (no tut_done), effective at once - and the state is Ended (3), never Completed: the row offers a fresh Start");
        PawnSettingsRowActivate(8); // Start again, from Ended
        Check(g_Pawn.tour == 1 && g_Pawn.beat == 0 && FileContains("pawntour=1") && SettingsRowLabel(8) == "Guider's tour: Start",
              "row restart: Start after an End restarts the tour at beat 0 behind its save, consent/defer preserved");
        // Start behind a failed save
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.tour = 0;
        std::error_code ec;
        fs::create_directory("settings.txt.tmp", ec);
        PawnSettingsRowActivate(8);
        Check(g_Pawn.tour == 0 && menuStatus == "the tour choice could not be saved",
              "row start fail: a failed Start save changes nothing and says so");
        fs::remove_all("settings.txt.tmp", ec);
        g_Pawn.enabled = 0;
        Check(SettingsRowLabel(8) == "Guider's tour: he is switched off", "row off: while he is off, the row says so");
        PawnSettingsRowActivate(8);
        Check(g_Pawn.tour == 0, "row off: and stays inert");
        menuStatus.clear();
    }

    // ---------- Phase 3 stage 1: records, migration, the state split ----------
    {
        ResetPawnWorld();
        Check(PawnSettingsParse("pawnguide=12345") && g_Pawn.guide == 12345, "records: pawnguide parses and lands");
        Check(PawnSettingsParse("pawnstats=20261202") && g_Pawn.stats == 20261202, "records: pawnstats parses and lands");
        Check(PawnSettingsParse("pawnguide=-4") && g_Pawn.guide == 0, "records: a negative guide clamps to the initial value");
        Check(PawnSettingsParse("pawntour=9") && g_Pawn.tour == 3, "records: the tour clamp is four-valued now");
        // legacy migration (post-parse, per ChatGPT's caution)
        g_Pawn = PawnState(); g_Pawn.tour = 2; g_Pawn.beat = 5;
        PawnSettingsLoaded();
        Check(g_Pawn.tour == 3, "migration: a legacy pawntour=2 without bit 15 loads as Ended");
        g_Pawn.tour = 2; g_Pawn.beat = 5 | (1 << 15);
        PawnSettingsLoaded();
        Check(g_Pawn.tour == 2, "migration: pawntour=2 WITH bit 15 stays naturally Completed");
        g_Pawn.tour = 1; PawnSettingsLoaded();
        Check(g_Pawn.tour == 1, "migration: an in-progress tour is untouched");
        menuStatus.clear();
    }

    // ---------- Phase 3 stage 1: the review's exact sequence - complete, Replay, End ----------
    {
        TourFixture(2);
        g_Pawn.tour = 2; g_Pawn.beat = 5 | (1 << 11) | (1 << 15); // the state the completion transaction leaves: Completed, history standing
        ui = UI_SETTINGS;
        Check(SettingsRowLabel(8) == "Guider's tour: Completed - Replay", "state split: a naturally completed tour offers Replay");
        PawnSettingsRowActivate(8); // Replay
        Check(g_Pawn.tour == 1 && PawnBeatCursor() == 0 && PawnTourNaturalEver(), "state split: Replay restarts the run and the history bit survives it");
        PawnSettingsRowAdjust(8, 1); // arm End
        PawnSettingsRowActivate(8); // End the replay
        Check(g_Pawn.tour == 3 && SettingsRowLabel(8) == "Guider's tour: Start", "state split: End after a Replay lands on Ended - the row offers Start, not Replay");
        Check(PawnTourNaturalEver(), "state split: and the history bit STILL stands - the joke gate keeps its eligibility");
        menuStatus.clear();
    }

    // ---------- Phase 3 stage 1: the guide row and mutual exclusion ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1;
        ui = UI_SETTINGS;
        Check(SettingsRowLabel(9) == "Guider's guide: he will ask you here", "guide row: while his question is unanswered, the row says so");
        PawnSettingsRowActivate(9);
        Check(PawnGuideState() == 0 && menuStatus == "he has a question for you first - it appears on this page", "guide row: no bypass around the offer");
        g_Pawn.guide = 2 << PAWN_GUIDE_OFFER_SHIFT; // the offer answered Later: guide Not started, offer resolved
        Check(SettingsRowLabel(9) == "Guider's guide: Start", "guide row: an answered offer unlocks Start");
        { string dl[2]; Check(WrapDescLines(PawnSettingsRowDesc(9), 700, 700, dl) <= 2, "guide row: its description fits the two-line help area at the reference size"); }
        PawnSettingsRowActivate(9); // Start
        Check(PawnGuideState() == 1 && PawnGuideCursor() == 0 && FileContains("pawnguide="), "guide row: Start begins the guide at chapter 0 behind its save");
        Check(SettingsRowLabel(9) == "Guider's guide: Start", "guide row: at chapter 0 the honest word is Start (the tour row's lesson)");
        // exclusion: the tour cannot start while the guide runs
        PawnSettingsRowActivate(8);
        Check(g_Pawn.tour == 0 && menuStatus == "his Settings guide is in progress - finish it or end it first", "exclusion: the tour's Start is refused while the guide is in progress - at the transition, not just the row");
        // the guide's own End, armed by its arrows
        PawnSettingsRowAdjust(9, 1);
        Check(SettingsRowLabel(9) == "Guider's guide: End guide", "guide row: the armed End names itself");
        PawnSettingsRowActivate(9);
        Check(PawnGuideState() == 3 && SettingsRowLabel(9) == "Guider's guide: Start", "guide row: End guide lands on Ended, and the row offers a fresh Start");
        // and the reverse exclusion: with the tour running, the guide cannot start
        PawnSettingsRowActivate(8); // tour Start (guide is Ended now, so this is allowed)
        Check(g_Pawn.tour == 1, "exclusion: the tour starts once the guide has ended");
        PawnSettingsRowActivate(9);
        Check(PawnGuideState() == 3 && menuStatus == "his tour is in progress - finish it or end it first", "exclusion: the guide's Start is refused while the tour is in progress");
        menuStatus.clear();
    }

    // ---------- Phase 3 fix round: silence cleanup + Resume exclusion ----------
    {
        // P2: silence clears the guide row's armed End, exactly
        // as PawnRuntimeClear does - the guide's PROGRESS is not
        // presentation and must survive; the armed End must not
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1;
        g_Pawn.guide = (2 << PAWN_GUIDE_OFFER_SHIFT); PawnGuideWrite(1, 2, false); // guide In progress, at chapter 2
        PawnSettingsRowAdjust(9, 1); // arm End on the guide row
        Check(SettingsRowLabel(9) == "Guider's guide: End guide", "silence cleanup: End arms on the guide row");
        PawnSettingsRowAdjust(6, -1); // switch him off: PawnSilence runs
        Check(!g_Pawn.enabled, "silence cleanup: the toggle switched him off");
        PawnSettingsRowAdjust(6, 1); // back on, in the same family visit
        Check(g_Pawn.enabled && PawnGuideState() == 1 && PawnGuideCursor() == 2, "silence cleanup: the guide's progress survives the off/on round trip");
        Check(SettingsRowLabel(9) == "Guider's guide: Resume", "silence cleanup: the armed End presentation does not survive silence");

        // Resume exclusion: Start and Replay already refused a
        // running guide; a restored pair of In-progress records
        // must not let the tour row's Resume walk past it either
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1;
        g_Pawn.tour = 1; g_Pawn.beat = 1; // tour In progress, past beat 0
        g_Pawn.guide = (2 << PAWN_GUIDE_OFFER_SHIFT); PawnGuideWrite(1, 0, false); // the guide In progress too
        ui = UI_SETTINGS; settingsReturn = 0; // Back would land on the Main menu
        menuStatus.clear();
        PawnSettingsRowActivate(8); // unarmed: the Resume branch
        Check(ui == UI_SETTINGS && menuStatus == "his Settings guide is in progress - finish it or end it first", "exclusion: the tour's Resume is refused while the guide is in progress");
        PawnGuideWrite(3, 0, false); // the guide ends
        menuStatus.clear();
        PawnSettingsRowActivate(8);
        Check(ui == UI_MENU, "exclusion: Resume still returns once no guide runs");
        menuStatus.clear();
    }

    // ---------- Phase 3 stage 1: family presentation ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1;
        g_Pawn.guide = (2 << PAWN_GUIDE_OFFER_SHIFT) | 1; // offer answered, guide In progress
        ui = UI_SETTINGS;
        Check(PawnFamilyPresent(), "family: he is present on Settings while the guide runs");
        PawnSpeak("poke_1", PRIO_TOUR, 1000);
        DrawOnce();
        Check(g_BubShownValid, "family: the draw pass renders his bubble on Settings");
        float cx = (g_BubShown[0] + g_BubShown[2]) / 2, cy = (g_BubShown[1] + g_BubShown[3]) / 2;
        Check(PawnClickAt(cx, cy), "family: a click on his bubble is his, not a row's");
        Tick(1100);
        DismissViaClicks();
        Check(!g_Dlg.active, "family: clicks dismiss the line on Settings");
        ui = UI_GRAPHICS;
        Check(PawnFamilyPresent(), "family: and present on Graphics - one family");
        g_Pawn.guide = (2 << PAWN_GUIDE_OFFER_SHIFT) | 0; // guide Not started, no offer up
        ui = UI_SETTINGS;
        Check(!PawnFamilyPresent(), "family: no guide, no offer - he is not on the family pages");
        // geometry (Stage 2, ChatGPT's P1 gate): his cell and
        // his bubble's MAX rect are measured against the REAL
        // ComputeSettingsLayout of each page - every row's hit
        // band, the title ink, the description ink at its worst
        // (the Guider rows' two lines), the centred footer/status
        // ink, and (Graphics) the inspector card. The Stage 1
        // shell-plate assertions are gone: the shell plate was
        // never the constraint that mattered.
        Check(ComputeSettingsLayout(800, 700, 1).mode == 0, "family geometry: 800x700 sits on the narrow side of the Graphics two-column breakpoint");
        Check(ComputeSettingsLayout(1024, 768, 1).mode == 1, "family geometry: 1024x768 is two-column Graphics");
        auto rectHit = [](float ax0, float ay0, float ax1, float ay1, float bx0, float by0, float bx1, float by1) {
            return ax0 < bx1 && bx0 < ax1 && ay0 < by1 && by0 < ay1;
        };
        const int fsizes[5][2] = { {1600, 900}, {1280, 720}, {1024, 768}, {700, 700}, {800, 700} };
        for (int sz = 0; sz < 5; sz++) {
            int w = fsizes[sz][0], h = fsizes[sz][1];
            for (int kind = 0; kind <= 1; kind++) {
                SettingsLayout PL = ComputeSettingsLayout(w, h, kind);
                PawnLayout FL = ComputePawnLayoutFamily(w, h, kind);
                float s = FL.s;
                Check(FL.bubX1 > FL.bubX0 && FL.cellX1 > FL.cellX0 && FL.bubTextW > 0, "family geometry: a viable placement at every established size, both pages");
                const float pawnRects[2][4] = {
                    { FL.cellX0, FL.cellY0, FL.cellX1, FL.cellY1 },
                    { FL.bubX0, FL.bubY0, FL.bubX1, FL.bubY1 },
                };
                bool clear = true;
                for (int pr = 0; pr < 2 && clear; pr++) {
                    for (int r = 0; r < PL.rows; r++)
                        if (rectHit(pawnRects[pr][0], pawnRects[pr][1], pawnRects[pr][2], pawnRects[pr][3],
                                    PL.rowHitX0[r], PL.rowBandBot[r], PL.rowHitX1[r], PL.rowBandTop[r])) clear = false;
                    // the title ink (full width, conservative): cap height ~16s over its baseline
                    if (rectHit(pawnRects[pr][0], pawnRects[pr][1], pawnRects[pr][2], pawnRects[pr][3],
                                0, PL.titleBase, (float)w, PL.titleBase + 16.0f * s)) clear = false;
                    // the description ink at its worst: left-aligned inside the plate, two lines under descBase, running to the plate's right edge
                    { float plateL = w / 2.0f - (kind == 1 && PL.mode == 1 ? 422.0f : 334.0f) * s;
                      float plateR = w / 2.0f + (kind == 1 && PL.mode == 1 ? 422.0f : 334.0f) * s;
                      if (rectHit(pawnRects[pr][0], pawnRects[pr][1], pawnRects[pr][2], pawnRects[pr][3],
                                  plateL + 20.0f * s, PL.descBase - 34.0f * s, plateR, PL.descBase + 5.0f * s)) clear = false; }
                    // the footer/status ink: centred text, modelled generously at +/-340s around the centre
                    if (rectHit(pawnRects[pr][0], pawnRects[pr][1], pawnRects[pr][2], pawnRects[pr][3],
                                w / 2.0f - 340.0f * s, PL.foot2Base - 4.0f * s, w / 2.0f + 340.0f * s, PL.foot1Base + 14.0f * s)) clear = false;
                    // the Graphics inspector card: the plate's full width, 40s..146s
                    if (kind == 1) {
                        float plateW2 = PL.mode == 1 ? 422.0f * s : 334.0f * s;
                        if (rectHit(pawnRects[pr][0], pawnRects[pr][1], pawnRects[pr][2], pawnRects[pr][3],
                                    w / 2.0f - plateW2, 40.0f * s, w / 2.0f + plateW2, 146.0f * s)) clear = false;
                    }
                }
                Check(clear, "family geometry: cell + bubble clear of every row hit band, title, descriptions, footer and the inspector card (real layouts)");
                // the mode map the design promises: margin only
                // where the page's plate leaves a real margin
                // (Settings at wide sizes), the top strip elsewhere
                bool marginMode = FL.cellY0 < 10.0f * s && FL.cellY1 < h / 2.0f;
                Check(!marginMode && FL.cellY1 > h / 2.0f, "family geometry v1.97: TOP placement on BOTH pages at every size - MARGIN is retired (section 6.3)");
                // every guide line wraps inside the bubble this
                // page actually gives him (4 lines fit the
                // Settings spans; the Graphics top span holds 3)
                bool wrapOk = true;
                static const char* const guideIds[17] = { "guide_offer", "guide_later", "guide_sound", "guide_camera_scene", "guide_uianim",
                    "guide_preset", "guide_quality", "guide_potato", "guide_looks", "guide_shadows", "guide_screen", "guide_his_rows",
                    "guide_offswitch", "guide_done", "joke_bubble", "joke_budget", "joke_complaints" };
                for (int li = 0; li < 17; li++) {
                    string out[4];
                    int n = PawnWrapText(PawnLineText(guideIds[li]), FL.bubTextW, h, out);
                    if (n > (kind == 1 ? 3 : 4)) wrapOk = false;
                }
                Check(wrapOk, "family geometry: every guide line wraps within the page's own bubble span");
            }
        }
        // the collapse fallback: at widths where even the top
        // bubble would fold up (and the pages' own plates have
        // long overflowed the window), there is no placement
        { PawnLayout FL = ComputePawnLayoutFamily(160, 700, 0);
          Check(FL.bubX1 <= FL.bubX0 && FL.cellX1 <= FL.cellX0 && !PawnFamilyLayoutViable(160, 700, 0), "family geometry v1.97: a width whose bubble span falls under the 72s floor collapses to no placement");
          Check(PawnFamilyLayoutViable(700, 700, 0) && PawnFamilyLayoutViable(700, 700, 1), "family geometry: the reference size is viable on both pages"); }
        // click-swallowing, functionally: with the guide live at
        // the reference size, a click at a row's hit-band centre
        // is NOT his on either page (ui.cpp consults him first,
        // so this is the defect class itself)
        {
            ResetPawnWorld();
            g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1;
            g_Pawn.guide = (2 << PAWN_GUIDE_OFFER_SHIFT) | 1;
            winW = 700; winH = 700;
            ui = UI_SETTINGS;
            PawnSpeak("guide_sound", PRIO_TOUR, 1000);
            DrawOnce();
            SettingsLayout PL = ComputeSettingsLayout(700, 700, 0);
            Check(!PawnClickAt((PL.rowHitX0[0] + PL.rowHitX1[0]) / 2, (PL.rowBandBot[0] + PL.rowBandTop[0]) / 2), "family clicks: a Settings row centre is not swallowed by him");
            Check(ClickBubble(), "family clicks: his bubble centre is still his");
            ui = UI_GRAPHICS;
            DrawOnce();
            SettingsLayout PG = ComputeSettingsLayout(700, 700, 1);
            Check(!PawnClickAt((PG.rowHitX0[0] + PG.rowHitX1[0]) / 2, (PG.rowBandBot[0] + PG.rowBandTop[0]) / 2), "family clicks: a Graphics row centre is not swallowed by him");
            PawnDialogueStop();
        }
        winW = 1600; winH = 900;
        menuStatus.clear();
    }

    // ---------- in-game clicks: his regions, and only his ----------
    {
        TourFixture(1);
        ui = UI_GAME;
        PawnNoteGameStarted();
        Tick(1000);
        Check(strcmp(DlgId(), "tut_first_move") == 0 && !g_Dlg.complete, "game click: a beat line is delivering");
        Check(ClickPawnGame() && g_Dlg.complete, "game click: clicking HIM completes the line (the two-click rule works in game)");
        Check(ClickPawnGame() && !g_Dlg.active, "game click: the second click takes an owed instruction down (for its nudge - the v1.93.1 ruling; the dismissal reading predates it)");
        Check(!PawnClickAt(10, winH - 10), "game click: a click far from his corner falls through to the board");
        paused = true;
        Check(!ClickPawnGame(), "game click: while paused his regions are dead (the gate is closed)");
        paused = false;
    }

    // ---------- game layout: raised clear of the real HUD ----------
    {
        auto overlap = [](float ax0, float ay0, float ax1, float ay1, float bx0, float by0, float bx1, float by1) {
            return ax0 < bx1 && bx0 < ax1 && ay0 < by1 && by0 < ay1;
        };
        const int sizes[4][2] = { {700, 700}, {1280, 720}, {1536, 864}, {1920, 1080} };
        bool raiseOk = true, clear = true;
        for (int si = 0; si < 4; si++) {
            int w = sizes[si][0], h = sizes[si][1];
            PawnLayout G = ComputePawnLayoutGame(w, h);
            PawnLayout M = ComputePawnLayout(w, h);
            float s = G.s;
            if (fabsf((G.cellY0 - M.cellY0) - PAWN_GAME_RAISE_S * s) > 0.01f || fabsf((G.bubY0 - M.bubY0) - PAWN_GAME_RAISE_S * s) > 0.01f
                || fabsf(G.cellX0 - M.cellX0) > 0.01f || fabsf(G.bubX1 - M.bubX1) > 0.01f) raiseOk = false;
            const float rects[2][4] = {
                { G.cellX0, G.cellY0, G.cellX1, G.cellY1 },
                { G.bubX0, G.bubY0, G.bubX1, G.bubY1 },
            };
            // the HUD at its worst: a long status on the plate, a
            // long clock pair, the side plate fully expanded with
            // eval/material/theme lines and eleven move rows, and
            // the promotion backdrop
            float targets[5][4];
            int nt = 0;
            HUDContent hc;
            hc.nameW = "White"; hc.nameB = "Black"; hc.clockW = "10:00"; hc.clockB = "9:58";
            hc.status = "Hint: Qxh7+ sacrifices the queen for a long and winding combination";
            hc.evalLine = "Eval +1.23 (depth 4)"; hc.matLine = "Material: +P"; hc.clockThemeLine = "Clock: 10+5 - Theme: Classic";
            for (int r = 0; r < 11; r++) hc.moveRows.push_back("12. Nf3 Nc6");
            hc.expanded = true;
            HUDLayout HL = ComputeHUDLayout(w, h, hc);
            targets[nt][0] = w / 2.0f - HL.statusW / 2; targets[nt][1] = HL.statusBot; targets[nt][2] = w / 2.0f + HL.statusW / 2; targets[nt][3] = HL.statusBot + 32 * s; nt++; // the status plate
            targets[nt][0] = HL.wX0; targets[nt][1] = HL.plateTop - HL.plateH; targets[nt][2] = HL.wX0 + HL.wW; targets[nt][3] = HL.plateTop; nt++; // the white clock plate
            targets[nt][0] = HL.bX0; targets[nt][1] = HL.plateTop - HL.plateH; targets[nt][2] = HL.bX0 + HL.bW; targets[nt][3] = HL.plateTop; nt++; // the black clock plate
            targets[nt][0] = HL.sideX0; targets[nt][1] = HL.sideBot; targets[nt][2] = HL.sideX1; targets[nt][3] = HL.sideTop; nt++; // the side plate, fully expanded
            PromoLayout P = ComputePromoLayout(w, h);
            targets[nt][0] = (float)P.backX0; targets[nt][1] = (float)P.backY0; targets[nt][2] = (float)P.backX1; targets[nt][3] = (float)P.backY1; nt++; // the promotion backdrop
            for (int r = 0; r < 2; r++)
                for (int t = 0; t < nt; t++)
                    if (overlap(rects[r][0], rects[r][1], rects[r][2], rects[r][3], targets[t][0], targets[t][1], targets[t][2], targets[t][3])) {
                        clear = false;
                        printf("  game-layout overlap at %dx%d: pawn rect %d vs HUD target %d [%.0f,%.0f]-[%.0f,%.0f]\n", w, h, r, t,
                               targets[t][0], targets[t][1], targets[t][2], targets[t][3]);
                    }
        }
        Check(raiseOk, "game layout: exactly the menu geometry raised by the fixed offset (4 sizes)");
        Check(clear, "game layout: his cell + bubble overlap NO HUD element at worst-case contents (4 sizes)");
    }

    // ---------- Phase 3 stage 2: the target translation ----------
    {
        Check(PawnTargetForRow(UI_SETTINGS, 0) == PGT_SETTINGS_MUSIC && PawnTargetForRow(UI_SETTINGS, 1) == PGT_SETTINGS_MUSIC, "targets: the volume rows are the sound chapter's");
        Check(PawnTargetForRow(UI_SETTINGS, 2) == PGT_SETTINGS_CAMERA && PawnTargetForRow(UI_SETTINGS, 3) == PGT_SETTINGS_CAMERA && PawnTargetForRow(UI_SETTINGS, 4) == PGT_SETTINGS_CAMERA, "targets: camera speed, scene and board theme form one group");
        Check(PawnTargetForRow(UI_SETTINGS, 5) == PGT_SETTINGS_UIANIM && PawnTargetForRow(UI_SETTINGS, 6) == PGT_GUIDE_OFFSWITCH, "targets: UI animations, and his own switch");
        Check(PawnTargetForRow(UI_SETTINGS, 7) == PGT_GUIDE_HIS_ROWS && PawnTargetForRow(UI_SETTINGS, 8) == PGT_GUIDE_HIS_ROWS, "targets: the Reset row and his tour row are his-rows");
        Check(PawnTargetForRow(UI_SETTINGS, 9) == PGT_NONE && PawnTargetForRow(UI_SETTINGS, 10) == PGT_NONE, "targets: his guide row and Back trigger nothing");
        Check(PawnTargetForRow(UI_GRAPHICS, 0) == PGT_GRAPHICS_PRESET && PawnTargetForRow(UI_GRAPHICS, 3) == PGT_GRAPHICS_QUALITY && PawnTargetForRow(UI_GRAPHICS, 10) == PGT_GRAPHICS_RENDERER, "targets: preset, quality, renderer");
        Check(PawnTargetForRow(UI_GRAPHICS, 1) == PGT_GRAPHICS_SHADOWS && PawnTargetForRow(UI_GRAPHICS, 2) == PGT_GRAPHICS_SHADOWS, "targets v1.97: BOTH shadow rows trigger the shadows chapter (the extended map, section 5.1)");
        Check(PawnTargetForRow(UI_GRAPHICS, 7) == PGT_GRAPHICS_SCREEN && PawnTargetForRow(UI_GRAPHICS, 8) == PGT_GRAPHICS_SCREEN, "targets: fullscreen and resolution form the screen group");
    }

    // ---------- Phase 3 stage 2: the guide offer ----------
    {
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        Check(PawnFamilyPresent(), "offer: he is present on Settings while the offer is due");
        Tick(1000);
        Check(strcmp(DlgId(), "guide_offer") == 0 && PawnChipsVisible(), "offer: the question presents on Settings with its Now/Later chips");
        // leaving the family suspends it; the other page does not take it over
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1200);
        Check(!g_Dlg.active && g_GuideSuspended, "offer: leaving the family suspends the question (its line dies with the page)");
        ui = UI_GRAPHICS; Tick(1400);
        Check(!g_Dlg.active, "offer: the question does not present on Graphics");
        ui = UI_SETTINGS; Tick(1600);
        Check(strcmp(DlgId(), "guide_offer") == 0, "offer: back on Settings the question resumes");
        // Now: ONE transaction, then the guide is running
        Check(ClickChip(6), "offer: the Now chip is clickable");
        Check(PawnGuideState() == 1 && PawnGuideCursor() == 0 && PawnGuideOffer() == 1, "offer: Now starts the guide at chapter 0");
        Check(FileContains("pawnguide=65"), "offer: the start record is persisted whole (state 1, cursor 0, offer Now)");
        Tick(1800);
        Check(strcmp(DlgId(), "joke_bubble") == 0, "offer: the opening joke is the guide's first breath");
        DismissAndAdvance(2000);
        Check(!g_Dlg.active && PawnGuideCursor() == 0, "offer: after the joke, the first chapter waits for its focus");
        PawnNoteSettingsFocus(UI_SETTINGS, 0); Tick(2200);
        Check(strcmp(DlgId(), "guide_sound") == 0 && !(g_Pawn.guide & PAWN_GUIDE_FLAG_JOKE_BUDGET), "offer v1.97: chapter 0 speaks DIRECTLY at its first focus - joke_budget no longer rides chapter 0 (it moved to chapter 3, section 7)");
        DismissAndAdvance(2600);
        Check(PawnGuideCursor() == 0, "offer v1.97: dismissing a COVERED chapter's line alone does NOT advance the cursor (section 5.1 - chapters complete on the try)");
        settingsSel = 0; SettingsAdjust(1); Tick(2800); // a change on chapter 0's target (a volume row) after presentation
        Check(PawnGuideCursor() == 1, "offer v1.97: a change on the chapter's target after presentation advances the cursor");
        Check(FileContains("pawnguide=4165"), "offer v1.97: the advance persists only the flags set at presentation (state 1, cursor 1, offer Now, joke_bubble only - budget unset)");
    }

    // ---------- Phase 3 stage 2: offer Later, suppression, save failures ----------
    {
        // Later: answered, acknowledged, not started
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        Tick(1000);
        Check(ClickChip(7), "later: the Later chip is clickable");
        Check(PawnGuideOffer() == 2 && PawnGuideState() == 0, "later: the answer is recorded and the guide has not started");
        Tick(1200);
        Check(strcmp(DlgId(), "guide_later") == 0, "later: his acknowledgement presents");
        DismissAndAdvance(1400);
        Check(!g_Dlg.active && PawnGuideState() == 0, "later: after the acknowledgement he waits for the row");
        // suppression: a plain dismissal is an answer too
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        ui = UI_SETTINGS;
        Tick(1000);
        Check(strcmp(DlgId(), "guide_offer") == 0, "suppression: the question is up");
        DismissViaClicks(); Tick(1200); Tick(1240);
        Check(PawnGuideOffer() == 3 && !g_Dlg.active, "suppression: dismissal records suppression, checked");
        Check(FileContains("pawnguide=192"), "suppression: the suppressed answer is what the file holds");
        Tick(1400);
        Check(!g_Dlg.active, "suppression: the question does not come back this run");
        // suppression behind a failed save: the question re-presents fresh
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        ui = UI_SETTINGS;
        Tick(1000);
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); }
        DismissViaClicks(); Tick(1200); Tick(1240);
        Check(PawnGuideOffer() == 0 && strcmp(DlgId(), "guide_offer") == 0, "suppression fail: a failed save re-presents the question fresh - the answer is not guessed");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        DismissViaClicks(); Tick(1400); Tick(1440);
        Check(PawnGuideOffer() == 3, "suppression fail: the retry records it");
        // Now behind a failed save: the whole record rolls back, the question stays
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        ui = UI_SETTINGS;
        Tick(1000);
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); }
        Check(ClickChip(6), "now fail: the Now chip is clickable");
        Check(PawnGuideState() == 0 && PawnGuideOffer() == 0 && strcmp(DlgId(), "guide_offer") == 0, "now fail: a failed start save rolls the record back and the question stays up");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        Check(ClickChip(6), "now fail: the retry is clickable");
        Check(PawnGuideState() == 1 && PawnGuideCursor() == 0, "now fail: the retry starts the guide");
        PawnGuideStopPresentation();
        // the offer waits while the tour runs
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        g_Pawn.tour = 1; g_Pawn.beat = 0;
        ui = UI_SETTINGS;
        Tick(1000); Tick(1040);
        Check(!g_Dlg.active && !PawnFamilyPresent(), "offer: while the tour runs, no offer and no family presence for it");
    }

    // ---------- Phase 3 stage 2: the service-level exclusion guard ----------
    {
        // a restored pair of In-progress records: neither
        // service may present while the other guide runs
        GuideFixture(2);
        g_Pawn.tour = 1; g_Pawn.beat = 0; // the tour In progress too - the pair the transitions refuse, restored
        winW = 700; winH = 700;
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(1000); Tick(1040); Tick(1080);
        Check(!g_Dlg.active, "guard: on Main, the tour presents nothing while the guide runs");
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 5); // chapter 2's own target - the guide would speak if it could
        Tick(1200); Tick(1240);
        Check(!g_Dlg.active, "guard: on the family pages, the guide presents nothing while the tour runs");
        Check(!PawnFamilyPresent(), "guard: and he is not PRESENT on Settings either - the exclusion contract covers presence, not only dialogue (fix round)");
        ui = UI_GRAPHICS;
        Check(!PawnFamilyPresent(), "guard: nor on Graphics - a restored conflicting pair yields no family presence at all");
        ui = UI_SETTINGS;
        // end the guide (the row's transition is always available): the tour resumes
        PawnGuideWrite(3, 2, false);
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(1400); Tick(1440);
        Check(strcmp(DlgId(), "tut_detour_settings") == 0, "guard: with the guide ended, the tour speaks again (the beat-0 detour owed from the Settings trip comes first)");
        DismissAndAdvance(1500);
        Check(strcmp(DlgId(), "tut_start_game") == 0, "guard: and its first beat offers behind the detour");
        PawnDialogueStop();
    }

    // ---------- Phase 3 stage 2: the chapter walk ----------
    {
        GuideFixture(0);
        g_Pawn.guide |= PAWN_GUIDE_FLAG_JOKE_BUBBLE | PAWN_GUIDE_FLAG_JOKE_BUDGET; // the jokes are other chapters' business
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 3); Tick(1000); // the camera group, while chapter 0 is pending
        Check(!g_Dlg.active, "walk: a later chapter's focus does not speak out of turn");
        PawnNoteSettingsFocus(UI_SETTINGS, 1); Tick(1200);
        Check(strcmp(DlgId(), "guide_sound") == 0, "walk: chapter 0 speaks at the volume rows");
        DismissAndAdvance(1400);
        Check(PawnGuideCursor() == 0 && !g_Dlg.active, "walk v1.97 (T4): chapter 0's dismissal alone does not advance - chapter 1 waits for the try, not just its focus");
        settingsSel = 1; SettingsAdjust(1); Tick(1500); // an effects-volume change: chapter 0's target, after presentation
        Check(PawnGuideCursor() == 1 && !g_Dlg.active, "walk v1.97 (T4): a change on chapter 0's target after presentation advances it; chapter 1 waits for its own focus");
        PawnNoteSettingsFocus(UI_SETTINGS, 4); Tick(1600);
        Check(strcmp(DlgId(), "guide_camera_scene") == 0, "walk: any row of the camera group triggers chapter 1");
        DismissAndAdvance(1800);
        settingsSel = 3; SettingsAdjust(1); Tick(1900); // a scene change: chapter 1's target
        Check(PawnGuideCursor() == 2, "walk v1.97 (T4): chapter 1 completes on the try");
        PawnNoteSettingsFocus(UI_SETTINGS, 5); Tick(2000);
        Check(strcmp(DlgId(), "guide_uianim") == 0, "walk: chapter 2 at UI animations");
        DismissAndAdvance(2200);
        settingsSel = 5; SettingsAdjust(1); Tick(2300); // the UI-animations toggle: chapter 2's target
        Check(PawnGuideCursor() == 3, "walk v1.97 (T4): the Settings chapters complete in order, each on its try");
        Tick(2400);
        Check(!g_Dlg.active, "walk: chapter 3 waits for the Graphics page");
        ui = UI_GRAPHICS;
        PawnNoteSettingsFocus(UI_GRAPHICS, 0); Tick(2600);
        Check(strcmp(DlgId(), "guide_preset") == 0, "walk: chapter 3 at the Preset row");
        DismissAndAdvance(2800);
        graphicsSel = 0; GraphicsAdjust(1); Tick(2900); // a preset change: chapter 3's target
        Check(PawnGuideCursor() == 4, "walk v1.97 (T4): chapter 3 completes on the try");
        settings.quality = 0; // the already-Low case: chapter 4 as a plain comment (the accident has its own chapter below)
        PawnNoteSettingsFocus(UI_GRAPHICS, 3); Tick(3000);
        Check(strcmp(DlgId(), "guide_quality") == 0 && !(g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT), "walk: chapter 4 speaks with no accident owed at Low");
        DismissAndAdvance(3200);
        Check(PawnGuideCursor() == 5 && !g_Dlg.active, "walk: no potato follows the already-Low chapter");
        PawnNoteSettingsFocus(UI_GRAPHICS, 10); Tick(3400);
        Check(strcmp(DlgId(), "guide_looks") == 0, "walk: chapter 5 at the Renderer row");
        DismissAndAdvance(3600);
        graphicsSel = 10; GraphicsAdjust(1); Tick(3700); // the Renderer toggle: chapter 5's target
        Check(PawnGuideCursor() == 6, "walk v1.97 (T4): chapter 5 completes on the try");
        PawnNoteSettingsFocus(UI_GRAPHICS, 1); Tick(3800);
        Check(strcmp(DlgId(), "guide_shadows") == 0, "walk: chapter 6 at Piece shadows");
        DismissAndAdvance(4000);
        graphicsSel = 1; GraphicsAdjust(1); Tick(4100); // a Piece shadows change: chapter 6's target
        Check(PawnGuideCursor() == 7, "walk v1.97 (T4): chapter 6 completes on the try");
        PawnNoteSettingsFocus(UI_GRAPHICS, 8); Tick(4200);
        Check(strcmp(DlgId(), "guide_screen") == 0, "walk: chapter 7 at the Resolution row (the screen group)");
        DismissAndAdvance(4400);
        graphicsSel = 7; GraphicsAdjust(1); Tick(4500); // the Fullscreen toggle: chapter 7's target group
        Check(PawnGuideCursor() == 8, "walk v1.97 (T4): the Graphics chapters complete in order, each on its try");
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 8); Tick(4600);
        Check(strcmp(DlgId(), "guide_his_rows") == 0, "walk: chapter 8 at his own tour row");
        DismissAndAdvance(4800);
        PawnNoteSettingsFocus(UI_SETTINGS, 6); Tick(5000);
        Check(strcmp(DlgId(), "guide_offswitch") == 0, "walk: chapter 9 is a focus comment on his own switch");
        DismissAndAdvance(5200);
        Check(strcmp(DlgId(), "guide_done") == 0, "walk: the done line follows the last chapter");
        DismissAndAdvance(5400);
        Check(strcmp(DlgId(), "joke_complaints") == 0, "walk: the complaints joke closes the done sequence");
        DismissAndAdvance(5600);
        Check(PawnGuideState() == 2 && PawnGuideCursor() == 10 && PawnGuideNaturalEver(), "walk: the guide completes naturally, history bit set in the same transaction");
        Check(FileContains("pawnguide=30826"), "walk: the completed record is what the file holds");
    }

    // ---------- Phase 3 stage 2: suspension - reshow vs re-speak ----------
    {
        GuideFixture(1);
        winW = 700; winH = 700;
        g_BlipCount = 0; g_BlipSubmit = CountingBlipSubmit;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 2); Tick(1000);
        Check(strcmp(DlgId(), "guide_camera_scene") == 0, "suspend: the chapter speaks");
        TickRange(1000, 9000, 200);
        Check(g_Dlg.complete, "suspend: the line finishes delivering");
        int blipsAtComplete = g_BlipCount;
        Check(blipsAtComplete > 0, "suspend: the delivery blipped (the counter is live)");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(9200);
        Check(!g_Dlg.active, "suspend: leaving the family stops the line");
        ui = UI_SETTINGS; Tick(9400);
        Check(g_Dlg.active && g_Dlg.complete && strcmp(DlgId(), "guide_camera_scene") == 0, "suspend: a completed line returns as a finished bubble");
        Check(g_BlipCount == blipsAtComplete, "suspend: the return fires no new blips (no second delivery)");
        DismissAndAdvance(9600);
        Check(PawnGuideCursor() == 1, "suspend v1.97: the restored COVERED bubble's dismissal alone does not advance (section 5.1)");
        settingsSel = 2; SettingsAdjust(1); Tick(9800); // a camera-group change after presentation
        Check(PawnGuideCursor() == 2, "suspend v1.97: a change on chapter 1's target after presentation advances it");
        // mid-delivery: re-spoken, not restored
        GuideFixture(0);
        g_Pawn.guide |= PAWN_GUIDE_FLAG_JOKE_BUBBLE | PAWN_GUIDE_FLAG_JOKE_BUDGET;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 0); Tick(1000);
        Check(strcmp(DlgId(), "guide_sound") == 0 && !g_Dlg.complete, "suspend: a fresh chapter line is mid-delivery");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1100);
        ui = UI_SETTINGS; Tick(1200);
        Check(g_Dlg.active && !g_Dlg.complete && strcmp(DlgId(), "guide_sound") == 0, "suspend: a line cut mid-delivery is re-spoken on return");
        PawnDialogueStop();
    }

    // ---------- Phase 3 stage 2: the quality accident ----------
    {
        // performed: he sets Low himself, the potato follows,
        // the player's own change completes the chapter
        GuideFixture(4);
        settings.quality = 2;
        winW = 700; winH = 700;
        ui = UI_GRAPHICS;
        PawnNoteSettingsFocus(UI_GRAPHICS, 3); Tick(1000);
        Check(settings.quality == 0 && (g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT) && (g_Pawn.guide & PAWN_GUIDE_FLAG_OWED), "accident: performed in one transaction - Low set, both flags standing");
        Check(strcmp(DlgId(), "guide_quality") == 0, "accident: the instruction line follows the act");
        Check(FileContains("pawnguide=849"), "accident: the performed record is what the file holds");
        DismissAndAdvance(1200);
        Check(strcmp(DlgId(), "guide_potato_chapter") == 0 && PawnGuideCursor() == 4, "accident: the potato line is owed before the cursor moves");
        DismissAndAdvance(1400);
        Check(PawnGuideCursor() == 4 && !g_Dlg.active, "accident: the chapter waits for the player's own change");
        graphicsSel = 3; GraphicsAdjust(1); // Scene detail 0 -> 1, through the real adjust path
        Check(settings.quality == 1 && g_GuideQualityLatched, "accident: a player change through GraphicsAdjust latches the restoration");
        Tick(1600);
        Check(PawnGuideCursor() == 5, "accident: the latch alone advances the chapter (no dismissal pending)");
        // a preset change counts when it moves quality (judged by value)
        GuideFixture(4);
        ApplyPreset(0); settings.quality = 2; // Low's fields with High's quality: the accident will restore the match
        ui = UI_GRAPHICS;
        PawnNoteSettingsFocus(UI_GRAPHICS, 3); Tick(1000);
        Check(settings.quality == 0 && (g_Pawn.guide & PAWN_GUIDE_FLAG_OWED), "preset: the accident performed");
        DismissAndAdvance(1200);
        Check(strcmp(DlgId(), "guide_potato_chapter") == 0, "preset v1.97: the chapter potato (guide_potato_chapter) is up");
        graphicsSel = 0; GraphicsAdjust(1); // Preset Low -> Medium: quality 0 -> 1 as a side effect
        Check(settings.quality == 1 && g_GuideQualityLatched, "preset: a preset change that moves quality latches like a direct one");
        DismissAndAdvance(1400);
        Check(PawnGuideCursor() == 5, "preset: the chapter completes on the potato's dismissal");
        // save failure: both the record and the setting roll back
        GuideFixture(4);
        settings.quality = 2;
        ui = UI_GRAPHICS;
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); }
        PawnNoteSettingsFocus(UI_GRAPHICS, 3); Tick(1000);
        Check(settings.quality == 2 && !(g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT), "accident fail: a failed save rolls the setting and the flags back");
        Check(strcmp(DlgId(), "guide_quality") == 0, "accident fail: the chapter proceeds as a plain comment");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        DismissAndAdvance(1200);
        Check(PawnGuideCursor() == 5 && strcmp(DlgId(), "guide_potato_chapter") != 0, "accident fail: no potato follows a rolled-back accident");
        // forestalled: the player changes quality before the accident can perform
        GuideFixture(4);
        settings.quality = 2;
        ui = UI_GRAPHICS;
        graphicsSel = 3; GraphicsAdjust(-1); // quality 2 -> 1 while chapter 4 is pending, before its focus
        Check(g_GuideAccidentTried && (g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT) && !(g_Pawn.guide & PAWN_GUIDE_FLAG_OWED), "forestall: a player change first retires the accident - persisted as handled (ACCIDENT standing, OWED clear)");
        Check(FileContains("pawnguide=337"), "forestall: the handled record is what the file holds (state 1, cursor 4, offer Now, accident handled)");
        PawnNoteSettingsFocus(UI_GRAPHICS, 3); Tick(1000);
        Check(settings.quality == 1 && strcmp(DlgId(), "guide_quality") == 0, "forestall: the chapter speaks as a plain comment at the player's own value");
        DismissAndAdvance(1200);
        Check(PawnGuideCursor() == 5, "forestall: its dismissal advances like the already-Low case");
        settings.quality = 1;
        // forestall, persisted: a restart between the forestall
        // and the chapter's focus must not resurrect the
        // accident (fix round, on ChatGPT's ruling) - the
        // record alone carries the handled outcome
        GuideFixture(4);
        settings.quality = 2;
        ui = UI_GRAPHICS;
        graphicsSel = 3; GraphicsAdjust(-1); // forestall again: quality 2 -> 1, before any focus
        Check((g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT) && !(g_Pawn.guide & PAWN_GUIDE_FLAG_OWED) && FileContains("pawnguide=337"), "forestall persist: the handled outcome is in the record before the restart");
        ResetPawnWorld();
        LoadSettings(); // the process restarts: the runtime dies, the record is all that survives
        Check(PawnGuideState() == 1 && PawnGuideCursor() == 4 && (g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT) && !g_GuideAccidentTried, "forestall persist: the restart finds the accident handled, its runtime flag gone");
        ui = UI_GRAPHICS;
        PawnNoteSettingsFocus(UI_GRAPHICS, 3); Tick(2000);
        Check(settings.quality == 1 && !(g_Pawn.guide & PAWN_GUIDE_FLAG_OWED) && strcmp(DlgId(), "guide_quality") == 0, "forestall persist: the accident does not perform after the restart - the chapter speaks as a comment at the player's value");
        DismissAndAdvance(2200);
        Check(PawnGuideCursor() == 5, "forestall persist: its dismissal advances like the already-Low case");
        settings.quality = 1;
    }

    // ---------- Phase 3 stage 2: the accident's carry-on ----------
    {
        // the player restores quality while the instruction is
        // still typing: the line finishes, retires by itself,
        // and the potato follows - no click on him anywhere
        GuideFixture(4);
        settings.quality = 2;
        winW = 700; winH = 700;
        ui = UI_GRAPHICS;
        PawnNoteSettingsFocus(UI_GRAPHICS, 3); Tick(1000);
        Check(strcmp(DlgId(), "guide_quality") == 0 && !g_Dlg.complete, "carry-on: the instruction is still delivering");
        graphicsSel = 3; GraphicsAdjust(1); // quality 0 -> 1 under the typing line
        Check(g_GuideQualityLatched, "carry-on: the change latches under the line");
        TickRange(1200, 12000, 200);
        Check(strcmp(DlgId(), "guide_potato_chapter") == 0 && PawnGuideCursor() == 4, "carry-on: the finished instruction retired itself and the potato followed - no click");
        DismissAndAdvance(12200);
        Check(PawnGuideCursor() == 5, "carry-on: the potato's dismissal completes the chapter (the latch already stood)");
        settings.quality = 1;
    }

    // ---------- Phase 3 stage 2 fix round: the collapsed layout (P1) ----------
    {
        // a due offer at a collapsed size: no dialogue, no
        // chips, no blips - no presence and no guide activity
        // at all - and the question presents the moment a
        // viable size returns
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        winW = 160; winH = 700;
        ui = UI_SETTINGS;
        g_BlipCount = 0; g_BlipSubmit = CountingBlipSubmit;
        Tick(1000); Tick(1400); Tick(2000);
        Check(!g_Dlg.active && !PawnChipsVisible() && g_BlipCount == 0, "collapse: a due offer at 160x700 speaks nothing, shows no chips, fires no blips");
        Check(!PawnFamilyPresent() && PawnGuideOffer() == 0, "collapse: no presence, and nothing is recorded on his behalf");
        winW = 700;
        Tick(2400);
        Check(strcmp(DlgId(), "guide_offer") == 0, "collapse: the question presents once the size is viable again");
        PawnDialogueStop();
        g_BlipSubmit = PlaySfxGenerated;
        // chapter 4 at its target focus with the layout
        // collapsed: the accident must not perform - a setting
        // is never saved by a Pawn who is not on screen to
        // explain it
        GuideFixture(4);
        settings.quality = 2;
        winW = 160; winH = 700;
        ui = UI_GRAPHICS;
        PawnNoteSettingsFocus(UI_GRAPHICS, 3); Tick(1000); Tick(1400);
        Check(settings.quality == 2 && !(g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT) && !g_Dlg.active, "collapse: chapter 4 at its focus performs no accident and speaks no line at 160x700");
        winW = 700;
        Tick(1800);
        Check(settings.quality == 0 && (g_Pawn.guide & PAWN_GUIDE_FLAG_OWED) && strcmp(DlgId(), "guide_quality") == 0, "collapse: restored to a viable size, the accident performs and the chapter speaks");
        PawnDialogueStop();
        // a line cut by the collapse mid-delivery: the show
        // suspends and stops - no invisible delivery - and
        // restoring the size re-speaks it (the no-repeat rule,
        // applied to the collapse as to a departure)
        GuideFixture(0);
        g_Pawn.guide |= PAWN_GUIDE_FLAG_JOKE_BUBBLE | PAWN_GUIDE_FLAG_JOKE_BUDGET; // the jokes are other chapters' business
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 1); Tick(1000);
        Check(strcmp(DlgId(), "guide_sound") == 0 && !g_Dlg.complete, "collapse: a fresh chapter line is mid-delivery");
        g_BlipCount = 0; g_BlipSubmit = CountingBlipSubmit;
        winW = 160;
        Tick(1200); TickRange(1600, 6000, 400);
        Check(!g_Dlg.active && g_GuideSuspended && g_BlipCount == 0, "collapse: shrinking mid-line suspends and stops the show - no invisible delivery, no blips");
        winW = 700;
        Tick(6400);
        Check(g_Dlg.active && !g_Dlg.complete && strcmp(DlgId(), "guide_sound") == 0, "collapse: restoring the size re-speaks the cut line");
        g_BlipSubmit = PlaySfxGenerated;
        DismissAndAdvance(6600);
        Check(PawnGuideCursor() == 0 && !g_Dlg.active, "collapse v1.97: the re-spoken COVERED line's dismissal alone does not advance (section 5.1)");
        settingsSel = 0; SettingsAdjust(1); Tick(6800);
        Check(PawnGuideCursor() == 1, "collapse v1.97: a change on its target after the re-presentation advances it");
        winW = 700; winH = 700;
    }

    // ---------- v1.97 diff-review fix round: chapter 4 at a viable-but-unfit size ----------
    {
        // the layout is VIABLE (he is present, the service runs)
        // but guide_quality does not FIT it: the chapter must not
        // partially start - no accident, no flags, no line -
        // until the layout fits (diff review P2: the accident
        // previously ran ahead of the chapter's fit check)
        GuideFixture(4);
        settings.quality = 2;
        winH = 700;
        ui = UI_GRAPHICS;
        int unfitW = 0; // found mechanically: the widest Graphics width that is still viable while guide_quality does not fit it
        for (int w = 690; w >= 100 && !unfitW; w -= 5) { winW = w; if (PawnFamilyLayoutViable(w, 700, 1) && !PawnFamilyPresentationFits(UI_GRAPHICS, "guide_quality", PCHIPS_NONE)) unfitW = w; }
        Check(unfitW > 0, "accident unfit: setup - a viable-but-unfit width exists for guide_quality on Graphics");
        winW = unfitW;
        PawnNoteSettingsFocus(UI_GRAPHICS, 3); Tick(1000); Tick(1400);
        Check(settings.quality == 2 && !(g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT) && !(g_Pawn.guide & PAWN_GUIDE_FLAG_OWED) && !g_GuideAccidentTried && !g_Dlg.active,
              "accident unfit: a viable-but-unfit layout performs NO accident - quality and accident flags untouched, the chapter has not started");
        winW = 700;
        Tick(1800);
        Check(settings.quality == 0 && (g_Pawn.guide & PAWN_GUIDE_FLAG_OWED) && strcmp(DlgId(), "guide_quality") == 0,
              "accident unfit: at a fitting size the accident performs and the chapter speaks");
        PawnDialogueStop();
        settings.quality = 1;
        winW = 700; winH = 700;
    }

    // ---------- Phase 3 stage 2 fix round: the show's home page (P2) ----------
    {
        // a chapter show carried to the wrong family page by a
        // hop no tick observed in between: home is enforced on
        // the tick that finds it there - it suspends and waits
        GuideFixture(1);
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 4); Tick(1000);
        Check(strcmp(DlgId(), "guide_camera_scene") == 0, "wrong page: chapter 1 is up on Settings");
        ui = UI_GRAPHICS; // the hop itself: NO tick runs anywhere in between
        Tick(1200);
        Check(!g_Dlg.active && g_GuideSuspended, "wrong page: the tick on Graphics suspends the Settings chapter instead of leaving it standing there");
        Tick(1400);
        Check(!g_Dlg.active, "wrong page: it stays down while its home page is away");
        ui = UI_SETTINGS; Tick(1600);
        Check(g_Dlg.active && strcmp(DlgId(), "guide_camera_scene") == 0, "wrong page: back on Settings it resumes");
        PawnDialogueStop();
        // the offer, same hop: suspended - and present nowhere
        // while it waits, its presence being Settings-only
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        Tick(1000);
        Check(strcmp(DlgId(), "guide_offer") == 0 && PawnFamilyPresent(), "wrong page: the offer is up and present on Settings");
        ui = UI_GRAPHICS; // again, no tick in between
        Tick(1200);
        Check(!g_Dlg.active && g_GuideSuspended && !PawnFamilyPresent(), "wrong page: on Graphics the offer suspends and grants no presence");
        ui = UI_SETTINGS; Tick(1400);
        Check(strcmp(DlgId(), "guide_offer") == 0 && PawnFamilyPresent(), "wrong page: back on Settings the question resumes, presence with it");
        PawnDialogueStop();
        winW = 700; winH = 700;
    }

    // ---------- Phase 3 stage 2 fix round 2: the pre-tick home boundary (P2) ----------
    {
        // the round-1 tests above tick first and watch the
        // service suspend the stranded show. These never tick
        // in the gap: the hop happens, and the DRAW and CLICK
        // surfaces are exercised while the show still stands
        // unsuspended - the boundary itself must refuse. The
        // figure's presence is not gated: he stands on both
        // pages while the guide runs.
        //
        // the offer: up on Settings, its bubble and chips drawn
        // there; hop to Graphics; the stale chip and bubble
        // rects must not answer, and a fresh draw on Graphics
        // must show neither
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        Tick(1000);
        Check(strcmp(DlgId(), "guide_offer") == 0 && PawnFamilyPresent(), "pre-tick: the offer is up and present on Settings");
        DrawOnce();
        Check(g_BubShownValid && g_ChipCount == 2, "pre-tick: on Settings the offer's bubble and both chips are drawn");
        float chip6x = 0, chip6y = 0, bubCx = 0, bubCy = 0;
        for (int i = 0; i < g_ChipCount; i++)
            if (g_Chips[i].id == 6) { chip6x = (g_Chips[i].x0 + g_Chips[i].x1) / 2; chip6y = (g_Chips[i].y0 + g_Chips[i].y1) / 2; }
        bubCx = (g_BubShown[0] + g_BubShown[2]) / 2; bubCy = (g_BubShown[1] + g_BubShown[3]) / 2;
        ClickBubble(); // complete the line on its home page, so a stray dismissal in the gap is observable
        Check(g_Dlg.active && g_Dlg.complete, "pre-tick: the offer line stands completed on Settings");
        ui = UI_GRAPHICS; // the hop itself: NO tick, NO draw anywhere in between
        Check(PawnFamilyPresent(), "pre-tick: the figure's presence stands on Graphics - only the show is gated");
        PawnClickAt(chip6x, chip6y); // the stale Now chip, exactly where Settings drew it
        Check(PawnGuideState() == 0 && g_GuideShow == GSHOW_OFFER && g_GuideOfferUp, "pre-tick: the stale Now chip answers nothing on Graphics - the offer is still unanswered");
        PawnClickAt(bubCx, bubCy); // the stale bubble rect
        Check(g_Dlg.active && strcmp(DlgId(), "guide_offer") == 0, "pre-tick: the stale bubble rect does not dismiss the offer on Graphics");
        DrawOnce();
        Check(!g_BubShownValid && g_ChipCount == 0, "pre-tick: a draw on Graphics shows no bubble and no chips for the Settings offer");
        Check(!ClickChip(6) && !ClickChip(7) && !ClickBubble(), "pre-tick: neither chip nor bubble takes a click on the wrong page");
        Check(PawnGuideState() == 0 && g_Dlg.active, "pre-tick: after every refused surface the offer still stands unanswered");
        Tick(1200);
        Check(!g_Dlg.active && g_GuideSuspended && !PawnFamilyPresent(), "pre-tick: the tick then suspends the offer as before");
        ui = UI_SETTINGS; Tick(1400);
        Check(strcmp(DlgId(), "guide_offer") == 0 && PawnFamilyPresent(), "pre-tick: back on Settings the question resumes as before");
        PawnDialogueStop();
        // a chapter line, same hop: mid-delivery on Settings,
        // and on Graphics - before any tick - its bubble is
        // neither drawn nor clickable, and a click at the rect
        // Settings drew cannot even complete it
        GuideFixture(1);
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 4); Tick(1000);
        Check(strcmp(DlgId(), "guide_camera_scene") == 0 && !g_Dlg.complete, "pre-tick: chapter 1 is mid-delivery on Settings");
        DrawOnce();
        Check(g_BubShownValid, "pre-tick: on Settings the chapter's bubble is drawn");
        bubCx = (g_BubShown[0] + g_BubShown[2]) / 2; bubCy = (g_BubShown[1] + g_BubShown[3]) / 2;
        ui = UI_GRAPHICS; // again, no tick and no draw in between
        PawnClickAt(bubCx, bubCy); // the stale bubble rect
        Check(g_Dlg.active && !g_Dlg.complete && strcmp(DlgId(), "guide_camera_scene") == 0, "pre-tick: the stale bubble rect cannot complete or dismiss the chapter on Graphics");
        DrawOnce();
        Check(!g_BubShownValid && g_ChipCount == 0, "pre-tick: a draw on Graphics shows no bubble for the Settings chapter");
        Check(!ClickBubble(), "pre-tick: the chapter's bubble takes no click on the wrong page");
        Tick(1200);
        Check(!g_Dlg.active && g_GuideSuspended, "pre-tick: the tick then suspends the stranded chapter as before");
        ui = UI_SETTINGS; Tick(1400);
        Check(g_Dlg.active && strcmp(DlgId(), "guide_camera_scene") == 0, "pre-tick: back on Settings the chapter resumes as before");
        PawnDialogueStop();
        winW = 700; winH = 700;
    }

    // ---------- Phase 3 stage 2 fix round 3: a dismissed show's processing is home-bound (P2) ----------
    {
        // the boundary guards a show while its line is UP.
        // These guard what its dismissal TRIGGERS: chapter 9
        // dismissed on Settings, then a hop to Graphics no tick
        // observed - the tick on Graphics must not process the
        // dismissal, because its follow-ups are durable (the
        // done marker) and their delivery belongs on Settings.
        // The dismissal stays pending - not lost, not consumed -
        // and the return home processes it with no second
        // dismissal asked of the player.
        GuideFixture(9);
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 6); Tick(1000);
        Check(strcmp(DlgId(), "guide_offswitch") == 0, "pending dismissal: chapter 9 is up on Settings");
        DismissViaClicks(); // dismissed on its home page; no tick has processed it yet
        Check(!g_Dlg.active && g_GuideShow == GSHOW_CHAPTER, "pending dismissal: the dismissed chapter awaits processing");
        ui = UI_GRAPHICS; // the hop itself: NO tick runs anywhere in between
        Tick(1200);
        Check(!(g_Pawn.guide & PAWN_GUIDE_FLAG_DONE) && !g_Dlg.active, "pending dismissal: the tick on Graphics writes no done marker and starts no guide_done");
        Check(g_GuideShow == GSHOW_CHAPTER && PawnGuideCursor() == 9, "pending dismissal: the show stays pending on the wrong page - the dismissal is not consumed");
        Tick(1400);
        Check(!(g_Pawn.guide & PAWN_GUIDE_FLAG_DONE) && !g_Dlg.active, "pending dismissal: further ticks on Graphics still process nothing");
        ui = UI_SETTINGS; Tick(1600);
        Check((g_Pawn.guide & PAWN_GUIDE_FLAG_DONE) && strcmp(DlgId(), "guide_done") == 0, "pending dismissal: back on Settings the same dismissal is processed - guide_done behind its marker, no re-dismissal");
        DismissAndAdvance(1800);
        Check(strcmp(DlgId(), "joke_complaints") == 0, "pending dismissal: the done sequence continues normally");
        DismissAndAdvance(2000);
        Check(PawnGuideState() == 2, "pending dismissal: the guide completes");
        // the complaints transition, same shape: guide_done
        // dismissed on Settings, hop, tick on Graphics - the
        // one-shot must not be consumed and the joke must not
        // start away from its home; on return it proceeds
        GuideFixture(9);
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 6); Tick(1000);
        DismissAndAdvance(1200); // chapter 9 processed at home: guide_done stands behind its marker
        Check(strcmp(DlgId(), "guide_done") == 0 && (g_Pawn.guide & PAWN_GUIDE_FLAG_DONE), "complaints pending: guide_done is up on Settings");
        DismissViaClicks(); // dismissed at home, unprocessed
        Check(!g_Dlg.active && g_GuideShow == GSHOW_DONE, "complaints pending: the dismissed done line awaits processing");
        ui = UI_GRAPHICS; // again, no tick in between
        Tick(1400);
        Check(!(g_Pawn.guide & PAWN_GUIDE_FLAG_JOKE_COMPLAINTS) && !g_Dlg.active && PawnGuideState() == 1, "complaints pending: the tick on Graphics consumes no one-shot, starts no joke, completes nothing");
        Check(g_GuideShow == GSHOW_DONE, "complaints pending: the done show stays pending on the wrong page");
        ui = UI_SETTINGS; Tick(1600);
        Check((g_Pawn.guide & PAWN_GUIDE_FLAG_JOKE_COMPLAINTS) && strcmp(DlgId(), "joke_complaints") == 0, "complaints pending: back on Settings the dismissal is processed and the joke starts at home");
        DismissAndAdvance(1800);
        Check(PawnGuideState() == 2, "complaints pending: the guide completes");
        PawnDialogueStop();
        winW = 700; winH = 700;
    }

    // ---------- Phase 3 stage 2: silence, End, and failed advances ----------
    {
        // switching him off mid-guide stops his line (jokes
        // included) and keeps his progress
        GuideFixture(0);
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        Tick(1000);
        Check(strcmp(DlgId(), "joke_bubble") == 0, "silence: the opening joke is up");
        PawnSettingsRowAdjust(6, -1); // off
        Check(!g_Dlg.active && PawnGuideState() == 1 && PawnGuideCursor() == 0, "silence: off stops the joke line and keeps the guide's progress");
        PawnSettingsRowAdjust(6, 1); // back on
        Tick(1200);
        Check(!g_Dlg.active && PawnGuideCursor() == 0, "silence: the consumed joke does not repeat, and flipping his switch is never a guide event");
        // End guide stops a joke line (the old prefix test could not see it)
        GuideFixture(0);
        ui = UI_SETTINGS;
        Tick(1000);
        Check(strcmp(DlgId(), "joke_bubble") == 0, "end: the opening joke is up again in a fresh run");
        PawnSettingsRowAdjust(9, 1); // arm End
        PawnSettingsRowActivate(9);
        Check(PawnGuideState() == 3 && !g_Dlg.active, "end: End guide lands on Ended and stops the joke line");
        // §T4 (v1.97): a chapter advance behind a failed save - the
        // change lands on the pending covered chapter's target, the
        // advance's checked save fails: the latch stands, the line
        // does NOT reappear, and the cursor eventually advances
        // through the retry path without repeating the change
        GuideFixture(0);
        g_Pawn.guide |= PAWN_GUIDE_FLAG_JOKE_BUBBLE | PAWN_GUIDE_FLAG_JOKE_BUDGET;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 0); Tick(1000);
        Check(strcmp(DlgId(), "guide_sound") == 0, "advance fail: chapter 0 is up");
        DismissViaClicks(); Tick(1200);
        Check(PawnGuideCursor() == 0 && !g_Dlg.active, "advance fail v1.97: dismissal alone leaves the covered chapter pending, waiting for its change");
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); }
        settingsSel = 0; SettingsAdjust(1); // the change lands; every save behind it fails
        Tick(1400); Tick(1440);
        Check(g_GuideChLatched[0] && PawnGuideCursor() == 0 && !g_Dlg.active, "advance fail v1.97: the latch stands behind the failed save, the cursor has not moved, and the fulfilled chapter's line does NOT reappear");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        Tick(1600); Tick(1640);
        Check(PawnGuideCursor() == 1, "advance fail v1.97: with saves healthy the retry advances the cursor - the player never repeats the change");
        // the done marker behind a failed save: guide_done is never delivered unmarked
        GuideFixture(9);
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 6); Tick(1000);
        Check(strcmp(DlgId(), "guide_offswitch") == 0, "done fail: the last chapter is up");
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); }
        DismissViaClicks(); Tick(1200); Tick(1240);
        Check(g_Dlg.active && strcmp(DlgId(), "guide_offswitch") == 0 && !(g_Pawn.guide & PAWN_GUIDE_FLAG_DONE), "done fail: a failed marker save restores the chapter line instead of delivering guide_done");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        DismissAndAdvance(1400);
        Check(strcmp(DlgId(), "guide_done") == 0, "done fail: the retry delivers guide_done behind its marker");
        DismissAndAdvance(1600);
        DismissAndAdvance(1800);
        Check(PawnGuideState() == 2, "done fail: the sequence still completes");
    }

    // ---------- Phase 3 stage 2: the initial focus ----------
    {
        // the brief's case 1: the player accepts the offer with
        // row 0 already selected (the page entry reported it) -
        // chapter 0 is eligible with no further input
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        g_Pawn.guide = PAWN_GUIDE_FLAG_JOKE_BUBBLE | PAWN_GUIDE_FLAG_JOKE_BUDGET; // the jokes are other chapters' business
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 0); // the page opens on row 0
        Tick(1000);
        Check(strcmp(DlgId(), "guide_offer") == 0, "initial focus: the offer presents");
        Check(ClickChip(6), "initial focus: Now is clickable");
        Tick(1200);
        Check(strcmp(DlgId(), "guide_sound") == 0, "initial focus: chapter 0 speaks at once - the standing selection was already its focus");
        PawnDialogueStop();
        winW = 700; winH = 700;
    }

    // ================= Phase 3, Stage 3 =================
    // ---------- Stage 3: the new lines ----------
    {
        Check(PawnLineCount() == 81, "T1 lines: the table holds exactly 81 lines (69 shipped + the brief's twelve new keys)");
        Check(strcmp(PawnLineText("menu_music_switch"), "We have five songs. You've heard all of them. Twice. I counted.") == 0, "stage3 lines: menu_music_switch is the library's text, verbatim");
        Check(strcmp(PawnLineText("dev_bugs_chapters"), "Somewhere there is a list of my bugs. It has chapters.") == 0, "stage3 lines: dev_bugs_chapters is the library's text, verbatim");
        Check(strcmp(PawnLineText("react_reset"), "That one makes me forget everything. The tour, the jokes, you. Especially you. No hard feelings. I will not remember having them.") == 0, "stage3 lines: react_reset is the library's text, verbatim");
        Check(strcmp(PawnLineText("end_resign_fast"), "Bold. I usually get captured against my will, but sure, your way works too.") == 0, "T1 lines: end_resign_fast is the library's RESTORED text, verbatim (section 3.1)");
        Check(strcmp(PawnLineText("menu_settings_fiddle"), "Stop changing the settings too much, you will crash the game.") == 0, "stage3 lines: menu_settings_fiddle is the library's text, verbatim");
        Check(PawnLineText("guide_potato") && PawnLineText("guide_potato_chapter") && strcmp(PawnLineText("guide_potato"), PawnLineText("guide_potato_chapter")) != 0, "T1 lines: the two potato keys carry DIFFERENT texts (section 3.4)");
        Check(strcmp(PawnLineText("react_reset"), PawnLineText("guide_his_rows")) != 0, "T1 lines: react_reset differs from guide_his_rows - the A6 photocopy cannot return (section 3.3)");
    }

    // ---------- Stage 3: the day-stamp ordinals ----------
    {
        Check(PawnStampOrdinal(20261231) + 1 == PawnStampOrdinal(20270101), "stamp: the ordinal crosses the year boundary by one day");
        Check(PawnStampOrdinal(20240228) + 1 == PawnStampOrdinal(20240229), "stamp: 2024 is a leap year - Feb 29 exists");
        Check(PawnStampOrdinal(20240228) + 2 == PawnStampOrdinal(20240301), "stamp: the leap gap Feb 28 -> Mar 1 is two days");
        Check(PawnStampOrdinal(20230228) + 1 == PawnStampOrdinal(20230301), "stamp: the non-leap gap Feb 28 -> Mar 1 is one day");
        Check(PawnStampOrdinal(20261210) - PawnStampOrdinal(20261207) == 3, "stamp: a three-day absence is a gap of three, by ordinal, never by packed-integer subtraction");
    }

    // ---------- Stage 3: menu_return and the stamp step ----------
    {
        Stage3Fixture();
        g_PawnTodayOverride = 20261210;
        g_Pawn.stats = 20261207; SaveSettings();
        Tick(1000); // the arrival: gap 3 from the previous stamp
        Check(strcmp(DlgId(), "menu_return") == 0, "return: a gap of three days presents menu_return on arrival");
        Check(g_Pawn.stats == 20261210 && FileContains("pawnstats=20261210"), "return: the stamp advanced to today in the same step, through the checked save");
        // a one-day gap does not fire
        Stage3Fixture();
        g_PawnTodayOverride = 20261210; g_Pawn.stats = 20261209; SaveSettings();
        Tick(1000);
        Check(!g_Dlg.active && g_Pawn.stats == 20261210, "return: a gap of one day is silent, and the stamp still advances");
        // a gap of exactly two fires (the boundary)
        Stage3Fixture();
        g_PawnTodayOverride = 20261210; g_Pawn.stats = 20261208; SaveSettings();
        Tick(1000);
        Check(strcmp(DlgId(), "menu_return") == 0, "return: a gap of exactly two days fires");
        // the first-ever stamp: nothing to return from
        Stage3Fixture();
        g_PawnTodayOverride = 20261210;
        Tick(1000);
        Check(!g_Dlg.active && g_Pawn.stats == 20261210, "return: the first-ever stamp is written with no return line");
        // a failed stamp write: the latched line is still
        // processed for THIS arrival, the stamp rolls back, and
        // the same gap is re-evaluated on the next arrival
        Stage3Fixture();
        g_PawnTodayOverride = 20261210; g_Pawn.stats = 20261207; SaveSettings();
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); } // the suite's save-failure seam
        Tick(1000);
        Check(strcmp(DlgId(), "menu_return") == 0, "return: the latched line is processed for the current arrival despite the failed stamp write (read-before-write)");
        Check(g_Pawn.stats == 20261207, "return: the failed write rolls the runtime stamp back - the old stamp stands");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        PawnCompleteLine(1000); PawnDismissLine(1000);
        ui = UI_GAME; Tick(2000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(47000); // the next arrival, past the ambient cooldown
        Check(strcmp(DlgId(), "menu_return") == 0 && g_Pawn.stats == 20261210, "return: the same gap is re-evaluated on the next arrival - it was not treated as already-seen");
        // a backwards clock: no gap, no update
        Stage3Fixture();
        g_PawnTodayOverride = 20261205; g_Pawn.stats = 20261210; SaveSettings();
        Tick(1000);
        Check(!g_Dlg.active && g_Pawn.stats == 20261210, "return: a backwards clock yields no gap and no stamp update (the stamp never moves backwards)");
        // a disabled arrival: the stamp advances as bookkeeping,
        // the return is never observed - and the gap is spent
        Stage3Fixture();
        g_PawnTodayOverride = 20261210; g_Pawn.stats = 20261207; SaveSettings();
        g_Pawn.enabled = 0;
        Tick(1000);
        Check(!g_Dlg.active && g_Pawn.stats == 20261210, "return: a disabled arrival advances the stamp silently and observes nothing");
        g_Pawn.enabled = 1;
        ui = UI_GAME; Tick(2000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(47000);
        Check(!g_Dlg.active, "return: the absence was spent as bookkeeping - re-enabling does not replay it");
        // an Unasked arrival: the stamp does not advance at all
        ResetPawnWorld();
        g_PawnTodayOverride = 20261210; g_Pawn.stats = 20261207;
        Tick(1000);
        Check(g_Pawn.stats == 20261207, "return: under Unasked consent the stamp never advances (decision D7)");
        g_PawnTodayOverride = 0;
    }

    // ---------- Stage 3: the bug-chapters joke ----------
    {
        // the positive case, and its persistence
        Stage3Fixture();
        g_Pawn.beat |= PAWN_BEAT_FLAG_NATURAL; g_Pawn.guide |= PAWN_GUIDE_FLAG_NATURAL;
        Tick(1000);
        Check(strcmp(DlgId(), "dev_bugs_chapters") == 0, "joke: with both natural-completion histories standing, the joke fires on arrival");
        Check((g_Pawn.guide & PAWN_GUIDE_FLAG_BUGS_SPENT) != 0, "joke: BUGS_SPENT is set in the runtime mirror at the same moment");
        SaveSettings();
        g_Pawn = PawnState(); LoadSettings();
        Check((g_Pawn.guide & PAWN_GUIDE_FLAG_BUGS_SPENT) != 0, "joke: the consumed flag persists through the next checked save (a crash in between loses the joke, never duplicates the histories)");
        PawnCompleteLine(1000); PawnDismissLine(1000);
        ui = UI_GAME; Tick(2000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(47000);
        Check(strcmp(DlgId(), "dev_bugs_chapters") != 0, "joke: once ever - the second arrival is silent");
        // §T2 (v1.97): a protected stage does NOT spend it any more -
        // the flag sets only when the line is actually presented
        TourFixture(0);
        g_Pawn.guide |= PAWN_GUIDE_FLAG_NATURAL; g_Pawn.beat |= PAWN_BEAT_FLAG_NATURAL;
        Tick(1000); // the tour's first line owns the arrival's stage
        Check(strcmp(DlgId(), "tut_start_game") == 0 && (g_Pawn.guide & PAWN_GUIDE_FLAG_BUGS_SPENT) == 0,
              "joke v1.97 (T2): a protected stage leaves dev_bugs_chapters UNSPENT - the flag is unset after the blocked visit");
        DismissViaClicks();
        g_Pawn.tour = 3; SaveSettings(); // the tour ends: its beat-0 re-offer would otherwise own every arrival's stage (the joke's eligibility is the two histories, which stand)
        ui = UI_GAME; Tick(2000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(47000); // the next arrival, past the ambient cooldown
        Check(strcmp(DlgId(), "dev_bugs_chapters") == 0 && (g_Pawn.guide & PAWN_GUIDE_FLAG_BUGS_SPENT) != 0,
              "joke v1.97 (T2): on the next arrival it delivers, and only then does the flag set");
        // a disabled arrival does not spend its eligibility
        Stage3Fixture();
        g_Pawn.beat |= PAWN_BEAT_FLAG_NATURAL; g_Pawn.guide |= PAWN_GUIDE_FLAG_NATURAL;
        g_Pawn.enabled = 0;
        Tick(1000);
        Check((g_Pawn.guide & PAWN_GUIDE_FLAG_BUGS_SPENT) == 0, "joke: a disabled arrival leaves the stable eligibility unconsumed");
        g_Pawn.enabled = 1;
        ui = UI_GAME; Tick(2000);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(47000);
        Check(strcmp(DlgId(), "dev_bugs_chapters") == 0, "joke: after re-enabling, the next arrival fires it normally");
    }

    // ---------- Stage 3: the ambient budget machinery ----------
    {
        // one global cooldown across keys: the Quit dwell and
        // the idle threshold land on the SAME tick - the dwell
        // is processed first and delivers; the idle event is
        // consumed behind it without moving the timestamp, and
        // a later event on a new visit still fires on schedule
        Stage3Fixture();
        Tick(1000); // arrival (the idle clock starts here)
        mainMenuSel = 6; // the Quit row
        Tick(40000); // the dwell begins
        Tick(46000); // dwell 6 s AND idle 45 s, one tick
        Check(strcmp(DlgId(), "menu_quit_hover") == 0 && g_AmbientLastMs == 46000, "ambient: the Quit dwell (6 s, decision D4) fires menu_quit_hover and advances the global timestamp");
        Check(g_MainAmbientVisit[AMBK_IDLE] == g_Visit, "ambient: the idle event on the same tick was observed and consumed behind it - without moving the timestamp");
        PawnCompleteLine(46000); PawnDismissLine(46000);
        mainMenuSel = 0;
        Tick(92000); // the cooldown has long passed - but the visit's idle budget is spent
        Check(!g_Dlg.active, "ambient: a blocked event is spent, not deferred - it does not fire later in the same visit");
        ui = UI_GAME; Tick(92100);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(92200); // a new visit
        Tick(92200 + 45000);
        Check(strcmp(DlgId(), "menu_idle_long") == 0, "ambient: on a new visit, a different reaction still fires on schedule");
        mainMenuSel = 0;
        // a busy stage consumes the idle event the same way
        TourFixture(0);
        Tick(1000); // arrival; the tour's first line owns the stage
        Check(strcmp(DlgId(), "tut_start_game") == 0, "ambient: setup - the tour's line is up");
        Tick(47000); // the idle threshold passes under the tour's line
        Check(g_MainAmbientVisit[AMBK_IDLE] == g_Visit && strcmp(DlgId(), "menu_idle_long") != 0,
              "ambient: the idle event is observed and consumed even while a tour line is up (it does not wait for a free stage)");
        DismissViaClicks();
        Tick(94000);
        Check(strcmp(DlgId(), "menu_idle_long") != 0, "ambient: the busy-stage-consumed event does not fire later in the visit");
    }

    // ---------- Stage 3: the deterministic order ----------
    {
        // an arrival qualifying for return + joke + a loop
        // rotation at once: the return delivers, the joke and
        // the loop are consumed behind it, and the timestamp is
        // the arrival's own
        Stage3Fixture();
        g_PawnTodayOverride = 20261210; g_Pawn.stats = 20261207; SaveSettings();
        g_Pawn.beat |= PAWN_BEAT_FLAG_NATURAL; g_Pawn.guide |= PAWN_GUIDE_FLAG_NATURAL;
        MusPollResult pr; pr.rotatedTo = MusicActiveTrack(); // the seeded track: heard by construction
        PawnNoteMusicPoll(pr); // the rotation is observed on Main, before the arrival tick processes anything
        Check(g_PendLoop, "order: setup - the loop rotation is observed and pending");
        Tick(5000); // the arrival
        Check(strcmp(DlgId(), "menu_return") == 0, "order: at a qualifying arrival the return is processed first and delivers");
        Check((g_Pawn.guide & PAWN_GUIDE_FLAG_BUGS_SPENT) == 0 && g_AmbientLastMs == 5000,
              "order v1.97 (T2): the joke is BLOCKED behind the return but NOT spent - its flag stays unset (the loop keeps its consumed discipline)");
        PawnCompleteLine(5000); PawnDismissLine(5000);
        Tick(51000);
        Check(strcmp(DlgId(), "menu_music_loop") != 0 && strcmp(DlgId(), "dev_bugs_chapters") != 0,
              "order v1.97: within the same visit neither is delivered - the loop was consumed, the joke waits for the next arrival");
        PawnCompleteLine(51000); PawnDismissLine(51000); // an idle line may hold the stage by now - clear it
        ui = UI_GAME; Tick(51100);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(97000); // the next arrival, past the ambient cooldown the idle delivery moved
        Check(strcmp(DlgId(), "dev_bugs_chapters") == 0 && (g_Pawn.guide & PAWN_GUIDE_FLAG_BUGS_SPENT) != 0,
              "order v1.97 (T2): the next arrival delivers the joke and sets its flag");
        g_PawnTodayOverride = 0;
        // the same order on an ORDINARY tick (the approval's
        // binding note): Quit and idle qualifying together -
        // the Quit dwell is processed first
        Stage3Fixture();
        Tick(1000); // arrival
        g_LastInputMs = 7000; // the idle threshold lands exactly at t=52000
        mainMenuSel = 6;
        Tick(46000); // the dwell begins; the idle age here is 39 s - not yet
        Check(!g_Dlg.active, "order: setup - neither event has qualified yet");
        Tick(52000); // dwell 6 s AND idle 45 s, on the same ordinary tick
        Check(strcmp(DlgId(), "menu_quit_hover") == 0 && g_MainAmbientVisit[AMBK_IDLE] == g_Visit && g_AmbientLastMs == 52000,
              "order: on an ordinary tick the Quit dwell is processed before the idle - the idle is consumed behind it");
        mainMenuSel = 0;
    }

    // ---------- Stage 3: the game-end recorder ----------
    {
        // arm against the AI, human White; a win records, the
        // arrival presents it, and the result owns its visit
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        Check(g_RecArmed && g_RecHumanWhite, "recorder: New Game vs AI arms it with the human's colour snapshotted");
        gameResult = "1-0"; gameOver = true; PawnNoteGameFinished();
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_win") == 0, "recorder: a human win records end_win into the slot");
        gameOver = false;
        Tick(5000); // the arrival arbitrates the slot
        Check(strcmp(DlgId(), "end_win") == 0 && !g_ResultSlotPending, "recorder: the next Main arrival presents the recorded line and consumes the slot");
        Check(g_ResultVetoVisit == g_Visit, "recorder: the presented result owns its visit");
        PawnCompleteLine(5000); PawnDismissLine(5000);
        mainMenuSel = 6; Tick(5100); // the dwell begins
        Tick(11100); // the dwell completes inside the result's own visit
        Check(!g_Dlg.active && g_AmbientLastMs == 11100, "recorder: an ambient event in the result's visit is cooldown-processed (the timestamp advances) but never delivered (the veto)");
        mainMenuSel = 0;
        // the latch: one game, one record
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        gameResult = "1-0"; gameOver = true; PawnNoteGameFinished();
        gameResult = "1/2-1/2"; PawnNoteGameFinished();
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_win") == 0, "recorder: the latch - a second finish note in the same game changes nothing");
        gameOver = false;
        // latest wins, and the slot survives fresh-game actions
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame(); // a new game starts while end_win is undelivered
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_win") == 0, "recorder: a fresh-game action never touches the pending slot");
        gameResult = "0-1"; gameOver = true; PawnNoteGameFinished();
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_lose") == 0, "recorder: a newer record replaces an undelivered older one (latest wins)");
        gameOver = false;
        Tick(20000);
        Check(strcmp(DlgId(), "end_lose") == 0, "recorder: the arrival delivers the newer line only");
        // two-player leaves the recorder disarmed
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        aiEnabled = false; PawnNoteFreshGame();
        Check(!g_RecArmed, "recorder: New Game 2P leaves it disarmed (disarm-first, in both modes)");
        gameResult = "1-0"; gameOver = true; PawnNoteGameFinished();
        Check(!g_ResultSlotPending, "recorder: a two-player finish records nothing");
        gameOver = false;
        aiEnabled = false;
    }

    // ---------- Stage 3: the recorder's classification ----------
    {
        Stage3Fixture();
        // the queen fact: the AI capturing the human's queen, by
        // value, judged against the snapshot - and it outranks
        // even a win
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame(); // human White
        PawnNoteQueenCapture(PAWN_SRC_PLAYER, -QUEEN);
        Check(!g_RecQueenLost, "recorder: the PLAYER capturing a queen is not the fact");
        PawnNoteQueenCapture(PAWN_SRC_SYSTEM, -ROOK);
        Check(!g_RecQueenLost, "recorder: the AI capturing a rook is not the fact");
        PawnNoteQueenCapture(PAWN_SRC_SYSTEM, QUEEN);
        Check(g_RecQueenLost, "recorder: the AI capturing the human's queen is the fact");
        gameResult = "1-0"; gameOver = true; PawnNoteGameFinished();
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_queen_lost") == 0, "recorder: the queen fact outranks the result - even a win records end_queen_lost");
        gameOver = false;
        aiEnabled = true; aiPlaysWhite = true; PawnNoteFreshGame(); // human Black
        PawnNoteQueenCapture(PAWN_SRC_SYSTEM, -QUEEN);
        Check(g_RecQueenLost, "recorder: with the human Black, the captured queen is the negative code");
        // the fast-resignation boundary, through the note
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        gameResult = "0-1"; gameOver = true;
        PawnNoteGameResigned(true, 19);
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_resign_fast") == 0, "recorder: the human resigning at 19 plies is a fast resignation");
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        PawnNoteGameResigned(true, 20);
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_lose") == 0, "recorder: at 20 plies it is a plain loss (the boundary is strict)");
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        gameResult = "1-0";
        PawnNoteGameResigned(false, 5);
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_win") == 0, "recorder: the snapshotted AI side resigning is a human win, never a fast resignation");
        gameOver = false;
        // the same case through the REAL Resign(): the AI is
        // toggled OFF mid-game, so the live-mode refusal no
        // longer applies, and the former AI side resigns
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame(); // the snapshot: human White
        aiEnabled = false; // the A-toggle, after the snapshot was taken
        state = InitialState(); moveLog.clear(); moveLog.push_back("e4"); moveLog.push_back("e5"); moveLog.push_back("Nf3");
        state.wt = false; // Black - the former AI side - to move
        gameOver = false; reviewing = false; promoPending = false; anim.active = false; resignArmed = false;
        Resign(); // arms
        Check(!gameOver, "recorder: the first Resign press arms, as ever");
        Resign(); // confirms
        Check(gameOver && gameResult == "1-0", "recorder: the former AI side's resignation settles as a human win");
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_win") == 0, "recorder: classification read the SNAPSHOT, not the live mode - a win, not a fast resignation");
        gameOver = false; aiEnabled = false;
        // a draw through the REAL OfferDraw (the AI accepts at
        // the initial evaluation)
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        state = InitialState(); moveLog.clear(); lastDrawDeclinePly = -1;
        state.wt = true; gameOver = false; reviewing = false; promoPending = false; anim.active = false;
        OfferDraw();
        Check(gameOver && gameResult == "1/2-1/2" && g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_draw") == 0,
              "recorder: an accepted draw offer records end_draw at the acceptance itself");
        gameOver = false; aiEnabled = false;
        // checkmate through the REAL DoMove sequence (Fool's mate)
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        state = InitialState(); moveLog.clear(); undoStack.clear(); positionHistory.clear(); coordHistory.clear();
        gameOver = false; settings.anim = false;
        auto playMove = [&](int from, int to, int src) {
            for (const Move& m : LegalMoves(state, state.wt)) if (m.from == from && m.to == to) { DoMove(m, false, src); return true; }
            return false;
        };
        Check(playMove(53, 45, PAWN_SRC_PLAYER), "recorder: setup - f3 is legal"); // f2-f3
        Check(playMove(12, 28, PAWN_SRC_SYSTEM), "recorder: setup - e5 is legal"); // e7-e5
        Check(playMove(54, 38, PAWN_SRC_PLAYER), "recorder: setup - g4 is legal"); // g2-g4
        Check(playMove(3, 39, PAWN_SRC_SYSTEM), "recorder: setup - Qh4 is legal"); // d8-h4, mate
        Check(gameOver && gameResult == "0-1", "recorder: the mate settles through the real DoMove");
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_lose") == 0, "recorder: the DoMove tail's finish note recorded it - no manual note was involved");
        gameOver = false; aiEnabled = false; settings.anim = true;
    }

    // ---------- Stage 3: the recorder's slot lifecycle ----------
    {
        // a disabled arrival spends the slot
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        gameResult = "1-0"; gameOver = true; PawnNoteGameFinished(); gameOver = false;
        g_Pawn.enabled = 0;
        Tick(5000);
        Check(!g_ResultSlotPending && !g_Dlg.active, "recorder: an arrival while he is off spends the slot, undelivered");
        g_Pawn.enabled = 1;
        Tick(6000);
        Check(!g_Dlg.active, "recorder: the spent slot does not reappear when he returns");
        // a protected arrival spends it too (the tour owns the stage)
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        gameResult = "0-1"; gameOver = true; PawnNoteGameFinished(); gameOver = false;
        g_Pawn.tour = 1; g_Pawn.beat = 0; // the tour in progress at its first beat
        Tick(5000);
        Check(!g_ResultSlotPending && strcmp(DlgId(), "tut_start_game") == 0, "recorder: a protected arrival (the tour's line up) spends the slot - the protected dialogue is never displaced");
        aiEnabled = false;
        // the PGN transaction, through the REAL ParsePGN: a
        // terminal import records nothing and disarms; a failed
        // import restores the recorder whole
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        gameResult = "1-0"; gameOver = true; PawnNoteGameFinished(); gameOver = false; // the slot holds end_win
        Check(ParsePGN("1. f3 e5 2. g4 Qh4# 0-1"), "recorder: setup - the mating PGN imports");
        Check(!g_RecArmed && g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_win") == 0,
              "recorder: a successful import disarms (a loaded game is never eligible), records nothing itself, and leaves the slot untouched");
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        PawnNoteQueenCapture(PAWN_SRC_SYSTEM, QUEEN); // a fact the failed import must restore
        Check(!ParsePGN("1. e4 e5 2. Ke3"), "recorder: setup - an illegal move fails the import");
        Check(g_RecArmed && g_RecQueenLost, "recorder: a failed import restores the recorder whole - armed state and queen fact alike");
        gameResult = "1-0"; gameOver = true; PawnNoteGameFinished();
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_queen_lost") == 0, "recorder: the restored recorder goes on to record the restored game");
        gameOver = false; aiEnabled = false;
        // flag-fall, through the REAL OnTimer: both clocks at
        // zero in one tick record the final settled result, once
        Stage3Fixture();
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        started = true; clocksOn = true; ui = UI_GAME; paused = false; reviewing = false; promoPending = false; gameOver = false;
        state.wc = -1.0f; state.bc = -1.0f; state.wt = true;
        OnTimer(g_timerGen);
        Check(gameOver && gameResult == "1-0", "recorder: both flag checks ran - the second check's result is the settled one");
        Check(g_ResultSlotPending && strcmp(g_ResultSlotLine, "end_win") == 0, "recorder: the clock-path note, after both checks, recorded that final result once");
        started = false; clocksOn = false; gameOver = false; aiEnabled = false; ui = UI_MENU; menuPage = MenuPage::Main;
    }

    // ---------- Stage 3: the recorder's caller audit ----------
    {
        Stage3Fixture();
        // the New Game page's own actions arm and disarm
        menuPage = MenuPage::NewGame; newGameSel = 0;
        MenuActivate(); // New Game vs AI
        Check(ui == UI_GAME && g_RecArmed, "recorder audit: New Game vs AI (the menu action) arms the recorder");
        ui = UI_MENU; menuPage = MenuPage::NewGame; newGameSel = 1;
        MenuActivate(); // New Game 2P
        Check(!g_RecArmed, "recorder audit: New Game 2P (the menu action) leaves it disarmed");
        // StartGame itself carries no note: the test driver
        // starts through it, so a direct call must not arm
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        StartGame(false);
        Check(g_RecArmed && g_RecHumanWhite, "recorder audit: StartGame alone does not touch the recorder (the driver exclusion, by construction)");
        // the pause menu's Restart re-snapshots the current mode
        aiEnabled = true; aiPlaysWhite = true; paused = true; pauseSel = 4;
        PauseActivate();
        Check(g_RecArmed && !g_RecHumanWhite, "recorder audit: pause Restart arms with a fresh snapshot of the kept mode");
        // the in-game keys: R restarts (and notes), N after a
        // game, K's restarting branch only
        ui = UI_GAME; aiEnabled = false;
        OnKeyboard('r', 0, 0);
        Check(!g_RecArmed, "recorder audit: R in a two-player game leaves it disarmed");
        aiEnabled = true; aiPlaysWhite = false;
        OnKeyboard('r', 0, 0);
        Check(g_RecArmed && g_RecHumanWhite, "recorder audit: R against the AI re-arms with the current snapshot");
        gameOver = true;
        OnKeyboard('n', 0, 0);
        Check(g_RecArmed && !gameOver, "recorder audit: N after a finished game restarts and re-arms");
        started = false; aiEnabled = false;
        OnKeyboard('k', 0, 0);
        Check(!g_RecArmed, "recorder audit: K's restarting branch notes too - two-player stays disarmed");
        ui = UI_MENU; menuPage = MenuPage::Main; aiEnabled = false; started = false; gameOver = false;
    }

    // ---------- Stage 3: the music observations ----------
    {
        // direct switches count at completion; the fifth is
        // observed and delivered on Main; the threshold is
        // one-shot per Guider session
        Stage3Fixture();
        Tick(1000); // arrival
        MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1);
        Check(g_MusSwitchCount == 4 && !g_Dlg.active, "music: four completed switches are counted, none remarked on");
        MusicStepTrack(1); // the fifth completes
        Check(g_MusSwitchCount == 5 && g_PendSwitch, "music: the fifth completion is observed (the threshold event pends)");
        Tick(2000);
        Check(strcmp(DlgId(), "menu_music_switch") == 0, "music: the fifth switch speaks menu_music_switch on Main");
        PawnCompleteLine(2000); PawnDismissLine(2000);
        MusicStepTrack(1); MusicStepTrack(1);
        Tick(3000);
        Check(strcmp(DlgId(), "menu_music_switch") != 0, "music: the threshold is one-shot - switches six and seven are silent");
        // a deferred completion (credited through the poll's
        // note) that lands off Main is processed, never presented
        Stage3Fixture();
        Tick(1000);
        MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1);
        MusPollResult pr; pr.manualTo = (MusicActiveTrack() + 1) % MusicTrackCount();
        PawnNoteMusicPoll(pr); // the fifth switch completes HERE, deferred (the Windows path's shape; the note is the seam)
        Check(g_MusSwitchCount == 5 && g_PendSwitch, "music: a deferred completion is credited exactly like a direct one");
        ui = UI_GAME; Tick(3000); // the first tick after completion is off Main
        Check(!g_Dlg.active && g_AmbientLastMs == 3000, "music: off Main, the event is processed (the cooldown step runs) but never presented");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(3100);
        Check(strcmp(DlgId(), "menu_music_switch") != 0, "music: the off-Main event is not replayed on arrival");
        // the fifth switch completing while he is off passes
        // unobserved and unqueued - and the one-shot is spent
        Stage3Fixture();
        Tick(1000);
        MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1);
        g_Pawn.enabled = 0;
        MusicStepTrack(1);
        Check(g_MusSwitchCount == 5 && g_MusSwitchSpent && !g_PendSwitch, "music: bookkeeping advances while he is off (the counter tracks), but the moment passes unobserved");
        g_Pawn.enabled = 1;
        MusicStepTrack(1);
        Tick(2000);
        Check(strcmp(DlgId(), "menu_music_switch") != 0, "music: re-enabling does not replay the spent threshold");
        // the loop reaction: a rotation to an already-heard
        // track, observed only on Main
        Stage3Fixture();
        Tick(1000); // the heard-set was seeded at the reset with the active track
        int t0 = MusicActiveTrack();
        MusPollResult rot; rot.rotatedTo = t0;
        PawnNoteMusicPoll(rot);
        Check(g_PendLoop, "music: a rotation to the seeded (already-heard) track is observed on Main");
        Tick(1500);
        Check(strcmp(DlgId(), "menu_music_loop") == 0, "music: the loop rotation speaks menu_music_loop");
        PawnCompleteLine(1500); PawnDismissLine(1500);
        // an unheard destination is bookkeeping only - until it
        // has been heard, when a later rotation to it counts
        ui = UI_GAME; Tick(1600);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(47000); // a new visit, past the first loop line's ambient cooldown
        int t1 = (t0 + 2) % MusicTrackCount();
        MusPollResult rot2; rot2.rotatedTo = t1;
        PawnNoteMusicPoll(rot2);
        Check(!g_PendLoop && g_Heard[t1], "music: a rotation to an unheard track is not observed - but the heard-set learns it (bookkeeping on every page)");
        PawnNoteMusicPoll(rot2);
        Tick(47500);
        Check(strcmp(DlgId(), "menu_music_loop") == 0, "music: the same destination, now heard, is observed - the first rotation spent no budget");
        PawnCompleteLine(47500); PawnDismissLine(47500);
        // a rotation landing off Main is never presented and
        // never replayed - its bookkeeping still lands
        Stage3Fixture();
        Tick(1000);
        int tc = MusicActiveTrack();
        ui = UI_GAME;
        MusPollResult rot3; rot3.rotatedTo = tc;
        PawnNoteMusicPoll(rot3);
        Check(!g_PendLoop, "music: a rotation landing off Main is not observed");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(2000);
        Check(strcmp(DlgId(), "menu_music_loop") != 0, "music: nor is it replayed on arrival");
        // inside one poll outcome, the manual completion is
        // credited before the rotation is observed (the order
        // shows at processing: the switch delivers, the loop is
        // consumed behind it)
        Stage3Fixture();
        Tick(1000);
        MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1);
        MusPollResult both; both.manualTo = (MusicActiveTrack() + 1) % MusicTrackCount(); both.rotatedTo = MusicActiveTrack();
        PawnNoteMusicPoll(both);
        Check(g_PendSwitch && g_PendLoop, "music: one poll outcome can carry both - the manual completion credited first, the rotation observed after");
        Tick(2000);
        Check(strcmp(DlgId(), "menu_music_switch") == 0, "music: at processing the switch is delivered before the loop (which the advanced timestamp then blocks)");
        PawnCompleteLine(2000); PawnDismissLine(2000);
        // Reset reseeds the heard-set with the then-active track
        Stage3Fixture();
        Tick(1000);
        int before = MusicActiveTrack();
        MusicStepTrack(1); // the set now holds both tracks
        PawnRuntimeClear();
        Check(g_Heard[MusicActiveTrack()] && !g_Heard[before], "music: Reset clears the heard-set and reseeds it with the then-active track");
    }

    // ---------- Stage 3: the family reactions ----------
    {
        // the potato: quality set to its minimum, outside the
        // guide, once per session - presenting through the
        // transient family path
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_GRAPHICS; Tick(1000); // the family visit begins
        settings.quality = 2; graphicsSel = 3;
        GraphicsAdjust(-1); // 2 -> 1: not the minimum
        Check(!g_FamReact.active && !g_Dlg.active, "family: quality above the minimum is not the potato");
        GraphicsAdjust(-1); // 1 -> 0: the minimum
        Check(g_FamReact.active && g_FamReact.homePage == UI_GRAPHICS && strcmp(DlgId(), "guide_potato") == 0,
              "family: setting quality to its minimum presents the potato (the guide's own line, through the reaction's state)");
        Check(PawnFamilyPresent(), "family: a presenting reaction is presence on its home page (section 9.6 rule 3)");
        DismissViaClicks(); Tick(1100);
        Check(!g_FamReact.active, "family: once the reaction's line is dismissed, its presenting state is over");
        settings.quality = 2;
        GraphicsAdjust(-1); GraphicsAdjust(-1); // to the minimum again
        Check(!g_FamReact.active && strcmp(DlgId(), "guide_potato") != 0, "family: the potato is once per session");
        // during the guide, the same act belongs to chapter 4 -
        // the reaction never presents
        GuideFixture(4);
        winW = 700; winH = 700;
        ui = UI_GRAPHICS; Tick(1000);
        settings.quality = 2; graphicsSel = 3;
        GraphicsAdjust(-1); GraphicsAdjust(-1);
        Check(!g_FamReact.active, "family: while the guide runs, the potato reaction does not present (chapter 4 owns the ground)");
        // the Rich reaction requires Rich actually active, not
        // merely requested: in this suite Rich never initialises
        // (richOK is rich.cpp's own static, set only by the full
        // asset init the suite deliberately never runs), so the
        // toggle is a request the reaction must refuse - and
        // refuse WITHOUT spending its session budget. (The
        // active-Rich positive path is verified by construction
        // - the note gates on the renderer's own RichActive() -
        // and by the owner's playthrough; see the build log.)
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_GRAPHICS; Tick(1000);
        settings.rich = false; graphicsSel = 10;
        GraphicsAdjust(1); // toggle Rich on (requested)
        Check(settings.rich && !g_FamReact.active && !g_RichSeen, "family: Rich requested but not active fires nothing and spends nothing (decision D5)");
        GraphicsAdjust(1); GraphicsAdjust(1); // off, on again
        Check(!g_FamReact.active && !g_RichSeen, "family: repeated requests while Rich cannot take still spend nothing");
        ui = UI_MENU; menuPage = MenuPage::Main;
    }

    // ---------- Stage 3: the focus reactions ----------
    {
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        PawnNoteSettingsFocus(UI_SETTINGS, 5);
        Tick(1100);
        PawnNoteSettingsFocus(UI_SETTINGS, 6); // the off switch's row
        Check(g_FamReact.active && g_FamReact.homePage == UI_SETTINGS && strcmp(DlgId(), "react_offswitch") == 0,
              "focus v1.97: focusing the off row presents the off-switch reaction under its OWN line (react_offswitch, section 3.2)");
        DismissViaClicks(); Tick(1200);
        PawnNoteSettingsFocus(UI_SETTINGS, 5); PawnNoteSettingsFocus(UI_SETTINGS, 6);
        Check(!g_FamReact.active, "focus: the off reaction is once per family visit - a second focus in the visit is silent");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(2000);
        ui = UI_SETTINGS; Tick(2100); // a new family visit
        PawnNoteSettingsFocus(UI_SETTINGS, 5); PawnNoteSettingsFocus(UI_SETTINGS, 6);
        Check(g_FamReact.active && strcmp(DlgId(), "react_offswitch") == 0, "focus: a new family visit re-arms the budget");
        DismissViaClicks(); Tick(2200);
        // while he is off, a focus is neither observed nor spent
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        g_Pawn.enabled = 0;
        PawnNoteSettingsFocus(UI_SETTINGS, 5); PawnNoteSettingsFocus(UI_SETTINGS, 6);
        Check(!g_FamReact.active && g_FamilyAmbientVisit[AMBF_OFF] != g_FamilyVisit, "focus: a focus while he is off is neither observed nor budget-consumed (section 11 iii)");
        g_Pawn.enabled = 1;
        PawnNoteSettingsFocus(UI_SETTINGS, 5); PawnNoteSettingsFocus(UI_SETTINGS, 6);
        Check(g_FamReact.active && strcmp(DlgId(), "react_offswitch") == 0, "focus: focusing the row again after re-enabling fires normally");
        DismissViaClicks(); Tick(1200);
        // the Reset row: a dual membership - the guide's primary
        // target is untouched, the sibling carries the reaction
        Check(PawnTargetForRow(UI_SETTINGS, 7) == PGT_GUIDE_HIS_ROWS && PawnTarget2ForRow(UI_SETTINGS, 7) == PGT_GUIDE_RESET,
              "focus: the Reset row's dual membership - PGT_GUIDE_HIS_ROWS primary (the guide's), PGT_GUIDE_RESET alongside (Stage 3's)");
        Check(PawnTarget2ForRow(UI_SETTINGS, 6) == PGT_NONE && PawnTarget2ForRow(UI_GRAPHICS, 7) == PGT_NONE,
              "focus: no other row carries a second target");
        PawnNoteSettingsFocus(UI_SETTINGS, 5); PawnNoteSettingsFocus(UI_SETTINGS, 7);
        Check(g_FamReact.active && strcmp(DlgId(), "react_reset") == 0, "focus: focusing the Reset row presents react_reset");
        DismissViaClicks(); Tick(1300);
        // the chapter is unbroken by the dual membership: with
        // the guide at chapter 8, the same focus speaks the
        // chapter, not the reaction
        GuideFixture(8);
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        PawnNoteSettingsFocus(UI_SETTINGS, 7); Tick(1200);
        Check(strcmp(DlgId(), "guide_his_rows") == 0 && !g_FamReact.active, "focus: with the guide at chapter 8, focusing the Reset row speaks the chapter - the reaction stays out of the guide's way");
        PawnDialogueStop();
        // the collapsed layout spends the budget without
        // delivery, and resizing does not resurrect the row
        Stage3Fixture();
        winW = 160; winH = 700; // the collapsed family size (Stage 2's chapters establish it)
        ui = UI_SETTINGS; Tick(1000);
        PawnNoteSettingsFocus(UI_SETTINGS, 5); PawnNoteSettingsFocus(UI_SETTINGS, 6);
        Check(!g_Dlg.active && !g_FamReact.active && g_FamilyAmbientVisit[AMBF_OFF] == g_FamilyVisit,
              "focus: at a collapsed size the focus is still observed and the budget spent, undelivered (ChatGPT's Stage 3 ruling)");
        winW = 700;
        PawnNoteSettingsFocus(UI_SETTINGS, 5); PawnNoteSettingsFocus(UI_SETTINGS, 6);
        Check(!g_FamReact.active, "focus: resizing afterwards does not resurrect the spent reaction on the still-focused row");
        winW = 700; winH = 700;
    }

    // ---------- Stage 3: the family reaction's page discipline ----------
    {
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        PawnNoteSettingsFocus(UI_SETTINGS, 5); PawnNoteSettingsFocus(UI_SETTINGS, 6); // the off reaction, on Settings
        Check(g_FamReact.active, "hop: setup - the reaction is presenting on Settings");
        DrawOnce();
        Check(g_BubShownValid, "hop: setup - its bubble is drawn at home");
        float bx = (g_BubShown[0] + g_BubShown[2]) / 2, by = (g_BubShown[1] + g_BubShown[3]) / 2;
        ui = UI_GRAPHICS; // the hop, with NO tick in between
        DrawOnce();
        Check(!g_BubShownValid, "hop: off its home page the reaction draws no bubble (the draw clears the shown state)");
        Check(!PawnClickAt(bx, by), "hop: the stale bubble geometry answers no click on the wrong page");
        Tick(2000); // the tick finds it away from home
        Check(!g_FamReact.active && !g_Dlg.active, "hop: the tick stops and discards it - never suspended, never resumed");
        ui = UI_SETTINGS; Tick(2100);
        Check(!g_Dlg.active, "hop: returning home does not resurrect it (its budget stays spent)");
    }

    // ---------- Stage 3: the fiddle pair ----------
    {
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000); // the family visit begins
        settingsSel = 0; settings.musicVol = 50;
        SettingsAdjust(1); SettingsAdjust(1); SettingsAdjust(1); SettingsAdjust(1);
        Check(g_FiddleCount == 4 && !g_FamReact.active, "fiddle: four value changes in a visit are counted, unremarked");
        SettingsAdjust(1); // the fifth
        Check(g_FamReact.active && strcmp(DlgId(), "menu_settings_fiddle") == 0 && g_FamReact.homePage == UI_SETTINGS,
              "fiddle: the fifth value-changing adjustment presents menu_settings_fiddle on the page of observation");
        DismissViaClicks(); Tick(1100);
        // a clamped no-op never counts; a Guider row never counts
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        settingsSel = 0; settings.musicVol = 50;
        SettingsAdjust(1); SettingsAdjust(1); SettingsAdjust(1); SettingsAdjust(1); // four real changes
        settings.musicVol = 100;
        SettingsAdjust(1); // clamped at the top: no change, no count
        Check(g_FiddleCount == 4, "fiddle: a clamped no-op adjustment never counts (decision D1)");
        settingsSel = 8; // the Guider's tour row: arrows never reach the value path
        SettingsAdjust(1); SettingsAdjust(1); SettingsAdjust(1);
        Check(g_FiddleCount == 4, "fiddle: Guider-row adjustments never count");
        settingsSel = 1; settings.sfxVol = 50; SettingsAdjust(1); // the fifth real change (Effects volume)
        Check(g_FamReact.active && strcmp(DlgId(), "menu_settings_fiddle") == 0, "fiddle: the count resumes where it left off - the fifth real change fires");
        DismissViaClicks(); Tick(1100);
        // a preset step counts ONCE, though it moves many fields
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_GRAPHICS; Tick(1000);
        ApplyPreset(0); // the Low bundle, as the starting point
        graphicsSel = 0;
        int beforeCount = g_FiddleCount;
        GraphicsAdjust(1); // Low -> Medium: several fields move
        Check(g_FiddleCount == beforeCount + 1, "fiddle: a preset change counts once, however many fields it moves (decision D1)");
        // a resolution change counts at its COMMIT: the ladder
        // step applies and commits in the windowed path; a
        // no-move step (dir 0 onto the same rung) commits nothing
        graphicsSel = 8; settings.fullscreen = 0; settings.resw = 1280; settings.resh = 720;
        GraphicsAdjust(1); // 1280x720 -> 1366x768, applied + saved by ResApplyChoice
        Check(g_FiddleCount == beforeCount + 2 && settings.resw == 1366, "fiddle: a committed resolution change counts (at the commit, through main.cpp's note)");
        GraphicsAdjust(0); // the same rung again: no change, no commit, no count
        Check(g_FiddleCount == beforeCount + 2, "fiddle: a resolution step that changes nothing counts nothing");
        // the counter is the FAMILY visit's, not the page's:
        // changes continue across a Settings<->Graphics hop
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        settingsSel = 0; settings.musicVol = 50;
        SettingsAdjust(1); SettingsAdjust(1); SettingsAdjust(1); // three on Settings
        ui = UI_GRAPHICS; Tick(1100); // the hop: the same visit
        graphicsSel = 1; // Piece shadows
        GraphicsAdjust(1); GraphicsAdjust(1); // two more: the fifth lands on Graphics
        Check(g_FamReact.active && g_FamReact.homePage == UI_GRAPHICS && strcmp(DlgId(), "menu_settings_fiddle") == 0,
              "fiddle: the count is per family visit - a page hop neither resets it nor moves the reaction's home from the page of observation");
        DismissViaClicks(); Tick(1200);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(2000);
        ui = UI_SETTINGS; Tick(2100); // a new family visit
        settingsSel = 0;
        SettingsAdjust(1); SettingsAdjust(1); SettingsAdjust(1);
        Check(g_FiddleCount == 3 && !g_FamReact.active, "fiddle: leaving the family ends the visit - the counter restarts");
    }

    // ---------- Stage 3: the again chain (decision D2) ----------
    {
        Stage3Fixture();
        winW = 700; winH = 700;
        auto fiveChanges = [&]() { settingsSel = 0; for (int i = 0; i < 5; i++) SettingsAdjust(1); };
        ui = UI_SETTINGS; Tick(1000);
        settings.musicVol = 10;
        fiveChanges(); // visit 1 reaches the threshold
        Check(strcmp(DlgId(), "menu_settings_fiddle") == 0, "again: the first qualifying visit hears the fiddle line");
        DismissViaClicks(); Tick(1100);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(2000);
        ui = UI_SETTINGS; Tick(47000); // visit 2 (past the ambient cooldown)
        settings.musicVol = 10;
        fiveChanges();
        Check(strcmp(DlgId(), "menu_settings_again") == 0, "again: a second consecutive qualifying visit hears menu_settings_again instead");
        DismissViaClicks(); Tick(47100);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(48000);
        ui = UI_SETTINGS; Tick(49000); // visit 3: below the threshold - the chain breaks
        settingsSel = 0; SettingsAdjust(1); SettingsAdjust(1);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(50000);
        ui = UI_SETTINGS; Tick(94000); // visit 4
        settings.musicVol = 10;
        fiveChanges();
        Check(strcmp(DlgId(), "menu_settings_fiddle") == 0, "again: a below-threshold visit breaks the chain - the fiddle line returns");
        DismissViaClicks(); Tick(94100);
        // a first visit whose delivery was cooldown-blocked
        // still qualifies the chain (reaching, not delivery)
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        g_AmbientLastMs = 1000; // a recent ambient line: this visit's delivery will be blocked
        settingsSel = 0; settings.musicVol = 10;
        fiveChanges();
        Check(!g_FamReact.active && g_FiddleThisQualified, "again: a cooldown-blocked first visit still REACHED the threshold (the chain reads reaching, decision D2)");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(2000);
        ui = UI_SETTINGS; Tick(47000); // visit 2, the cooldown long past
        settings.musicVol = 10;
        fiveChanges();
        Check(strcmp(DlgId(), "menu_settings_again") == 0, "again: the blocked first visit still arms the again for the second");
        DismissViaClicks(); Tick(47100);
    }

    // ---------- Stage 3: Reset completeness ----------
    {
        Stage3Fixture();
        // dirty every piece of Stage 3 runtime: a pending slot,
        // an armed recorder, switch counts, a spent session latch
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        gameResult = "1-0"; gameOver = true; PawnNoteGameFinished(); gameOver = false;
        Tick(1000); // the arrival presents the result (and stamps the day)
        PawnCompleteLine(1000); PawnDismissLine(1000);
        MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1);
        aiEnabled = true; aiPlaysWhite = false; PawnNoteFreshGame();
        gameResult = "0-1"; gameOver = true; PawnNoteGameFinished(); gameOver = false; // a second slot, pending
        Check(g_ResultSlotPending && g_MusSwitchCount == 3 && g_Pawn.stats != 0, "reset: setup - the Stage 3 runtime is dirty");
        g_Pawn.resetArmed = 1;
        Check(PawnResetConsume(), "reset: the consumer runs");
        Check(g_Pawn.stats == 0 && !g_ResultSlotPending && !g_RecArmed && g_MusSwitchCount == 0,
              "reset: the day stamp, the result slot, the recorder and the session counters all clear (section 9 constraint 2)");
        Check(FileContains("pawnguide=0") && FileContains("pawnstats=0"), "reset: the saved record is the complete reset state");
        // and the machinery is genuinely initial, not just zeroed
        // flags: the idle budget is fresh, the switch threshold
        // is re-armed. (The accepted state is restored by direct
        // writes BEFORE the first post-reset tick, so no
        // onboarding flow ever starts in between.)
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0; g_Pawn.guide = (3 << PAWN_GUIDE_OFFER_SHIFT);
        SaveSettings();
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(7000); // the arrival
        Tick(7000 + 46000);
        Check(strcmp(DlgId(), "menu_idle_long") == 0, "reset: the visit budgets are initial - the idle reaction can fire again");
        PawnCompleteLine(53000); PawnDismissLine(53000);
        MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1); MusicStepTrack(1);
        Check(g_MusSwitchCount == 4, "reset: the switch counter restarted from zero");
        MusicStepTrack(1);
        Tick(98000); // past the idle line's ambient cooldown
        Check(strcmp(DlgId(), "menu_music_switch") == 0, "reset: the fifth-switch threshold is re-armed in the new Guider session");
        aiEnabled = false;
    }

    // ---------- Stage 3 fix round: the loop budget's visit (P1) ----------
    {
        // a rotation observed on the FIRST poll after an
        // arrival belongs to the incoming visit: the poll runs
        // before the tick that increments the visit, and
        // charging the budget to the previous visit let a
        // second qualifying rotation pass the once-per-visit
        // check again inside the same visit
        Stage3Fixture();
        Tick(1000); // visit 1 established
        ui = UI_GAME; Tick(2000); // away
        ui = UI_MENU; menuPage = MenuPage::Main; // back - no tick yet: the arrival is still pending
        MusPollResult rot; rot.rotatedTo = MusicActiveTrack(); // the seeded track: heard by construction
        PawnNoteMusicPoll(rot); // the first callback after the arrival
        Check(g_PendLoop, "loop visit: the pre-tick rotation is observed");
        Tick(3000); // the arrival tick: the new visit begins and processes it
        Check(strcmp(DlgId(), "menu_music_loop") == 0, "loop visit: the rotation delivers in the visit it arrived in");
        PawnCompleteLine(3000); PawnDismissLine(3000);
        MusPollResult rot2; rot2.rotatedTo = MusicActiveTrack();
        PawnNoteMusicPoll(rot2); // a second qualifying rotation, still the same visit
        Check(!g_PendLoop, "loop visit: the same visit cannot be charged twice - the second rotation is not observed");
        Tick(49000); // past the ambient cooldown, still the same visit
        Check(strcmp(DlgId(), "menu_music_loop") != 0, "loop visit: and it does not fire later in the visit either");
    }

    // ---------- Stage 3 fix round: End guide vs a presenting reaction (P2) ----------
    {
        // a reused-ID family reaction is presenting when the
        // guide is ended: it must be stopped by its OWN state
        // before the generic guide teardown, whose line-ID
        // prefix test would otherwise catch its line and leave
        // the reaction state standing
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        PawnNoteSettingsFocus(UI_SETTINGS, 5); PawnNoteSettingsFocus(UI_SETTINGS, 6); // the off reaction, reusing the guide_offswitch line
        Check(g_FamReact.active && strcmp(DlgId(), "react_offswitch") == 0, "end react: setup - the reaction is presenting the reused line");
        PawnGuideWrite(1, 0, false); SaveSettings(); // the guide is now In progress; its End is the action under test
        g_GuideRowEndArmed = true;
        PawnSettingsRowActivate(9); // End guide
        Check(PawnGuideState() == 3 && !g_Dlg.active, "end react: End guide lands on Ended and the line stops");
        Check(!g_FamReact.active, "end react: the reaction was stopped by its own state first - no stale reaction state survives the End");
        winW = 700; winH = 700;
    }

    // ---------- Stage 3 fix round: a resolution commit behind a failed save (P2) ----------
    {
        // the non-Windows fullscreen path: a changed
        // resolution whose save FAILS committed nothing, so
        // the fiddle count must not move (the windowed path
        // and the confirmation transaction already gate on
        // their saves; this branch did not)
        Stage3Fixture();
        winW = 700; winH = 700;
        ui = UI_GRAPHICS; Tick(1000); // the family visit begins
        fullscreenOn = true; settings.fullscreen = 1; settings.resw = 1280; settings.resh = 720;
        int before = g_FiddleCount;
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); } // the suite's save-failure seam: the temp name is squatted
        ResApplyChoice(1366, 768); // the dimensions change, the save fails
        Check(g_FiddleCount == before, "res save: a changed resolution behind a FAILED save counts no family adjustment");
        Check(settings.resw == 1280 && settings.resh == 720, "res save: a FAILED save also rolls the preference back - the attempted values do not stay live in memory for a later, unrelated save to persist (rollback fix)");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        ResApplyChoice(1600, 900); // the dimensions change, the save lands
        Check(g_FiddleCount == before + 1, "res save: the same change behind a successful save counts exactly one");
        Check(settings.resw == 1600 && settings.resh == 900, "res save: a successful save leaves the new values standing");
        fullscreenOn = false; settings.fullscreen = 0;
    }

    // ---------- Stage 3 fix round: the Quit dwell resets at the change (P2) ----------
    {
        // the dwell is reset by the selection-change paths,
        // not by the tick's sampling: a move away from Quit
        // and back BETWEEN two ticks restarts it, where the
        // sampled reset saw Quit at both ticks and kept the
        // stale timestamp alive
        Stage3Fixture();
        ui = UI_MENU; menuPage = MenuPage::Main;
        Tick(1000); // the arrival
        mainMenuSel = 6; // Quit
        Tick(2000); // the dwell begins
        Check(g_QuitSinceMs == 2000, "quit dwell: setup - the dwell is running");
        lastTickMs = glutGet(GLUT_ELAPSED_TIME); // keep KickTimer from firing a stray real-time tick inside the key handler
        OnSpecial(GLUT_KEY_UP, 0, 0); // away from Quit, between ticks
        lastTickMs = glutGet(GLUT_ELAPSED_TIME);
        OnSpecial(GLUT_KEY_DOWN, 0, 0); // and back, still between ticks
        Check(mainMenuSel == 6 && g_QuitSinceMs == -1, "quit dwell: the change itself reset the dwell, before any tick sampled it");
        Tick(8000); // the OLD dwell would have completed here (2000 + 6000)
        Check(strcmp(DlgId(), "menu_quit_hover") != 0 && g_QuitSinceMs == 8000, "quit dwell: no fire from the stale timestamp - the dwell restarted at this tick");
        Tick(14000); // the restarted dwell completes
        Check(strcmp(DlgId(), "menu_quit_hover") == 0, "quit dwell: the restarted dwell still fires, 6 s after the restart");
        mainMenuSel = 0;
    }


    // ================= v1.97.0 polish round: §T1-§T11 =================
    // ---------- §T1: line-table integrity (G1) ----------
    {
        // every key exactly once (the table is scanned through its
        // own exports: a duplicate key would shadow in PawnFindLine,
        // so uniqueness is asserted on the raw id list)
        bool unique = true;
        for (int i = 0; i < PawnLineCount(); i++)
            for (int j = i + 1; j < PawnLineCount(); j++)
                if (strcmp(PawnLineIdAt(i), PawnLineIdAt(j)) == 0) unique = false;
        Check(unique && PawnLineCount() == 81, "T1: 81 keys, each exactly once");
        // the twelve new keys, byte-for-byte per brief section 3
        Check(strcmp(PawnLineText("react_offswitch"), "You are looking at my off switch. I can see you looking. I am not nervous. Pawns do not sweat.") == 0, "T1: react_offswitch text (3.2)");
        Check(strcmp(PawnLineText("guide_potato_chapter"), "That was me. I did that. I am a potato now. Your turn - change it to anything. Even back. Especially back.") == 0, "T1: guide_potato_chapter text (3.4)");
        Check(strcmp(PawnLineText("tut_resume"), "Ah, there you are. New game, same tour - right where we left it. I waited. I am magnificent at waiting.") == 0, "T1: tut_resume replaced text (3.5)");
        Check(strcmp(PawnLineText("tut_resume_days"), "Days, that took. I counted them. The tour is exactly where you left it. So am I. That is the job.") == 0, "T1: tut_resume_days text (3.5)");
        Check(strcmp(PawnLineText("tut_game_finished"), "Game over - and the tour is not. We were in the middle of something. It will keep. So will I.") == 0, "T1: tut_game_finished text (3.6)");
        Check(strcmp(PawnLineText("end_win_2"), "Another one. I keep a list of my contributions. It is a short list. It says 'morale'.") == 0, "T1: end_win_2 text (3.7)");
        Check(strcmp(PawnLineText("end_lose_2"), "Again? The knights send their regards. I made that up. Blame them anyway.") == 0, "T1: end_lose_2 text (3.7)");
        Check(strcmp(PawnLineText("menu_idle_long_2"), "Still here. Still a pawn. The profession has not changed.") == 0, "T1: menu_idle_long_2 text (3.8)");
        Check(strcmp(PawnLineText("menu_idle_long_3"), "I have been practising standing still. I am ready for the championships.") == 0, "T1: menu_idle_long_3 text (3.8)");
        Check(strcmp(PawnLineText("crossroads_tour"), "A scheduling problem. The tour is still running, and this page is guide country. Finish the tour first - or park it, and I guide you here?") == 0, "T1: crossroads_tour text (5.3)");
        Check(strcmp(PawnLineText("crossroads_stay"), "Good. Tour first. I respect a priority. Even one that is not me.") == 0, "T1: crossroads_stay text (5.3)");
        Check(strcmp(PawnLineText("crossroads_to_guide"), "Parked. The tour waits where it stands. The guide starts from Settings - its first chapters live there. I will meet you there.") == 0, "T1: crossroads_to_guide text (5.3)");
        Check(strcmp(PawnLineText("tut_ended"), "Oh - ending it there? Fine. The tour lives in Settings, if you ever want it back. I will be here. Standing. It is a whole thing.") == 0, "T1: tut_ended text (3.9)");
        Check(strcmp(PawnLineText("guide_his_rows"), "These two are mine. One runs my tour. The other makes me forget everything - the tour, the jokes, you. I keep them together. Safer that way.") == 0, "T1: guide_his_rows two-row text (3.3)");
        // the three protected verbatim lines, unchanged
        Check(strcmp(PawnLineText("menu_idle_long"), "Take your time. I'm a pawn. Standing still is my entire profession.") == 0, "T1: protected verbatim - menu_idle_long");
        Check(strcmp(PawnLineText("menu_music_switch"), "We have five songs. You've heard all of them. Twice. I counted.") == 0, "T1: protected verbatim - menu_music_switch");
        Check(strcmp(PawnLineText("end_resign_fast"), "Bold. I usually get captured against my will, but sure, your way works too.") == 0, "T1: protected verbatim - end_resign_fast (as restored, 3.1)");
        Check(strcmp(PawnLineText("react_reset"), PawnLineText("guide_his_rows")) != 0, "T1: react_reset != guide_his_rows (the A6 photocopy cannot return)");
        Check(strcmp(PawnLineText("guide_potato"), PawnLineText("guide_potato_chapter")) != 0, "T1: the two potato keys differ");
    }

    // ---------- §T3: one-shot queueing (G2/A4) ----------
    {
        // event order: promotion + check owed together present in event order
        TourFixture(0);
        ui = UI_GAME; PawnNoteGameStarted();
        PawnNoteMove(PAWN_SRC_PLAYER, true, true); // promotion, then check, in one move
        Check(g_TourOneShotCount == 2 && strcmp(g_TourOneShotQueue[0], "tut_promotion") == 0 && strcmp(g_TourOneShotQueue[1], "tut_check") == 0
              && !PawnBeatFlag(PAWN_BEAT_FLAG_PROMO) && !PawnBeatFlag(PAWN_BEAT_FLAG_CHECK),
              "T3: promotion + check owed together queue in event order, heard-bits unset");
        Tick(1000);
        Check(strcmp(DlgId(), "tut_promotion") == 0 && PawnBeatFlag(PAWN_BEAT_FLAG_PROMO) && !PawnBeatFlag(PAWN_BEAT_FLAG_CHECK), "T3: the head presents first and sets only its own bit");
        DismissViaClicks(); Tick(1100);
        Check(strcmp(DlgId(), "tut_check") == 0 && PawnBeatFlag(PAWN_BEAT_FLAG_CHECK), "T3: the second one-shot follows in order");
        DismissViaClicks();
        // departure clearing, both halves
        TourFixture(0);
        ui = UI_GAME; PawnNoteGameStarted();
        PawnNoteMove(PAWN_SRC_PLAYER, true, false);
        Check(g_TourOneShotCount == 1 && (g_TourOwedMask & PAWN_BEAT_FLAG_PROMO), "T3: setup - a one-shot is owed");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1000); // the departure
        Check(g_TourOneShotCount == 0 && g_TourOwedMask == 0 && !PawnBeatFlag(PAWN_BEAT_FLAG_PROMO),
              "T3: departure clears the FIFO AND the owed mask, and the persisted bit was never set");
        ui = UI_GAME; PawnNoteGameStarted();
        PawnNoteMove(PAWN_SRC_PLAYER, true, false); Tick(1100);
        Check(strcmp(DlgId(), "tut_promotion") == 0, "T3: a later tour game can earn the departed one-shot again");
        DismissViaClicks();
        // THE persistence regression sequence (exact): queue -> unrelated
        // successful SaveSettings -> depart -> reload from the written
        // record -> the persisted bit is unset and re-earnable
        TourFixture(0);
        ui = UI_GAME; PawnNoteGameStarted();
        PawnNoteMove(PAWN_SRC_PLAYER, true, false);
        Check(g_TourOneShotCount == 1, "T3 persist: setup - the promotion is queued");
        Check(SaveSettings(), "T3 persist: an unrelated successful SaveSettings lands");
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_PROMO) && FileContains("pawnbeat=2"), "T3 persist: the written record carries the advanced cursor (2 - beats 0/1 completed by the game start and the move) and NO promo bit (256) - the queued flag never reached g_Pawn.beat");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1000); // depart
        g_Pawn = PawnState(); PawnRuntimeClear(); LoadSettings(); // simulate a restart from the written record
        Check(g_Pawn.tour == 1 && !PawnBeatFlag(PAWN_BEAT_FLAG_PROMO), "T3 persist: after the reload the PROMO bit is unset");
        ui = UI_GAME; PawnNoteGameStarted();
        PawnNoteMove(PAWN_SRC_PLAYER, true, false); Tick(1100);
        Check(strcmp(DlgId(), "tut_promotion") == 0, "T3 persist: the event can be earned again in a new tour game");
        DismissViaClicks();
        // OFF/ON while queued: the queue and owed mask survive silence
        TourFixture(0);
        ui = UI_GAME; PawnNoteGameStarted();
        PawnNoteMove(PAWN_SRC_PLAYER, true, false);
        PawnSettingsRowAdjust(6, -1); // switch him off
        Check(g_TourOneShotCount == 1 && (g_TourOwedMask & PAWN_BEAT_FLAG_PROMO), "T3: switch-off PRESERVES the queue and the owed mask (4.2.6)");
        Tick(1000);
        Check(!g_Dlg.active, "T3: nothing presents while he is disabled");
        PawnSettingsRowAdjust(6, 1); // back on
        ui = UI_GAME; Tick(1100);
        Check(strcmp(DlgId(), "tut_promotion") == 0, "T3: switch-on presents the queued head into the free stage");
        DismissViaClicks();
        // core completion with an owed one-shot: it presents before tut_done
        TourFixture(4);
        ui = UI_GAME; PawnNoteGameStarted();
        PawnNoteMove(PAWN_SRC_PLAYER, false, true); // check owed while the last core beat pends
        PawnNoteHintDisplayed(); // the core completes (cursor 5)
        Tick(1000);
        Check(strcmp(DlgId(), "tut_check") == 0, "T3: core completion with an owed one-shot presents it BEFORE tut_done (4.2.5)");
        DismissViaClicks(); Tick(1100);
        Check(strcmp(DlgId(), "tut_hint_done") == 0, "T3: the hint beat's own completion line follows the retired one-shot");
        DismissViaClicks(); Tick(1200); Tick(1400);
        Check(strcmp(DlgId(), "tut_done") == 0, "T3: tut_done follows the retired one-shot");
        DismissViaClicks();
    }

    // ---------- §T5: anchor marker exports (G3/B2) ----------
    {
        GuideFixture(3);
        Check(PawnGuidePendingTarget() == PGT_GRAPHICS_PRESET, "T5: the pending export returns chapter 3's target");
        GuideFixture(6);
        Check(PawnGuidePendingTarget() == PGT_GRAPHICS_SHADOWS, "T5: chapter 6's pending target is the shadows group");
        Check(PawnTargetForRow(UI_GRAPHICS, 1) == PawnGuidePendingTarget() && PawnTargetForRow(UI_GRAPHICS, 2) == PawnGuidePendingTarget(),
              "T5: while chapter 6 is pending, BOTH Graphics shadow rows (1 and 2) carry the marker (the extended map)");
        ResetPawnWorld();
        Check(PawnGuidePendingTarget() == -1, "T5: no guide running - the export is -1");
        GuideFixture(0);
        g_Pawn.guide |= PAWN_GUIDE_FLAG_JOKE_BUBBLE | PAWN_GUIDE_FLAG_JOKE_BUDGET; // the opening joke is another chapter's business
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 0); Tick(1000);
        Check(PawnGuidePendingTarget() == PGT_SETTINGS_MUSIC && PawnGuidePendingLineActive(), "T5: chapter 0 pending, its line the active dialogue (full-alpha condition)");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1200); // the show suspends
        Check(PawnGuidePendingTarget() == -1 && !PawnGuidePendingLineActive(), "T5: suspended - the export is -1 and no line is active");
        ui = UI_SETTINGS; Tick(1400);
        Check(PawnGuidePendingTarget() == PGT_SETTINGS_MUSIC, "T5: restored at home, the target returns");
        PawnDialogueStop();
        // the beat-0 ring's band export (its three-pass geometry -
        // outsets 3s/4.2s/5.4s, radius 8s - is drawn from the band
        // this export resolves; the passes themselves are a
        // draw-side constant in pawn.cpp/ui.cpp, source-verified)
        ui = UI_MENU; menuPage = MenuPage::Main;
        float bx0, by0, bx1, by1;
        Check(MainMenuNewGameBand(bx0, by0, bx1, by1) && bx1 > bx0 && by1 > by0, "T5: the beat-0 ring's band resolves on Main");
        winW = 700; winH = 700;
    }

    // ---------- §T4 tail: a change BEFORE presentation never
    // latches (§5.1 B1: the latch requires presented) ----------
    {
        GuideFixture(0);
        ui = UI_SETTINGS;
        PawnNoteGuideChanged(UI_SETTINGS, 0); // a change with no line up
        Check(!g_GuideChLatched[0], "T4: a change before the chapter's line was presented does NOT latch - completion is earned on the try, after presentation");
        PawnNoteSettingsFocus(UI_SETTINGS, 0); Tick(1000);
        Check(strcmp(DlgId(), "joke_bubble") == 0, "T4: chapter 0's joke still rides first at the chapter's first focus");
        DismissAndAdvance(1100);
        PawnNoteSettingsFocus(UI_SETTINGS, 0); Tick(1300);
        Check(strcmp(DlgId(), "guide_sound") == 0, "T4: the chapter still presents normally afterwards");
        DismissViaClicks();
        Check(PawnGuideCursor() == 0, "T4: and the pre-presentation change is not retroactively counted on dismissal either");
    }

    // ---------- §T10: joke relocation (G5) ----------
    {
        GuideFixture(3); // chapter 3 pending, budget flag unset
        winW = 700; winH = 700;
        ui = UI_GRAPHICS;
        PawnNoteSettingsFocus(UI_GRAPHICS, 0); Tick(1000);
        Check(strcmp(DlgId(), "joke_budget") == 0 && (g_Pawn.guide & PAWN_GUIDE_FLAG_JOKE_BUDGET), "T10: joke_budget presents BEFORE guide_preset at chapter 3's first focus, its flag set at presentation");
        DismissAndAdvance(1200);
        Tick(1300); Tick(1400);
        // BRIEF EXPECTATION - currently FAILING against the
        // implementation (see the test report): joke_budget rides
        // chapter 3 on Graphics, so its dismissal must be processed
        // there and guide_preset must follow on Graphics. The
        // implementation's PawnGuideShowHome maps every GSHOW_JOKE
        // to Settings, so the dismissal is never processed on
        // Graphics and the chapter stays blocked until a Settings
        // tick clears the joke show.
        Check(strcmp(DlgId(), "guide_preset") == 0, "T10: chapter 3's line follows its joke (dismissal processed on the joke's home page, Graphics)");
        DismissViaClicks();
        GuideFixture(0);
        g_Pawn.guide |= PAWN_GUIDE_FLAG_JOKE_BUBBLE; // the opening joke only - budget is the flag under test
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 0); Tick(1000);
        Check(strcmp(DlgId(), "guide_sound") == 0 && !(g_Pawn.guide & PAWN_GUIDE_FLAG_JOKE_BUDGET), "T10: at chapter 0 the joke does NOT present and its flag stays unset");
        PawnDialogueStop();
        winW = 700; winH = 700;
    }

    // ---------- §T7: description band (G4/item 1) ----------
    {
        for (int sz = 0; sz < 2; sz++) {
            int w = sz == 0 ? 700 : 1920, h = sz == 0 ? 700 : 1080;
            SettingsLayout L = ComputeSettingsLayout(w, h, 0);
            float s = h / 700.0f;
            CheckNear(L.descBase, L.rowBandBot[SETTINGS_ROWS - 1] - 2.0f * s, 0.6f, "T7: descBase derives from the Back band (Back band bottom - 2s) at both sizes");
            Check(L.descBase < L.rowBandBot[SETTINGS_ROWS - 1] && L.descBase - 32.0f * s > L.foot1Base, "T7: the reserved band (descBase down 32s: two lines + margins) hangs below the Back band and clears the footer - the plate contains it (the draw extends plateBot to descBase - 32s)");
            SettingsLayout G = ComputeSettingsLayout(w, h, 1);
            CheckNear(G.descBase, 114.0f * s, 0.6f, "T7: Graphics (kind 1) keeps the shared descBase - section 6.1 touches kind 0 only");
        }
    }

    // ---------- §T8: row composition (G4/item 2) ----------
    {
        // every producible state string of rows 8/9 splits into
        // label + state at the ": " seam
        auto splitOk = [](const string& full, const char* label) {
            string a, b; SplitRowLabel(full, a, b);
            return a == label && !b.empty() && full == a + ": " + b;
        };
        ResetPawnWorld();
        g_Pawn.consent = 1; g_Pawn.enabled = 1; g_Pawn.defer = 1; g_Pawn.lang = 0;
        Check(splitOk(SettingsRowLabel(8), "Guider's tour") && splitOk(SettingsRowLabel(9), "Guider's guide"), "T8: unstarted rows split label + state");
        g_Pawn.tour = 1; g_Pawn.beat = 0;
        Check(splitOk(SettingsRowLabel(8), "Guider's tour"), "T8: tour Start splits");
        g_Pawn.beat = 2;
        Check(splitOk(SettingsRowLabel(8), "Guider's tour"), "T8: tour Resume splits");
        g_TourRowEndArmed = true;
        Check(splitOk(SettingsRowLabel(8), "Guider's tour"), "T8: tour End tour splits");
        g_TourRowEndArmed = false;
        g_Pawn.beat |= PAWN_BEAT_FLAG_SUSPENDED;
        Check(SettingsRowLabel(8) == "Guider's tour: Paused for the guide" && splitOk(SettingsRowLabel(8), "Guider's tour"), "T8: the suspended arm splits (and reads exactly as section 5.3.2.5 names it)");
        g_Pawn.beat &= ~PAWN_BEAT_FLAG_SUSPENDED;
        g_Pawn.tour = 2;
        Check(splitOk(SettingsRowLabel(8), "Guider's tour"), "T8: tour Completed - Replay splits (its state carries the dash, the seam is the colon)");
        PawnGuideWrite(1, 4, false);
        Check(splitOk(SettingsRowLabel(9), "Guider's guide"), "T8: guide Resume splits");
        g_GuideRowEndArmed = true;
        Check(splitOk(SettingsRowLabel(9), "Guider's guide"), "T8: guide End guide splits");
        g_GuideRowEndArmed = false;
        PawnGuideWrite(2, 10, false);
        Check(splitOk(SettingsRowLabel(9), "Guider's guide"), "T8: guide Completed - Replay splits");
        // the state lands in the value column's span: the split
        // value, drawn at the layout's value x, ends inside the plate
        {
            SettingsLayout L = ComputeSettingsLayout(700, 700, 0);
            string a, b; SplitRowLabel(SettingsRowLabel(8), a, b);
            float vw = UITextWidthAtHeight(b.c_str(), 14, 0, 700);
            Check(L.rowValueCx[8] - vw / 2 >= L.rowLabelX[8] && L.rowValueCx[8] + vw / 2 <= L.rowHitX1[8] + 24.0f * L.s + 0.6f, "T8: the state text, centred on the layout's value anchor, lands in the value column's span");
        }
        // non-adjustable recomposition: Back and Reset byte-identical
        Check(SettingsRowLabel(10) == "Back", "T8: Back renders byte-identically");
        Check(PawnSettingsRowLabel(7) == "Reset the Guider", "T8: Reset renders byte-identically");
        winW = 700; winH = 700;
    }


    // ---------- §T6: the crossroads (G3/B3) ----------
    {
        // entry presents the question on Settings, with presence,
        // drawing and chips asserted - and Controls has no presence
        TourFixture(1);
        winW = 700; winH = 700;
        ui = UI_CONTROLS; Tick(500);
        Check(!PawnFamilyPresent(), "T6: Controls has NO family presence (asserted, as today)");
        ui = UI_SETTINGS; Tick(1000);
        Check(strcmp(DlgId(), "crossroads_tour") == 0 && PawnFamilyPresent() && PawnChipsVisible(), "T6: family entry with the tour running presents the question on Settings - presence holds through the crossroads exception");
        DrawOnce();
        Check(g_BubShownValid && g_ChipCount == 2 && g_Chips[0].id == 8 && g_Chips[1].id == 9, "T6: the draw emits the bubble and BOTH crossroads chips (ids 8/9 standing in g_Chips)");
        // dismissal = decline-for-visit; re-offered next visit, never suppressed
        DismissViaClicks(); Tick(1100);
        Check(!g_Dlg.active && !PawnFamilyPresent(), "T6: after the question is dismissed, presence is gone for the rest of the visit - the exception does not leak");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1200);
        ui = UI_SETTINGS; Tick(1300);
        Check(strcmp(DlgId(), "crossroads_tour") == 0, "T6: the question re-offers on the next visit (decline is for the visit only)");
        // chip 8: finish-first - the stay acknowledgement, then presence ends
        Check(ClickChip(8), "T6: chip 8 (Finish the tour first) is clickable at its drawn rect");
        Tick(1400);
        Check(strcmp(DlgId(), "crossroads_stay") == 0 && !PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED) && g_Pawn.tour == 1, "T6: chip 8 answers stay - the tour runs on, unsuspended");
        DismissViaClicks(); Tick(1500);
        Check(!PawnFamilyPresent(), "T6: after the stay acknowledgement is dismissed, presence is false again for the visit");
        // Graphics: presence, drawing and chips asserted there too
        // (at 1920x1080: the question wraps to one line there - at
        // 700x700 its two wrapped lines + chips exceed Graphics'
        // 77s span and the fit gate would defer it, per section 6.4.6)
        TourFixture(1);
        g_WasInFamily = false;
        winW = 1920; winH = 1080;
        ui = UI_GRAPHICS; Tick(1000);
        Check(strcmp(DlgId(), "crossroads_tour") == 0 && PawnFamilyPresent(), "T6: the question presents on Graphics too, presence holding");
        DrawOnce();
        Check(g_BubShownValid && g_ChipCount == 2 && g_Chips[0].id == 8 && g_Chips[1].id == 9, "T6: on Graphics the bubble and both chips stand in the draw");
        Check(ClickChip(8), "T6: on Graphics, chip 8 dispatches the finish-first answer");
        Tick(1100);
        Check(strcmp(DlgId(), "crossroads_stay") == 0, "T6: the stay acknowledgement presents on its home page (Graphics)");
        DismissViaClicks(); Tick(1200);
        Check(!PawnFamilyPresent(), "T6: after the Graphics stay acknowledgement, presence ends for the visit");
        winW = 700; winH = 700; g_WasInFamily = false;
    }
    {
        // "Guide me here" with the offer RESOLVED: SUSPENDED + guide
        // start in one transaction; while suspended the tour is parked
        TourFixture(1);
        g_Pawn.guide = (1 << PAWN_GUIDE_OFFER_SHIFT); SaveSettings(); // offer answered Now, guide not started
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        Check(strcmp(DlgId(), "crossroads_tour") == 0, "T6 suspend: the question is up");
        Check(ClickChip(9), "T6 suspend: chip 9 (Guide me here) is clickable");
        Check(PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED) && PawnGuideState() == 1, "T6 suspend: one answer sets SUSPENDED and starts the guide");
        Check(FileContains("pawnbeat=9"), "T6 suspend: the transaction persisted both (beat cursor 1 + SUSPENDED bit 3)");
        Check(SettingsRowLabel(8) == "Guider's tour: Paused for the guide" && !PawnSettingsRowAdjustable(8), "T6 suspend: row 8 reads Paused for the guide and is not adjustable");
        menuStatus.clear();
        PawnSettingsRowActivate(8);
        Check(menuStatus == "the tour is paused for the guide - finish or end the guide and it resumes" && g_Pawn.tour == 1 && PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED), "T6 suspend: activating row 8 posts its status text and changes nothing");
        Check(!PawnTourStateOn(), "T6 suspend: the EFFECTIVE tour predicate is off while suspended (notes inert, beat-0 ring off, tour service parked)");
        int beatBefore = g_Pawn.beat;
        PawnNoteMove(PAWN_SRC_PLAYER, true, true);
        Check(g_Pawn.beat == beatBefore && g_TourOneShotCount == 0, "T6 suspend: tour notes are inert while suspended - no one-shot queues, no beat moves");
        // guide completion clears SUSPENDED in its transaction
        Check(PawnGuideComplete(), "T6 suspend: the guide completion transaction lands");
        Check(PawnGuideState() == 2 && !PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED), "T6 suspend: completion clears SUSPENDED in the same transaction");
        // End-guide clears it too
        g_Pawn.beat |= PAWN_BEAT_FLAG_SUSPENDED; PawnGuideWrite(1, 0, false); SaveSettings();
        g_GuideRowEndArmed = true;
        PawnSettingsRowActivate(9);
        Check(PawnGuideState() == 3 && !PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED), "T6 suspend: End-guide clears SUSPENDED in its transaction");
        winW = 700; winH = 700;
    }
    {
        // save failure at the crossroads choice: both records
        // unchanged, the question stays up
        TourFixture(1);
        g_Pawn.guide = (1 << PAWN_GUIDE_OFFER_SHIFT); SaveSettings();
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        Check(strcmp(DlgId(), "crossroads_tour") == 0, "T6 savefail: the question is up");
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); }
        Check(ClickChip(9), "T6 savefail: chip 9 is clicked");
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED) && PawnGuideState() == 0 && strcmp(DlgId(), "crossroads_tour") == 0,
              "T6 savefail: a failed save at the choice changes NEITHER record and the question stays up");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        // save failure at a resolution seam: the rollback is whole
        Check(ClickChip(9), "T6 savefail: with saves healthy the answer lands");
        Check(PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED) && PawnGuideState() == 1, "T6 savefail: setup - suspended, guide running");
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); }
        Check(!PawnGuideComplete(), "T6 savefail: the completion transaction reports its failure");
        Check(PawnGuideState() == 1 && PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED), "T6 savefail: the resolution rollback is WHOLE - guide state and SUSPENDED both unchanged");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        Check(PawnGuideComplete() && !PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED), "T6 savefail: with saves healthy the resolution lands and clears SUSPENDED");
        winW = 700; winH = 700;
    }
    {
        // the stale End-tour arm, RESOLVED-offer variant
        TourFixture(1);
        g_Pawn.guide = (1 << PAWN_GUIDE_OFFER_SHIFT); SaveSettings();
        g_TourRowEndArmed = true; // armed, then the player leaves the family - the arm stands
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        Check(ClickChip(9), "T6 stale arm: Guide me here is answered");
        Check(!g_TourRowEndArmed, "T6 stale arm: the suspension transaction clears the stale End-tour arm");
        g_GuideRowEndArmed = true; PawnSettingsRowActivate(9); // resolve the guide by ending it
        Check(SettingsRowLabel(8) == "Guider's tour: Resume", "T6 stale arm: after resolution row 8 presents its ordinary Resume arm, not End tour");
        PawnSettingsRowActivate(8);
        Check(g_Pawn.tour == 1, "T6 stale arm: activating it RESUMES the tour rather than ending it - Enter cannot end the tour off the stale arm");
        // the stale arm, UNRESOLVED-offer variant: the clearing
        // belongs to the suspension, not the guide start
        TourFixture(1);
        g_TourRowEndArmed = true;
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        Check(strcmp(DlgId(), "crossroads_tour") == 0, "T6 stale arm (unresolved): the question is up, the offer unresolved");
        Check(ClickChip(9), "T6 stale arm (unresolved): Guide me here is answered");
        Check(PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED) && PawnGuideState() == 0 && !g_TourRowEndArmed,
              "T6 stale arm (unresolved): SUSPENDED stands, the guide has NOT started - and the arm is already clear");
        Tick(1100); Tick(1200);
        Check(strcmp(DlgId(), "guide_offer") == 0, "T6 stale arm (unresolved): the offer itself presents next, under its own rules");
        Check(ClickChip(6), "T6 stale arm (unresolved): Now is answered");
        Tick(1300);
        g_GuideRowEndArmed = true; PawnSettingsRowActivate(9); // resolve the guide
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED) && SettingsRowLabel(8) == "Guider's tour: Resume", "T6 stale arm (unresolved): after the guide resolves, row 8 is the ordinary Resume arm");
        PawnSettingsRowActivate(8);
        Check(g_Pawn.tour == 1, "T6 stale arm (unresolved): activating it resumes the tour");
        // failed-save variant on the unresolved path: the arm stands
        TourFixture(1);
        g_TourRowEndArmed = true;
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); }
        Check(ClickChip(9), "T6 stale arm (unresolved, savefail): Guide me here is clicked");
        Check(g_TourRowEndArmed && !PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED) && PawnGuideState() == 0 && strcmp(DlgId(), "crossroads_tour") == 0,
              "T6 stale arm (unresolved, savefail): the arm STANDS and both records are unchanged");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        winW = 700; winH = 700;
    }
    {
        // suspension from inside a tour game: the in-game context
        // survives the guide's detour whole
        TourFixture(0);
        g_Pawn.guide = (1 << PAWN_GUIDE_OFFER_SHIFT); SaveSettings();
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_GAME; PawnNoteGameStarted();
        PawnNoteMove(PAWN_SRC_PLAYER, true, false); // a one-shot owed in the preserved game
        Check(g_TourInGame && g_TourOneShotCount == 1, "T6 in-game suspension: setup - a tour game is live with a one-shot owed");
        paused = true;
        ui = UI_SETTINGS; Tick(1000); // enter Settings from the paused game
        Check(strcmp(DlgId(), "crossroads_tour") == 0, "T6 in-game suspension: the question asks on entry");
        Check(ClickChip(9), "T6 in-game suspension: Guide me here is answered");
        Check(PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED) && PawnGuideState() == 1, "T6 in-game suspension: suspended, guide running");
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1100); // visit Main while the tour remains suspended
        Check(g_TourInGame && g_TourOneShotCount == 1 && !PawnBeatFlag(PAWN_BEAT_FLAG_RESUME) && !g_TourWanderedOwed,
              "T6 in-game suspension: the in-game context is INTACT (game + owed one-shot), no RESUME debt was created and no wandered-off is owed - the early departure guard held");
        g_GuideRowEndArmed = true; PawnSettingsRowActivate(9); // resolve the guide
        Check(!PawnBeatFlag(PAWN_BEAT_FLAG_SUSPENDED), "T6 in-game suspension: resolution clears SUSPENDED");
        paused = false;
        ui = UI_GAME; Tick(1200); Tick(1300);
        Check(strcmp(DlgId(), "tut_promotion") == 0, "T6 in-game suspension: back in the preserved game, its owed one-shot presents");
        DismissViaClicks();
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1400); // its departure now behaves normally
        Check(PawnBeatFlag(PAWN_BEAT_FLAG_RESUME), "T6 in-game suspension: after resolution, a real departure records the RESUME debt as usual");
        winW = 700; winH = 700;
    }
    {
        // Graphics, unresolved offer: presence holds for
        // crossroads_to_guide before any guide-side ground exists
        TourFixture(1);
        g_WasInFamily = false;
        winW = 1920; winH = 1080;
        ui = UI_GRAPHICS; Tick(1000);
        Check(ClickChip(9), "T6 to-guide: Guide me here is answered on Graphics");
        Tick(1100); Tick(1200);
        Check(strcmp(DlgId(), "crossroads_to_guide") == 0 && PawnFamilyPresent() && PawnGuideState() == 0,
              "T6 to-guide: on Graphics the acknowledgement presents and presence HOLDS for it, the guide not started and its offer unresolved");
        DismissViaClicks(); Tick(1300);
        Check(!PawnFamilyPresent(), "T6 to-guide: after its dismissal the exception does not leak - presence ends");
        winW = 700; winH = 700; g_WasInFamily = false;
    }

    // ---------- §T9: bubble fit and anchor (G4/items 3, 9, 10) ----------
    {
        // TOP at 1920x1080 Settings + the tail-tip geometry, from
        // the figure constants
        PawnLayout FL = ComputePawnLayoutFamily(1920, 1080, 0);
        float s = FL.s;
        CheckNear(FL.cellY1, 1080.0f - 6.0f * s, 0.6f, "T9: the family layout at 1920x1080 Settings is TOP geometry - the cell top sits 6s under the window top (MARGIN is gone)");
        CheckNear(FL.bubY1, FL.cellY1, 0.6f, "T9: the TOP bubble shares the strip top edge");
        float figRight = FL.cellX0 + (FL.cellX1 - FL.cellX0) * (PAWN_FIG_RIGHT_S / 104.0f);
        float tailTip = FL.bubX0 - 12.0f * s; // the draw's tail tip stands 12s left of the bubble's left edge
        CheckNear(tailTip - figRight, 6.0f * s, 1.0f * s, "T9: the tail tip lands ~6s (+-1s) short of the silhouette's right edge, computed from the figure constants");
        // the fitted potato width at 1920x1080: a small fraction of
        // the old ~1710px span, and no line's fit ever exceeds the span
        GuideFixture(4);
        settings.quality = 2;
        winW = 1920; winH = 1080;
        ui = UI_GRAPHICS;
        PawnNoteSettingsFocus(UI_GRAPHICS, 3); Tick(1000);
        DismissAndAdvance(1200); // the instruction dismisses; the chapter potato follows
        Check(strcmp(DlgId(), "guide_potato_chapter") == 0, "T9 potato: setup - the chapter potato is up at 1920x1080");
        DrawOnce();
        PawnLayout GL = ComputePawnLayoutFamily(1920, 1080, 1);
        float span = GL.bubX1 - GL.bubX0;
        Check(g_BubShownValid && (g_BubShown[2] - g_BubShown[0]) < span * 0.6f, "T9 potato: the FITTED bubble width is a small fraction of the layout span (the unfitted span at this size is ~1770px)");
        bool fitNeverExceeds = true;
        for (int i = 0; i < PawnLineCount(); i++) {
            string out[4];
            int n = PawnWrapText(PawnLineText(PawnLineIdAt(i)), GL.bubTextW, 1080, out);
            float fitW = 0;
            for (int li = 0; li < n && li < 4; li++) { float lw = UITextWidthAtHeight(out[li].c_str(), 14, 0, 1080); if (lw > fitW) fitW = lw; }
            if (fitW + 24.0f * GL.s > span) fitNeverExceeds = false;
        }
        Check(fitNeverExceeds, "T9: no line in the table fits wider than the layout span at 1920x1080");
        PawnDialogueStop();
        winW = 700; winH = 700;
    }
    {
        // crossroads chips candidate wins the fit; span in
        // [72s,140s) chipless defers; chips that do not fit stack
        PawnLayout L700 = ComputePawnLayoutFamily(700, 700, 0);
        PawnChipFit CF = PawnChipFitFor(PCHIPS_CROSSROADS, L700.bubX1 - L700.bubX0, 1.0f);
        Check(!CF.stacked && CF.floor >= CF.totalW + 24.0f - 0.6f, "T9 chips: setup - at 700x700 the crossroads chips are unstacked and the applicable floor IS the chips candidate (total + 24s, section 6.4.5)");
        TourFixture(1);
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        DrawOnce();
        Check(g_BubShownValid && (g_BubShown[2] - g_BubShown[0]) >= CF.totalW + 24.0f - 0.6f, "T9 chips: with the crossroads up, the fitted width is at least chips width + padding - the chips candidate wins (6.4.1)");
        PawnDialogueStop(); PawnCrossroadsStopPresentation();
        winW = 700;
        // span in [72s, 140s), chipless: no bubble, defers, widening presents
        GuideFixture(0);
        g_Pawn.guide |= PAWN_GUIDE_FLAG_JOKE_BUBBLE | PAWN_GUIDE_FLAG_JOKE_BUDGET;
        winW = 200; winH = 700; // family span 95s: viable layout, below the 140s floor
        Check(PawnFamilyLayoutViable(200, 700, 0), "T9 floor: setup - the 200px layout is viable (span in [72s,140s))");
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 0); Tick(1000); Tick(1100);
        Check(!g_Dlg.active && !g_GuideChPresented[0] && PawnGuideCursor() == 0, "T9 floor: a chipless line in the [72s,140s) span band is NOT drawn - it defers with its state intact");
        winW = 700;
        Tick(1200);
        Check(strcmp(DlgId(), "guide_sound") == 0, "T9 floor: widening the window presents the deferred line");
        PawnDialogueStop();
        // chips that do not fit horizontally stack (Settings)
        int stackW = -1; float stackSpan = 0, stackWidest = 0;
        for (int w = 260; w <= 1400 && stackW < 0; w += 4) {
            PawnLayout L = ComputePawnLayoutFamily(w, 700, 0);
            float sp = L.bubX1 - L.bubX0;
            PawnChipFit F = PawnChipFitFor(PCHIPS_CROSSROADS, sp, 1.0f);
            if (F.stacked && sp >= F.floor) { stackW = w; stackSpan = sp; stackWidest = F.widestW; }
        }
        Check(stackW > 0, "T9 stacked: the stacking DECISION exists in its band (widest pill + 24s fits the span, the pair does not)");
        // NOTE (reported as an implementation/brief discrepancy):
        // at every stacking width the question wraps to 4 lines, so
        // the stacked height (10 + 16*4 + 32*2 + 8 = 146s) exceeds
        // Settings' own 141s bubble span and the fit gate defers the
        // question on Settings too - the brief's fitting stacked
        // case cannot be produced through the gate for this line.
        // The stacked DRAW geometry is therefore pinned by speaking
        // the question through its own seam at the stacking width.
        // DRAW-GEOMETRY TEST ONLY (diff review, accepted): the
        // direct-speak seam bypasses the fit gate on purpose - it
        // proves the stacked chips DRAW and CLICK correctly, and is
        // NOT proof that the live question is admissible at this
        // size. Live admissibility is the deferral check above:
        // at stacked widths the question defers on BOTH family
        // pages (146s needed vs the 141s Settings span), behaviour
        // the reviewer accepted as consistent with the approved
        // vertical-fit formula.
        TourFixture(1);
        g_WasInFamily = false;
        winW = stackW; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        Check(!g_Dlg.active && g_XRoadPending, "T9 stacked: through the gate, the stacked question defers on Settings as well (146s needed vs the 141s span) - accepted behaviour (diff review)");
        Check(PawnCrossroadsSpeakAs(XSHOW_QUESTION, "crossroads_tour", 1000), "T9 stacked: setup - the question is spoken through its own seam for the DRAW-GEOMETRY pins only (not a live presentation)");
        DrawOnce();
        Check(g_ChipCount == 2 && fabsf(g_Chips[0].y0 - g_Chips[1].y0) > 20.0f, "T9 stacked: the chips draw STACKED - two chip rows standing in g_Chips, the second one chip height + gap below the first");
        float fitW2 = g_BubShown[2] - g_BubShown[0];
        Check(fitW2 >= stackWidest + 24.0f - 0.6f && fitW2 <= stackSpan + 0.6f, "T9 stacked: the fitted width is at least the widest pill + 24s and at most the span");
        Check(ClickChip(8), "T9 stacked: both chips remain clickable at their stacked rects (chip 8 answers)");
        Tick(1100);
        Check(strcmp(DlgId(), "crossroads_stay") == 0, "T9 stacked: the stacked chip's answer lands");
        DismissViaClicks();
        // stacked on Graphics: NOT drawn at all, the question stays owed
        TourFixture(1);
        g_WasInFamily = false;
        winW = stackW; winH = 700;
        ui = UI_GRAPHICS; Tick(1000); Tick(1100);
        Check(!g_Dlg.active && g_XRoadPending, "T9 stacked Graphics: the stacked presentation is NOT drawn on Graphics (98s needed vs the 77s span) - the question remains OWED, never spoken");
        DrawOnce();
        Check(!g_BubShownValid && g_ChipCount == 0, "T9 stacked Graphics: no bubble, no chips are drawn");
        winW = 1920; // widen until the chips fit unstacked and the height fits
        Tick(1200);
        Check(strcmp(DlgId(), "crossroads_tour") == 0, "T9 stacked Graphics: widened to unstacked, the question presents");
        DrawOnce();
        Check(g_ChipCount == 2 && fabsf(g_Chips[0].y0 - g_Chips[1].y0) < 1.0f
              && g_Chips[0].x0 >= g_BubShown[0] && g_Chips[1].x1 <= g_BubShown[2] && g_Chips[0].y0 >= g_BubShown[1] && g_Chips[0].y1 <= g_BubShown[3],
              "T9 stacked Graphics: unstacked, both chip rects stand inside the drawn bubble rect without overlap");
        PawnDialogueStop(); PawnCrossroadsStopPresentation();
        winW = 700; winH = 700; g_WasInFamily = false;
    }
    {
        // vertical deferral is not consumption; a family reaction
        // at a viable-but-unfit size is discarded, budget spent
        // a four-line wrap on Graphics (82s > 77s) via the predicate
        // at a width where the floor passes but the height cannot
        bool foundVert = false;
        for (int w = 300; w <= 700 && !foundVert; w += 4) {
            winW = w; winH = 700;
            PawnLayout L = ComputePawnLayoutFamily(w, 700, 1);
            string o[4]; int nl = PawnWrapText(PawnLineText("guide_his_rows"), L.bubTextW, 700, o);
            if (nl >= 4 && (L.bubX1 - L.bubX0) >= 140.0f && !PawnFamilyPresentationFits(UI_GRAPHICS, "guide_his_rows", PCHIPS_NONE)) foundVert = true;
        }
        Check(foundVert, "T9 vertical: a chipless line whose wrap exceeds Graphics' 77s span is refused by the fit predicate (deferral, not consumption - its pending state is the caller's, untouched)");
        winW = 700; winH = 700;
        // the reaction at a viable-but-unfit size (horizontal)
        Stage3Fixture();
        winW = 200; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        PawnNoteSettingsFocus(UI_SETTINGS, 5); PawnNoteSettingsFocus(UI_SETTINGS, 6);
        Check(!g_FamReact.active && !g_Dlg.active && g_FamilyAmbientVisit[AMBF_OFF] == g_FamilyVisit,
              "T9 reaction unfit: the off-switch reaction at a [72s,140s) span is NOT spoken - and its budget is CONSUMED (no re-offer on later ticks)");
        Tick(1100); Tick(1200);
        Check(!g_FamReact.active && !g_Dlg.active, "T9 reaction unfit: later ticks do not resurrect the discarded reaction");
        winW = 700; winH = 700;
        // guide restoration at an unfit size stays suspended
        GuideFixture(6);
        winW = 700; winH = 700;
        ui = UI_GRAPHICS;
        PawnNoteSettingsFocus(UI_GRAPHICS, 1); Tick(1000);
        Check(strcmp(DlgId(), "guide_shadows") == 0, "T9 restoration: setup - chapter 6 is up on Graphics");
        TickRange(1000, 9000, 200);
        Check(g_Dlg.complete, "T9 restoration: the line finishes delivering");
        ui = UI_SETTINGS; Tick(9200); // hop inside the family: the finished show suspends
        Check(!g_Dlg.active && g_GuideSuspended, "T9 restoration: the hop suspends the finished show");
        winW = 310; // Graphics at this width: guide_shadows wraps to four lines, past the 77s span
        ui = UI_GRAPHICS; Tick(9400); Tick(9500);
        Check(!g_Dlg.active && g_GuideSuspended, "T9 restoration: at a vertically unfit size the restoration is REFUSED - no bubble stands, the show stays suspended, its state intact");
        winW = 700;
        Tick(9600);
        Check(g_Dlg.active && g_Dlg.complete && strcmp(DlgId(), "guide_shadows") == 0, "T9 restoration: resized to a fitting size, the finished bubble restores and its dismissal processes normally");
        DismissViaClicks(); Tick(9800);
        settingsSel = 0; // (no-op anchor for the next block)
        winW = 700; winH = 700;
    }
    {
        // §6.4.8: a refused dismissal restoration stays pending -
        // and (§6.4.8 v7) the pending restoration reserves the stage
        GuideFixture(6);
        winW = 700; winH = 700;
        ui = UI_GRAPHICS;
        PawnNoteSettingsFocus(UI_GRAPHICS, 1); Tick(1000);
        Check(strcmp(DlgId(), "guide_shadows") == 0, "T9 pending: setup - chapter 6 is up");
        PawnNoteGuideChanged(UI_GRAPHICS, 2); // a Scene shadows change (row 2) latches the chapter - §T4's second-row pin rides here
        Check(g_GuideChLatched[6], "T9 pending: the latch stands from a Scene shadows (row 2) change");
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); } // the advance's save will fail
        winW = 310; // and the finished bubble no longer fits Graphics vertically
        DismissViaClicks(); Tick(1200); Tick(1300);
        Check(g_GuidePendingRestore && !g_Dlg.active && PawnGuideCursor() == 6,
              "T9 pending (6.4.8): the refused dismissal arms the pending restoration - no bubble stands, the cursor has NOT advanced, the show is not lost");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        Tick(1400); Tick(1500);
        Check(!g_Dlg.active && PawnGuideCursor() == 6, "T9 pending (6.4.8): the chapter is NOT re-presented fresh while the restoration pends (no typewriter re-delivery)");
        // the stage is reserved: a reaction whose own line WOULD
        // fit this layout is refused - on EITHER page. (The pin is
        // driven at the PRESENTER, PawnFamilyReactionPresent: it is
        // the unit the brief's teeth name - "a build without the
        // presenter refusal speaks react_rich into the stage the
        // predicate reads as free". The observation notes all stand
        // down while the guide runs, so no note can reach it here;
        // budget consumption lives in the notes and is pinned by
        // the reaction-unfit chapter above.)
        Check(PawnFamilyPresentationFits(UI_GRAPHICS, "react_rich", PCHIPS_NONE), "T9 pending (6.4.8 v7): setup - react_rich's own line WOULD fit the current Graphics layout");
        PawnFamilyReactionPresent("react_rich", UI_GRAPHICS, 1500);
        Check(!g_FamReact.active && !g_Dlg.active, "T9 pending (6.4.8 v7): while the restoration pends, the fitting reaction is REFUSED at the presenter - unspoken, the stage stays reserved");
        PawnFamilyReactionPresent("react_reset", UI_SETTINGS, 1500);
        Check(!g_FamReact.active && !g_Dlg.active, "T9 pending (6.4.8 v7): the refusal is page-blind - a Settings-home reaction is refused the same way");
        ui = UI_GRAPHICS;
        winW = 700; // a fitting layout returns
        Tick(1600);
        Check(g_Dlg.active && g_Dlg.complete && strcmp(DlgId(), "guide_shadows") == 0,
              "T9 pending (6.4.8 v7): on resize the FINISHED bubble restores BEFORE any other family presentation (full text, no typewriter)");
        DismissViaClicks(); Tick(1800);
        Check(PawnGuideCursor() == 7, "T9 pending (6.4.8): the restored bubble's dismissal RETRIES the failed transaction - the chapter advances");
        winW = 700; winH = 700;
    }
    {
        // §6.4.8, chapter 9's marker shape: marker save fails at an
        // unfit size -> pending; resize -> finished bubble; dismissal retries
        GuideFixture(9);
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 6); Tick(1000);
        Check(strcmp(DlgId(), "guide_offswitch") == 0, "T9 pending ch9: setup - the last chapter is up");
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); }
        winW = 200; // Settings span 95s: below the floor for the finished bubble
        DismissViaClicks(); Tick(1200); Tick(1300);
        Check(g_GuidePendingRestore && !g_Dlg.active && !(g_Pawn.guide & PAWN_GUIDE_FLAG_DONE),
              "T9 pending ch9 (6.4.8): the refused marker reshow pends - no bubble, no marker, the show is not lost");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        winW = 700;
        Tick(1400);
        Check(g_Dlg.active && g_Dlg.complete && strcmp(DlgId(), "guide_offswitch") == 0, "T9 pending ch9 (6.4.8): resized, the finished chapter-9 bubble restores");
        DismissAndAdvance(1600);
        Check(strcmp(DlgId(), "guide_done") == 0, "T9 pending ch9 (6.4.8): its dismissal retries the marker transaction - guide_done follows");
        PawnDialogueStop();
        winW = 700; winH = 700;
    }

    {
        // fix round (diff review P2): a suspended crossroads show
        // resumes only through the fit gate - a resize during the
        // suspension can make its presentation unfit at home
        TourFixture(1);
        g_Pawn.guide = (3 << PAWN_GUIDE_OFFER_SHIFT); SaveSettings(); // offer resolved, guide not started (the T11 fixture shape)
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        Check(strcmp(DlgId(), "crossroads_tour") == 0, "T9 xroad resume: setup - the question is up on Settings");
        ui = UI_GRAPHICS; Tick(1200); // the hop suspends it
        Check(!g_Dlg.active && g_XRoadSuspended, "T9 xroad resume: the hop to Graphics suspends the question");
        winW = 200; // home again, but the question no longer fits there
        Check(!PawnFamilyPresentationFits(UI_SETTINGS, "crossroads_tour", PCHIPS_CROSSROADS), "T9 xroad resume: setup - at 200 wide the question (with its chips) does not fit Settings");
        ui = UI_SETTINGS; Tick(1400); Tick(1600);
        Check(!g_Dlg.active && g_XRoadSuspended, "T9 xroad resume: at an unfit size the resume is REFUSED - no bubble stands, the show stays suspended");
        winW = 700; Tick(1800);
        Check(strcmp(DlgId(), "crossroads_tour") == 0, "T9 xroad resume: at a fitting size the question resumes");
        PawnDialogueStop(); PawnCrossroadsStopPresentation();
        winW = 700; winH = 700;
    }
    {
        // §6.4.8 fix round (diff review P2): the pending
        // restoration's reservation binds the OTHER family
        // services - the crossroads service runs AHEAD of the
        // guide service where the retry lives, and the dismissal
        // seam has already cleared the guide's show, so the stage
        // reads free. The review's case: an acknowledgement owed
        // on Graphics while a restoration pends on Settings.
        GuideFixture(9);
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 6); Tick(1000);
        Check(strcmp(DlgId(), "guide_offswitch") == 0, "T9 pending svc: setup - the last chapter is up");
        { std::error_code ec; fs::create_directory("settings.txt.tmp", ec); }
        winW = 200; // the finished bubble no longer fits
        DismissViaClicks(); Tick(1200); Tick(1300);
        Check(g_GuidePendingRestore && !g_Dlg.active && g_GuideShow == GSHOW_NONE,
              "T9 pending svc: setup - the dismissal restoration pends on Settings, and the guide's show is cleared (the stage reads free)");
        { std::error_code ec; fs::remove_all("settings.txt.tmp", ec); }
        g_XRoadHome = UI_GRAPHICS; g_XRoadToGuideOwed = true; // an acknowledgement owed on the OTHER page
        winW = 700; // a layout where the acknowledgement itself fits
        ui = UI_GRAPHICS; Tick(1400); Tick(1500);
        Check(!g_Dlg.active && g_XRoadToGuideOwed,
              "T9 pending svc: the owed crossroads acknowledgement is REFUSED while the restoration pends - unspoken, still owed (the crossroads service runs first, so only the reservation stops it)");
        g_TutEndedOwed = true;
        ui = UI_SETTINGS; Tick(1600);
        Check(g_Dlg.active && g_Dlg.complete && strcmp(DlgId(), "guide_offswitch") == 0 && g_TutEndedOwed && g_XRoadToGuideOwed,
              "T9 pending svc: back on Settings the restoration restores BEFORE any other family presentation - tut_ended refused in service order, the acknowledgement still owed");
        DismissAndAdvance(1800);
        Check(strcmp(DlgId(), "guide_done") == 0 && g_XRoadToGuideOwed, "T9 pending svc: the restored bubble's dismissal retries the marker - guide_done follows, the acknowledgement never jumped the queue");
        PawnDialogueStop(); PawnCrossroadsStopPresentation();
        winW = 700; winH = 700;
    }
    {
        // §6.4.8 fix round, same-page shape: the restoration and
        // the owed acknowledgement share a home page - the
        // restoration still restores first, the acknowledgement
        // presents only once the stage is truly free
        GuideFixture(6);
        winW = 700; winH = 700;
        ui = UI_GRAPHICS;
        PawnGuideArmPendingRestore(GSHOW_CHAPTER, "guide_shadows", 6);
        g_XRoadHome = UI_GRAPHICS; g_XRoadToGuideOwed = true;
        Tick(1000);
        Check(g_Dlg.active && g_Dlg.complete && strcmp(DlgId(), "guide_shadows") == 0 && g_XRoadToGuideOwed,
              "T9 pending svc (same page): the pending restoration restores FIRST - the owed acknowledgement waits, unspoken");
        DismissViaClicks(); Tick(1200); Tick(1300);
        Check(strcmp(DlgId(), "crossroads_to_guide") == 0,
              "T9 pending svc (same page): with the restoration's dismissal processed, the owed acknowledgement presents");
        DismissViaClicks(); PawnCrossroadsStopPresentation();
        winW = 700; winH = 700;
    }

    {
        // fix round (diff review P2): joke_complaints is consumed
        // only when it FITS - at an unfit size its flag stays
        // clear, the completion does not run, and the dismissal
        // of guide_done stays pending until a fitting layout
        GuideFixture(9);
        winW = 700; winH = 700;
        ui = UI_SETTINGS;
        PawnNoteSettingsFocus(UI_SETTINGS, 6); Tick(1000);
        Check(strcmp(DlgId(), "guide_offswitch") == 0, "T9 done-joke unfit: setup - the last chapter is up");
        DismissAndAdvance(1200);
        Check(strcmp(DlgId(), "guide_done") == 0, "T9 done-joke unfit: setup - guide_done is up");
        winW = 200; // Settings span 95s: below the floor for a chipless line (the T9 floor band)
        Check(PawnFamilyLayoutViable(200, 700, 0) && !PawnFamilyPresentationFits(UI_SETTINGS, "joke_complaints", PCHIPS_NONE),
              "T9 done-joke unfit: setup - 200x700 Settings is viable but joke_complaints does not fit it");
        DismissViaClicks(); Tick(1400); Tick(1600);
        Check(!(g_Pawn.guide & PAWN_GUIDE_FLAG_JOKE_COMPLAINTS) && (g_Pawn.guide & PAWN_GUIDE_FLAG_DONE) && PawnGuideState() == 1 && !g_Dlg.active,
              "T9 done-joke unfit: at an unfit size the joke is NOT consumed - its flag stays clear, the completion does not run, FLAG_DONE stands and the guide still stands In progress");
        winW = 700; Tick(1800);
        Check(g_Dlg.active && g_Dlg.complete && strcmp(DlgId(), "guide_done") == 0,
              "T9 done-joke unfit: at a fitting size guide_done is restored finished (the cascade's retry), its dismissal to retry the joke");
        DismissAndAdvance(2000);
        Check(strcmp(DlgId(), "joke_complaints") == 0 && (g_Pawn.guide & PAWN_GUIDE_FLAG_JOKE_COMPLAINTS),
              "T9 done-joke unfit: the restored bubble's dismissal presents the joke, its flag set at presentation");
        DismissAndAdvance(2200);
        winW = 700; winH = 700;
    }

    // ---------- §T11: tut_ended presents (G1/B7 + section 5.4) ----------
    {
        // the presence-gap path: no guide presentation active, the
        // guide offer already resolved
        TourFixture(1);
        g_Pawn.guide = (3 << PAWN_GUIDE_OFFER_SHIFT); SaveSettings(); // offer suppressed (resolved), guide not started
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        Check(strcmp(DlgId(), "crossroads_tour") == 0, "T11: setup - the crossroads asks first on this entry");
        DismissViaClicks(); Tick(1100); // decline-for-visit: the stage is free, no guide presentation active
        g_TourRowEndArmed = true;
        PawnSettingsRowActivate(8); // End tour from its row
        Check(g_Pawn.tour == 3 && g_TutEndedOwed, "T11: ending the tour from its row owes tut_ended");
        Tick(1200);
        Check(strcmp(DlgId(), "tut_ended") == 0, "T11: tut_ended actually APPEARS on Settings (the presence-gap path of 5.4.1)");
        DismissViaClicks();
        // a busy stage delays it only within the visit
        TourFixture(1);
        g_Pawn.guide = (3 << PAWN_GUIDE_OFFER_SHIFT); SaveSettings();
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000); // the crossroads question owns the stage
        g_TourRowEndArmed = true;
        PawnSettingsRowActivate(8);
        Tick(1100);
        Check(g_TutEndedOwed && strcmp(DlgId(), "crossroads_tour") == 0, "T11: a busy stage delays tut_ended - the question still owns the stage");
        DismissViaClicks(); Tick(1200); Tick(1300);
        Check(strcmp(DlgId(), "tut_ended") == 0, "T11: when the stage frees, tut_ended presents in the SAME visit");
        DismissViaClicks();
        // leaving the family unpresented drops it for good
        TourFixture(1);
        g_Pawn.guide = (3 << PAWN_GUIDE_OFFER_SHIFT); SaveSettings();
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        g_TourRowEndArmed = true;
        PawnSettingsRowActivate(8);
        ui = UI_MENU; menuPage = MenuPage::Main; Tick(1100); // family exit, unpresented
        Check(!g_TutEndedOwed, "T11: leaving the family unpresented drops tut_ended");
        ui = UI_SETTINGS; Tick(1200);
        Check(strcmp(DlgId(), "tut_ended") != 0, "T11: it never appears on a later visit");
        PawnDialogueStop(); PawnCrossroadsStopPresentation();
        // switch-off while owed clears it
        TourFixture(1);
        g_Pawn.guide = (3 << PAWN_GUIDE_OFFER_SHIFT); SaveSettings();
        g_WasInFamily = false;
        winW = 700; winH = 700;
        ui = UI_SETTINGS; Tick(1000);
        DismissViaClicks(); Tick(1050);
        g_TourRowEndArmed = true;
        PawnSettingsRowActivate(8);
        Check(g_TutEndedOwed, "T11: setup - tut_ended is owed");
        PawnSettingsRowAdjust(6, -1); // switch him off: silence clears the owed line
        Check(!g_TutEndedOwed, "T11: switch-off while owed clears tut_ended");
        PawnSettingsRowAdjust(6, 1);
        Tick(1100);
        Check(strcmp(DlgId(), "tut_ended") != 0, "T11: and it does not present after he returns");
        winW = 700; winH = 700;
    }


    printf("----\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures;
}
