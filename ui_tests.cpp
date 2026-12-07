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

    // ---- full-game Arabic, Step 1: the UI string table ----
    {
        // every ID returns a non-empty payload in both languages
        int emptyEn = 0, emptyAr = 0;
        for (int id = 0; id < UIS_COUNT; id++) {
            if (!UiStringIn((UiStrId)id, 0)[0]) emptyEn++;
            if (!UiStringIn((UiStrId)id, 1)[0]) emptyAr++;
        }
        Check(emptyEn == 0, "uistr: every ID has a non-empty English payload");
        Check(emptyAr == 0, "uistr: every ID has a non-empty Arabic payload");
        Check(string(UiStringIn(UIS_COUNT, 0)) == "" && string(UiStringIn((UiStrId)-1, 1)) == "", "uistr: out-of-range IDs return empty");

        // every Arabic payload shapes through the one pipeline
        // without error, and differs from English except the
        // deliberate proper-name / notation keeps
        const UiStrId keeps[] = {UIS_VAL_CLASSIC, UIS_LBL_HDR_MSAA, UIS_LBL_FXAA, UIS_MNT_CLASSIC_RICH, UIS_HUD_TAB};
        auto isKeep = [&](UiStrId id) { for (UiStrId k : keeps) if (k == id) return true; return false; };
        int shapeBad = 0, sameBad = 0;
        for (int id = 0; id < UIS_COUNT; id++) {
            string ar = UiStringIn((UiStrId)id, 1);
            string shaped = PawnShapeVisualShared(ar);
            if (shaped.empty()) shapeBad++;
            bool same = shaped == string(UiStringIn((UiStrId)id, 0));
            if (same != isKeep((UiStrId)id)) sameBad++;
        }
        Check(shapeBad == 0, "uistr: every Arabic payload shapes without error");
        Check(sameBad == 0, "uistr: Arabic differs from English except the deliberate keeps");

        // the accessor reads the one committed language (the
        // Pawn's persisted selector - no second language state)
        PawnStateRef() = PawnState();
        Check(UiCommittedLang() == 0 && string(UiString(UIS_MENU_NEW_GAME)) == "New Game", "uistr: unset language commits to English");
        PawnStateRef().lang = 0;
        Check(UiCommittedLang() == 0 && string(UiString(UIS_MENU_NEW_GAME)) == "New Game", "uistr: lang 0 fetches English");
        PawnStateRef().lang = 1;
        Check(UiCommittedLang() == 1 && string(UiString(UIS_MENU_NEW_GAME)) == "لعبة جديدة", "uistr: lang 1 fetches Arabic");
        Check(RowVisual("لعبة جديدة") != "لعبة جديدة", "uistr: rows shape under Arabic");
        PawnStateRef().lang = 0;
        Check(RowVisual("لعبة جديدة") == "لعبة جديدة", "uistr: rows pass through untouched under English");

        // composed rows: English byte-identical to the literals
        // the refactor replaced; Arabic composed from the frozen
        // fragments
        settings.uianim = true; settings.shadows = 1;
        Check(SettingsRowLabel(5) == "UI animations: On", "uistr: Settings row 5 composes in English");
        Check(SettingsRowLabel(11) == "Back", "uistr: Settings Back in English");
        menuPage = MenuPage::Main;
        Check(MenuRowLabel(1) == "New Game" && MenuRowLabel(6) == "Quit", "uistr: Main rows in English");
        menuPage = MenuPage::NewGame;
        aiLevel = 2; playAsBlack = true;
        Check(MenuRowLabel(2) == "Difficulty: Hard", "uistr: New Game difficulty in English");
        Check(MenuRowLabel(3) == "Play as: Black", "uistr: New Game colour in English");
        Check(PauseRowLabel(0) == "Resume" && PauseRowLabel(4) == "Restart game", "uistr: pause rows in English");
        Check(GraphicsRowLabel(1) == "Piece shadows: Blob", "uistr: Graphics shadows in English");
        PawnStateRef().lang = 1;
        Check(SettingsRowLabel(5) == "حركات الواجهة: مفعّلة", "uistr: Settings row 5 composes in Arabic");
        menuPage = MenuPage::Main;
        Check(MenuRowLabel(1) == "لعبة جديدة", "uistr: Main rows in Arabic");
        menuPage = MenuPage::NewGame;
        Check(MenuRowLabel(2) == "الصعوبة: صعب", "uistr: New Game difficulty in Arabic");
        Check(MenuRowLabel(3) == "اللعب بـ: الأسود", "uistr: New Game colour in Arabic");
        Check(PauseRowLabel(4) == "إعادة اللعبة", "uistr: pause rows in Arabic");
        Check(GraphicsRowLabel(1) == "ظلال القطع: بقعة", "uistr: Graphics shadows in Arabic");
        Check(PawnSettingsRowLabel(10) == "اللغة: العربية", "uistr: the language row composes in Arabic at lang 1");
        PawnStateRef() = PawnState();

        // frozen payload spot-checks across the data blocks
        Check(string(UiStringIn(UIS_MENU_SUBTITLE, 1)) == "لعبة شطرنج", "uistr: subtitle payload");
        Check(string(UiStringIn(UIS_CARD_RICH_LINE1, 1)) == "ضوء مُصيَّر وظلال ناعمة،", "uistr: Rich card payload");
        Check(string(UiStringIn(UIS_FMT_TRACK, 0)) == "TRACK %d/%d" && string(UiStringIn(UIS_FMT_TRACK, 1)) == "المقطع %d/%d", "uistr: track caption payload");
        Check(string(UiStringIn(UIS_D_SET_LANGUAGE, 1)) == "لغة اللعبة كلها: القوائم والأزرار والمرشد. عند تغييرها يقول المرشد جملة أولًا، ثم يتبدّل كل شيء بمجرد أن ينتهي.", "uistr: D-SET language payload (new census text)");
        Check(string(UiStringIn(UIS_HUD_YOU, 1)) == "أنت", "uistr: HUD payload");
        Check(string(UiStringIn(UIS_ST_03_W, 1)) == "دور الأبيض - كش!", "uistr: status payload");
        Check(string(UiStringIn(UIS_CTL_R7, 1)) == "استسلم (اضغط مرتين)", "uistr: controls payload");
        Check(string(UiStringIn(UIS_CHIP_LATER, 1)) == "لاحقًا", "uistr: chip payload");
        Check(string(UiStringIn(UIS_METER_VISUAL, 1)) == "التأثير البصري", "uistr: meter payload");
        Check(string(UiStringIn(UIS_POST_38, 1)) == "الجولة متوقفة - الدليل الجاري لم يتولَّها؛ عندما يتوقف ابدأ دليلًا من صفه الخاص - وإن كان سؤاله ما زال بلا إجابة فأجب أولًا", "uistr: POST-38 payload");
        Check(string(UiStringIn(UIS_RES_B07, 1)) == "تعذّر حفظ الدقة - تم التراجع.", "uistr: resolution payload");
        Check(string(UiStringIn(UIS_GO_S5, 1)) == "نتيجة نهائية مستوردة من PGN", "uistr: game-over payload");
        Check(string(UiStringIn(UIS_VAL_NO_CLOCK, 1)) == "بدون ساعة", "uistr: no-clock payload");
        Check(string(UiStringIn(UIS_MENU_FOOTER_HINT, 1)) == "الأسهم + Enter، أو الفأرة - M: تشغيل/إيقاف الموسيقى", "uistr: footer hint payload");
    }

    // ---- full-game Arabic, Step 1 fix round: the localized
    // compositions are std::string-built (a fixed buffer limits
    // UTF-8 bytes, not glyph width). Assert the FULL composed
    // text in both languages for every state the byte audit
    // covered - untruncated, and English unchanged. ----
    {
        int keepResw = settings.resw, keepResh = settings.resh;
        int keepMsaa = settings.hdrmsaa, keepAniso = settings.aniso;

        // resolution, no transaction open: the plain states,
        // asserted on the actual returned row string
        settings.resw = 0; settings.resh = 0;
        PawnStateRef().lang = 0;
        Check(GraphicsRowLabel(8) == "Resolution: Native", "uifix: resolution Native row in English");
        settings.resw = 1920; settings.resh = 1080;
        Check(GraphicsRowLabel(8) == "Resolution: 1920x1080", "uifix: resolution numeric row in English");
        PawnStateRef().lang = 1;
        Check(GraphicsRowLabel(8) == "الدقة: 1920x1080", "uifix: resolution numeric row in Arabic");
        settings.resw = 0; settings.resh = 0;
        Check(GraphicsRowLabel(8) == "الدقة: الأصلية", "uifix: resolution Native row in Arabic");

        // resolution transaction states: a confirmation cannot
        // open headless (the transaction state is main.cpp's and
        // opens only on a real display change), so assert the
        // exact value composition GraphicsRowLabel(8) returns
        // while one is open, prefixed exactly as the row prefixes
        // it - Native + checking / confirming, numeric + both
        auto resRow = [](int pw, int ph, int phase) {
            return string(UiString(UIS_LBL_RESOLUTION)) + ": " + ResConfirmValueText(pw, ph, phase);
        };
        PawnStateRef().lang = 0;
        Check(resRow(0, 0, 1) == "Resolution: Native (checking...)", "uifix: res Native+checking in English");
        Check(resRow(0, 0, 2) == "Resolution: Native (confirming...)", "uifix: res Native+confirming in English");
        Check(resRow(1920, 1080, 1) == "Resolution: 1920x1080 (checking...)", "uifix: res numeric+checking in English");
        Check(resRow(1920, 1080, 2) == "Resolution: 1920x1080 (confirming...)", "uifix: res numeric+confirming in English");
        PawnStateRef().lang = 1;
        Check(resRow(0, 0, 1) == "الدقة: الأصلية (جارٍ التحقق...)", "uifix: res Native+checking in Arabic, untruncated");
        Check(resRow(0, 0, 2) == "الدقة: الأصلية (جارٍ التأكيد...)", "uifix: res Native+confirming in Arabic, untruncated");
        Check(resRow(1920, 1080, 1) == "الدقة: 1920x1080 (جارٍ التحقق...)", "uifix: res numeric+checking in Arabic, untruncated");
        Check(resRow(1920, 1080, 2) == "الدقة: 1920x1080 (جارٍ التأكيد...)", "uifix: res numeric+confirming in Arabic, untruncated");

        // HDR MSAA: the active-count composition (the exact
        // helper row 14 appends) in full, both languages; and
        // the row-level inactive state - the only qualifier
        // state reachable without a live post pipeline
        PawnStateRef().lang = 0;
        Check(UiFormatInt(UIS_FMT_MSAA_ACTIVE, 2) == "(2x active)", "uifix: MSAA active qualifier in English");
        PawnStateRef().lang = 1;
        Check(UiFormatInt(UIS_FMT_MSAA_ACTIVE, 2) == "(المفعّل 2x)", "uifix: MSAA active qualifier in Arabic, untruncated");
        settings.hdrmsaa = 4;
        Check(GraphicsRowLabel(14) == "HDR MSAA: 4x (غير نشط)", "uifix: MSAA inactive row in Arabic");
        PawnStateRef().lang = 0;
        Check(GraphicsRowLabel(14) == "HDR MSAA: 4x (inactive)", "uifix: MSAA inactive row in English");
        // the unavailable state needs a live post pipeline
        // (fallback latches only inside PostInit), so pin its
        // full text through the row's exact pieces instead
        PawnStateRef().lang = 1;
        Check(string(UiString(UIS_LBL_HDR_MSAA)) + ": 4x " + UiString(UIS_SUFFIX_UNAVAILABLE_M) == "HDR MSAA: 4x (غير متاح)", "uifix: MSAA unavailable row text in Arabic, untruncated");
        PawnStateRef().lang = 0;
        Check(string(UiString(UIS_LBL_HDR_MSAA)) + ": 4x " + UiString(UIS_SUFFIX_UNAVAILABLE_M) == "HDR MSAA: 4x (unavailable)", "uifix: MSAA unavailable row text in English");

        // Aniso: the reduced-maximum composition (the exact
        // helper row 16 appends) in full, both languages; the
        // row itself is asserted in whichever state this
        // machine's GL capability latches (support and the
        // effective cap are read once per process, so the
        // unsupported and reduced-maximum rows cannot both be
        // driven in one run) - and the reduced-maximum row's
        // full text is ALSO pinned literally through the row's
        // exact pieces, so every state's text is covered
        Check(UiFormatInt(UIS_FMT_ANISO_MAX, 4) == "(max 4x)", "uifix: aniso max qualifier in English");
        PawnStateRef().lang = 1;
        Check(UiFormatInt(UIS_FMT_ANISO_MAX, 4) == "(الحد الأقصى 4x)", "uifix: aniso max qualifier in Arabic, untruncated");
        Check(string(UiString(UIS_LBL_ANISO)) + ": 16x " + UiFormatInt(UIS_FMT_ANISO_MAX, 4) == "التصفية متباينة الخواص: 16x (الحد الأقصى 4x)", "uifix: aniso reduced-max row text in Arabic, untruncated");
        PawnStateRef().lang = 0;
        Check(string(UiString(UIS_LBL_ANISO)) + ": 16x " + UiFormatInt(UIS_FMT_ANISO_MAX, 4) == "Aniso filtering: 16x (max 4x)", "uifix: aniso reduced-max row text in English");
        settings.aniso = 16;
        PawnStateRef().lang = 1;
        string anisoRowAr = GraphicsRowLabel(16);
        PawnStateRef().lang = 0;
        string anisoRowEn = GraphicsRowLabel(16);
        if (!AnisoSupported()) {
            Check(anisoRowEn == "Aniso filtering: 16x (unavailable)", "uifix: aniso unsupported row in English");
            Check(anisoRowAr == "التصفية متباينة الخواص: 16x (غير متاحة)", "uifix: aniso unsupported row in Arabic, untruncated");
        } else if (AnisoEffective() < 16) {
            Check(anisoRowEn == string("Aniso filtering: 16x ") + UiFormatInt(UIS_FMT_ANISO_MAX, AnisoEffective()), "uifix: aniso reduced-max row in English");
            Check(anisoRowAr == string("التصفية متباينة الخواص: 16x ") + UiFormatInt(UIS_FMT_ANISO_MAX, AnisoEffective()), "uifix: aniso reduced-max row in Arabic, untruncated");
        } else {
            Check(anisoRowEn == "Aniso filtering: 16x", "uifix: aniso full row in English");
            Check(anisoRowAr == "التصفية متباينة الخواص: 16x", "uifix: aniso full row in Arabic");
        }

        settings.resw = keepResw; settings.resh = keepResh;
        settings.hdrmsaa = keepMsaa; settings.aniso = keepAniso;
        PawnStateRef() = PawnState();
    }

    AudioShutdown(); // the game shuts its stream down at exit, and so does this test - returning with a stream still playing races the driver's thread against process teardown (an exit crash on Windows taught this)

    printf("----\n%d checks, %d failed\n", g_checks, g_failures);
    return g_failures;
}
