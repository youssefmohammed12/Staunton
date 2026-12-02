// Staunton - pawn.cpp
// Pawn the Guider: the menu companion. This unit owns his one
// persisted state object, the narrow settings interface main.cpp
// serialises through, the line table, the dialogue/typewriter
// runtime with its blip voice and music ducking, the first-launch
// consent flow, the presence pass, and the one-shot reset.
// Phase 2 adds the tour: the defer question after the opt-in,
// the gated beat sequence, and the ONE presence exception -
// during the tour, and only while its strict gate holds, he
// stands in the corner of the game page. Outside the tour
// nothing here draws or speaks during active play and no new
// duck begins there - an already-active duck may only complete
// its short release (see PawnTick). Every activity gate checks
// consent AND enablement together.
#include "Staunton.h"
#include <cstdio>
#include <cstring>
#include <cmath>

// ----------------------------- tunables -----------------------------
// Named so the owner's ear/eye acceptance pass can move them
// without hunting through logic.
static const int PAWN_TYPE_MS = 26;          // typewriter: ms per character
static const int PAWN_BLIP_EVERY = 3;        // delivery blips: one per this many characters
static const float PAWN_DUCK_DEPTH = 0.575f; // ducked music level, as a fraction of the player's volume
static const int PAWN_DUCK_DOWN_MS = 150;    // envelope: time to reach the depth
static const int PAWN_DUCK_HOLD_MS = 250;    // envelope: hold after delivery ends, before release
static const int PAWN_DUCK_UP_MS = 375;      // envelope: time back to full volume
static const int PAWN_DUCK_RETRY_MS = 100;   // a refused live-volume application is retried no more often than this
static const int PAWN_IDLE_SPEAK_MS = 45000; // menu idle before menu_idle_long is observed (Stage 3: the old per-key 120 s cooldown is replaced outright by the one global 45 s ambient cooldown - PAWN_AMBIENT_COOLDOWN_MS below)
static const int PAWN_DOZE_MS = 20000;       // idle before the silent doze pose
static const int PAWN_POKE_COOLDOWN_MS = 1200;
static const int PAWN_RESET_CONFIRM_MS = 4000; // the Settings reset's quick-confirmation window

// ----------------------------- persisted state -----------------------------
static PawnState g_Pawn;
PawnState& PawnStateRef() { return g_Pawn; }

// The narrow persistence interface: main.cpp's serializer writes
// through PawnSettingsWrite and its loader hands each line to
// PawnSettingsParse; neither touches the fields directly.
bool PawnSettingsParse(const char* line) {
    int v;
    if (sscanf(line, "pawnconsent=%d", &v) == 1) { g_Pawn.consent = v < 0 ? 0 : v > 2 ? 2 : v; return true; }
    if (sscanf(line, "pawnenabled=%d", &v) == 1) { g_Pawn.enabled = v ? 1 : 0; return true; }
    if (sscanf(line, "pawndefer=%d", &v) == 1) { g_Pawn.defer = v ? 1 : 0; return true; }
    if (sscanf(line, "pawnlang=%d", &v) == 1) { g_Pawn.lang = v < -1 ? -1 : v > 0 ? 0 : v; return true; } // only English exists; later locales widen the clamp
    if (sscanf(line, "pawntour=%d", &v) == 1) { g_Pawn.tour = v < 0 ? 0 : v > 3 ? 3 : v; return true; } // four-valued since Phase 3 (3 = Ended)
    if (sscanf(line, "pawnbeat=%d", &v) == 1) { g_Pawn.beat = v < 0 ? 0 : v; return true; }
    if (sscanf(line, "pawnreset=%d", &v) == 1) { g_Pawn.resetArmed = v ? 1 : 0; return true; }
    if (sscanf(line, "pawnguide=%d", &v) == 1) { g_Pawn.guide = v < 0 ? 0 : v; return true; }
    if (sscanf(line, "pawnstats=%d", &v) == 1) { g_Pawn.stats = v < 0 ? 0 : v; return true; }
    return false;
}

int PawnSettingsWrite(FILE* f) {
    return fprintf(f, "pawnconsent=%d\npawnenabled=%d\npawndefer=%d\npawnlang=%d\npawntour=%d\npawnbeat=%d\npawnreset=%d\npawnguide=%d\npawnstats=%d\n",
                   g_Pawn.consent, g_Pawn.enabled, g_Pawn.defer, g_Pawn.lang, g_Pawn.tour, g_Pawn.beat, g_Pawn.resetArmed, g_Pawn.guide, g_Pawn.stats);
}

// Post-parse normalization (ChatGPT's Phase 3 implementation
// caution): the serializer writes pawntour BEFORE pawnbeat, and
// the loader reads the file sequentially, so the legacy
// reclassification cannot happen inside the pawntour line's own
// parse - bit 15 may not have been read yet. Once the whole file
// is in: a pawntour=2 whose beat record carries the natural_ever
// bit is a genuine natural completion; a pawntour=2 without it is
// a pre-split record that proves neither outcome, and loads as
// Ended (3) - the reading that grants nothing unearned.
void PawnSettingsLoaded() {
    if (g_Pawn.tour == 2 && !(g_Pawn.beat & (1 << 15))) g_Pawn.tour = 3;
}

// ----------------------------- the line table -----------------------------
// All of the Pawn's dialogue, keyed by stable IDs. English is the
// first locale; the language scope is his dialogue only. Phase 1
// text stays ASCII-safe (the glyph map is printable ASCII), so the
// library's em dashes are written as the game's own " - ".
enum { MOOD_FLAT = 0, MOOD_SMUG = 1, MOOD_WOUNDED = 2 };
struct PawnLineDef { const char* id; int mood; const char* text; };
static const PawnLineDef kPawnLines[] = {
    { "greet_first",     MOOD_FLAT,    "Oh good, you're awake. I'm Pawn the Guider. Yes, that's my real title. No, I did not choose it." },
    { "greet_language",  MOOD_FLAT,    "One problem: I don't know which language you speak yet. Pick one, and I'll finally be able to introduce myself properly." },
    { "greet_after_pick", MOOD_SMUG,   "There we go. Now I can talk. You have no idea how long I've been standing here in silence. It has been at least four seconds." },
    { "greet_name_joke", MOOD_SMUG,    "Pawn the Guider. It sounds important, doesn't it? I move one square at a time. The title is doing a lot of heavy lifting." },
    { "optin_ask",       MOOD_FLAT,    "So - want me to show you around? I promise I'll be funny. Mostly." },
    { "optin_yes",       MOOD_SMUG,    "Excellent choice. Best decision you've made all day, and the day only just started." },
    { "optin_no",        MOOD_WOUNDED, "Fair enough. I'll be over here. Standing still. It's my entire profession, remember?" },
    { "defer_ask",       MOOD_FLAT,    "I can show you around right now, or whenever you feel like it. The tour waits. I am very good at waiting." },
    { "defer_now",       MOOD_SMUG,    "Excellent. Follow me. Metaphorically. I will be in the corner, pointing at things." },
    { "defer_later",     MOOD_FLAT,    "No rush. When you want the tour, it lives in Settings. I will be here. Standing. Professionally." },
    { "tut_start_game",  MOOD_FLAT,    "Step one: start a game. Press the big obvious button. I would do it myself, but I have no arms. Pawn problems." },
    { "tut_detour_settings", MOOD_FLAT, "Settings first? Fine, rearrange the furniture. The tour waits. It is patient. One of us is." },
    { "tut_detour_graphics", MOOD_SMUG, "Graphics? Polishing the room before your first game. Bold priorities. I approve, sadly." },
    { "tut_detour_controls", MOOD_SMUG, "The controls page? That is literally my job. I explain the buttons. It is the whole job." },
    { "tut_wandered_off", MOOD_FLAT,   "Oh, wandering off? Fine. I'll just wait here. I am excellent at waiting. It is, again, my whole job." },
    { "tut_resume",      MOOD_SMUG,    "Ah, there you are. We were at 'start a game'. You just did it. See? I am a wonderful teacher." },
    { "tut_first_move",  MOOD_FLAT,    "Your move. Pick a piece, pick a square. If it's a bad move, I will pretend I didn't see it. I am very loyal like that." },
    { "tut_mute_accident", MOOD_WOUNDED, "Oops. I pressed something and the music stopped. That was... M, by the way. M for mute. Press it again. Please. The silence is unsettling." },
    { "tut_unmute",      MOOD_SMUG,    "Music's back. See? You fixed my mistake faster than I made it. You're hired as my assistant." },
    { "tut_mute_accident_on", MOOD_WOUNDED, "Who turned that on? ...It was me. I pressed M. In my defence, the silence was showing off. Press M again and mute it back. Quickly, before I start enjoying it." },
    { "tut_remute",      MOOD_SMUG,    "And... quiet. Perfect. You fixed my mistake, I take the credit. That is management." },
    { "tut_scene_key",   MOOD_FLAT,    "Press B and the whole room changes. I have lived in four rooms and I still get lost in all of them." },
    { "tut_scene_done",  MOOD_SMUG,    "A new room! Fresh walls, same pawn. I redecorate by standing still while the world changes. Efficient." },
    { "tut_hint",        MOOD_SMUG,    "Stuck? Press H and I'll whisper a suggestion. Well - the game will. I will take the credit." },
    { "tut_hint_done",   MOOD_SMUG,    "See? The game just said its best idea out loud. I knew it too. I was being polite." },
    { "tut_nudge_move",  MOOD_FLAT,    "No no, I am not the button for that. Move a piece. Any legal move. That is the whole assignment." },
    { "tut_nudge_unmute", MOOD_WOUNDED, "M. The letter M. It brings the music back. I am pointing at it. I have no fingers, but imagine." },
    { "tut_nudge_mute",  MOOD_WOUNDED, "M. The letter M. It brings the quiet back. Press it before I start enjoying this song." },
    { "tut_nudge_scene", MOOD_FLAT,    "B. The letter B. New room, remember? Press it and watch the walls change." },
    { "tut_nudge_hint",  MOOD_SMUG,    "H. The letter H. The game thinks for you, once, for free. Press it." },
    { "tut_promotion",   MOOD_SMUG,    "Your pawn reached the end! That's me, by the way. That's my whole dream. You can turn it into a queen. I would. Queens get to move anywhere. Show-offs." },
    { "tut_check",       MOOD_WOUNDED, "Check! That means the king is in danger. Not my king, obviously. I would never let that happen. I was... elsewhere." },
    { "tut_done",        MOOD_SMUG,    "And that's the tour. From now on, I stay quiet during your games - a professional, see? - but I'll be in the menus if you miss me. You will." },
    { "guide_offer",     MOOD_SMUG,    "You found my page. Everything here changes how the game looks and sounds - including me. Want me to walk you through it?" },
    { "guide_later",     MOOD_FLAT,    "Fine. It starts from my row down there, whenever you want it. I will practise my pointing." },
    { "guide_sound",     MOOD_SMUG,    "Music volume, effects volume. Everything you hear comes through these two. Even me. Especially me." },
    { "guide_camera_scene", MOOD_FLAT, "How fast the camera swings, which room we are in, and what the board wears. The room is my whole world. I have opinions about the wallpaper." },
    { "guide_uianim",    MOOD_SMUG,    "This one makes the menus glide and bounce a little. Turn it off and everything snaps. Efficient. Joyless. Like a knight's sense of humour." },
    { "guide_preset",    MOOD_FLAT,    "The big lever. One choice sets all nine graphics options below it at once. For people who want pretty without the homework." },
    { "guide_quality",   MOOD_WOUNDED, "This decides how pretty I am. Lowest: I am a rumour of a pawn. Highest: you can count my regrets." },
    { "guide_potato",    MOOD_WOUNDED, "Bold. I now have the detail of a potato." },
    { "guide_looks",     MOOD_SMUG,    "Two wardrobes. Classic is my work suit. Rich is the same suit, but the light loves it more." },
    { "guide_shadows",   MOOD_FLAT,    "My shadow is projected. Like my confidence. Ask the developer why - he has a whole story. We do not have that kind of time." },
    { "guide_screen",    MOOD_FLAT,    "Fullscreen, and how big the window is. This is my frame. Too small and I am a portrait. Too big and I am a mural." },
    { "guide_his_rows",  MOOD_WOUNDED, "That one makes me forget everything. The tour, the jokes, you. Especially you. No hard feelings. I will not remember having them." },
    { "guide_offswitch", MOOD_WOUNDED, "And this... is the button that closes me. I am showing it to you because I trust you. That was not a guilt trip. It was a little bit a guilt trip." },
    { "guide_done",      MOOD_SMUG,    "And that is the settings, all of them. You drive, I comment. It has always been the arrangement. Now it is official." },
    { "joke_bubble",     MOOD_WOUNDED, "He spent three hours moving my speech bubble. Three. Hours. I could have learned to fly." },
    { "joke_budget",     MOOD_FLAT,    "I was supposed to have a real voice. Then the developer saw the budget. The budget was zero. So: blips." },
    { "joke_complaints", MOOD_WOUNDED, "The developer made the chess engine smarter than me on purpose. I filed a complaint. He is also the complaints department." },
    { "poke_1",          MOOD_WOUNDED, "Hey. Careful. I am fragile. I am also the guide. Show some respect." },
    { "poke_2",          MOOD_FLAT,    "Again? I am not a button. I am a personality." },
    { "poke_3",          MOOD_SMUG,    "Okay, that's three. I am telling the king about this." },
    { "off_back",        MOOD_SMUG,    "I'm back! Did you miss me? Don't answer that. I already know." },
    { "menu_idle_long",  MOOD_FLAT,    "Take your time. I'm a pawn. Standing still is my entire profession." },
    // Phase 3, Stage 3: the menu reactions, the game-end lines,
    // the change reactions and the developer joke. The wording is
    // the Line Library's, verbatim (the owner's copy approval is
    // his own gate); the potato and off-switch reactions REUSE the
    // guide's chapter lines above (guide_potato / guide_offswitch)
    // rather than duplicating their text here.
    { "menu_settings_fiddle", MOOD_FLAT,    "Stop changing the settings too much, you will crash the game." },
    { "menu_settings_again",  MOOD_WOUNDED, "You again. He is going to catch you messing with the settings, you know." },
    { "menu_music_switch",    MOOD_SMUG,    "We have five songs. You've heard all of them. Twice. I counted." },
    { "menu_music_loop",      MOOD_SMUG,    "This song again. We've been here before. I remember. I remember everything." },
    { "menu_return",          MOOD_SMUG,    "You're back. The board missed you. I kept it warm. Pawns are excellent at sitting on things." },
    { "menu_quit_hover",      MOOD_WOUNDED, "Leaving already? Fine. I'll guard the board. Nothing can get past me. Except, historically, everything." },
    { "end_win",              MOOD_SMUG,    "You won. I take partial credit. I was here the whole time, being supportive. Silently. From the menu." },
    { "end_lose",             MOOD_WOUNDED, "You lost. Shake it off. Even the king falls sometimes. Usually because nobody protected him. Not naming names." },
    { "end_draw",             MOOD_FLAT,    "A draw. Nobody won. Philosophically, that's the most chess outcome possible." },
    { "end_resign_fast",      MOOD_SMUG,    "That was fast. I've seen longer loading screens." },
    { "end_queen_lost",       MOOD_WOUNDED, "You lost your queen. I saw it happen. I said nothing. I am a pawn; intervention is above my rank." },
    { "dev_bugs_chapters",    MOOD_WOUNDED, "Somewhere there is a list of my bugs. It has chapters." },
    { "react_rich",           MOOD_SMUG,    "Oh, we are fancy now. Hold on, let me stand straighter." },
    { "react_reset",          MOOD_WOUNDED, "That one makes me forget everything. The tour, the jokes, you. Especially you. No hard feelings. I will not remember having them." },
};
static const int kPawnLineCount = (int)(sizeof(kPawnLines) / sizeof(kPawnLines[0]));

static const PawnLineDef* PawnFindLine(const char* id) {
    if (!id) return nullptr;
    for (int i = 0; i < kPawnLineCount; i++)
        if (strcmp(kPawnLines[i].id, id) == 0) return &kPawnLines[i];
    return nullptr;
}
const char* PawnLineText(const char* id) {
    const PawnLineDef* d = PawnFindLine(id);
    return d ? d->text : nullptr;
}
int PawnLineCount() { return kPawnLineCount; }
const char* PawnLineIdAt(int i) { return (i >= 0 && i < kPawnLineCount) ? kPawnLines[i].id : nullptr; }

// Character counts and byte offsets go through the one UTF-8
// iterator, so measuring and drawing can never drift apart.
static int PawnCountChars(const char* text) {
    int n = 0;
    const char* p = text;
    while (*p) { NextChar(p); n++; }
    return n;
}
static int PawnByteLenForChars(const char* text, int chars) {
    const char* p = text;
    for (int i = 0; i < chars && *p; i++) NextChar(p);
    return (int)(p - text);
}

// ----------------------------- the blip voice -----------------------------
// Short procedural PCM: a sine with a per-mood pitch contour and
// a fast attack / decay envelope, at the effects pool's format
// (22050 Hz mono 16-bit). Pitch and cadence are tunables for the
// owner's ear (PawnSynthBlip's bases, PAWN_BLIP_EVERY above).
int PawnSynthBlip(int mood, int variant, short* out, int cap) {
    const int rate = 22050;
    float base = mood == MOOD_SMUG ? 640.0f : mood == MOOD_WOUNDED ? 500.0f : 660.0f;
    float sweep = mood == MOOD_SMUG ? 280.0f : mood == MOOD_WOUNDED ? -190.0f : -30.0f;
    int durMs = mood == MOOD_WOUNDED ? 85 : 65;
    int n = rate * durMs / 1000;
    if (!out || cap < n) return 0;
    float jit = 1.0f + ((variant * 37) % 5 - 2) * 0.02f; // deterministic per-blip variation, so a run of blips is not one stamped sound
    double phase = 0;
    for (int i = 0; i < n; i++) {
        float t = (float)i / (float)n;
        double freq = (double)((base + sweep * t) * jit);
        phase += 2.0 * 3.14159265358979 * freq / rate;
        float attack = t < 0.08f ? t / 0.08f : 1.0f;
        float env = attack * powf(1.0f - t, 1.6f);
        float s = (float)(sin(phase) + 0.3 * sin(2.0 * phase)) * env * 0.42f;
        int v = (int)(s * 32767.0f);
        if (v > 32767) v = 32767; else if (v < -32768) v = -32768;
        out[i] = (short)v;
    }
    return n;
}

// The generated-blip submission (audio.cpp's PlaySfxGenerated);
// a variable rather than a direct call so the suite can stand in
// a succeeding or refusing double on platforms where waveOut
// does not exist and the real submission is silence by contract.
static bool (*g_BlipSubmit)(const short*, unsigned long) = PlaySfxGenerated;

// Fire one blip. Returns its audible length in ms, or 0 when
// the submission failed and there was only silence.
static int PawnFireBlip(int mood, int variant) {
    static short buf[4096]; // synth scratch only - audio.cpp copies the samples into the voice's own buffer before returning, so the device never reads this
    int n = PawnSynthBlip(mood, variant, buf, 4096);
    if (n <= 0) return 0;
    if (!g_BlipSubmit(buf, (unsigned long)n)) return 0; // waveOut only; failure is silence
    // round to the nearest millisecond: plain truncation
    // systematically shortened every window (a 65 ms blip became
    // 64 ms), and the duck envelope is timed against this length
    return (n * 1000 + 11025) / 22050;
}

static void PawnDuckNoteBlip(int nowMs, int audibleMs); // ducking section, below: a successfully submitted blip is audible delivery, and delivery is what the duck follows

// ----------------------------- dialogue runtime -----------------------------
// Priorities: a new line may replace an existing one - still
// delivering or completed and lingering - ONLY at strictly
// greater priority. An equal- or lower-priority arrival is
// discarded, never queued (the reaction budget's coalesce rule).
enum { PRIO_IDLE = 10, PRIO_POKE = 30, PRIO_OFFBACK = 50, PRIO_TOUR = 80, PRIO_ONBOARD = 100 }; // the tour sits above every ambient line and below onboarding: it never interrupts a question, and no poke or idle line interrupts it
struct PawnDialogue {
    bool active = false;
    const PawnLineDef* line = nullptr;
    int startMs = 0;
    int totalChars = 0;
    int revealed = 0;
    bool complete = false;
    int priority = 0;
    int blipsFired = 0;
};
static PawnDialogue g_Dlg;
static int g_LastLineEndMs = -100000;
static int g_LastTickMs = 0;

bool PawnSpeaking() { return g_Dlg.active && !g_Dlg.complete; }

static void PawnStopBlips() { StopSfxGenerated(); }

static void PawnDialogueStop() {
    if (g_Dlg.active) PawnStopBlips();
    g_Dlg = PawnDialogue();
}

// Start a line. With UI animations off the text is instant and
// the line gets at most one soft opening blip (no per-character
// burst); when that blip is actually submitted it is audible
// delivery, so it carries a short duck envelope of its own.
// Returns false when the line is missing or an existing line
// outranks it (see the priority rule above).
static bool PawnSpeak(const char* id, int priority, int nowMs) {
    const PawnLineDef* def = PawnFindLine(id);
    if (!def) return false;
    if (g_Dlg.active && priority <= g_Dlg.priority) return false; // delivering or lingering: only a strictly higher priority replaces
    PawnDialogueStop();
    g_Dlg.active = true;
    g_Dlg.line = def;
    g_Dlg.startMs = nowMs;
    g_Dlg.priority = priority;
    g_Dlg.totalChars = PawnCountChars(def->text);
    if (!settings.uianim) {
        g_Dlg.revealed = g_Dlg.totalChars;
        g_Dlg.complete = true;
        g_LastLineEndMs = nowMs;
        int blipMs = PawnFireBlip(def->mood, 0);
        if (blipMs > 0) PawnDuckNoteBlip(nowMs, blipMs); // ducking follows audible delivery - a failed submission stays unducked
    }
    return true;
}

// The two-click rule's first half: complete the line (delivery -
// and with it the duck - ends; the bubble itself may linger).
static void PawnCompleteLine(int nowMs) {
    if (!g_Dlg.active || g_Dlg.complete) return;
    g_Dlg.revealed = g_Dlg.totalChars;
    g_Dlg.complete = true;
    g_LastLineEndMs = nowMs;
    PawnStopBlips();
}

// The two-click rule's second half: dismiss the bubble.
static void PawnDismissLine(int nowMs) {
    if (!g_Dlg.active) return;
    PawnDialogueStop();
    g_LastLineEndMs = nowMs;
}

// Re-present a line whose delivery already COMPLETED as a static,
// finished bubble: full text, no typewriter, no blips, no duck.
// This is not a second delivery - it is the same finished line
// still awaiting its dismissal (the no-repeat rule: a completed
// line is never delivered twice for the same trigger).
static bool PawnReshowCompleted(const char* id, int priority, int nowMs) {
    const PawnLineDef* def = PawnFindLine(id);
    if (!def) return false;
    if (g_Dlg.active && priority <= g_Dlg.priority) return false;
    PawnDialogueStop();
    g_Dlg.active = true;
    g_Dlg.line = def;
    g_Dlg.startMs = nowMs;
    g_Dlg.priority = priority;
    g_Dlg.totalChars = PawnCountChars(def->text);
    g_Dlg.revealed = g_Dlg.totalChars;
    g_Dlg.complete = true;
    return true;
}

// ----------------------------- music ducking -----------------------------
// The envelope state. audio.cpp's MusicVolPacked multiplies the
// player's volume by PawnDuckGain(); the gain moves only here,
// driven by actual delivery (the typewriter running, or the
// instant-delivery opening blip's audible window), never by a
// lingering bubble. settings.musicVol is never written.
static float g_DuckGain = 1.0f;
static float g_DuckPushed = 1.0f; // the last gain the live volume path ACCEPTED
static int g_DuckPrevMs = -1;
static int g_DeliveryEndMs = -1;  // when delivery last ended; -1 while delivering or fully released
static int g_DuckRetryMs = 0;     // a refused application may be retried no sooner than this
static int g_BlipDuckStartMs = 0; // the instant-delivery blip's audible window (start)
static int g_BlipDuckUntilMs = -1; // ... and its end; -1 = no blip window

// The live-volume application the duck pushes through
// (audio.cpp's MusicApplyVolume); a variable so the suite can
// substitute a refusing double and prove the bookkeeping on
// platforms whose volume path cannot refuse.
static bool (*g_DuckApply)() = MusicApplyVolume;

float PawnDuckGain() { return g_DuckGain; }

// A successfully submitted instant-delivery blip opens its
// audible window: for its length, the duck treats the blip as
// delivery and reaches the same depth within the window.
static void PawnDuckNoteBlip(int nowMs, int audibleMs) {
    g_BlipDuckStartMs = nowMs;
    g_BlipDuckUntilMs = nowMs + audibleMs;
}

// Begin the release now (disable / reset / interrupt / menu
// exit): the gain still ramps back smoothly over the up-time.
static void PawnDuckForceRelease(int nowMs) {
    g_BlipDuckUntilMs = -1; // a forced release ends any blip window too: nothing is delivering any more
    if (g_DuckGain < 1.0f) g_DeliveryEndMs = nowMs - PAWN_DUCK_HOLD_MS;
}

// The blip window's gain as a pure function of elapsed time:
// 1 at the window's start, the depth at its end, linear between.
// Because it is computed from the clock rather than accumulated
// tick by tick, any frame cadence - the real ~16-17 ms loop,
// finer, or irregular - lands on the same gain at the same
// moment, and the descent reaches the depth inside the window.
static float PawnBlipDuckGainAt(int elapsedMs, int windowMs) {
    if (windowMs < 1) windowMs = 1;
    if (elapsedMs < 0) elapsedMs = 0;
    if (elapsedMs > windowMs) elapsedMs = windowMs;
    float frac = (float)elapsedMs / (float)windowMs;
    return 1.0f - (1.0f - PAWN_DUCK_DEPTH) * frac;
}

static void PawnDuckService(int nowMs) {
    if (g_DuckPrevMs < 0) { g_DuckPrevMs = nowMs; return; }
    int dt = nowMs - g_DuckPrevMs;
    g_DuckPrevMs = nowMs;
    if (dt < 0) dt = 0; else if (dt > 100) dt = 100; // a stalled tick must not teleport the envelope
    bool typing = g_Dlg.active && !g_Dlg.complete;
    bool blipWindow = g_BlipDuckUntilMs >= 0 && nowMs < g_BlipDuckUntilMs;
    if (g_BlipDuckUntilMs >= 0 && !blipWindow) {
        // the blip window has expired since the last tick: settle
        // the gain to the value the elapsed-time envelope had
        // actually reached at the window's end (the full depth -
        // the function is clamped there), so the release below
        // starts from the reached gain, and date the delivery's
        // end at the window's end, not at this late tick
        if (!typing) {
            float reached = PawnBlipDuckGainAt(nowMs - g_BlipDuckStartMs, g_BlipDuckUntilMs - g_BlipDuckStartMs);
            if (reached < g_DuckGain) g_DuckGain = reached;
            g_DeliveryEndMs = g_BlipDuckUntilMs;
        }
        g_BlipDuckUntilMs = -1; // the window is spent
    }
    bool delivering = typing || blipWindow;
    if (delivering) {
        g_DeliveryEndMs = -1;
        if (blipWindow && !typing) {
            // the blip's own envelope, from elapsed time (see
            // PawnBlipDuckGainAt): the gain follows the clock, so
            // the tick cadence cannot strand the descent partway
            float target = PawnBlipDuckGainAt(nowMs - g_BlipDuckStartMs, g_BlipDuckUntilMs - g_BlipDuckStartMs);
            if (target < g_DuckGain) g_DuckGain = target;
        } else {
            float step = (1.0f - PAWN_DUCK_DEPTH) * (float)dt / (float)PAWN_DUCK_DOWN_MS;
            g_DuckGain -= step;
            if (g_DuckGain < PAWN_DUCK_DEPTH) g_DuckGain = PAWN_DUCK_DEPTH;
        }
    } else if (g_DuckGain < 1.0f) {
        if (g_DeliveryEndMs < 0) g_DeliveryEndMs = nowMs;
        if (nowMs - g_DeliveryEndMs >= PAWN_DUCK_HOLD_MS) {
            float step = (1.0f - PAWN_DUCK_DEPTH) * (float)dt / (float)PAWN_DUCK_UP_MS;
            g_DuckGain += step;
            if (g_DuckGain > 1.0f) g_DuckGain = 1.0f;
        }
    }
    // push only what changed, and record only what the device
    // ACCEPTED: a refusal leaves the pushed gain where it was
    // and schedules a bounded retry instead of hammering the
    // device every frame or believing the gain was applied
    if (g_DuckGain != g_DuckPushed && nowMs >= g_DuckRetryMs) {
        if (g_DuckApply()) g_DuckPushed = g_DuckGain;
        else g_DuckRetryMs = nowMs + PAWN_DUCK_RETRY_MS;
    }
}

// ----------------------------- the reaction engine -----------------------------
// A line record: id, trigger, conditions (checked in the post),
// once/cooldown policy, priority, mood (in the line table), text
// key (the id itself). Events carry a source; Phase 1 sources are
// the player and the system. One line at a time: a reaction that
// cannot speak now is dropped, not queued.
enum PawnTrigger { TRIG_POKE = 1, TRIG_OFF_BACK = 2, TRIG_IDLE_LONG = 3 };
// the event sources (PAWN_SRC_*) are declared in Staunton.h -
// ui.cpp and engine.cpp tag their events with them too
struct PawnReactionDef { int trigger; const char* lineId; int priority; int cooldownMs; bool oncePerVisit; };
static const PawnReactionDef kReactions[] = {
    { TRIG_OFF_BACK,  "off_back",       PRIO_OFFBACK, 0,                    false },
};
static int g_LastReactionMs[4] = { -100000, -100000, -100000, -100000 }; // by trigger
static int g_ReactionVisit[4] = { -1, -1, -1, -1 };                     // visit of last firing (once-per-visit rules)
static int g_LastEventSource = PAWN_SRC_SYSTEM;                          // provenance of the most recent event (Phase 3 consumes)

static bool PawnPostReaction(int trigger, int source, int nowMs, int visit) {
    g_LastEventSource = source;
    const PawnReactionDef* def = nullptr;
    for (size_t i = 0; i < sizeof(kReactions) / sizeof(kReactions[0]); i++)
        if (kReactions[i].trigger == trigger) { def = &kReactions[i]; break; }
    if (!def) return false;
    if (def->oncePerVisit && g_ReactionVisit[trigger] == visit) return false;
    if (def->cooldownMs > 0 && nowMs - g_LastReactionMs[trigger] < def->cooldownMs) return false;
    if (!PawnSpeak(def->lineId, def->priority, nowMs)) return false;
    g_LastReactionMs[trigger] = nowMs;
    g_ReactionVisit[trigger] = visit;
    return true;
}

// ------------------- Stage 3: the ambient budget system -------------------
// Every Stage 3 AMBIENT reaction (the menu reactions and the
// fiddle pair) is governed by ONE system, and the vocabulary is
// exact: an event is OBSERVED when its condition becomes true
// (only while consent is accepted and he is enabled - §2 item 9);
// observing CONSUMES it (its budget is spent, once, at that
// moment, whatever happens next); the consumed events of a tick
// are then PROCESSED in the brief's fixed order - processing
// checks the ONE global 45 s cooldown, and a processing that the
// cooldown permits ADVANCES the global timestamp immediately,
// whether or not any line is then delivered; DELIVERY is
// attempted only into a free stage and is discarded, never
// queued, when the stage is busy, the result owns the visit, or
// the surface cannot hold him. A blocked event is spent, not
// deferred; a permitted-but-undelivered one has still advanced
// the timestamp. The §4 action/focus reactions are NOT ambient:
// they keep their own budgets and never touch this timestamp.
static const int PAWN_AMBIENT_COOLDOWN_MS = 45000; // the one global ambient cooldown (Stage 3 §2 item 1); the idle THRESHOLD below stays 45 s and is a different number that happens to match
static const int PAWN_QUIT_DWELL_MS = 6000;        // the Quit dwell before menu_quit_hover is observed (Stage 3, decision D4)
static const int PAWN_FIDDLE_THRESHOLD = 5;        // value-changing adjustments per family visit that observe the fiddle event (Stage 3, decision D1)
static int g_AmbientLastMs = -1000000;             // when the last ambient processing was permitted (any key); starts long ago
// Per-key visit budgets, consumed at observation: Main-visit keys
// store g_Visit, family-visit keys store g_FamilyVisit.
enum { AMBK_QUIT = 0, AMBK_IDLE = 1, AMBK_LOOP = 2 };
static int g_MainAmbientVisit[3] = { -1, -1, -1 };
enum { AMBF_FIDDLE = 0, AMBF_OFF = 1, AMBF_RESET = 2 };
static int g_FamilyAmbientVisit[3] = { -1, -1, -1 };
// Pending Main observations awaiting the tick's ordered ambient
// processing (latched at the arrival step, or by the music notes).
static bool g_PendReturn = false; // menu_return, latched at arrival step 2(b)
static bool g_PendJoke = false;   // dev_bugs_chapters, observed at arrival step 2(d); its BUGS_SPENT bit is already set
static bool g_PendSwitch = false; // the fifth-switch threshold event, observed at the switch's completion
static bool g_PendLoop = false;   // a loop rotation observed on Main; its visit budget is already spent
static int g_QuitSinceMs = -1;    // the current continuous Quit dwell began (Main only; -1 = not dwelling)
// The game-end result's visit veto (§5.3 step 5): the visit a
// presented result owns admits no ambient delivery, though the
// events are still observed, consumed and cooldown-processed.
static int g_ResultVetoVisit = -1;
// The family reactions' presenting state (§9.6): identity by
// STATE, never by line ID - two reactions reuse guide chapter
// line IDs (guide_potato, guide_offswitch), and no guide
// consumer may ever mistake one for a chapter. (The functions
// that run this state live with the family layout section,
// below; the state itself is declared here because the tick and
// the runtime clear consult it.)
struct PawnFamilyReactionState {
    bool active = false;
    const char* lineId = nullptr; // the line the state owns (a table pointer, compared by identity with the dialogue's)
    int homePage = 0;             // UI_SETTINGS or UI_GRAPHICS: the page of observation
};
static PawnFamilyReactionState g_FamReact;
// The fiddle counter and the again-chain carrier (decision D2:
// session-only, in-memory; a below-threshold visit breaks the
// chain, a period with no family visit does not).
static int g_FiddleCount = 0;          // value-changing adjustments in the current family visit
static int g_FiddleVisitSeen = 0;      // the family visit the counter belongs to
static bool g_FiddleThisQualified = false; // the current (or most recent) family visit reached the threshold
static bool g_FiddlePrevQualified = false; // the family visit before it did
// The §4 session budgets: once per session each.
static bool g_PotatoSeen = false;
static bool g_RichSeen = false;
// The music bookkeeping (§3): the session switch counter, its
// one-shot latch, and the heard-set. Bookkeeping advances even
// while he is off (§2 item 9); observation never does.
static int g_MusSwitchCount = 0;
static bool g_MusSwitchSpent = false;
static bool g_Heard[16] = {};     // tracks are indices into audio.cpp's table (5 today); sized generously
static bool g_HeardInit = false;
static void PawnHeardSeed() {
    for (int i = 0; i < 16; i++) g_Heard[i] = false;
    int t = MusicActiveTrack();
    if (t >= 0 && t < 16) g_Heard[t] = true; // the track playing when the set is created counts as heard
    g_HeardInit = true;
}
static void PawnHeardAdd(int track) { if (track >= 0 && track < 16) g_Heard[track] = true; }
// The ambient gate (§2 item 9): observation and budget
// consumption require consent accepted AND the Guider enabled.
static bool PawnAmbientGate() { return g_Pawn.consent == 1 && g_Pawn.enabled; }
// (PawnAmbientProcess itself lives just before PawnTick: it reads
// the flow/dialogue state, which is defined below.)

// ----------------------------- the first-launch flow -----------------------------
// greeting -> language -> opt-in -> the tour defer question, at
// the first safe Main-menu visit while consent is Unasked (the
// defer step also opens on its own for players who accepted
// before the question existed). The flow step is the source of
// truth; the dialogue is just its current line. Dismissing a
// step's line advances the narration steps; the language,
// opt-in and defer steps advance only on an explicit chip
// answer - dismissing a question's bubble is not an answer.
enum PawnFlowStep {
    FLOW_NONE = 0, FLOW_GREET, FLOW_LANGUAGE, FLOW_AFTER_PICK,
    FLOW_NAME_JOKE, FLOW_OPTIN, FLOW_YES, FLOW_NO,
    FLOW_DEFER, FLOW_DEFER_NOW, FLOW_DEFER_LATER // Phase 2: the tour defer question and its two answer narrations
};
static int g_Flow = FLOW_NONE;
static bool g_FlowLineUp = false;     // the step's line is (or was) on screen; its dismissal advances
static bool g_StepSpoken = false;     // the step's line has been presented
static bool g_StepInterrupted = false; // the step's line was cut MID-delivery by leaving the Main page
static bool g_StepWasComplete = false; // the step's line had COMPLETED delivery when the player left (no-repeat rule)

int PawnFlowStep() { return g_Flow; }

static const char* PawnFlowLineId(int step) {
    switch (step) {
        case FLOW_GREET: return "greet_first";
        case FLOW_LANGUAGE: return "greet_language";
        case FLOW_AFTER_PICK: return "greet_after_pick";
        case FLOW_NAME_JOKE: return "greet_name_joke";
        case FLOW_OPTIN: return "optin_ask";
        case FLOW_YES: return "optin_yes";
        case FLOW_NO: return "optin_no";
        case FLOW_DEFER: return "defer_ask";
        case FLOW_DEFER_NOW: return "defer_now";
        case FLOW_DEFER_LATER: return "defer_later";
    }
    return nullptr;
}

static void PawnFlowSetStep(int step) {
    g_Flow = step;
    g_StepSpoken = false;
    g_StepInterrupted = false;
    g_StepWasComplete = false;
    g_FlowLineUp = false;
}

static void PawnFlowService(int nowMs) {
    if (g_Flow == FLOW_NONE) return;
    if (g_Dlg.active) { g_FlowLineUp = true; return; }
    if (g_FlowLineUp) {
        // the step's line was dismissed: advance the narration
        // steps; the two choice steps wait for their chip
        g_FlowLineUp = false;
        g_StepWasComplete = false; // the dismissal consumes the completion too: the choice steps do not advance here, so a restored question left marked complete would resurrect itself on the next tick
        switch (g_Flow) {
            case FLOW_GREET: PawnFlowSetStep(FLOW_LANGUAGE); break;
            case FLOW_AFTER_PICK: PawnFlowSetStep(FLOW_NAME_JOKE); break;
            case FLOW_NAME_JOKE: PawnFlowSetStep(FLOW_OPTIN); break;
            case FLOW_YES: PawnFlowSetStep(FLOW_DEFER); break; // Phase 2: the tour question follows the welcome
            case FLOW_NO: PawnFlowSetStep(FLOW_NONE); break; // optin_no was the final word; presence ends with it
            case FLOW_DEFER_NOW: PawnFlowSetStep(FLOW_NONE); break; // the tour itself starts from here - its first beat is offered by the tour service once this line is gone
            case FLOW_DEFER_LATER: PawnFlowSetStep(FLOW_NONE); break;
            default: break; // FLOW_LANGUAGE / FLOW_OPTIN / FLOW_DEFER: no advance without an answer
        }
        return;
    }
    if (!g_Dlg.active && g_StepSpoken && g_StepWasComplete) {
        // the step's line completed delivery before the player
        // left the page: restore it as a finished bubble - the
        // same line, still awaiting its dismissal or its chip
        // answer - instead of delivering it a second time
        const char* id = PawnFlowLineId(g_Flow);
        if (id && PawnReshowCompleted(id, PRIO_ONBOARD, nowMs)) g_FlowLineUp = true; // on screen again: its dismissal advances, as before
        return;
    }
    if (!g_StepSpoken || g_StepInterrupted) {
        const char* id = PawnFlowLineId(g_Flow);
        if (id && PawnSpeak(id, PRIO_ONBOARD, nowMs)) {
            g_StepSpoken = true;
            g_StepInterrupted = false;
            g_FlowLineUp = true;
        } else {
            g_StepSpoken = true; // a missing line must never wedge onboarding (the suite asserts every line resolves)
        }
    }
}

static void PawnTourRuntimeReset(); // the tour's session runtime (defined with the tour below) - a fresh tour start clears it

// The chip answers. Both are checked state transitions through
// the save path: if the save fails, the in-memory change is
// rolled back and the flow does NOT advance - the chips stay up
// and the step is simply unanswered, so the player can answer
// again. (For the opt-in this matters most on No: Declined is
// permanent once recorded, so a failed save must never record
// it - the file on disk would still say Unasked and he would
// ask again next launch while this session believed otherwise.)
static void PawnAnswerLanguage(int nowMs) {
    if (g_Flow != FLOW_LANGUAGE) return;
    int prevLang = g_Pawn.lang;
    g_Pawn.lang = 0; // English - the only selectable locale in Phase 1
    if (!SaveSettings()) { g_Pawn.lang = prevLang; return; }
    PawnDismissLine(nowMs);
    PawnFlowSetStep(FLOW_AFTER_PICK);
}
static void PawnAnswerOptIn(bool yes, int nowMs) {
    if (g_Flow != FLOW_OPTIN) return;
    int prevConsent = g_Pawn.consent;
    g_Pawn.consent = yes ? 1 : 2;
    if (!SaveSettings()) { g_Pawn.consent = prevConsent; return; }
    PawnDismissLine(nowMs);
    PawnFlowSetStep(yes ? FLOW_YES : FLOW_NO);
}
// The defer answers, same checked discipline - with the tour's
// crash-safety contract on Now: the FULL start record
// (defer answered, tour In progress, beat record at its start)
// is saved BEFORE defer_now is dismissed, so a close at any
// later moment - even mid-line - resumes at the tour's first
// beat rather than at a half-started tour. If the save fails,
// all three fields roll back and the question stays up.
static void PawnAnswerDefer(bool now, int nowMs) {
    if (g_Flow != FLOW_DEFER) return;
    if (now) {
        int prevDefer = g_Pawn.defer, prevTour = g_Pawn.tour, prevBeat = g_Pawn.beat;
        g_Pawn.defer = 1; g_Pawn.tour = 1; g_Pawn.beat = 0;
        if (!SaveSettings()) { g_Pawn.defer = prevDefer; g_Pawn.tour = prevTour; g_Pawn.beat = prevBeat; return; }
        PawnTourRuntimeReset();
        PawnDismissLine(nowMs);
        PawnFlowSetStep(FLOW_DEFER_NOW);
    } else {
        int prevDefer = g_Pawn.defer;
        g_Pawn.defer = 1;
        if (!SaveSettings()) { g_Pawn.defer = prevDefer; return; }
        PawnDismissLine(nowMs);
        PawnFlowSetStep(FLOW_DEFER_LATER);
    }
}

// ----------------------------- the tour (Phase 2) -----------------------------
// The guided tutorial. The persisted model: pawndefer records
// that the Now/Later question was answered; pawntour is Not
// started / In progress / Completed; pawnbeat packs the beat
// record - its low byte is the NEXT pending core beat (0 first
// game, 1 first move, 2 music toggle, 3 scene, 4 hint, 5 core
// complete) and its high bits are the one-shot flags below. The
// helpers here are the only readers/writers of the packed value.
//
// Beats complete on EVENTS, not on their lines: a beat's line is
// an offer the tour service makes in the right context, and it
// is re-offered in each new context until the event lands. The
// game reports events through the PawnNote* seam (Staunton.h)
// and stays ignorant of beats; everything tour-shaped is
// decided here. Save discipline follows one rule: anything the
// player can do again (start a game, move, toggle back, press
// B, display a hint) completes behind the checked save with a
// full rollback on failure, so a failed save never silently
// advances the record; one-way consumptions (a floating line
// firing, the resume debt) are recorded in memory at the same
// moment their save is attempted, so they can never double-fire
// within the session even if that save fails.
static const int PAWN_BEAT_CURSOR_MASK = 0xFF;
static const int PAWN_BEAT_FLAG_PROMO = 1 << 8;   // the promotion line has fired (or retired)
static const int PAWN_BEAT_FLAG_CHECK = 1 << 9;   // the check line has fired (or retired)
static const int PAWN_BEAT_FLAG_RESUME = 1 << 10; // a wandered-off departure owes its tut_resume
static const int PAWN_BEAT_FLAG_DONE = 1 << 11;   // tut_done's presentation has begun - recorded before delivery, so a process that dies during it restores a finished bubble instead of delivering it twice
static const int PAWN_BEAT_FLAG_PAYOFF = 1 << 12;       // the accident's payoff line is owed - written in the same checked save as the beat's completion, so a restart cannot lose it
static const int PAWN_BEAT_FLAG_PAYOFF_REMUTE = 1 << 13; // the owed payoff is tut_remute (the accident unmuted the music); clear = tut_unmute (it muted)
static const int PAWN_BEAT_FLAG_PAYOFF_SEEN = 1 << 14;   // the payoff's presentation has begun - recorded before delivery, so a process that dies during it restores a finished bubble
static const int PAWN_BEAT_FLAG_NATURAL = 1 << 15;       // natural_ever (Phase 3): the tour was NATURALLY completed at least once - history, not current state; set only inside the completion transaction, cleared by neither Replay nor End, read only by the developer-joke gate

// ------------------------- the guide record (Phase 3) -------------------------
// pawnguide's packing, beside pawnbeat's: bits 0-1 the guide's
// current state (0 Not started / 1 In progress / 2 Naturally
// Completed / 3 Ended), bits 2-5 the chapter cursor (the NEXT
// pending chapter, 0-10), bits 6-7 the offer resolution
// (0 unresolved / 1 Now / 2 Later / 3 suppressed), bit 8 the
// quality accident HANDLED - performed, or forestalled by the
// player's own earlier change (bit 9 distinguishes them: it
// stands only when the accident actually performed), bit 9
// restoration owed, bit 10 the
// guide_done presentation marker, bit 11 guide_natural_ever (the
// guide's sticky natural-completion HISTORY: set inside the
// completion transaction, cleared by Reset, never by Replay),
// bits 12-14 the one-shot joke flags, bit 15 the bug-chapters
// joke's consumed flag.
static const int PAWN_GUIDE_STATE_MASK = 0x3;
static const int PAWN_GUIDE_CURSOR_SHIFT = 2;
static const int PAWN_GUIDE_CURSOR_MASK = 0xF;
static const int PAWN_GUIDE_OFFER_SHIFT = 6;
static const int PAWN_GUIDE_OFFER_MASK = 0x3;
static const int PAWN_GUIDE_FLAG_ACCIDENT = 1 << 8;
static const int PAWN_GUIDE_FLAG_OWED = 1 << 9;
static const int PAWN_GUIDE_FLAG_DONE = 1 << 10;
static const int PAWN_GUIDE_FLAG_NATURAL = 1 << 11;
static const int PAWN_GUIDE_FLAG_JOKE_BUBBLE = 1 << 12;
static const int PAWN_GUIDE_FLAG_JOKE_BUDGET = 1 << 13;
static const int PAWN_GUIDE_FLAG_JOKE_COMPLAINTS = 1 << 14;
static const int PAWN_GUIDE_FLAG_BUGS_SPENT = 1 << 15;

static void PawnGuideWrite(int state, int cursor, bool clearAccident) {
    int g = g_Pawn.guide;
    g = (g & ~PAWN_GUIDE_STATE_MASK) | (state & PAWN_GUIDE_STATE_MASK);
    g = (g & ~(PAWN_GUIDE_CURSOR_MASK << PAWN_GUIDE_CURSOR_SHIFT)) | ((cursor & PAWN_GUIDE_CURSOR_MASK) << PAWN_GUIDE_CURSOR_SHIFT);
    if (clearAccident) g &= ~(PAWN_GUIDE_FLAG_ACCIDENT | PAWN_GUIDE_FLAG_OWED | PAWN_GUIDE_FLAG_DONE);
    g_Pawn.guide = g;
}

static int PawnGuideState() { return g_Pawn.guide & PAWN_GUIDE_STATE_MASK; }
static int PawnGuideCursor() { return (g_Pawn.guide >> PAWN_GUIDE_CURSOR_SHIFT) & PAWN_GUIDE_CURSOR_MASK; }
static int PawnGuideOffer() { return (g_Pawn.guide >> PAWN_GUIDE_OFFER_SHIFT) & PAWN_GUIDE_OFFER_MASK; }
static bool PawnGuideNaturalEver() { return (g_Pawn.guide & PAWN_GUIDE_FLAG_NATURAL) != 0; }
static bool PawnTourNaturalEver() { return (g_Pawn.beat & PAWN_BEAT_FLAG_NATURAL) != 0; }

// ------------------- Stage 3: the day stamp (pawnstats) -------------------
// g_Pawn.stats carries the last Main-presence day as a local
// YYYYMMDD integer (0 = never stamped). Day gaps are ORDINAL
// differences, never arithmetic on the packed integer: the
// days-from-civil conversion (Howard Hinnant's public-domain
// algorithm) makes month, year and leap boundaries exact.
static long PawnDaysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    long era = (y >= 0 ? y : y - 399) / 400;
    long yoe = (long)y - era * 400;
    long doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static int PawnStampOrdinal(int stamp) { // a YYYYMMDD stamp -> its day ordinal; a non-stamp reads as long ago
    if (stamp < 10000101 || stamp > 99991231) return -1000000;
    return (int)PawnDaysFromCivil(stamp / 10000, (stamp / 100) % 100, stamp % 100);
}
static int g_PawnTodayOverride = 0; // test seam: a YYYYMMDD standing in for today; 0 = the real local date
static int PawnTodayStamp() {
    if (g_PawnTodayOverride != 0) return g_PawnTodayOverride;
    time_t t0 = time(nullptr);
    struct tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &t0);
#else
    localtime_r(&t0, &tmv);
#endif
    return (tmv.tm_year + 1900) * 10000 + (tmv.tm_mon + 1) * 100 + tmv.tm_mday;
}

static int PawnBeatCursor() { return g_Pawn.beat & PAWN_BEAT_CURSOR_MASK; }
static bool PawnBeatFlag(int f) { return (g_Pawn.beat & f) != 0; }
static const char* PawnBeatLineId(int cursor) {
    switch (cursor) {
        case 0: return "tut_start_game";
        case 1: return "tut_first_move";
        case 3: return "tut_scene_key";
        case 4: return "tut_hint";
    }
    return nullptr; // beat 2's line depends on the accident's direction; cursor 5 is tut_done, owned by the completion path
}

// session runtime - never persisted directly; the persisted
// facts (defer/tour/beat) are saved at the transitions
static bool g_TourInGame = false;      // a game begun through StartGame is the tour's live context
static bool g_TourGameEnded = false;   // gameOver rose inside that game; the departure is processed at the next Main arrival
static int g_TourContextId = 0;        // bumps at each context entry (Main arrival, fresh tour game, in-place restart)
static int g_TourOfferCtx = -1;        // the context the pending beat's line was last offered in
static int g_TourOfferBeat = -1;
static bool g_TourWanderedOwed = false; // tut_wandered_off is owed in this Main visit
static bool g_AccidentOut = false;     // the music accident has been performed and awaits the player's toggle back
static bool g_AccidentMuted = false;   // the accident muted the music (false: it unmuted it)
static const char* g_TourPendingLine = nullptr; // an OPTIONAL one-shot owed delivery in the game context (a floating line) - disposable by design
static const char* g_TourDetourLine = nullptr; // a beat-0 detour comment owed at the next Main arrival (session-only, like the floating lines)
static int g_TourDetourSeen = 0; // bitmask: which destinations already earned their detour comment this tour run (1 Settings, 2 Graphics, 4 Controls)
static const char* g_TourPayoffLine = nullptr;  // a REQUIRED beat-completion line owed delivery (tut_unmute / tut_remute) - its own slot: a floating line can never displace it, and a departure never drops it
static bool g_TutDonePresented = false; // tut_done has been presented since the core completed (later presentations are static restorations)
static bool g_TutDoneHandled = false;  // the completion transaction's final step has run (or the tour moved on without it)
static bool g_TourRowEndArmed = false; // the Settings tour row currently presents End tour instead of Resume
static bool g_GuideRowEndArmed = false; // the same presentation flip on the guide row (Phase 3)
static bool g_GuideOfferUp = false;     // the guide's offer question is currently presented on a family page (Phase 3; the offer itself is Stage 2's service)
static bool g_WasInFamily = false;      // the previous tick's page was inside the Settings/Graphics family
static int g_FamilyVisit = 0;           // counts family visits (a continuous family presence); Stage 3's focus budgets key off it
static int g_Visit = 0;                 // increments on each arrival at the Main page (declared here: Stage 3's music note, above the presence section, keys a budget off it)
static bool g_WasOnMain = false;        // the previous tick ended on the Main page (declared here with g_Visit: the music note reads it to tell a pending arrival from a settled visit - Stage 3 fix round)
static bool g_PrevGameOverTour = false; // the tick's gameOver edge tracking
static bool g_TourWasInGamePage = false; // the tick's game-page edge tracking (leaving the page ends his on-screen game context)
static bool (*g_TourToggleHook)() = nullptr; // test seam: when set, the accident performs its toggle through this instead of MusicToggle() (a refusing device)

enum { TSHOW_NONE = 0, TSHOW_BEAT, TSHOW_FLOAT, TSHOW_DONE, TSHOW_RESUME, TSHOW_WANDERED, TSHOW_COMPLETION, TSHOW_NUDGE };
static int g_TourShow = TSHOW_NONE;         // what the tour currently has on screen
static const char* g_TourShowId = nullptr;  // its line id - a dismissal is matched against the live dialogue
static bool g_TourShowSeen = false;         // the shown line was observed active; its disappearance is a dismissal
static int g_TourShowBeat = -1;             // the beat a TSHOW_BEAT line was offered for (the cursor at offer time)
static const char* g_TourNudgeId = nullptr; // a nudge owed by a poke at a still-owed instruction (the click path sets it, the service speaks it)

static void PawnTourClearShow() { g_TourShow = TSHOW_NONE; g_TourShowId = nullptr; g_TourShowSeen = false; g_TourShowBeat = -1; g_TourNudgeId = nullptr; }

static void PawnTourRuntimeReset() {
    g_TourInGame = false; g_TourGameEnded = false;
    g_TourOfferCtx = -1; g_TourOfferBeat = -1;
    g_TourWanderedOwed = false;
    g_AccidentOut = false; g_AccidentMuted = false;
    g_TourPendingLine = nullptr;
    g_TourPayoffLine = nullptr;
    g_TourDetourLine = nullptr; g_TourDetourSeen = 0;
    g_TutDonePresented = false; g_TutDoneHandled = false;
    g_TourRowEndArmed = false;
    PawnTourClearShow();
}

static bool PawnTourStateOn() { return g_Pawn.consent == 1 && g_Pawn.enabled != 0 && g_Pawn.tour == 1; }
static bool PawnTourGate() { // the strict in-game gate: all seven conditions, or he is not there
    return PawnTourStateOn() && ui == UI_GAME && !paused && !gameOver && !reviewing;
}

static void PawnTourOnSilence() {
    // switched off mid-tour (the Settings toggle): his screen
    // state clears with everything else - total, immediate
    // silence. An outstanding accident is abandoned as a beat
    // device; the music itself is left exactly as it stands (it
    // is the player's control, not his prop), and the beat
    // performs a fresh accident against the then-current state
    // when he is back
    PawnTourClearShow();
    g_TourPendingLine = nullptr;
    g_TourPayoffLine = nullptr;
    g_TourDetourLine = nullptr; // a detour joke is session fluff: it dies with the silence like the floating lines do
    g_Pawn.beat &= ~(PAWN_BEAT_FLAG_PAYOFF | PAWN_BEAT_FLAG_PAYOFF_REMUTE | PAWN_BEAT_FLAG_PAYOFF_SEEN); // an owed payoff is abandoned with everything else on his stage - in memory here; the Settings-off transaction clears the same bits before its own save, so the abandonment is persisted there
    g_AccidentOut = false;
}

// advance the beat cursor behind the checked save; on failure
// the record rolls back and the beat stays pending
static bool PawnTourAdvance() {
    int prev = g_Pawn.beat;
    g_Pawn.beat = (prev & ~PAWN_BEAT_CURSOR_MASK) | ((PawnBeatCursor() + 1) & PAWN_BEAT_CURSOR_MASK);
    if (!SaveSettings()) { g_Pawn.beat = prev; return false; }
    return true;
}

static void PawnTourShowLine(int kind, const char* id, int nowMs) {
    if (PawnSpeak(id, PRIO_TOUR, nowMs)) { g_TourShow = kind; g_TourShowId = id; g_TourShowSeen = true; if (kind == TSHOW_BEAT) g_TourShowBeat = PawnBeatCursor(); }
}

// the nudge a poke earns while a beat's instruction is still
// owed: he comments, and repeats the key (or the move) the
// player actually has to make. Beat 2's text follows the
// accident's direction - the key is M either way, but what
// it restores differs
static const char* PawnTourNudgeFor(int beat) {
    switch (beat) {
        case 1: return "tut_nudge_move";
        case 2: return g_AccidentMuted ? "tut_nudge_unmute" : "tut_nudge_mute";
        case 3: return "tut_nudge_scene";
        case 4: return "tut_nudge_hint";
    }
    return nullptr;
}

// the completion transaction's final step: tut_done has been
// delivered AND dismissed - only now does the tour record
// Completed, behind its own checked save. A failed save leaves
// the tour In progress with the core complete; the service
// re-presents tut_done as a finished bubble (the Phase 1
// no-repeat machinery) and its next dismissal retries the save,
// so the tour never completes silently on a failed write.
static void PawnTourFinishDone() {
    int prevTour = g_Pawn.tour, prevBeat = g_Pawn.beat;
    g_Pawn.tour = 2;
    g_Pawn.beat |= PAWN_BEAT_FLAG_NATURAL; // the history bit is written in the same checked transaction as the completion itself (Phase 3): a failed save leaves neither behind
    if (!SaveSettings()) { g_Pawn.tour = prevTour; g_Pawn.beat = prevBeat; return; }
    g_TutDoneHandled = true;
    g_TourRowEndArmed = false;
}

// the accident's payoff, as the record remembers it: the
// runtime slot is only this session's mirror - after a restart
// the packed record alone reconstitutes what is owed, and in
// which direction
// line ids compare by VALUE, never by address: the standard
// does not guarantee that two identical string literals share
// storage, and the slot's ownership checks (below) must hold
// on any compiler - a pooled-literal coincidence is not a
// mechanism
static bool PawnSameLineId(const char* a, const char* b) { return a && b && strcmp(a, b) == 0; }

static const char* PawnTourPayoffOwed() {
    // the persisted music payoff outranks any session comment:
    // the record is checked FIRST, so a comment parked in the
    // slot (say, by a B press in the first frame after a
    // restart) can never shadow it, be presented through its
    // marker path, or settle its obligation by mistake
    if (PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF)) return PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF_REMUTE) ? "tut_remute" : "tut_unmute";
    if (g_TourPayoffLine) return g_TourPayoffLine;
    return nullptr;
}

// the payoff's dismissal settles its record: the owed flags
// clear behind their own checked save. A failed save leaves
// the record as it stands - the service restores the payoff
// as a finished bubble and its next dismissal retries
static void PawnTourFinishPayoff() {
    int prev = g_Pawn.beat;
    g_Pawn.beat &= ~(PAWN_BEAT_FLAG_PAYOFF | PAWN_BEAT_FLAG_PAYOFF_REMUTE | PAWN_BEAT_FLAG_PAYOFF_SEEN);
    // the slot is deliberately NOT cleared here: every
    // presentation path already consumed the slot when the
    // dismissed line went on stage, so whatever the slot holds
    // now is a NEWER comment, owed after this one - clearing
    // it would erase a line the player has not seen yet
    if (g_Pawn.beat == prev) return; // a session-only payoff (the scene and hint comments): nothing was persisted, so nothing needs settling
    if (!SaveSettings()) g_Pawn.beat = prev;
}

// beat 2's offer performs the accident FIRST, through the
// game's own toggle (its provenance is the Tutorial - the
// toggle is his, and the note seam never sees it), so the line
// that follows describes the state the player is actually in.
// A device refusal skips the beat entirely: there is no state
// to fix and no accident line that would be true.
static void PawnTourOfferAccident(int nowMs) {
    if (!g_AccidentOut) {
        bool wasMuted = !musicOn;
        bool ok = g_TourToggleHook ? g_TourToggleHook() : MusicToggle();
        if (!ok) {
            // the skip advances in memory even if its save
            // fails: the player has no event that could retry
            // this beat, so a strict rollback would wedge the
            // tour on a dead device. The next successful save
            // persists the record as it stands
            g_Pawn.beat = (g_Pawn.beat & ~PAWN_BEAT_CURSOR_MASK) | 3;
            SaveSettings();
            return;
        }
        g_LastEventSource = PAWN_SRC_TUTORIAL;
        g_AccidentOut = true;
        g_AccidentMuted = !wasMuted; // he flipped it: was playing -> he muted it; was muted -> he unmuted it
    }
    g_TourOfferCtx = g_TourContextId; g_TourOfferBeat = 2;
    PawnTourShowLine(TSHOW_BEAT, g_AccidentMuted ? "tut_mute_accident" : "tut_mute_accident_on", nowMs);
}

// arriving at the Main menu ends the tour-game context: a game
// that finished, or one the player walked away from, both count
// as wandering off (a pause trip to Settings and back never
// reaches the Main page, so it never lands here)
static void PawnTourDeparture() {
    if (!g_TourInGame && !g_TourGameEnded) return;
    g_TourInGame = false; g_TourGameEnded = false;
    g_TourPendingLine = nullptr; // an undelivered FLOATING one-shot belonged to the game that just ended - the accident's payoff is not cleared here: it is owed to the player, and the next tour game presents it
    int cursor = PawnBeatCursor();
    if (PawnTourStateOn() && cursor >= 1 && cursor <= 4) {
        if (!PawnBeatFlag(PAWN_BEAT_FLAG_RESUME)) {
            g_Pawn.beat |= PAWN_BEAT_FLAG_RESUME;
            SaveSettings(); // the debt is recorded in memory at the same moment; a failed save only risks losing the acknowledgement across a restart
        }
        g_TourWanderedOwed = true;
    }
}

// The tour service: runs from the tick on the Main page and on
// the game page. It watches the line it has up for dismissal,
// then offers whatever the state calls for in this context -
// and only ever into a free stage: the tour never interrupts a
// line, never queues behind one, and onboarding outranks it.
static void PawnTourService(int nowMs, bool onMain) {
    if (!PawnTourStateOn()) { PawnTourClearShow(); return; }
    if (PawnGuideState() == 1) return; // the exclusion guard (Phase 3, Stage 2): while the Settings guide runs, the tour presents nothing - its show state freezes where it stands and resumes when the guide ends. The row transitions already refuse the pair; this covers a restored pair of In-progress records, which must never make both guides speak
    if (g_TourShow != TSHOW_NONE) {
        if (g_Dlg.active && g_Dlg.line && g_TourShowId && strcmp(g_Dlg.line->id, g_TourShowId) == 0) {
            // an instruction (or its nudge) whose action has
            // just landed retires itself: the tour carries on
            // without waiting for a click on him (owner's
            // ruling, 2 Dec) - the dismissal processing below
            // then runs exactly as if it had been clicked away
            if ((g_TourShow == TSHOW_BEAT || g_TourShow == TSHOW_NUDGE) && g_TourShowBeat >= 0 && PawnBeatCursor() != g_TourShowBeat) PawnDialogueStop();
            else { g_TourShowSeen = true; return; }
        }
        if (g_Dlg.active) return; // a different line holds the stage (a question outranks the tour): wait
        int kind = g_TourShow;
        bool seen = g_TourShowSeen;
        int shownBeat = g_TourShowBeat; // the nudge inherits its beat from the instruction it guards - the clear below would otherwise forget it, and the carry-on check needs it while the nudge is up
        const char* nudge = g_TourNudgeId; // copied before the clear drops it: a poke at an owed instruction spends it here
        PawnTourClearShow();
        if (seen && kind == TSHOW_DONE) {
            PawnTourFinishDone();
            if (g_Pawn.tour == 2) return; // completed: nothing more to offer
            // a failed final save falls through: tut_done is
            // re-presented below as a finished bubble
        }
        if (seen && kind == TSHOW_COMPLETION) PawnTourFinishPayoff();
        if (kind == TSHOW_BEAT && nudge && !onMain && PawnBeatCursor() == shownBeat) { // the last guard is the stale-nudge race (ChatGPT's v1.93.2 review): a poke and its keypress inside one service gap - the beat already advanced, so the nudge is discarded and the processing below carries on with the new beat
            // poked instead of pressing the key: the nudge
            // speaks now, and its own dismissal (handled just
            // below, on a later tick) re-offers the instruction
            PawnTourShowLine(TSHOW_NUDGE, nudge, nowMs);
            if (g_TourShow == TSHOW_NUDGE) { g_TourShowBeat = shownBeat; return; }
            g_TourOfferCtx = -1; g_TourOfferBeat = -1; // it could not speak: re-offer the instruction instead of losing it
        } else if (kind == TSHOW_NUDGE) {
            // the nudge is done: the instruction it guarded
            // re-offers, if its beat is still the pending one
            g_TourOfferCtx = -1; g_TourOfferBeat = -1;
        }
        // a failed payoff clear falls through likewise: the
        // record still owes it as presented, so it is restored
        // below as a finished bubble and its next dismissal
        // retries the clear
    }
    if (g_Dlg.active) return;
    if (g_Flow != FLOW_NONE) return;
    int cursor = PawnBeatCursor();
    if (cursor >= 5) {
        // his comment on the hint is spoken BEFORE the
        // farewell: it rides the session slot the completion
        // transaction left behind. A record payoff cannot be
        // owed here - that transaction clears those bits
        // itself, so the slot is the only source at cursor 5
        if (g_TourPayoffLine) {
            if (onMain ? !PawnPresent() : !PawnTourGate()) return;
            const char* id = g_TourPayoffLine;
            g_TourPayoffLine = nullptr;
            PawnTourShowLine(TSHOW_COMPLETION, id, nowMs);
            return;
        }
        // the completion transaction, step 3: tut_done is owed
        // in whichever presence context comes first - the game
        // the tour finished in, or the menus after it
        if (g_TutDoneHandled) return;
        if (onMain ? !PawnPresent() : !PawnTourGate()) return;
        if (!g_TutDonePresented && !PawnBeatFlag(PAWN_BEAT_FLAG_DONE)) {
            // the presentation marker is a CHECKED prerequisite
            // of delivery: the flag is saved first, and only a
            // successful save lets the line begin - if the
            // process dies during it, the next launch finds the
            // flag and restores a finished bubble instead of
            // delivering tut_done a second time. A failed save
            // rolls the flag back and delivers nothing; the
            // next service tick retries the save
            int prev = g_Pawn.beat;
            g_Pawn.beat |= PAWN_BEAT_FLAG_DONE;
            if (!SaveSettings()) { g_Pawn.beat = prev; return; }
            if (PawnSpeak("tut_done", PRIO_TOUR, nowMs)) { g_TourShow = TSHOW_DONE; g_TourShowId = "tut_done"; g_TourShowSeen = true; g_TutDonePresented = true; }
        } else {
            // presented once already (the app closed during it,
            // or its final save failed): restore it as a
            // finished bubble, never a second delivery
            if (PawnReshowCompleted("tut_done", PRIO_TOUR, nowMs)) { g_TourShow = TSHOW_DONE; g_TourShowId = "tut_done"; g_TourShowSeen = true; }
        }
        return;
    }
    if (!onMain) {
        if (!PawnTourGate()) return;
        // a wandered-off return is acknowledged before the beat
        if (PawnBeatFlag(PAWN_BEAT_FLAG_RESUME)) {
            g_Pawn.beat &= ~PAWN_BEAT_FLAG_RESUME;
            SaveSettings(); // cleared in memory as it is spoken; a failed save only risks a replay after a restart
            PawnTourShowLine(TSHOW_RESUME, "tut_resume", nowMs);
            return;
        }
        // a REQUIRED payoff owed from the accident delivers
        // before anything optional, and before the next beat's
        // offer - it is part of the lesson, not a reaction.
        // Its presentation marker is a checked prerequisite,
        // exactly like tut_done's: the SEEN flag saves first
        // and only then does the line begin, so a process that
        // dies during it restores a finished bubble instead of
        // delivering the payoff twice - and a process that
        // died before it finds the payoff still owed here
        if (const char* payoff = PawnTourPayoffOwed()) {
            if (!PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF)) {
                // a session-only payoff (the scene and hint
                // comments): no record stands behind it, so no
                // presentation marker - it is spoken from its
                // slot and spent
                g_TourPayoffLine = nullptr;
                PawnTourShowLine(TSHOW_COMPLETION, payoff, nowMs);
                return;
            }
            if (!PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF_SEEN)) {
                int prev = g_Pawn.beat;
                g_Pawn.beat |= PAWN_BEAT_FLAG_PAYOFF_SEEN;
                if (!SaveSettings()) { g_Pawn.beat = prev; return; }
                if (PawnSameLineId(g_TourPayoffLine, payoff)) g_TourPayoffLine = nullptr; // the record governs from here - only its own session mirror is retired; a session comment parked in the slot belongs to a later beat and is not the record's to clear
                PawnTourShowLine(TSHOW_COMPLETION, payoff, nowMs);
            } else {
                if (PawnReshowCompleted(payoff, PRIO_TOUR, nowMs)) { g_TourShow = TSHOW_COMPLETION; g_TourShowId = payoff; g_TourShowSeen = true; }
            }
            return;
        }
        // an optional floating one-shot delivers before the
        // next beat's offer
        if (g_TourPendingLine) {
            const char* id = g_TourPendingLine;
            g_TourPendingLine = nullptr;
            PawnTourShowLine(TSHOW_FLOAT, id, nowMs);
            return;
        }
        // the pending beat's own offer, once per context
        if (cursor >= 1 && cursor <= 4 && !(g_TourOfferCtx == g_TourContextId && g_TourOfferBeat == cursor)) {
            if (cursor == 2) { PawnTourOfferAccident(nowMs); return; }
            const char* id = PawnBeatLineId(cursor);
            if (id) { g_TourOfferCtx = g_TourContextId; g_TourOfferBeat = cursor; PawnTourShowLine(TSHOW_BEAT, id, nowMs); }
        }
        return;
    }
    // the Main-menu context: the wandered-off line for the game
    // just left, then the first beat for a tour not yet in a game
    if (!PawnPresent()) return;
    if (g_TourWanderedOwed) {
        g_TourWanderedOwed = false;
        PawnTourShowLine(TSHOW_WANDERED, "tut_wandered_off", nowMs);
        return;
    }
    // a detour comment precedes the start line's re-offer: he
    // remarks on where the player went before he asks again
    if (g_TourDetourLine) {
        const char* id = g_TourDetourLine;
        g_TourDetourLine = nullptr;
        PawnTourShowLine(TSHOW_FLOAT, id, nowMs);
        return;
    }
    if (cursor == 0 && !(g_TourOfferCtx == g_TourContextId && g_TourOfferBeat == 0)) {
        g_TourOfferCtx = g_TourContextId; g_TourOfferBeat = 0;
        PawnTourShowLine(TSHOW_BEAT, "tut_start_game", nowMs);
    }
}

// ----------------------------- the tour's event seam -----------------------------
// The notes the rest of the game reports through. Each checks
// the tour state first, so a note outside the tour is free.
void PawnNoteGameStarted() {
    if (!PawnTourStateOn()) return;
    g_TourInGame = true;
    g_TourGameEnded = false;
    g_TourWanderedOwed = false;
    g_TourContextId++;
    if (PawnBeatCursor() == 0) PawnTourAdvance(); // beat 0 completes on this seam only (StartGame) - the Load-PGN path never calls here; a failed save leaves it pending for the next fresh game
}

void PawnNoteMove(int source, bool promotion, bool givesCheck) {
    if (!PawnTourStateOn()) return;
    int cursor = PawnBeatCursor();
    if (cursor >= 5) return; // the core is complete: the floating beats retired with it
    if (source != PAWN_SRC_PLAYER) return; // the AI's moves - and every other system move - never advance the tour or fire its lines
    if (cursor == 1) PawnTourAdvance(); // the first-move beat; a failed save leaves it pending for the next player move
    if (gameOver) return; // a move that ended the game leaves no open tour context: his floating lines do not speak over the result
    if (promotion && !PawnBeatFlag(PAWN_BEAT_FLAG_PROMO)) {
        g_Pawn.beat |= PAWN_BEAT_FLAG_PROMO;
        SaveSettings(); // the flag is set in memory first, so the line can never fire twice this session; a failed save only risks a replay after a restart
        if (!g_Dlg.active && !g_TourPendingLine) g_TourPendingLine = "tut_promotion";
        // a line already delivering, or a one-shot already owed: consumed silently, never queued (the Phase 1 no-queue rule)
    }
    if (givesCheck && !PawnBeatFlag(PAWN_BEAT_FLAG_CHECK)) {
        g_Pawn.beat |= PAWN_BEAT_FLAG_CHECK;
        SaveSettings();
        if (!g_Dlg.active && !g_TourPendingLine) g_TourPendingLine = "tut_check";
    }
}

void PawnNoteMusicToggled(int source) {
    if (source != PAWN_SRC_PLAYER) return; // the accident's own toggle never passes through here - it calls MusicToggle directly, tagged Tutorial at its site
    if (!PawnTourStateOn()) return;
    if (PawnBeatCursor() != 2 || !g_AccidentOut) return;
    if (ui != UI_GAME || paused || gameOver || reviewing) return; // the toggle back counts only inside the live tour game - a menu toggle never completes the beat
    bool accidentMuted = g_AccidentMuted;
    // the completion is ONE checked transaction: the cursor
    // advance and the owed payoff (with its direction) are
    // written together, so a restart between the toggle and
    // the payoff's presentation can neither lose the line nor
    // resurrect the beat. A failed save rolls the whole record
    // back - the accident stays outstanding and the next
    // in-game toggle retries the completion
    int prev = g_Pawn.beat;
    g_Pawn.beat = (prev & ~PAWN_BEAT_CURSOR_MASK) | ((PawnBeatCursor() + 1) & PAWN_BEAT_CURSOR_MASK)
                | PAWN_BEAT_FLAG_PAYOFF | (accidentMuted ? 0 : PAWN_BEAT_FLAG_PAYOFF_REMUTE);
    if (!SaveSettings()) { g_Pawn.beat = prev; return; }
    g_AccidentOut = false;
    g_TourPayoffLine = accidentMuted ? "tut_unmute" : "tut_remute"; // this session's mirror of the record written above
}

void PawnNoteSceneChanged() {
    if (!PawnTourGate()) return; // the full strict gate (review finding, v1.93.1): the B handler still reaches this note on the game-over screen - a finished, paused or reviewed game must never advance the beat. Review-mode B never reaches the note at all
    if (PawnBeatCursor() != 3) return;
    // his comment on the new room is owed next (owner's
    // playtest ruling, 2 Dec: he comments after EVERY key,
    // not only M) - session-only: if the slot is somehow
    // occupied (the music payoff mid-flight), the comment is
    // dropped rather than displacing a required line
    if (PawnTourAdvance() && !g_TourPayoffLine) g_TourPayoffLine = "tut_scene_done";
}

void PawnNoteHintDisplayed() {
    if (!PawnTourStateOn()) return;
    if (PawnBeatCursor() != 4) return;
    if (ui != UI_GAME || gameOver) return; // the hint landed in the live game (HintService itself never lands one on a finished game)
    // the completion transaction, steps 1-2: the cursor moves
    // to core-complete and both floating beats retire, behind
    // ONE checked save; a failure rolls the whole record back
    // and the next displayed hint retries. Steps 3-4 (deliver
    // tut_done; record Completed at its dismissal) run in the
    // tour service above
    int prev = g_Pawn.beat;
    const char* accidentMirror = PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF) ? (PawnBeatFlag(PAWN_BEAT_FLAG_PAYOFF_REMUTE) ? "tut_remute" : "tut_unmute") : nullptr;
    g_Pawn.beat = (prev & ~(PAWN_BEAT_CURSOR_MASK | PAWN_BEAT_FLAG_DONE | PAWN_BEAT_FLAG_PAYOFF | PAWN_BEAT_FLAG_PAYOFF_REMUTE | PAWN_BEAT_FLAG_PAYOFF_SEEN)) | 5 | PAWN_BEAT_FLAG_PROMO | PAWN_BEAT_FLAG_CHECK;
    if (!SaveSettings()) { g_Pawn.beat = prev; return; }
    // the slot, after the transaction: a stale accident mirror
    // (its record is cleared by this very transaction) is
    // retired and replaced; a free slot is taken for his hint
    // comment (the owner's every-key ruling - spoken before
    // the farewell, which stays the tour's last word); a
    // session comment already pending there is owed FIRST and
    // is never overwritten - first-owed, first-shown, and the
    // hint comment simply yields (a comment, not a state)
    if (!g_TourPayoffLine || PawnSameLineId(g_TourPayoffLine, accidentMirror)) g_TourPayoffLine = "tut_hint_done";
    g_TutDonePresented = false;
    g_TutDoneHandled = false;
}

// ----------------------------- the Settings guide (Phase 3) -----------------------------
// The tour's sibling: a focus-driven walk of the Settings and
// Graphics pages. The persisted model is pawnguide (its packing
// sits beside pawnbeat's above); the chapters are comments keyed
// to semantic TARGETS - the player's focus, reported through
// PawnNoteSettingsFocus by every path that can set a family
// page's selection, is the only trigger, and chapter k speaks
// when the focus first lands on chapter k's target while k is
// the pending chapter. There is no next button and no forced
// order of VISITING: the cursor is the order, and a chapter
// whose page the player is not on simply waits. Dismissal of a
// chapter line is its completion, behind the same checked-save
// discipline as the tour's beats; jokes are one-shots whose
// flags are set at presentation and persisted by the next
// checked save (the tour's accepted one-shot pattern).
//
// The show machine mirrors PawnTourService's: it watches the
// line it has up for dismissal, processes the dismissal, then
// presents whatever the state calls for - dismissal processing
// BEFORE new presentations in the same tick, and only ever into
// a free stage. Leaving the family suspends a show where it
// stands (the tick's family edge stops its line): a line cut
// mid-delivery is re-spoken on return, a completed one is
// restored as a finished bubble - the no-repeat rule, on the
// family pages. The offer's dismissal processing is the one
// exception to page-binding: it runs on whichever family page
// the service next ticks on, because a dismissed question must
// record its suppression even if the player has already moved.
// Every other show's dismissal processing is home-bound like
// its presentation (fix round 3): a dismissal taken on the
// home page but not yet processed waits there, unprocessed,
// until the player returns to that page.
enum { GSHOW_NONE = 0, GSHOW_OFFER, GSHOW_LATER, GSHOW_JOKE, GSHOW_CHAPTER, GSHOW_POTATO, GSHOW_DONE, GSHOW_DONE_JOKE };
static int g_GuideShow = GSHOW_NONE;          // what the guide currently has on screen
static const char* g_GuideShowId = nullptr;   // its line id - a dismissal is matched against the live dialogue
static bool g_GuideShowSeen = false;          // the shown line was observed active; its disappearance is a dismissal
static int g_GuideShowChapter = -1;           // the chapter a GSHOW_CHAPTER line was presented for
static bool g_GuideSuspended = false;         // the show was up when the player left the family; it resumes on return
static bool g_GuideSuspendedMid = false;      // ... and its line was still delivering (re-speak, not reshow)
static int g_GuideFocusPage = 0;              // the last family focus note: page (UI_SETTINGS / UI_GRAPHICS) ...
static int g_GuideFocusRow = -1;              // ... and its raw row (translated by PawnTargetForRow, ui.cpp)
static bool g_GuideLaterOwed = false;         // guide_later is owed presentation (the Later answer's acknowledgement)
static bool g_GuidePotatoOwed = false;        // the potato line is owed (the quality accident's second half)
static bool g_GuideAccidentTried = false;     // the quality accident was performed, failed, or forestalled for this run of chapter 4
static bool g_GuideQualityLatched = false;    // a player quality change landed after the accident: restoration made (or deliberately not made). Runtime-only: a restart before the chapter cursor advances loses it, and the restoration must be made again - the note's known limits carry the full wording
static bool g_GuideAccidentLineDone = false;  // chapter 4's line was delivered and dismissed with the accident standing: the chapter now waits for the latch alone and must not re-present its line at the standing focus

struct PawnChapterDef { const char* lineId; int target; int page; };
static const PawnChapterDef kPawnChapters[10] = {
    { "guide_sound",        PGT_SETTINGS_MUSIC,    UI_SETTINGS }, // 0: the two volume rows
    { "guide_camera_scene", PGT_SETTINGS_CAMERA,   UI_SETTINGS }, // 1: camera speed, scene, board theme
    { "guide_uianim",       PGT_SETTINGS_UIANIM,   UI_SETTINGS }, // 2: UI animations
    { "guide_preset",       PGT_GRAPHICS_PRESET,   UI_GRAPHICS }, // 3: the Preset row
    { "guide_quality",      PGT_GRAPHICS_QUALITY,  UI_GRAPHICS }, // 4: Scene detail - the accident's chapter
    { "guide_looks",        PGT_GRAPHICS_RENDERER, UI_GRAPHICS }, // 5: the Renderer row (the two Looks)
    { "guide_shadows",      PGT_GRAPHICS_SHADOWS,  UI_GRAPHICS }, // 6: Piece shadows (its line covers Scene shadows too)
    { "guide_screen",       PGT_GRAPHICS_SCREEN,   UI_GRAPHICS }, // 7: Fullscreen, Resolution
    { "guide_his_rows",     PGT_GUIDE_HIS_ROWS,    UI_SETTINGS }, // 8: the Reset row and his own tour row
    { "guide_offswitch",    PGT_GUIDE_OFFSWITCH,   UI_SETTINGS }, // 9: his own On/Off switch - a comment only; flipping it is never a guide event
};

static void PawnGuideClearShow() {
    g_GuideShow = GSHOW_NONE; g_GuideShowId = nullptr; g_GuideShowSeen = false; g_GuideShowChapter = -1;
    g_GuideSuspended = false; g_GuideSuspendedMid = false;
}

static bool PawnGuideSpeakAs(int kind, const char* id, int nowMs) {
    if (!PawnSpeak(id, PRIO_TOUR, nowMs)) return false;
    g_GuideShow = kind; g_GuideShowId = id; g_GuideShowSeen = true;
    return true;
}
static bool PawnGuideReshowAs(int kind, const char* id, int nowMs) {
    if (!PawnReshowCompleted(id, PRIO_TOUR, nowMs)) return false;
    g_GuideShow = kind; g_GuideShowId = id; g_GuideShowSeen = true;
    return true;
}
static bool PawnGuideSpeakChapter(int chapter, int nowMs) {
    if (!PawnGuideSpeakAs(GSHOW_CHAPTER, kPawnChapters[chapter].lineId, nowMs)) return false;
    g_GuideShowChapter = chapter;
    return true;
}
static bool PawnGuideReshowChapter(int chapter, int nowMs) {
    if (!PawnGuideReshowAs(GSHOW_CHAPTER, kPawnChapters[chapter].lineId, nowMs)) return false;
    g_GuideShowChapter = chapter;
    return true;
}

static bool PawnFamilyLayoutViable(int w, int h, int kind); // the family layout section, below - the guide service consults it (fix round, P1)
static void PawnFamilyReactionPresent(const char* lineId, int homePage, int nowMs); // the Stage 3 family-reaction path (§9.6), with the family layout section below - the observation notes up here deliver through it
static void PawnFamilyAmbientPresent(const char* lineId, int homePage, int nowMs); // the fiddle pair's ambient-governed sibling of the above
static void PawnFamilyReactionStop(); // stops a presenting family reaction by its own state - silence and Reset call it before any generic stop

static int PawnGuideShowHome(int kind, int chapter) {
    switch (kind) {
        case GSHOW_CHAPTER: return (chapter >= 0 && chapter < 10) ? kPawnChapters[chapter].page : UI_SETTINGS;
        case GSHOW_POTATO: return UI_GRAPHICS; // chapter 4's second half lives where the accident happened
        default: return UI_SETTINGS;           // the offer, its Later line, the jokes and the done sequence are Settings-side
    }
}

// The show-home boundary (fix round 2, P2): the service
// suspends a show that wakes on the wrong family page, but
// suspension runs on a tick - and drawing and clicking happen
// between ticks. A hop from Settings to Graphics that no tick
// observed leaves the show standing and unsuspended, and the
// presence clauses alone would let its bubble be drawn and its
// chips answered on the wrong page in the gap. So the boundary
// enforces home itself, at the draw and the click: while the
// current page is not the active show's home, the show's
// bubble and chips are neither drawn nor clickable here. The
// FIGURE's presence is not this gate's business - he may stand
// on both family pages while the guide runs; he may not speak,
// or be answered, from a page that does not own the show. With
// no show up there is nothing to gate. This composes with the
// service's suspension (the state cleanup, unchanged) and with
// the presence rules: presence decides whether he stands here
// at all, this decides whether his show may surface here.
static bool PawnGuideShowAtHome() {
    if (g_GuideShow == GSHOW_NONE) return true;
    return PawnGuideShowHome(g_GuideShow, g_GuideShowChapter) == ui;
}

static bool PawnIsGuideLine(const char* id) {
    return id && (strncmp(id, "guide_", 6) == 0 || strncmp(id, "joke_", 5) == 0);
}

// His guide presentation dies; his guide PROGRESS is untouched.
// Shared by silence (the switch-off), the guide row's End and
// the reset's runtime clear - the row's old prefix test could
// not see the joke lines; the show machine can.
static void PawnGuideStopPresentation() {
    if (g_Dlg.active && g_Dlg.line && (PawnIsGuideLine(g_Dlg.line->id) ||
        (g_GuideShowId && strcmp(g_Dlg.line->id, g_GuideShowId) == 0))) PawnDialogueStop();
    PawnGuideClearShow();
    g_GuideOfferUp = false;
    g_GuideLaterOwed = false;
}

static void PawnGuideRuntimeReset() {
    PawnGuideClearShow();
    g_GuideOfferUp = false;
    g_GuideLaterOwed = false;
    g_GuidePotatoOwed = false;
    g_GuideAccidentTried = false;
    g_GuideQualityLatched = false;
    g_GuideAccidentLineDone = false;
    g_GuideFocusPage = 0;
    g_GuideFocusRow = -1;
}

// The chapter cursor's advance, one checked transaction: a
// failed save rolls the record back and the caller restores the
// dismissed line as a finished bubble, so the dismissal can be
// retried - a failed save never silently advances the guide.
static bool PawnGuideAdvanceChapter() {
    int prev = g_Pawn.guide;
    PawnGuideWrite(1, PawnGuideCursor() + 1, false);
    if (!SaveSettings()) { g_Pawn.guide = prev; return false; }
    return true;
}

// guide_done's presentation marker, checked BEFORE the line is
// delivered (tut_done's discipline): a process that dies during
// guide_done finds the flag standing and restores a finished
// bubble instead of delivering it a second time.
static bool PawnGuideMarkDonePresented() {
    int prev = g_Pawn.guide;
    g_Pawn.guide |= PAWN_GUIDE_FLAG_DONE;
    if (!SaveSettings()) { g_Pawn.guide = prev; return false; }
    return true;
}

// The completion transaction: state Naturally Completed, cursor
// at its end, the accident flags cleared and natural_ever set -
// all in the one checked write (the tour's completion shape).
static bool PawnGuideComplete() {
    int prev = g_Pawn.guide;
    PawnGuideWrite(2, 10, true);
    g_Pawn.guide |= PAWN_GUIDE_FLAG_NATURAL;
    if (!SaveSettings()) { g_Pawn.guide = prev; return false; }
    return true;
}

// The quality accident (chapter 4): at its chapter's focus the
// guide sets Scene detail to Low itself, in ONE checked
// transaction with the accident + restoration-owed flags - the
// music accident's shape, on a setting instead of a toggle. The
// player's own later change (any value, either direction) is
// the restoration; the guide never sets it back. A failed save
// rolls both the record and the setting back and the chapter
// proceeds as a plain comment chapter.
static void PawnGuidePerformAccident() {
    if (g_GuideAccidentTried) return;
    g_GuideAccidentTried = true;
    if (g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT) return; // already handled (a restart found the flag standing): performed, and the setting on disk is already Low - or forestalled, and the player's own value stands. Either way it must not perform now
    if (settings.quality <= 0) return; // already at the bottom: nothing to perform, nothing owed - the chapter is a plain comment
    int prevGuide = g_Pawn.guide;
    int prevQuality = settings.quality;
    g_Pawn.guide |= PAWN_GUIDE_FLAG_ACCIDENT | PAWN_GUIDE_FLAG_OWED;
    settings.quality = 0;
    if (!SaveSettings()) { g_Pawn.guide = prevGuide; settings.quality = prevQuality; return; }
    g_LastEventSource = PAWN_SRC_TUTORIAL; // provenance: this change is his, not the player's - the latch below keys off exactly that distinction
}

void PawnNoteSettingsFocus(int page, int row) {
    int prevPage = g_GuideFocusPage, prevRow = g_GuideFocusRow;
    g_GuideFocusPage = page;
    g_GuideFocusRow = row;
    // Stage 3's focus reactions (the off switch, the Reset row):
    // observed on the focus EDGE onto the row - focus is a level
    // for the guide, an event for these. They live outside the
    // guide (a focus that belongs to a running chapter never
    // feeds them) and under the §2 item 9 gate: while he is off,
    // a focus is neither observed nor budget-consumed.
    if (page == prevPage && row == prevRow) return; // not a new focus
    if (!PawnAmbientGate()) return;
    if (PawnGuideState() == 1 || g_Pawn.tour == 1) return; // outside the guide only; the tour exclusion likewise
    if (PawnTarget2ForRow(page, row) == PGT_GUIDE_RESET) {
        if (g_FamilyAmbientVisit[AMBF_RESET] == g_FamilyVisit) return; // this visit's budget is spent
        g_FamilyAmbientVisit[AMBF_RESET] = g_FamilyVisit; // consumed at observation - spent even if the layout then refuses delivery (the collapsed-layout ruling)
        PawnFamilyReactionPresent("react_reset", UI_SETTINGS, g_LastTickMs);
    } else if (PawnTargetForRow(page, row) == PGT_GUIDE_OFFSWITCH) {
        if (g_FamilyAmbientVisit[AMBF_OFF] == g_FamilyVisit) return;
        g_FamilyAmbientVisit[AMBF_OFF] = g_FamilyVisit;
        PawnFamilyReactionPresent("guide_offswitch", UI_SETTINGS, g_LastTickMs); // the reaction REUSES the chapter's line ID (§7); its identity is the reaction state, never the ID
    }
}

// A completed Graphics adjustment (ui.cpp's GraphicsAdjust,
// player path only). The guide's quality chapter judges the
// change by VALUE - a preset change counts when it moves
// quality - and only a PLAYER change counts: the accident's own
// write never passes through here (it saves directly, tagged
// Tutorial at its site).
void PawnNoteGraphicsAdjusted(int source, int qualityBefore, int qualityAfter) {
    if (source != PAWN_SRC_PLAYER) return;
    // Stage 3's potato reaction (§4): the player set quality to
    // its minimum - observed by VALUE, so a preset landing on the
    // minimum counts, judged outside the guide only (chapter 4
    // owns this ground while it runs; the accident's own write
    // never reaches this note at all). Once per session.
    if (PawnGuideState() != 1 && g_Pawn.tour != 1 && PawnAmbientGate()
        && qualityAfter == 0 && qualityBefore != qualityAfter && !g_PotatoSeen) {
        g_PotatoSeen = true; // consumed at observation, delivery or not
        PawnFamilyReactionPresent("guide_potato", UI_GRAPHICS, g_LastTickMs); // the reaction REUSES the chapter's line ID (§7); its identity is the reaction state, never the ID
    }
    if (PawnGuideState() != 1 || PawnGuideCursor() != 4) return;
    if (qualityBefore == qualityAfter) return;
    if ((g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT) && (g_Pawn.guide & PAWN_GUIDE_FLAG_OWED)) g_GuideQualityLatched = true; // the restoration: made, or deliberately not made - either way the player's own act, and the chapter may complete. OWED is the distinguisher: it stands only when the accident actually performed, so a forestalled chapter's later changes never latch it into a carry-on it did not earn
    else {
        // changed before the accident could perform:
        // forestalled - the player has already exercised the
        // control, so the chapter proceeds as the already-Low
        // case (builder's ruling on an interleaving the brief
        // does not pin; flagged in the Stage 2 note). The
        // handled outcome is PERSISTED (fix round, on
        // ChatGPT's ruling): the ACCIDENT flag stands with
        // OWED clear - the accident chapter handled without
        // the accident performing - behind the same checked
        // save as every other guide fact, so a restart cannot
        // resurrect an accident the player already
        // forestalled. A failed save rolls the flag back and
        // the outcome degrades to this session only: the
        // runtime flag still retires the accident here.
        g_GuideAccidentTried = true;
        if (!(g_Pawn.guide & PAWN_GUIDE_FLAG_ACCIDENT)) {
            int prev = g_Pawn.guide;
            g_Pawn.guide |= PAWN_GUIDE_FLAG_ACCIDENT;
            if (!SaveSettings()) g_Pawn.guide = prev;
        }
    }
}

// Stage 3's Rich reaction (§4): the player switched TO Rich and
// Rich actually took - the effective state, not the request.
// Once per session. Observed at the same call site as the note
// above (ui.cpp's GraphicsAdjust), outside the guide only.
void PawnNoteGraphicsRich(int source, bool richBefore, bool richAfter) {
    if (source != PAWN_SRC_PLAYER) return;
    if (PawnGuideState() == 1 || g_Pawn.tour == 1) return;
    if (!PawnAmbientGate()) return;
    if (!richAfter || richBefore) return; // a switch TO Rich, not away, not a no-op
    if (!RichActive()) return; // requested is not active: nothing to admire
    if (g_RichSeen) return;
    g_RichSeen = true; // consumed at observation, delivery or not
    PawnFamilyReactionPresent("react_rich", UI_GRAPHICS, g_LastTickMs);
}

// Stage 3's fiddle counting (§3, decision D1): ui.cpp calls this
// only after verifying a real value change completed on the
// current family page - its own act, not a rollback's, not a
// navigation's, never a Guider row's. Five in one family visit
// observe the fiddle event (or the again event, when the
// immediately preceding visit also reached five - decision D2);
// the pair share one budget per family visit, and the event is
// ambient: the global cooldown governs its delivery.
void PawnNoteFamilyAdjusted() {
    if (!PawnAmbientGate()) return; // while he is off, no family observation is taken (§3's gate paragraph)
    if (PawnGuideState() == 1 || g_Pawn.tour == 1) return; // the guide's habitat is its own: chapter-driven changes are not fiddling
    if (g_FiddleVisitSeen != g_FamilyVisit) { g_FiddleCount = 0; g_FiddleThisQualified = false; g_FiddleVisitSeen = g_FamilyVisit; } // safety alignment; the tick's family edge normally maintains this
    g_FiddleCount++;
    if (g_FiddleCount != PAWN_FIDDLE_THRESHOLD) return; // the event is REACHING five; further changes in the visit are not new events
    g_FiddleThisQualified = true; // the chain reads reaching, not delivery (D2): a cooldown-blocked or busy-stage first visit still arms the again
    if (g_FamilyAmbientVisit[AMBF_FIDDLE] == g_FamilyVisit) return; // the pair's shared budget for this visit is spent
    g_FamilyAmbientVisit[AMBF_FIDDLE] = g_FamilyVisit;
    PawnFamilyAmbientPresent(g_FiddlePrevQualified ? "menu_settings_again" : "menu_settings_fiddle", ui, g_LastTickMs);
}

// A committed resolution change IS a family adjustment (§3); its
// confirmation transaction lives in main.cpp, so the count is
// taken here, at the commit, never at the request.
void PawnNoteResolutionCommitted() { PawnNoteFamilyAdjusted(); }

// ------------------- Stage 3: the music observations (§3) -------------------
// A switch counts when it COMPLETES, by whichever path completes
// it. The completion feeds the bookkeeping unconditionally (the
// heard-set and the counter advance even while he is off - §2
// item 9); only the fifth completion's OBSERVATION is gated, and
// while he is off the moment passes unobserved and unqueued -
// the one-shot is spent either way.
static void PawnMusicSwitchCompleted(int toTrack) {
    if (!g_HeardInit) PawnHeardSeed();
    PawnHeardAdd(toTrack);
    g_MusSwitchCount++;
    if (g_MusSwitchCount == 5 && !g_MusSwitchSpent) {
        g_MusSwitchSpent = true; // the threshold moment is one-shot per Guider session, spent however it passes
        if (PawnAmbientGate()) g_PendSwitch = true; // observed only under the gate
    }
}

void PawnNoteManualSwitch(int toTrack) { PawnMusicSwitchCompleted(toTrack); }

// The poll's outcome, handed over by OnTimer between the poll
// and the tick. Inside the poll step the order is fixed (§2
// item 8): a manual completion is credited (above) BEFORE a
// rotation is observed (here). A rotation's bookkeeping (the
// heard-set) happens on every page; its OBSERVATION as the loop
// reaction happens only for a rotation on Main, under the gate,
// once per Main visit - a rotation landing elsewhere is never
// presented and never replayed on arrival.
void PawnNoteMusicPoll(const MusPollResult& r) {
    if (!g_HeardInit) PawnHeardSeed();
    if (r.manualTo >= 0) PawnMusicSwitchCompleted(r.manualTo);
    if (r.rotatedTo >= 0) {
        bool heard = r.rotatedTo < 16 && g_Heard[r.rotatedTo];
        PawnHeardAdd(r.rotatedTo);
        bool onMain = (ui == UI_MENU && menuPage == MenuPage::Main);
        if (heard && onMain && PawnAmbientGate()) {
            // the visit this observation belongs to (fix round,
            // P1): OnTimer hands the poll over BEFORE the tick,
            // so on the first callback after an arrival the
            // tick's visit increment has not run yet - the
            // observation is the INCOMING visit's, not the one
            // just left. Charging the old visit let a second
            // qualifying rotation pass the once-per-visit check
            // again inside the same visit.
            int visit = g_WasOnMain ? g_Visit : g_Visit + 1;
            if (g_MainAmbientVisit[AMBK_LOOP] != visit) {
                g_MainAmbientVisit[AMBK_LOOP] = visit; // consumed at observation
                g_PendLoop = true;
            }
        }
    }
}

// ------------------- Stage 3: the game-end recorder (§5) -------------------
// The recorder watches ONE game: the one the most recent
// user-facing fresh-game action started against the AI. It is
// armed with a SNAPSHOT (the human's colour, from the mode at
// the start) because the live mode can change mid-game - the
// A/C toggles can turn the AI off after the snapshot was taken,
// and classification reads the snapshot, never the live mode.
// It records at most one result, into a one-line slot whose
// lifecycle is its own: fresh-game actions never touch the slot,
// Reset clears it, and the next Main arrival arbitrates it.
static bool g_RecArmed = false;
static bool g_RecHumanWhite = true;
static bool g_RecQueenLost = false;
static bool g_RecLatched = false;   // this game has recorded (or is recording) its one result
static bool g_RecSuppress = false;  // a PGN import transaction is running: notes are inert
static bool g_RecSavedArmed = false, g_RecSavedHumanWhite = true, g_RecSavedQueen = false, g_RecSavedLatched = false; // the import transaction's saved copy
static bool g_ResultSlotPending = false;
static const char* g_ResultSlotLine = nullptr;

void PawnNoteFreshGame() {
    // Disarm/replace FIRST, in both modes (§5.3): a stale latch
    // or queen fact from the previous game can never leak into
    // the new one. Against the AI the recorder arms with a fresh
    // snapshot; two-player leaves it disarmed. The pending
    // result slot is NOT touched: it has its own lifecycle.
    g_RecArmed = false;
    g_RecQueenLost = false;
    g_RecLatched = false;
    if (aiEnabled) {
        g_RecArmed = true;
        g_RecHumanWhite = !aiPlaysWhite;
    }
}

static void PawnRecordFinish(bool resignFast) {
    if (!g_RecArmed || g_RecLatched || g_RecSuppress) return;
    if (!gameOver) return;
    g_RecLatched = true;
    const char* id;
    if (g_RecQueenLost) id = "end_queen_lost"; // the queen fact outranks the manner of the ending
    else if (resignFast) id = "end_resign_fast";
    else if (gameResult == "1/2-1/2") id = "end_draw";
    else {
        bool whiteWon = (gameResult == "1-0");
        id = (whiteWon == g_RecHumanWhite) ? "end_win" : "end_lose";
    }
    g_ResultSlotPending = true; // latest wins: a newer record replaces an undelivered older one
    g_ResultSlotLine = id;
}

void PawnNoteGameFinished() { PawnRecordFinish(false); }

void PawnNoteGameResigned(bool whiteResigned, int plies) {
    // Only the SNAPSHOTTED human's own quick resignation is a
    // fast resignation; the former AI side resigning (the
    // A-toggle case) is a human win, classified by the generic
    // path - never end_resign_fast.
    bool fast = (whiteResigned == g_RecHumanWhite) && plies < 20;
    PawnRecordFinish(fast);
}

void PawnNoteQueenCapture(int source, int capturedCode) {
    if (!g_RecArmed || g_RecSuppress) return;
    if (source != PAWN_SRC_SYSTEM) return; // the fact is the AI capturing, judged at the capture itself
    int humanQueen = g_RecHumanWhite ? QUEEN : -QUEEN; // piece codes: positive is White (Staunton.h)
    if (capturedCode == humanQueen) g_RecQueenLost = true;
}

void PawnRecorderImportBegin() {
    g_RecSavedArmed = g_RecArmed;
    g_RecSavedHumanWhite = g_RecHumanWhite;
    g_RecSavedQueen = g_RecQueenLost;
    g_RecSavedLatched = g_RecLatched;
    g_RecSuppress = true; // the import's internal restarts and instant moves never record
}

void PawnRecorderImportEnd(bool success) {
    g_RecSuppress = false;
    if (success) {
        g_RecArmed = false; // a loaded game is never eligible
        g_RecQueenLost = false;
        g_RecLatched = false;
    } else {
        g_RecArmed = g_RecSavedArmed; // failure restores the transaction's saved state whole
        g_RecHumanWhite = g_RecSavedHumanWhite;
        g_RecQueenLost = g_RecSavedQueen;
        g_RecLatched = g_RecSavedLatched;
    }
    // the slot is not part of the transaction: it survives either way
}

// The offer's answers, the defer's checked discipline - with
// the crash-safety contract on Now: the FULL start record
// (offer answered, guide In progress at chapter 0, accident
// history cleared) is saved BEFORE the question line is
// dismissed, so a close at any later moment resumes inside the
// guide rather than at a half-started one. If the save fails,
// the whole guide record rolls back and the question stays up.
static void PawnAnswerGuideOffer(bool now, int nowMs) {
    if (g_GuideShow != GSHOW_OFFER) return;
    int prev = g_Pawn.guide;
    if (now) {
        g_Pawn.guide = (prev & ~(PAWN_GUIDE_OFFER_MASK << PAWN_GUIDE_OFFER_SHIFT)) | (1 << PAWN_GUIDE_OFFER_SHIFT);
        PawnGuideWrite(1, 0, true); // a fresh run: accident and done flags reset; the joke flags and natural_ever are history and stay
        if (!SaveSettings()) { g_Pawn.guide = prev; return; }
        PawnGuideClearShow();
        g_GuideOfferUp = false;
        PawnDismissLine(nowMs);
    } else {
        g_Pawn.guide = (prev & ~(PAWN_GUIDE_OFFER_MASK << PAWN_GUIDE_OFFER_SHIFT)) | (2 << PAWN_GUIDE_OFFER_SHIFT);
        if (!SaveSettings()) { g_Pawn.guide = prev; return; }
        PawnGuideClearShow();
        g_GuideOfferUp = false;
        PawnDismissLine(nowMs);
        g_GuideLaterOwed = true; // his acknowledgement presents at the next service tick
    }
}

static void PawnGuideService(int nowMs) {
    if (g_Pawn.consent != 1 || !g_Pawn.enabled) return;
    if (g_Flow != FLOW_NONE) return; // onboarding outranks him everywhere (the tour's own rule)
    if (g_Pawn.tour == 1) return;    // the exclusion guard, guide side: while the tour runs the guide presents nothing - the transitions already refuse the pair; a restored pair must not make both speak
    bool onSettings = (ui == UI_SETTINGS);
    bool onGraphics = (ui == UI_GRAPHICS);
    if (!onSettings && !onGraphics) return; // the tick calls this only inside the family; the guard keeps the contract honest

    if (!PawnFamilyLayoutViable(winW, winH, onGraphics ? 1 : 0)) {
        // no placement: no presence AND no guide activity (fix
        // round, P1). The presence gate has always refused to
        // draw him at a collapsed size; the service now refuses
        // to act there too - no new presentation starts and no
        // guide action performs (the quality accident above
        // all: it must never save a setting he is not on screen
        // to explain). A show already up is suspended and
        // stopped with the same discipline as leaving the
        // family, so the typewriter later in PawnTick has
        // nothing invisible left to advance. A dismissal
        // already taken is not processed here either: like a
        // departure, it waits for his return to a viable size.
        if (g_GuideShow != GSHOW_NONE && !g_GuideSuspended && g_Dlg.active && g_Dlg.line && g_GuideShowId && strcmp(g_Dlg.line->id, g_GuideShowId) == 0) {
            g_GuideSuspendedMid = !g_Dlg.complete;
            g_GuideSuspended = true;
            PawnDialogueStop();
        }
        return;
    }

    if (g_GuideShow != GSHOW_NONE) {
        if (g_GuideSuspended) {
            // back in the family after a suspension: the show
            // resumes where the page change cut it - re-spoken
            // if it was mid-delivery, restored finished if it
            // had completed. A show whose home is the other
            // family page stays suspended until that page.
            if (PawnGuideShowHome(g_GuideShow, g_GuideShowChapter) != ui) return;
            bool mid = g_GuideSuspendedMid;
            int kind = g_GuideShow; const char* id = g_GuideShowId; int chapter = g_GuideShowChapter;
            g_GuideSuspended = false; g_GuideSuspendedMid = false;
            bool ok = mid ? PawnGuideSpeakAs(kind, id, nowMs) : PawnGuideReshowAs(kind, id, nowMs);
            if (ok && kind == GSHOW_CHAPTER) g_GuideShowChapter = chapter;
            if (!ok) g_GuideSuspended = true; // could not resume (a higher line holds the stage): stay suspended and retry
            return;
        }
        if (g_Dlg.active && g_Dlg.line && g_GuideShowId && strcmp(g_Dlg.line->id, g_GuideShowId) == 0
            && PawnGuideShowHome(g_GuideShow, g_GuideShowChapter) != ui) {
            // the show is up on the WRONG family page (fix
            // round, P2): a hop the tick's family edge never
            // observed - Settings to Graphics between ticks,
            // through Main or not - left it standing here, and
            // the suspension branch above only ever runs for a
            // show already marked. Home is enforced every tick:
            // suspend it with the departure discipline and let
            // it wait for its page. A show whose line was
            // already dismissed is not this - its processing
            // below is page-independent by design (the offer's
            // suppression above all).
            g_GuideSuspendedMid = !g_Dlg.complete;
            g_GuideSuspended = true;
            PawnDialogueStop();
            return;
        }
        if (g_Dlg.active && g_Dlg.line && g_GuideShowId && strcmp(g_Dlg.line->id, g_GuideShowId) == 0) {
            // chapter 4's carry-on (the LAW): the player changed
            // quality while the instruction was still up - once
            // the line has finished delivering, it retires by
            // itself and its dismissal is processed below, with
            // no click on him. Pure comments never do this.
            if (g_GuideShow == GSHOW_CHAPTER && g_GuideShowChapter == 4 && g_GuideQualityLatched && g_Dlg.complete) PawnDialogueStop();
            else { g_GuideShowSeen = true; return; }
        }
        if (g_Dlg.active) return; // a different line holds the stage: wait
        // ---- the dismissal processing ----
        int kind = g_GuideShow; const char* id = g_GuideShowId; int chapter = g_GuideShowChapter; bool seen = g_GuideShowSeen;
        if (kind != GSHOW_OFFER && PawnGuideShowHome(kind, chapter) != ui) {
            // a dismissed show's PROCESSING is home-bound too
            // (fix round 3, P2): the boundary predicate guards
            // the bubble while the line is up, but the follow-ups
            // a dismissal triggers are durable facts - chapter
            // 9's processing writes the done marker and starts
            // guide_done; guide_done's processing consumes the
            // complaints one-shot. Processed on the wrong page,
            // those facts persist for a delivery the boundary
            // rightly hides - and an exit before the next tick
            // would restore guide_done as a finished bubble the
            // player never received. So the show simply stays
            // pending here: nothing is cleared, nothing is
            // consumed, and the return to its home page
            // processes the same dismissal - the player is never
            // asked to dismiss twice. The offer is the standing
            // exception: its suppression is page-independent by
            // design (below).
            return;
        }
        PawnGuideClearShow();
        if (seen) {
            switch (kind) {
                case GSHOW_OFFER: {
                    // a plain dismissal is an answer too:
                    // suppression, recorded checked - and
                    // page-independent within the family, so it
                    // lands even if the player has already moved
                    // to Graphics. A failed save re-presents the
                    // question fresh rather than losing the
                    // answer or suppressing on a guess.
                    int prev = g_Pawn.guide;
                    g_Pawn.guide = (prev & ~(PAWN_GUIDE_OFFER_MASK << PAWN_GUIDE_OFFER_SHIFT)) | (3 << PAWN_GUIDE_OFFER_SHIFT);
                    if (!SaveSettings()) { g_Pawn.guide = prev; PawnGuideSpeakAs(GSHOW_OFFER, "guide_offer", nowMs); return; }
                    g_GuideOfferUp = false;
                    break;
                }
                case GSHOW_LATER: break; // a comment: nothing follows it
                case GSHOW_JOKE: break;  // one-shots: their flags were set at presentation
                case GSHOW_CHAPTER: {
                    if (chapter == 4 && (g_Pawn.guide & PAWN_GUIDE_FLAG_OWED)) {
                        g_GuidePotatoOwed = true; // the accident's second half is owed before the cursor moves; the presentations below speak it
                        g_GuideAccidentLineDone = true; // and the chapter has spoken: from here it waits for the latch alone
                        break;
                    }
                    if (chapter == 9) {
                        // the done sequence's marker transaction
                        // comes FIRST: guide_done is delivered
                        // only with FLAG_DONE standing behind it
                        if (!PawnGuideMarkDonePresented()) { PawnGuideReshowChapter(9, nowMs); return; }
                        if (PawnGuideSpeakAs(GSHOW_DONE, "guide_done", nowMs)) return;
                        break; // could not speak: FLAG_DONE stands, and the presentations below restore it finished
                    }
                    if (!PawnGuideAdvanceChapter()) { PawnGuideReshowChapter(chapter, nowMs); return; } // save failed: the line returns finished, its next dismissal retries
                    break;
                }
                case GSHOW_POTATO: {
                    if (g_GuideQualityLatched) {
                        if (!PawnGuideAdvanceChapter()) { PawnGuideReshowAs(GSHOW_POTATO, "guide_potato", nowMs); return; }
                        g_GuideAccidentTried = false; g_GuideQualityLatched = false; g_GuideAccidentLineDone = false;
                    }
                    // not latched: the potato stays dismissed and
                    // the chapter completes when the latch lands
                    // (the presentations check it every tick)
                    break;
                }
                case GSHOW_DONE: {
                    if (!(g_Pawn.guide & PAWN_GUIDE_FLAG_JOKE_COMPLAINTS)) {
                        g_Pawn.guide |= PAWN_GUIDE_FLAG_JOKE_COMPLAINTS; // set at presentation, persisted by the completion transaction below or the next checked save
                        if (PawnGuideSpeakAs(GSHOW_DONE_JOKE, "joke_complaints", nowMs)) return;
                    }
                    if (!PawnGuideComplete()) { PawnGuideReshowAs(GSHOW_DONE, "guide_done", nowMs); return; }
                    break;
                }
                case GSHOW_DONE_JOKE: {
                    if (!PawnGuideComplete()) { PawnGuideReshowAs(GSHOW_DONE_JOKE, "joke_complaints", nowMs); return; }
                    break;
                }
                default: break;
            }
        }
        if (g_Dlg.active) return; // the processing put a line up (a reshow, the done sequence): done for this tick
    }

    // ---- the presentations ----
    if (g_Dlg.active) return;
    if (PawnGuideState() == 0 && PawnGuideOffer() == 0) {
        // the offer: asked on the Settings page only, and only
        // while the tour is not running (the guard above has
        // already returned for that pair)
        if (!onSettings) return;
        if (PawnGuideSpeakAs(GSHOW_OFFER, "guide_offer", nowMs)) g_GuideOfferUp = true;
        return;
    }
    if (g_GuideLaterOwed) {
        if (!onSettings) return; // its home is the Settings page where the question was asked
        if (PawnGuideSpeakAs(GSHOW_LATER, "guide_later", nowMs)) g_GuideLaterOwed = false;
        return;
    }
    if (PawnGuideState() != 1) return;
    int cursor = PawnGuideCursor();
    if (cursor >= 10) return;
    if (cursor == 9 && (g_Pawn.guide & PAWN_GUIDE_FLAG_DONE)) {
        // a restart found the done marker standing with the
        // sequence unfinished: guide_done is restored as a
        // finished bubble, never re-delivered
        PawnGuideReshowAs(GSHOW_DONE, "guide_done", nowMs);
        return;
    }
    if (g_GuidePotatoOwed) {
        if (!onGraphics) return; // the potato speaks where the accident happened
        if (PawnGuideSpeakAs(GSHOW_POTATO, "guide_potato", nowMs)) g_GuidePotatoOwed = false;
        return;
    }
    if (cursor == 4 && (g_Pawn.guide & PAWN_GUIDE_FLAG_OWED) && g_GuideQualityLatched) {
        // the latch alone completes chapter 4: the potato was
        // dismissed on an earlier visit and the player changed
        // quality on this one - no dismissal is pending, so the
        // advance happens here (the LAW: his request, once
        // fulfilled, moves his dialogue on by itself)
        if (PawnGuideAdvanceChapter()) { g_GuideAccidentTried = false; g_GuideQualityLatched = false; g_GuideAccidentLineDone = false; }
        return;
    }
    if (cursor == 4 && g_GuideAccidentLineDone) return; // the accident's chapter has spoken and its potato has been seen: it waits for the latch alone - the standing focus must not re-present its line
    const PawnChapterDef& ch = kPawnChapters[cursor];
    if (ui != ch.page) return; // chapters speak only on their home page; a chapter whose page the player is not on waits
    if (cursor == 0 && !(g_Pawn.guide & PAWN_GUIDE_FLAG_JOKE_BUBBLE)) {
        // the opening joke: the guide's first breath on the
        // Settings page, before the first chapter - it needs no
        // focus (his presence is the occasion). Its flag is set
        // at presentation, the accepted one-shot pattern.
        g_Pawn.guide |= PAWN_GUIDE_FLAG_JOKE_BUBBLE;
        if (PawnGuideSpeakAs(GSHOW_JOKE, "joke_bubble", nowMs)) return;
    }
    if (g_GuideFocusPage != ch.page || PawnTargetForRow(g_GuideFocusPage, g_GuideFocusRow) != ch.target) return; // the chapter waits for its focus
    if (cursor == 0 && !(g_Pawn.guide & PAWN_GUIDE_FLAG_JOKE_BUDGET)) {
        // the budget joke rides chapter 0's first focus, before
        // its line: the player's first walk to the volume rows
        // is its occasion
        g_Pawn.guide |= PAWN_GUIDE_FLAG_JOKE_BUDGET;
        if (PawnGuideSpeakAs(GSHOW_JOKE, "joke_budget", nowMs)) return;
    }
    if (cursor == 4) PawnGuidePerformAccident(); // the accident performs at its chapter's focus, before the instruction line speaks
    PawnGuideSpeakChapter(cursor, nowMs);
}

// ----------------------------- presence + the frame tick -----------------------------
// (g_WasOnMain is declared with g_Visit above - the music note reads it.)
static int g_MainSinceMs = 0;
static int g_LastInputMs = 0;
static bool g_OffBackPending = false;
static int g_PokeIdx = 0;
static int g_LastPokeMs = -100000;

bool PawnPresent() {
    if (g_Pawn.consent == 1) return g_Pawn.enabled != 0;
    if (g_Pawn.consent == 0) return g_Flow != FLOW_NONE;
    return g_Flow == FLOW_NO; // Declined: he stays only until optin_no has been delivered
}

void PawnNoteInput(int nowMs) { g_LastInputMs = nowMs; }

// The Quit dwell's reset is an EVENT, not a sample (fix round,
// P2): ui.cpp calls this at the actual selection-change paths -
// the menu arrow keys, hover and clicks - at the moment the
// Main selection changes, so a move away from Quit and back
// BETWEEN two ticks still restarts the dwell (decision D4: the
// dwell resets on selection changes). The tick's own sampling
// remains only as the dwell's start and as a backstop.
void PawnNoteMainSelectionChanged() { g_QuitSinceMs = -1; }

// Silence everything, immediately: dialogue stopped (blips via
// the safe release), duck released smoothly. Presence itself is
// the caller's business (the state gate already covers it).
static void PawnSilence(int nowMs) {
    PawnFamilyReactionStop(); // a presenting family reaction is presentation too, stopped by its own state first (§9.6 rule 2's permitted stops) - before the generic stop below, so no line-ID test ever has to judge it
    PawnDialogueStop();
    PawnTourOnSilence();
    PawnGuideStopPresentation(); // the guide's presentation dies with the rest of him; its PROGRESS is untouched (the brief's family rule) - the stop helper also sees the joke lines the old flag clear could not
    g_GuideRowEndArmed = false; // the guide row's armed End is presentation too (fix round, P2): PawnRuntimeClear already cleared it - silence must not leave a stale End armed for his return
    PawnDuckForceRelease(nowMs);
}

// Processing for one consumed Main ambient event (Stage 3 §2
// item 2): the cooldown decides the timestamp - a permitted
// processing advances it immediately, delivery or not - and
// delivery is attempted only into a free stage, on a visit the
// game-end result does not own, while he is present.
// deliverable=false is the off-Main processing (§3's deferred
// switch rule): the cooldown step still runs, delivery never does.
static void PawnAmbientProcess(const char* lineId, int nowMs, bool deliverable) {
    if (nowMs - g_AmbientLastMs < PAWN_AMBIENT_COOLDOWN_MS) return; // blocked: consumed, the timestamp unmoved
    g_AmbientLastMs = nowMs;
    if (!deliverable) return;
    if (!PawnPresent()) return;
    if (g_ResultVetoVisit == g_Visit) return; // the result owns this visit (§5.3 step 5's veto, applied after the cooldown decision)
    if (g_Dlg.active || g_Flow != FLOW_NONE) return; // stage busy (§2 items 4/7): discarded, the timestamp stands
    PawnSpeak(lineId, PRIO_IDLE, nowMs);
}

void PawnTick(int nowMs) {
    g_LastTickMs = nowMs;
    if (!g_HeardInit) PawnHeardSeed(); // the heard-set is created at session start, seeded with the then-active track, before any rotation can be observed (§3); Reset reseeds it instead
    if (ui != UI_GAME && g_TourWasInGamePage) {
        // leaving the game page (the pause menu's exits, above
        // all) ends the tour's on-screen game context: a
        // game-context line dies with its page - it is re-offered
        // in the next context, never carried into the menus.
        // tut_done is the exception: context-free, it stays for
        // its dismissal wherever presence resumes
        if (g_TourShow != TSHOW_NONE && g_TourShow != TSHOW_DONE && g_Dlg.active && g_Dlg.line && g_TourShowId && strcmp(g_Dlg.line->id, g_TourShowId) == 0) {
            PawnDialogueStop();
            PawnTourClearShow();
        }
    }
    if (ui == UI_GAME && !g_TourWasInGamePage && g_TourInGame) g_TourContextId++; // returning to the tour game (a pause trip and back) is a fresh context: the pending beat is offered again
    g_TourWasInGamePage = (ui == UI_GAME);
    bool onMain = (ui == UI_MENU && menuPage == MenuPage::Main);
    bool mainArrival = onMain && !g_WasOnMain;
    if (mainArrival) {
        g_Visit++;
        g_MainSinceMs = nowMs;
        g_LastInputMs = nowMs;
        g_TourContextId++; // a new Main visit is a new tour context (offers refresh)
        PawnTourDeparture(); // arriving at Main ends the tour-game context, if there was one
        // §5.3 step 2, internally ordered: the day stamp and the
        // two arrival observations. (a) the previous stamp is
        // read and the gap computed from it alone; (b) the
        // return event is latched under the gate; (c) the stamp
        // itself is bookkeeping - it advances silently whenever
        // consent is accepted (either enablement, decision D7),
        // through a checked save whose failure rolls the runtime
        // value back so the same gap is re-evaluated next
        // arrival, and it never moves backwards; (d) the bug-
        // chapters joke is observed and consumed under the gate.
        {
            int prevStamp = g_Pawn.stats;
            int today = PawnTodayStamp();
            int gap = (prevStamp != 0 && today != 0) ? PawnStampOrdinal(today) - PawnStampOrdinal(prevStamp) : 0;
            if (gap < 0) gap = 0; // a backwards clock yields no gap and no update
            if (gap >= 2 && PawnAmbientGate()) g_PendReturn = true; // latched now, processed at step 5 - it survives even a failed stamp write below
            if (g_Pawn.consent == 1 && today != 0 && (prevStamp == 0 || PawnStampOrdinal(today) > PawnStampOrdinal(prevStamp))) {
                int prev = g_Pawn.stats;
                g_Pawn.stats = today;
                if (!SaveSettings()) g_Pawn.stats = prev; // rollback: the old stamp stands (§7)
            }
            if (PawnAmbientGate() && !(g_Pawn.guide & PAWN_GUIDE_FLAG_BUGS_SPENT) && PawnTourNaturalEver() && PawnGuideNaturalEver()) {
                g_Pawn.guide |= PAWN_GUIDE_FLAG_BUGS_SPENT; // consumed NOW, in the runtime mirror; it persists with the next checked save (§6)
                g_PendJoke = true;
            }
        }
    }
    if (!onMain && g_WasOnMain) {
        // a beat-0 detour (owner's addition, 2 Dec): he asked
        // for a new game and the player went somewhere else
        // instead - each destination earns its own comment,
        // delivered on the return to Main. Session-only, once
        // per destination per tour run; the New Game page is
        // compliance, not a detour, and the pause menu's pages
        // never pass through this edge
        if (PawnTourStateOn() && PawnBeatCursor() == 0) {
            int bit = ui == UI_SETTINGS ? 1 : ui == UI_GRAPHICS ? 2 : ui == UI_CONTROLS ? 4 : 0;
            if (bit && !(g_TourDetourSeen & bit) && !g_TourDetourLine) {
                g_TourDetourSeen |= bit;
                g_TourDetourLine = bit == 1 ? "tut_detour_settings" : bit == 2 ? "tut_detour_graphics" : "tut_detour_controls";
            }
        }
        // leaving the Main page ends any delivery where it stands
        // - with one exception: tut_done, the tour's one
        // context-free line, is left standing when it is up, so
        // its dismissal (and the completion record that rides on
        // it) survives the page change in either direction
        bool tourDoneUp = (g_TourShow == TSHOW_DONE && g_Dlg.active && g_Dlg.line && g_TourShowId && strcmp(g_Dlg.line->id, g_TourShowId) == 0);
        if (!tourDoneUp) {
            if (g_Dlg.active) {
                bool wasComplete = g_Dlg.complete;
                PawnDialogueStop();
                if (g_Flow != FLOW_NONE) {
                    // the no-repeat rule: only a line cut MID-delivery
                    // counts as interrupted and may be spoken again on
                    // return. A line that had completed delivery is
                    // restored as a finished bubble instead
                    // (PawnFlowService), never re-delivered.
                    g_StepInterrupted = !wasComplete;
                    g_StepWasComplete = wasComplete;
                    g_FlowLineUp = false;
                }
                if (g_TourShow != TSHOW_NONE) PawnTourClearShow(); // a tour line is context-bound: it is re-offered in the next context, never carried over
            }
            // The active-play boundary, stated narrowly: no new Pawn
            // delivery or duck may begin during active play. An
            // already-active duck may only complete its short
            // restoration to the player's normal music volume after
            // leaving the Main menu - which is what this force
            // release starts, and why PawnDuckService (below) keeps
            // running off-Main until the gain is back at 1.
            PawnDuckForceRelease(nowMs);
        }
    }
    g_WasOnMain = onMain;

    // the family visit counter (Phase 3): a continuous presence
    // inside Settings/Graphics is one visit - moving between the
    // two pages continues it, leaving the family ends it. The
    // guide's service and Stage 3's focus budgets key off it
    bool inFamily = (ui == UI_SETTINGS || ui == UI_GRAPHICS);
    if (inFamily && !g_WasInFamily) {
        g_FamilyVisit++;
        // the fiddle chain folds the visit that just ended into
        // its carrier (decision D2) before the new visit counts:
        // the carrier remembers whether the immediately preceding
        // visit reached the threshold
        g_FiddlePrevQualified = g_FiddleThisQualified;
        g_FiddleThisQualified = false;
        g_FiddleCount = 0;
        g_FiddleVisitSeen = g_FamilyVisit;
    }
    // a Stage 3 family reaction's page discipline (§9.6 rule 1):
    // any tick that finds it away from its home page - the other
    // family page, Main, anywhere - stops and discards it, and a
    // layout collapse under it discards it the same way; the
    // budget stays spent either way. A reaction whose line has
    // ended on its home page is simply over.
    if (g_FamReact.active) {
        if (!inFamily || g_FamReact.homePage != ui) PawnFamilyReactionStop();
        else if (!PawnFamilyLayoutViable(winW, winH, ui == UI_GRAPHICS ? 1 : 0)) PawnFamilyReactionStop();
        else if (!g_Dlg.active || !g_Dlg.line || g_Dlg.line->id != g_FamReact.lineId) g_FamReact = PawnFamilyReactionState();
    }
    if (!inFamily && g_WasInFamily && g_GuideShow != GSHOW_NONE && g_Dlg.active && g_Dlg.line && g_GuideShowId && strcmp(g_Dlg.line->id, g_GuideShowId) == 0) {
        // leaving the family suspends the guide's show where it
        // stands: its line dies with the page, and the service
        // resumes it on return - re-spoken if it was cut
        // mid-delivery, restored finished if it had completed
        // (the no-repeat rule, on the family pages). A show
        // whose line was already dismissed is not suspended:
        // its dismissal is simply processed on the return to
        // its home page (fix round 3).
        g_GuideSuspendedMid = !g_Dlg.complete;
        g_GuideSuspended = true;
        PawnDialogueStop();
    }
    g_WasInFamily = inFamily;
    if (inFamily) PawnGuideService(nowMs);

    if (onMain) {
        if (g_Pawn.consent == 0 && g_Flow == FLOW_NONE) {
            // a safe Main-menu visit with consent Unasked starts
            // (or resumes) onboarding; a saved language resumes at
            // the question, never a replayed greeting
            PawnFlowSetStep(g_Pawn.lang == 0 ? FLOW_OPTIN : FLOW_GREET);
        }
        if (g_Pawn.consent == 1 && g_Pawn.defer == 0 && g_Pawn.enabled && g_Flow == FLOW_NONE) {
            // the defer question, for a player who accepted
            // before it existed (or who closed the app with it
            // unanswered): it opens at the next safe Main visit
            // and resumes here until it is answered - dismissal
            // is not an answer. While he is switched off the
            // question waits with the rest of him
            PawnFlowSetStep(FLOW_DEFER);
        }
        PawnFlowService(nowMs);
        PawnTourService(nowMs, true);
        // §5.3 step 4: a pending game-end result is arbitrated on
        // the arrival tick, after onboarding and the tour have
        // had the stage. It is the visit's first-class event: on
        // a free stage it is presented (and owns the visit
        // against ambient delivery); a protected stage or a
        // disabled arrival spends it, undelivered.
        if (mainArrival && g_ResultSlotPending) {
            g_ResultSlotPending = false;
            const char* id = g_ResultSlotLine;
            g_ResultSlotLine = nullptr;
            bool protectedStage = g_Flow != FLOW_NONE || g_Dlg.active || g_TourShow != TSHOW_NONE;
            if (PawnAmbientGate() && !protectedStage && id && PawnSpeak(id, PRIO_TOUR, nowMs)) g_ResultVetoVisit = g_Visit;
        }
        // §5.3 step 5: the already-observed ambient events are
        // processed in §2 item 8's fixed order - return, the
        // joke, the Quit dwell, the idle, then the audio poll's
        // outcomes (the switch before the loop). The order
        // applies on EVERY Main tick, not just the arrival tick
        // (the approval's binding implementation note).
        // Observations taken here (quit, idle) require the §2
        // item 9 gate; latched events were gated when they
        // latched. The remaining greeting (off_back) follows.
        if (g_PendReturn) { g_PendReturn = false; PawnAmbientProcess("menu_return", nowMs, true); }
        if (g_PendJoke) { g_PendJoke = false; PawnAmbientProcess("dev_bugs_chapters", nowMs, true); }
        if (mainMenuSel == 6) { if (g_QuitSinceMs < 0) g_QuitSinceMs = nowMs; } // the Quit dwell's START, sampled from the live selection; its RESET is an event at the selection-change paths (PawnNoteMainSelectionChanged) - this sample is only the backstop
        else g_QuitSinceMs = -1; // not on Quit at the sample: no dwell (the event reset above normally lands first)
        if (PawnAmbientGate() && g_QuitSinceMs >= 0 && nowMs - g_QuitSinceMs >= PAWN_QUIT_DWELL_MS && g_MainAmbientVisit[AMBK_QUIT] != g_Visit) {
            g_MainAmbientVisit[AMBK_QUIT] = g_Visit; // observed: consumed, delivered or not
            PawnAmbientProcess("menu_quit_hover", nowMs, true);
        }
        if (PawnAmbientGate() && g_MainAmbientVisit[AMBK_IDLE] != g_Visit) {
            int idleSince = g_LastInputMs > g_MainSinceMs ? g_LastInputMs : g_MainSinceMs;
            if (g_LastLineEndMs > idleSince) idleSince = g_LastLineEndMs;
            if (nowMs - idleSince >= PAWN_IDLE_SPEAK_MS) {
                g_MainAmbientVisit[AMBK_IDLE] = g_Visit; // observed at the threshold even on a busy stage (§2 item 4): consumed, and it does not fire later in the visit
                PawnAmbientProcess("menu_idle_long", nowMs, true);
            }
        }
        if (g_PendSwitch) { g_PendSwitch = false; PawnAmbientProcess("menu_music_switch", nowMs, true); }
        if (g_PendLoop) { g_PendLoop = false; PawnAmbientProcess("menu_music_loop", nowMs, true); }
        if (g_OffBackPending && g_Flow == FLOW_NONE && !g_Dlg.active && PawnPresent()) {
            if (PawnPostReaction(TRIG_OFF_BACK, PAWN_SRC_SYSTEM, nowMs, g_Visit)) g_OffBackPending = false;
        }
    }
    if (!onMain) {
        g_QuitSinceMs = -1; // leaving Main resets the Quit dwell
        if (g_PendSwitch) {
            // §3's off-Main deferred-switch rule: an event that
            // completed away from Main is processed at the first
            // tick after its completion (the cooldown step runs)
            // but never presented, and never replayed on arrival
            g_PendSwitch = false;
            PawnAmbientProcess("menu_music_switch", nowMs, false);
        }
    }

    if (ui == UI_GAME) {
        // the tour's game-over edges. Presence itself cuts the
        // moment the game ends (the gate reads gameOver
        // directly); these edges handle the bookkeeping: an
        // undelivered one-shot belonged to the game that just
        // ended, a game-context line dies with its game, and a
        // fresh game begun in place renews the context so the
        // pending beat is offered again. tut_done is the one
        // exception - context-free, it is left for its dismissal
        // wherever presence resumes
        if (gameOver && !g_PrevGameOverTour) {
            if (g_TourInGame) g_TourGameEnded = true;
            g_TourPendingLine = nullptr;
            if (g_TourShow != TSHOW_NONE && g_TourShow != TSHOW_DONE && g_Dlg.active && g_Dlg.line && g_TourShowId && strcmp(g_Dlg.line->id, g_TourShowId) == 0) {
                PawnDialogueStop();
                PawnTourClearShow();
            }
        }
        if (!gameOver && g_PrevGameOverTour && g_TourInGame) {
            g_TourGameEnded = false;
            g_TourContextId++;
        }
        g_PrevGameOverTour = gameOver;
        PawnTourService(nowMs, false);
    }

    // the typewriter: elapsed time, advancing by decoded
    // characters - and the delivery blips that follow it
    if (g_Dlg.active && !g_Dlg.complete && settings.uianim) {
        int want = (nowMs - g_Dlg.startMs) / PAWN_TYPE_MS;
        if (want > g_Dlg.totalChars) want = g_Dlg.totalChars;
        if (want > g_Dlg.revealed) {
            g_Dlg.revealed = want;
            int targetBlips = want / PAWN_BLIP_EVERY;
            while (g_Dlg.blipsFired < targetBlips) {
                PawnFireBlip(g_Dlg.line->mood, g_Dlg.blipsFired);
                g_Dlg.blipsFired++;
            }
        }
        if (want >= g_Dlg.totalChars) {
            g_Dlg.complete = true;
            g_LastLineEndMs = nowMs;
            // natural completion is not an interruption: the
            // final blip is left to finish on its own. Forced
            // stops are for interruption (a click completing the
            // line early), disable, reset and menu exit.
        }
    }
    PawnDuckService(nowMs);
}

// ----------------------------- the reset -----------------------------
// Bench-style one-shot: the Settings action arms pawnreset with a
// checked save, then the shared consumer runs immediately - no
// restart. Startup consumes an armed flag the same way. The
// consumer restores the one state object to its initial value,
// clears the runtime, then saves + verifies the COMPLETE reset
// state in the file; if that save fails, the file still holds
// pawnreset=1 and startup consumes it again (the reset is
// idempotent). The request reports which stage failed - arm,
// save or verify - because "nothing was changed" is true only
// of the first. Player settings are never touched: the save
// writes back the loaded values with only the pawn keys changed.
static void PawnRuntimeClear() {
    PawnFamilyReactionStop(); // a presenting reaction dies with the rest of him, by its own state (§9.6)
    PawnDialogueStop();
    g_Flow = FLOW_NONE;
    g_FlowLineUp = false;
    g_StepSpoken = false;
    g_StepInterrupted = false;
    g_StepWasComplete = false;
    g_OffBackPending = false;
    g_GuideRowEndArmed = false;
    PawnGuideRuntimeReset(); // the guide's whole session runtime clears with the rest of him (show, suspension, focus, accident bookkeeping)
    g_PokeIdx = 0;
    g_LastPokeMs = -100000;
    for (int i = 0; i < 4; i++) { g_LastReactionMs[i] = -100000; g_ReactionVisit[i] = -1; }
    PawnTourRuntimeReset(); // the tour's session runtime clears with the rest of him
    g_PrevGameOverTour = false;
    g_TourWasInGamePage = false;
    // Stage 3's runtime clears with the rest of him (§9 constraint
    // 2): the ambient timestamp and every visit budget, the
    // pending observations, the fiddle counter and its chain
    // carrier, the session counters and latches, the heard-set
    // (cleared and reseeded), the recorder and the result slot.
    g_AmbientLastMs = -1000000;
    for (int i = 0; i < 3; i++) { g_MainAmbientVisit[i] = -1; g_FamilyAmbientVisit[i] = -1; }
    g_PendReturn = g_PendJoke = g_PendSwitch = g_PendLoop = false;
    g_QuitSinceMs = -1;
    g_ResultVetoVisit = -1;
    g_FiddleCount = 0;
    g_FiddleVisitSeen = 0;
    g_FiddleThisQualified = false;
    g_FiddlePrevQualified = false;
    g_PotatoSeen = false;
    g_RichSeen = false;
    g_MusSwitchCount = 0;
    g_MusSwitchSpent = false;
    PawnHeardSeed(); // the heard-set is cleared and reseeded with the then-active track (§3)
    g_RecArmed = false;
    g_RecQueenLost = false;
    g_RecLatched = false;
    g_RecSuppress = false;
    g_ResultSlotPending = false;
    g_ResultSlotLine = nullptr;
}

// Verify the saved file holds the complete reset state: every
// pawn key present, at its initial value. A key that is missing
// is a failed verification, never a pass.
static bool PawnResetVerifySaved() {
    static const struct { const char* key; int want; } kWant[9] = {
        { "pawnconsent", 0 }, { "pawnenabled", 1 }, { "pawndefer", 0 }, { "pawnlang", -1 },
        { "pawntour", 0 }, { "pawnbeat", 0 }, { "pawnreset", 0 },
        { "pawnguide", 0 }, { "pawnstats", 0 }, // Phase 3: Reset covers the new records too - it cannot report success while guide or stats state survives
    };
    FILE* f = fopen("settings.txt", "r");
    if (!f) return false;
    bool found[9] = { false, false, false, false, false, false, false, false, false };
    char line[64];
    while (fgets(line, sizeof(line), f)) {
        for (int i = 0; i < 9; i++) {
            char pat[24];
            snprintf(pat, sizeof(pat), "%s=%%d", kWant[i].key);
            int v;
            if (sscanf(line, pat, &v) == 1) found[i] = (v == kWant[i].want); // the last occurrence rules, as in the loader
        }
    }
    // a readback counts only on a completed, error-free read:
    // a read error mid-file or a failed close can leave matching
    // lines seen but the file's true contents unknown
    bool readErr = ferror(f) != 0;
    bool closeErr = fclose(f) != 0;
    if (readErr || closeErr) return false;
    for (int i = 0; i < 9; i++) if (!found[i]) return false;
    return true;
}

// Recovery for a verification failure, factored out so the suite
// can exercise it directly (no save-path seam can make a
// successful save produce a non-verifying file end to end). The
// consume run has just saved pawnreset=0, so a genuinely bad file
// may hold NO armed request: restore the request to armed and
// make a checked attempt to persist it. Returns 3 when the
// re-armed request was persisted (startup will retry the reset),
// 4 when even that save failed (persistence is uncertain; the
// in-memory flag stays armed, so a later successful ordinary
// save still carries the request into the file).
static int PawnResetVerifyFailureRecovery() {
    g_Pawn.resetArmed = 1;
    return SaveSettings() ? 3 : 4;
}

// The consumer's work, with its failure stage reported:
// 0 = saved + verified; 1 = the clear save failed (the file
// still holds pawnreset=1, so startup retries); 3 = saved, but
// the readback did not verify - the request was re-armed and
// persisted, so startup retries; 4 = the readback did not
// verify and the re-arm could not be persisted either.
static int PawnResetConsumeRun() {
    g_Pawn = PawnState(); // the initial value, resetArmed included (0)
    PawnRuntimeClear();
    PawnDuckForceRelease(g_LastTickMs);
    if (!SaveSettings()) { g_Pawn.resetArmed = 1; return 1; } // the file still holds pawnreset=1: keep the request armed in memory too, so a later ordinary save cannot erase the pending reset
    if (PawnResetVerifySaved()) return 0;
    return PawnResetVerifyFailureRecovery();
}

bool PawnResetConsume() {
    if (!g_Pawn.resetArmed) return false;
    return PawnResetConsumeRun() == 0;
}

int PawnRequestReset() {
    int prevArmed = g_Pawn.resetArmed;
    g_Pawn.resetArmed = 1;
    if (!SaveSettings()) { g_Pawn.resetArmed = prevArmed; return PAWN_RESET_ARM_FAILED; } // a failed arm: the reset does not begin, and a request armed earlier (e.g. by a recovery) is preserved, not erased
    int r = PawnResetConsumeRun();
    if (r == 1) return PAWN_RESET_SAVE_FAILED;
    if (r == 3) return PAWN_RESET_VERIFY_REARMED;
    if (r == 4) return PAWN_RESET_VERIFY_UNCERTAIN;
    return PAWN_RESET_DONE;
}

void PawnResetConsumeAtStartup() {
    if (g_Pawn.resetArmed) PawnResetConsume();
}

// ----------------------------- the Settings rows -----------------------------
// Rows 6..8 of the ten-row page. They are NOT left/right values
// through SettingsAdjust: the Guider row is a consent-gated
// toggle, Reset is a momentary action with a quick confirmation,
// and the tour row is the tour's home - Start / Resume / End
// tour / Replay by state, each behind its checked save, and
// subordinate to the consent/toggle row like everything of his.
static int g_ResetConfirmUntilMs = 0;

string PawnSettingsRowLabel(int i) {
    if (i == 6) {
        if (g_Pawn.consent == 1) return string("Guider: ") + (g_Pawn.enabled ? "On" : "Off");
        if (g_Pawn.consent == 2) return "Guider - declined";
        return "Guider - not set up yet";
    }
    if (i == 7) {
        if (g_LastTickMs < g_ResetConfirmUntilMs) return "Reset the Guider - press again to confirm";
        return "Reset the Guider";
    }
    if (i == 8) {
        if (g_Pawn.consent == 0) return "Guider's tour - not set up yet";
        if (g_Pawn.consent == 2) return "Guider's tour - declined";
        if (!g_Pawn.enabled) return "Guider's tour - he is switched off";
        if (g_Pawn.defer == 0) return "Guider's tour - answer him at the Main menu";
        if (g_Pawn.tour == 0 || g_Pawn.tour == 3) return "Guider's tour - Start"; // Not started, or Ended: a fresh run is what the row offers (Phase 3 - Ended no longer borrows Completed's Replay)
        if (g_Pawn.tour == 1) {
            if (g_TourRowEndArmed) return "Guider's tour - End tour"; // the armed action outranks the state word: the label must name what Activate will do (ChatGPT's v1.93.3 catch - at beat 0 the old order still showed Start while End was armed)
            if (PawnBeatCursor() == 0) return "Guider's tour - Start"; // armed but not yet begun: nothing exists to resume (owner's catch, 2 Dec - the row called it Resume from the first second)
            return "Guider's tour - Resume";
        }
        return "Guider's tour - Completed - Replay";
    }
    if (i == 9) {
        if (g_Pawn.consent == 0) return "Guider's guide - not set up yet";
        if (g_Pawn.consent == 2) return "Guider's guide - declined";
        if (!g_Pawn.enabled) return "Guider's guide - he is switched off";
        if (PawnGuideOffer() == 0) return "Guider's guide - he will ask you here";
        int gs = PawnGuideState();
        if (gs == 1) {
            if (g_GuideRowEndArmed) return "Guider's guide - End guide";
            if (PawnGuideCursor() == 0) return "Guider's guide - Start";
            return "Guider's guide - Resume";
        }
        if (gs == 2) return "Guider's guide - Completed - Replay";
        return "Guider's guide - Start"; // Not started (offer answered), or Ended: a fresh run
    }
    return "";
}

const char* PawnSettingsRowDesc(int i) {
    if (i == 6) return "The Guider. When off, he disappears completely - no comments, no tutorial, no appearances - until you turn him back on. His progress and memory are kept.";
    if (i == 8) return "His guided tour of the game: starting a game, your first move, and the keys that matter - M for the music, B for the room, H for a hint. It goes at your pace and resumes where you left it.";
    if (i == 9) return "His guided tour of these very settings: the sounds, the room, the graphics - and his own rows at the end. He talks, you drive.";
    return "";
}

bool PawnSettingsRowAdjustable(int i) {
    if (i == 6) return g_Pawn.consent == 1; // subordinate to consent: Unasked non-interactive, Declined locked
    if (i == 8) return g_Pawn.consent == 1 && g_Pawn.enabled != 0 && g_Pawn.defer == 1 && g_Pawn.tour == 1; // in progress only: the arrows flip the presented Resume/End choice
    if (i == 9) return g_Pawn.consent == 1 && g_Pawn.enabled != 0 && PawnGuideState() == 1; // the guide row's arrows flip Resume/End guide the same way
    return false; // Reset is an action row - it never draws as a value
}

void PawnSettingsRowAdjust(int i, int dir) {
    if (i == 8) {
        // the tour row's arrows flip which action it presents -
        // Resume or End tour - a presentation choice only: no
        // state changes, nothing is saved, until Activate runs it
        if (dir != 0 && PawnSettingsRowAdjustable(8)) g_TourRowEndArmed = !g_TourRowEndArmed;
        return;
    }
    if (i == 9) {
        if (dir != 0 && PawnSettingsRowAdjustable(9)) g_GuideRowEndArmed = !g_GuideRowEndArmed;
        return;
    }
    if (i != 6 || dir == 0) return;
    if (g_Pawn.consent != 1) return; // an enable attempt after Declined (or before asking) changes nothing
    bool was = g_Pawn.enabled != 0;
    int prevBeat = g_Pawn.beat;
    g_Pawn.enabled = was ? 0 : 1;
    if (was) {
        // switching OFF abandons an owed payoff, and the
        // abandonment belongs to this checked transaction: the
        // bits clear BEFORE the save, so the record on disk
        // matches the silence that follows - a payoff abandoned
        // only in memory would survive on disk and reappear
        // when he is switched back on
        g_Pawn.beat &= ~(PAWN_BEAT_FLAG_PAYOFF | PAWN_BEAT_FLAG_PAYOFF_REMUTE | PAWN_BEAT_FLAG_PAYOFF_SEEN);
    }
    if (!SaveSettings()) {
        // the music-volume row's rule: a failed save reverts the
        // value - what the player sees stays what is in effect -
        // and the status line says so. The beat record reverts
        // with it: a failed switch-off keeps its payoff owed
        g_Pawn.enabled = was ? 1 : 0;
        g_Pawn.beat = prevBeat;
        menuStatus = "the Guider choice could not be saved";
        return;
    }
    if (menuStatus == "the Guider choice could not be saved") menuStatus.clear(); // a later success clears this row's own note, never an unrelated one
    if (!g_Pawn.enabled) {
        PawnSilence(g_LastTickMs); // off means total, immediate disappearance - no goodbye line, no final blip
    } else if (!was) {
        g_OffBackPending = true; // delivered at the next safe Main-menu visit, never over the Settings screen
    }
}

void PawnSettingsRowActivate(int i) {
    if (i == 9) {
        // the guide row's actions, with the tour row's exact
        // discipline: state-gated, behind the checked save with
        // a full rollback, subordinate to consent and the
        // toggle - and the offer comes first: there is no
        // bypass around his question (it is asked on this page)
        if (g_Pawn.consent != 1 || !g_Pawn.enabled) return; // Unasked / Declined / off: inert
        if (PawnGuideOffer() == 0) { menuStatus = "he has a question for you first - it appears on this page"; return; }
        int gs = PawnGuideState();
        if (gs == 1) {
            if (!g_GuideRowEndArmed) { menuStatus = "the guide continues here - walk the rows and he will talk"; return; } // Resume: the guide lives on this page; there is nowhere to go back TO
            // End guide: quiet and immediate; the state is
            // Ended (3), never Completed
            int prevGuide = g_Pawn.guide;
            PawnGuideWrite(3, PawnGuideCursor(), false);
            if (!SaveSettings()) { g_Pawn.guide = prevGuide; menuStatus = "the guide choice could not be saved"; return; }
            PawnFamilyReactionStop(); // a presenting family reaction is stopped by its own state FIRST (fix round, P2): two reactions reuse guide line IDs, and the generic stop below judges by line-ID prefix - it must never be the path that catches a reaction
            PawnGuideStopPresentation(); // his current line dies with the guide - chapter, joke or the done sequence; the prefix test this replaces could not see the joke lines
            g_GuideRowEndArmed = false;
            if (menuStatus == "the guide choice could not be saved") menuStatus.clear();
            menuStatus = "the guide has ended";
            return;
        }
        // Start (Not started with the offer answered, or Ended)
        // and Replay (naturally Completed) both begin a fresh
        // run at chapter 0 - and both respect the exclusion:
        // the two guides never run at once
        if (g_Pawn.tour == 1) { menuStatus = "his tour is in progress - finish it or end it first"; return; }
        int prevGuide = g_Pawn.guide;
        PawnGuideWrite(1, 0, true); // a fresh run: accident and done flags reset; the offer, the joke flags and natural_ever are history and stay
        if (!SaveSettings()) { g_Pawn.guide = prevGuide; menuStatus = "the guide choice could not be saved"; return; }
        g_GuideAccidentTried = false; g_GuideQualityLatched = false; g_GuidePotatoOwed = false; g_GuideAccidentLineDone = false; // the accident's session bookkeeping belongs to the run that just ended
        g_GuideRowEndArmed = false;
        if (menuStatus == "the guide choice could not be saved") menuStatus.clear();
        menuStatus = gs == 2 ? "the guide will begin again here in Settings" : "the guide will begin here in Settings";
        return;
    }
    if (i == 8) {
        // the tour row's actions, each state-gated and each
        // behind the checked save with a full rollback - the
        // row is subordinate to consent and the toggle, and the
        // defer question comes first: there is no Settings
        // bypass around it
        if (g_Pawn.consent != 1 || !g_Pawn.enabled) return; // Unasked / Declined / off: inert
        if (g_Pawn.defer == 0) { menuStatus = "he is waiting with a question at the Main menu"; return; }
        if (g_Pawn.tour == 0 || g_Pawn.tour == 3) { // Start - fresh, or after an End: the tour begins at the next Main-menu visit
            if (PawnGuideState() == 1) { menuStatus = "his Settings guide is in progress - finish it or end it first"; return; } // mutual exclusion, enforced at the transition itself, not just the row (Phase 3)
            int prevTour = g_Pawn.tour, prevBeat = g_Pawn.beat;
            g_Pawn.tour = 1; g_Pawn.beat = prevBeat & PAWN_BEAT_FLAG_NATURAL; // a fresh run resets the record - except the history bit, which is not the run's to clear
            if (!SaveSettings()) { g_Pawn.tour = prevTour; g_Pawn.beat = prevBeat; menuStatus = "the tour choice could not be saved"; return; }
            PawnTourRuntimeReset();
            if (menuStatus == "the tour choice could not be saved") menuStatus.clear();
            menuStatus = "the tour will begin at the Main menu";
            return;
        }
        if (g_Pawn.tour == 1) {
            if (!g_TourRowEndArmed) { // Resume: back to wherever Settings was opened from - the tour continues from the persisted beat
                if (PawnGuideState() == 1) { menuStatus = "his Settings guide is in progress - finish it or end it first"; return; } // mutual exclusion on Resume too (fix round): Start and Replay checked the guide; a restored pair of In-progress records must not let Resume walk past it
                SettingsBack(); return;
            }
            // End tour: a quiet ending - no tut_done, no
            // ceremony - and presence ends at once, even under a
            // game paused behind this page. The state is Ended
            // (3), never Completed: the distinction is the row's
            // whole vocabulary now (Phase 3)
            int prevTour = g_Pawn.tour;
            g_Pawn.tour = 3;
            if (!SaveSettings()) { g_Pawn.tour = prevTour; menuStatus = "the tour choice could not be saved"; return; }
            if (g_Dlg.active && g_Dlg.line && strncmp(g_Dlg.line->id, "tut_", 4) == 0) PawnDialogueStop();
            PawnTourClearShow();
            g_AccidentOut = false; g_TourPendingLine = nullptr; g_TourPayoffLine = nullptr; g_TourDetourLine = nullptr; g_TourRowEndArmed = false;
            g_Pawn.beat &= ~(PAWN_BEAT_FLAG_PAYOFF | PAWN_BEAT_FLAG_PAYOFF_REMUTE | PAWN_BEAT_FLAG_PAYOFF_SEEN); // the tour is over: its owed payoff dies with it - the history bit is NOT among these; ending a run does not rewrite history
            if (menuStatus == "the tour choice could not be saved") menuStatus.clear();
            menuStatus = "the tour has ended";
            return;
        }
        // Completed: Replay - an immediate restart of the whole
        // tour. Consent, language and the defer answer are
        // preserved; the beat record returns to its start -
        // except the history bit, which Replay never clears
        if (PawnGuideState() == 1) { menuStatus = "his Settings guide is in progress - finish it or end it first"; return; } // mutual exclusion (Phase 3)
        int prevTour = g_Pawn.tour, prevBeat = g_Pawn.beat;
        g_Pawn.tour = 1; g_Pawn.beat = prevBeat & PAWN_BEAT_FLAG_NATURAL;
        if (!SaveSettings()) { g_Pawn.tour = prevTour; g_Pawn.beat = prevBeat; menuStatus = "the tour choice could not be saved"; return; }
        PawnTourRuntimeReset();
        if (menuStatus == "the tour choice could not be saved") menuStatus.clear();
        menuStatus = "the tour will begin again at the Main menu";
        return;
    }
    if (i != 7) return;
    int now = g_LastTickMs;
    if (now < g_ResetConfirmUntilMs) {
        g_ResetConfirmUntilMs = 0;
        switch (PawnRequestReset()) {
            case PAWN_RESET_DONE:
                menuStatus = "the Guider has been reset";
                break;
            case PAWN_RESET_ARM_FAILED:
                menuStatus = "the reset could not be saved - nothing was changed"; // true of this stage only: the reset never began
                break;
            case PAWN_RESET_SAVE_FAILED:
                menuStatus = "the Guider was reset, but the reset could not be saved - it will be retried at startup";
                break;
            case PAWN_RESET_VERIFY_REARMED:
                // the re-armed request is persisted, so the
                // retry promise is true of this case
                menuStatus = "the Guider was reset, but the saved settings could not be verified - the reset will be retried at startup";
                break;
            default: // PAWN_RESET_VERIFY_UNCERTAIN
                // no retry promise here: whether any reset
                // request survived is genuinely unknown
                menuStatus = "the Guider was reset, but the saved settings could not be verified and the retry could not be saved";
                break;
        }
    } else {
        g_ResetConfirmUntilMs = now + PAWN_RESET_CONFIRM_MS;
        menuStatus = "reset the Guider? activate again to confirm";
    }
}

// ----------------------------- layout -----------------------------
// Pure geometry in the codebase's layout idiom: the draw, the hit
// tests and the suite's overlap checks all consume this record.
// He lives in the strip below the menu panel: the pawn at the
// bottom-right, the bubble to his left, the music switcher at the
// bottom-left - three tenants, no shared walls.
// The game-page layout: the same corner geometry, raised by a
// fixed offset. The game HUD's status plate sits bottom-centre
// at y 26s..58s (ComputeHUDLayout), and at the reference sizes
// its span reaches into the menu bubble's strip - a mid-length
// status ("White to move - Check!") would slide under his
// bubble exactly when a tour line is up. Raising the whole
// layout by 54s puts the bubble's maximum rect (bottom 62s)
// clear of the plate's top (58s) with the pawn's cell directly
// above it; everything else the HUD draws at the bottom (the
// side plate, the clock plates, the promotion picker) sits far
// above the raised strip. pawn_tests asserts the clearance
// against the real HUD layouts, worst-case contents included.
static const float PAWN_GAME_RAISE_S = 54.0f;
PawnLayout ComputePawnLayoutGame(int w, int h) {
    PawnLayout L = ComputePawnLayout(w, h);
    float off = PAWN_GAME_RAISE_S * L.s;
    L.cellY0 += off; L.cellY1 += off;
    L.bubY0 += off; L.bubY1 += off;
    return L;
}

PawnLayout ComputePawnLayout(int w, int h) {
    PawnLayout L;
    float s = h / 700.0f;
    L.s = s;
    float cell = 104.0f * s;
    L.cellX1 = w - 24.0f * s;
    L.cellX0 = L.cellX1 - cell;
    L.cellY0 = 6.0f * s;
    L.cellY1 = L.cellY0 + cell;
    L.bubY0 = 8.0f * s;
    L.bubY1 = 118.0f * s; // below the panel's footer lines (version at 124s, hint at 144s)
    L.bubX1 = L.cellX0 - 10.0f * s;
    // the bubble's left edge stays clear of the music switcher:
    // the switcher's right edge, recomputed from the shell
    // layout's own inputs (its margins plus the longest track
    // name, measured as drawn). pawn_tests checks this span
    // against the real ComputeShellLayout so the two cannot drift.
    float wArrow = UITextWidth("<", 13, 0);
    float wName = 0;
    for (int i = 0; i < MusicTrackCount(); i++) {
        float wn = UITextWidth(MusicTrackName(i), 13, 1);
        if (wn > wName) wName = wn;
    }
    float musRight = 112.0f * s + wArrow + wName + 8.0f * s; // musX1 plus the switcher plate's padding
    float x0 = L.bubX1 - 340.0f * s;
    if (x0 < musRight + 8.0f * s) x0 = musRight + 8.0f * s;
    L.bubX0 = x0;
    L.bubTextW = (L.bubX1 - L.bubX0) - 24.0f * s;
    return L;
}

// The family pages' layout (Phase 3, placement settled in
// Stage 2 under ChatGPT's P1 gate): the Stage 1 corner was
// measured against the SHELL plate, but the Settings/Graphics
// pages carry their own content - row labels whose ink runs
// nearly the full plate width, descriptions under the rows, the
// Graphics inspector card - and at the 700x700 reference size
// the shell margin is 16px: no corner placement exists there
// that clears the pages' own content. The placement is
// therefore measured against each page's OWN layout
// (ComputeSettingsLayout's plate, recomputed here from its own
// inputs, the anti-drift discipline) and takes one of two
// homes:
//
// - MARGIN (bottom-left, the Stage 1 corner): only where the
//   page's plate genuinely leaves a margin wide enough for the
//   full cell AND a readable bubble - at the established sizes
//   that is Settings at wide aspect ratios, and never Graphics
//   (the two-column plate leaves ~200s at any 16:9 size, short
//   of the readable-bubble bar). Cell in the corner, bubble
//   above it, width clamped clear of the plate.
// - TOP (the strip above the page title): everywhere else. The
//   one band both pages keep empty at every size is the strip
//   between the window's top edge and the title's ink (~153s on
//   Settings, ~89s on Graphics, measured against the real
//   layouts). Cell at the strip's left, sized to the strip;
//   bubble beside it, its floor above the title's cap height.
//
// Where even the top bubble would collapse (w below ~234s -
// widths at which the pages' own 668s/844s plates have long
// overflowed the window; the game enforces no minimum size and
// 700x700 is its reference size), the layout collapses to zero
// extents and the family presence reports false: no placement
// at all, rather than one that touches the page.
PawnLayout ComputePawnLayoutFamily(int w, int h, int kind) {
    PawnLayout L;
    float s = h / 700.0f;
    L.s = s;
    float cx = w / 2.0f;
    // the page's own plate left edge, from ComputeSettingsLayout's
    // inputs: Settings' plate is 668s wide; Graphics' is 668s in
    // single-column mode and 844s in two-column mode (w >= 840s)
    float plateLeft;
    if (kind == 1 && (float)w >= 840.0f * s) plateLeft = cx - 422.0f * s;
    else plateLeft = cx - 334.0f * s;
    float margin = plateLeft; // the window's left edge to the plate
    float marginBubW = margin - 36.0f * s < 340.0f * s ? margin - 36.0f * s : 340.0f * s; // 24s cell offset + 12s clearance from the plate
    if (margin >= 140.0f * s && marginBubW - 24.0f * s >= 190.0f * s) {
        // MARGIN mode: the full cell fits with room to spare
        // (24s offset + 104s cell + 12s spare) and the bubble
        // keeps a readable text width
        float cell = 104.0f * s;
        L.cellX0 = 24.0f * s;
        L.cellX1 = L.cellX0 + cell;
        L.cellY0 = 6.0f * s;
        L.cellY1 = L.cellY0 + cell;
        L.bubX0 = L.cellX0;
        L.bubX1 = L.bubX0 + marginBubW;
        L.bubY0 = 126.0f * s; // above the cell, clear of the description band at the bottom centre
        L.bubY1 = 236.0f * s;
        L.bubTextW = marginBubW - 24.0f * s;
        return L;
    }
    // TOP mode: the strip above the title. titleBase is the
    // page layout's own (Settings h-168s, Graphics h-104s); the
    // cell keeps 6s off the top edge and ends 4s above the
    // title's cap height (~16s at the pages' 30px title), the
    // bubble's floor sits 21s above the baseline - above the
    // ink, clear of it at every width, the title being centred
    // and the bubble spanning the full remaining width.
    float titleBase = (float)h - (kind == 0 ? 168.0f : 104.0f) * s;
    float cellH = 104.0f * s;
    float stripCell = ((float)h - 6.0f * s) - (titleBase + 20.0f * s); // the cell the strip can hold
    if (cellH > stripCell) cellH = stripCell;
    L.cellX0 = 24.0f * s;
    L.cellX1 = L.cellX0 + cellH;
    L.cellY1 = (float)h - 6.0f * s;
    L.cellY0 = L.cellY1 - cellH;
    L.bubX0 = L.cellX1 + 10.0f * s;
    L.bubX1 = (float)w - 24.0f * s;
    L.bubY0 = titleBase + 21.0f * s;
    L.bubY1 = (float)h - 6.0f * s;
    L.bubTextW = (L.bubX1 - L.bubX0) - 24.0f * s;
    if (L.bubX1 - L.bubX0 < 72.0f * s || cellH <= 0.0f) {
        // the collapse fallback: no honest placement exists at
        // this width - zero extents, and PawnFamilyPresent
        // reports false on the viability check below
        L.cellX0 = L.cellX1 = L.cellY0 = L.cellY1 = 0.0f;
        L.bubX0 = L.bubX1 = L.bubY0 = L.bubY1 = 0.0f;
        L.bubTextW = 0.0f;
    }
    return L;
}

// A family layout is viable when it actually placed him: the
// collapse fallback above is the only non-viable outcome.
static bool PawnFamilyLayoutViable(int w, int h, int kind) {
    PawnLayout L = ComputePawnLayoutFamily(w, h, kind);
    return L.cellX1 > L.cellX0 && L.bubX1 > L.bubX0 && L.bubTextW > 0.0f;
}

// ---------------- Stage 3: the family reactions (§9.6) ----------------
// The six Settings/Graphics reactions present through a
// TRANSIENT path of their own, deliberately NOT the guide-show
// machinery: a reaction is never suspended, resumed or
// dismissal-processed - leaving its home page (or the layout
// collapsing under it) stops it and discards it, and the
// recorded budget stays spent. Its identity is this STATE, not
// its line ID: two reactions reuse guide chapter line IDs
// (guide_potato, guide_offswitch), and no guide consumer may
// ever mistake one for a chapter. (The audit behind that claim:
// guide suspension, resumption and dismissal processing all key
// off g_GuideShow / g_GuideShowId / g_GuideSuspended - state,
// never line IDs. The one line-ID consumer in the file,
// PawnIsGuideLine() inside PawnGuideStopPresentation(), only
// ever stops presentations - and every call path into that stop
// runs PawnFamilyReactionStop() FIRST, so a reaction is always
// stopped by its own state before the prefix test can see its
// line: silence (PawnSilence), the guide row's End
// (PawnSettingsRowActivate - the state-first call there is the
// Stage 3 fix round's addition; the original build reached the
// generic stop directly), and Reset (PawnRuntimeClear).)
static void PawnFamilyReactionStop() {
    if (!g_FamReact.active) return;
    if (g_Dlg.active && g_Dlg.line && g_Dlg.line->id == g_FamReact.lineId) PawnDialogueStop(); // stop only the line this state owns
    g_FamReact = PawnFamilyReactionState();
}
// The family stage is busy while anything else owns it: a line,
// a flow, a guide show, or another reaction.
static bool PawnFamilyStageBusy() {
    return g_Dlg.active || g_Flow != FLOW_NONE || g_GuideShow != GSHOW_NONE || g_FamReact.active;
}
// Present a consumed family event. Delivery only: viability and
// the free stage decide, and a failed delivery is discarded with
// the budget already spent (the caller consumed it).
static void PawnFamilyReactionPresent(const char* lineId, int homePage, int nowMs) {
    if (!PawnFamilyLayoutViable(winW, winH, homePage == UI_GRAPHICS ? 1 : 0)) return; // collapsed: consumed, never delivered (§9 constraint 4's discipline)
    if (PawnFamilyStageBusy()) return;
    if (!PawnSpeak(lineId, PRIO_IDLE, nowMs)) return;
    g_FamReact.active = true;
    g_FamReact.lineId = g_Dlg.line ? g_Dlg.line->id : nullptr;
    g_FamReact.homePage = homePage;
}
// Fiddle/again delivery: an AMBIENT event, so the global cooldown
// processing runs first (timestamp discipline identical to the
// Main reactions'), then the family delivery rules above.
static void PawnFamilyAmbientPresent(const char* lineId, int homePage, int nowMs) {
    if (nowMs - g_AmbientLastMs < PAWN_AMBIENT_COOLDOWN_MS) return; // blocked: consumed, timestamp unmoved
    g_AmbientLastMs = nowMs; // permitted: the timestamp advances even if the stage or the layout then refuses delivery
    PawnFamilyReactionPresent(lineId, homePage, nowMs);
}

// His presence on the family pages: the guide's - he is there
// while the guide runs, while its offer question is up, or (on
// the Settings page) while the offer is due, so the first
// presentation has a page to land on. A Stage 3 family reaction
// presenting on its home page is presence too (§9.6 rule 3),
// behind the same standing gates. Consent and the switch gate
// him exactly as everywhere else, and a collapsed layout gates
// him too: no placement, no presence.
static bool PawnFamilyPresent() {
    if (g_Pawn.consent != 1 || !g_Pawn.enabled) return false;
    if (!PawnFamilyLayoutViable(winW, winH, ui == UI_GRAPHICS ? 1 : 0)) return false;
    if (g_Pawn.tour == 1) return false; // the exclusion contract, stated for presence as for dialogue (fix round, P2): while the tour runs, the family pages are not his at all - a restored pair of In-progress records yields no Settings-guide presence, not merely no speech. The transitions refuse the pair, so in honest play this gate never bites; on the restored conflict it is the whole answer
    if (PawnGuideState() == 1 || g_GuideLaterOwed) return true; // running, or owing his Later acknowledgement
    if (g_GuideOfferUp && !g_GuideSuspended && ui == UI_SETTINGS) return true; // the offer's presence is its own page's, and only while the question is actually up: a suspended offer waiting out a trip to Graphics is present nowhere (fix round, P2)
    if (g_GuideShow != GSHOW_NONE && !g_GuideSuspended) return true; // a live guide line is up (the Later line above all: the answer cleared the offer flag, but its acknowledgement still needs his page to be drawn and clicked on)
    if (g_FamReact.active && g_FamReact.homePage == ui) return true; // a Stage 3 reaction presenting on its home page (§9.6 rule 3)
    return ui == UI_SETTINGS && PawnGuideState() == 0 && PawnGuideOffer() == 0; // the offer is due here (the tour gate above has already deferred it while the tour runs)
}

// The bubble's word wrap: greedy, at most four lines, measured
// through the same explicit-height helper the other layouts use.
// The width is the CALLER's layout's - the family pages wrap at
// their own bubble width, not the Main page's (Stage 2: the
// Stage 1 draw wrapped family lines at the Main width, which
// overflowed the narrow family bubble it drew them into).
static int PawnWrapText(const char* text, float maxW, int h, string out[4]) {
    int lines = 0;
    string cur;
    const char* p = text;
    string all = text ? text : "";
    size_t i = 0;
    while (i <= all.size()) {
        size_t j = all.find(' ', i);
        string word = all.substr(i, j == string::npos ? string::npos : j - i);
        if (!cur.empty() && UITextWidthAtHeight((cur + " " + word).c_str(), 14, 0, h) > maxW) {
            if (lines < 4) out[lines] = cur;
            lines++; cur = word;
        } else {
            cur = cur.empty() ? word : cur + " " + word;
        }
        if (j == string::npos) break;
        i = j + 1;
    }
    if (!cur.empty()) { if (lines < 4) out[lines] = cur; lines++; }
    (void)p;
    return lines;
}

// The Main layout's wrap, kept as the named entry the suite and
// the Main draw have always used.
int PawnWrapLine(const char* text, int w, int h, string out[4]) {
    PawnLayout L = ComputePawnLayout(w, h);
    return PawnWrapText(text, L.bubTextW, h, out);
}

// ----------------------------- bubble drawing -----------------------------
// The plate recipe mirrors the UI's own (UIRoundPlate in ui.cpp):
// the same gradient fill, ivory border and top hairline, so the
// bubble reads as a member of the menu's family.
static void PawnRoundPath(float x0, float y0, float x1, float y1, float r) {
    float w = x1 - x0, h = y1 - y0;
    if (w <= 0 || h <= 0) return;
    if (r < 0.0f) r = 0.0f;
    float maxR = (w < h ? w : h) * 0.5f;
    if (r > maxR) r = maxR;
    if (r < 0.5f) {
        glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        return;
    }
    const float kPi2 = 1.5707963f;
    const float cx[4] = { x1 - r, x1 - r, x0 + r, x0 + r };
    const float cy[4] = { y0 + r, y1 - r, y1 - r, y0 + r };
    const float a0[4] = { -kPi2, 0.0f, kPi2, 2.0f * kPi2 };
    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= 6; i++) {
            float a = a0[c] + kPi2 * ((float)i / 6);
            glVertex2f(cx[c] + cosf(a) * r, cy[c] + sinf(a) * r);
        }
}
static void PawnRoundFill(float x0, float y0, float x1, float y1, float r, float cr, float cg, float cb, float ca) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(cr, cg, cb, ca);
    glBegin(GL_POLYGON);
        PawnRoundPath(x0, y0, x1, y1, r);
    glEnd();
    glDisable(GL_BLEND);
}
static void PawnRoundBorder(float x0, float y0, float x1, float y1, float r, float cr, float cg, float cb, float ca) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(cr, cg, cb, ca);
    glBegin(GL_LINE_LOOP);
        PawnRoundPath(x0, y0, x1, y1, r);
    glEnd();
    glDisable(GL_BLEND);
}
static void PawnPlate(float x0, float y0, float x1, float y1, float r, float s) {
    PawnRoundFill(x0 - 1 * s, y0 - 2.5f * s, x1 + 1 * s, y1 + 0.5f * s, r + 1 * s, 0.0f, 0.0f, 0.0f, 0.22f);
    PawnRoundFill(x0, y0, x1, y1, r, 0.055f, 0.060f, 0.055f, 0.88f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1.0f, 0.98f, 0.92f, 0.08f);
    glBegin(GL_LINES);
        glVertex2f(x0 + r, y1 - 1.0f); glVertex2f(x1 - r, y1 - 1.0f);
    glEnd();
    glDisable(GL_BLEND);
    PawnRoundBorder(x0, y0, x1, y1, r, 0.90f, 0.86f, 0.75f, 0.16f);
}

// The drawn bubble's rect and the chips inside it - the hit test
// consumes exactly what was drawn.
static float g_BubShown[4] = { 0, 0, 0, 0 };
static bool g_BubShownValid = false;
struct PawnChipRect { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; int id = -1; bool enabled = false; };
static PawnChipRect g_Chips[4];
static int g_ChipCount = 0;

bool PawnChipsVisible() { return g_Flow == FLOW_LANGUAGE || g_Flow == FLOW_OPTIN || g_Flow == FLOW_DEFER || (g_GuideShow == GSHOW_OFFER && !g_GuideSuspended); } // the guide's offer question carries its own Now/Later chips (Phase 3) - but not while the show is suspended off its page: a suspended offer shows nothing, on Main least of all

// A chip label's baseline, chosen so the label's INK box - not
// its line box - sits centred in the 24s pill. Manrope's cap
// height is 0.5271 of the em and its deepest descender ('g' in
// "English" / "coming") 0.1867, both measured from the shipped
// faces. The old flat cy0 + 5s baseline left every label's ink
// ~5 s-units below the pill's centre (pixel-measured on captures
// at 700x700, 1280x720, 1536x864 and 1920x1080); centring the
// cap box (plus the descender depth for labels that have one)
// puts the ink centre on the pill's centre.
static float PawnChipBaseline(float cy0, float s, const char* label) {
    float capH = 0.5271f * 13.0f * s;
    bool descends = false;
    for (const char* p = label; *p; p++) if (strchr("gjpqy", *p)) descends = true;
    float descH = descends ? 0.1867f * 13.0f * s : 0.0f;
    return cy0 + 12.0f * s - (capH - descH) * 0.5f;
}

static void PawnDrawBubble(const PawnLayout& L, bool chipsStep) {
    float s = L.s;
    string lines[4];
    int nLines = 0;
    int lineChars[4] = { 0, 0, 0, 0 };
    if (g_Dlg.active) {
        nLines = PawnWrapText(g_Dlg.line->text, L.bubTextW, winH, lines); // wrapped at THIS layout's width - the family pages' narrower bubble included
        if (nLines > 4) nLines = 4;
        for (int i = 0; i < nLines; i++) lineChars[i] = PawnCountChars(lines[i].c_str());
    }
    float hgt = 10.0f * s + nLines * 16.0f * s + (chipsStep ? 32.0f * s : 0.0f) + 8.0f * s;
    float maxH = L.bubY1 - L.bubY0;
    if (hgt > maxH) hgt = maxH;
    float x0 = L.bubX0, x1 = L.bubX1;
    // the bubble is centred on the pawn's cell, not anchored to
    // the strip's floor: he stands centred in his cell, so the
    // floor-anchored bubble sat well below him (owner's v1.92.1
    // screenshot - the pawn visibly higher than his bubble, its
    // tail pointing at his feet). Centring puts the bubble, and
    // the tail with it, beside him at every line count; the
    // clamps keep it inside its layout span.
    float y0 = (L.cellY0 + L.cellY1) * 0.5f - hgt * 0.5f;
    if (y0 < L.bubY0) y0 = L.bubY0;
    if (y0 + hgt > L.bubY1) y0 = L.bubY1 - hgt;
    float y1 = y0 + hgt;
    g_BubShown[0] = x0; g_BubShown[1] = y0; g_BubShown[2] = x1; g_BubShown[3] = y1;
    g_BubShownValid = true;
    g_ChipCount = 0;

    // the same state discipline as the figure pass: the overlay
    // pair manages matrix stacks and assumes lighting/depth come
    // back on, so the bubble saves and restores the attribute
    // groups it draws through - blend state above all - plus the
    // entry matrix mode, and leaves the renderer as it found it
    GLint entryMode = GL_MODELVIEW;
    glGetIntegerv(GL_MATRIX_MODE, &entryMode);
    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_ENABLE_BIT | GL_CURRENT_BIT | GL_VIEWPORT_BIT |
                 GL_SCISSOR_BIT | GL_TEXTURE_BIT | GL_DEPTH_BUFFER_BIT | GL_LIGHTING_BIT);
    BeginOverlay();
    PawnPlate(x0, y0, x1, y1, 10.0f * s, s);
    // the tail: a small triangle on the bubble's edge nearest
    // the pawn, pointing at him. Which edge that is belongs to
    // the layout: on Main and in game he stands to the bubble's
    // right (the original edge); in the family's margin mode he
    // stands BELOW it; in the top mode he stands to its LEFT.
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.055f, 0.060f, 0.055f, 0.88f);
    float tailCy = y0 + hgt * 0.5f;
    glBegin(GL_TRIANGLES);
    if (L.cellX1 <= x0 + 0.5f) { // the pawn is left of the bubble (family top mode): tail on the left edge
        glVertex2f(x0 + 1.0f, tailCy + 8.0f * s);
        glVertex2f(x0 + 1.0f, tailCy - 8.0f * s);
        glVertex2f(x0 - 12.0f * s, tailCy);
    } else if (L.cellY1 <= y0 + 0.5f) { // the pawn is below the bubble (family margin mode): tail on the bottom edge, over his cell's centre
        float tailCx = (L.cellX0 + L.cellX1) * 0.5f;
        glVertex2f(tailCx - 8.0f * s, y0 + 1.0f);
        glVertex2f(tailCx + 8.0f * s, y0 + 1.0f);
        glVertex2f(tailCx, y0 - 12.0f * s);
    } else { // the pawn is right of the bubble (Main, game): tail on the right edge, centred on the bubble's mid-height, which is the pawn's own centre height
        glVertex2f(x1 - 1.0f, tailCy + 8.0f * s);
        glVertex2f(x1 - 1.0f, tailCy - 8.0f * s);
        glVertex2f(x1 + 12.0f * s, tailCy);
    }
    glEnd();
    glDisable(GL_BLEND);

    // the revealed text, line by line - the reveal counts decoded
    // characters across the wrapped lines
    int remaining = g_Dlg.active ? g_Dlg.revealed : 0;
    for (int i = 0; i < nLines; i++) {
        float base = y1 - 22.0f * s - i * 16.0f * s;
        int take = remaining < 0 ? 0 : remaining > lineChars[i] ? lineChars[i] : remaining;
        remaining -= lineChars[i];
        if (take <= 0) continue;
        int bytes = PawnByteLenForChars(lines[i].c_str(), take);
        string part = lines[i].substr(0, (size_t)bytes);
        UITextDraw(x0 + 12.0f * s, base, 14, 0, 0.94f, 0.93f, 0.88f, 1.0f, part.c_str());
    }

    if (chipsStep) {
        // the choice chips: independently available answers -
        // dismissing the bubble never dismisses them
        struct ChipDef { const char* label; int id; bool enabled; };
        ChipDef defs[2];
        int n = 0;
        if (g_Flow == FLOW_LANGUAGE) {
            defs[n++] = { "English", 0, true };
            defs[n++] = { "Arabic - coming soon", 1, false };
        } else if (g_Flow == FLOW_DEFER) {
            defs[n++] = { "Now", 4, true };
            defs[n++] = { "Later", 5, true };
        } else if (g_GuideShow == GSHOW_OFFER) {
            defs[n++] = { "Now", 6, true };
            defs[n++] = { "Later", 7, true };
        } else {
            defs[n++] = { "Yes", 2, true };
            defs[n++] = { "No", 3, true };
        }
        float cxp = x0 + 12.0f * s;
        float cy0 = y0 + 8.0f * s, cy1 = cy0 + 24.0f * s;
        for (int i = 0; i < n; i++) {
            float tw = UITextWidth(defs[i].label, 13, 0);
            float cw = tw + 22.0f * s;
            PawnChipRect& R = g_Chips[g_ChipCount];
            R.x0 = cxp; R.x1 = cxp + cw; R.y0 = cy0; R.y1 = cy1; R.id = defs[i].id; R.enabled = defs[i].enabled;
            g_ChipCount++;
            if (defs[i].enabled) {
                PawnRoundFill(cxp, cy0, cxp + cw, cy1, 6.0f * s, 0.85f, 0.68f, 0.35f, 0.20f);
                PawnRoundBorder(cxp, cy0, cxp + cw, cy1, 6.0f * s, 0.85f, 0.68f, 0.35f, 0.55f);
                UITextDraw(cxp + 11.0f * s, PawnChipBaseline(cy0, s, defs[i].label), 13, 0, 0.94f, 0.78f, 0.44f, 1.0f, defs[i].label);
            } else {
                PawnRoundFill(cxp, cy0, cxp + cw, cy1, 6.0f * s, 0.20f, 0.21f, 0.20f, 0.50f);
                PawnRoundBorder(cxp, cy0, cxp + cw, cy1, 6.0f * s, 0.75f, 0.74f, 0.68f, 0.16f);
                UITextDraw(cxp + 11.0f * s, PawnChipBaseline(cy0, s, defs[i].label), 13, 0, 0.58f, 0.60f, 0.55f, 1.0f, defs[i].label);
            }
            cxp += cw + 8.0f * s;
        }
    }
    EndOverlay();
    glMatrixMode((GLenum)entryMode);
    glPopAttrib();
}

// ----------------------------- the presence pass -----------------------------
// His own small 3D pass, after DrawMenu, in the promotion
// picker's idiom: a scissored viewport cell with its own
// projection, the real pawn geometry (models or fallback), full
// state save/restore, no shadows, and the piece-marker
// instrumentation explicitly blind to him.
//
// Where he stands inside the cell: the camera below centres the
// pawn model in the 104s cell, and the model is only ~0.45 world
// units wide, so unshifted his silhouette would span roughly
// [36s, 67s] of the cell - while the bubble's tail tip ends at
// cellX0 + 2s. That left ~34 s-units of empty floor between the
// tail and the pawn at every window size (pixel-measured on
// captures at 700x700, 1280x720, 1536x864 and 1920x1080: gaps of
// 36 / 36 / 43 / 55 px). The draw therefore shifts the viewport
// left by the difference, standing his left edge at
// PAWN_FIG_LEFT_S - immediately beside the tail - while the
// scissor stays on the cell, so nothing can spill past it and
// the cell remains his hit region exactly as laid out.
static const float PAWN_SIL_LEFT_S = 36.0f;  // the centred silhouette's left edge, s-units from cellX0
static const float PAWN_SIL_RIGHT_S = 67.0f; // ... and its right edge
static const float PAWN_FIG_LEFT_S = 8.0f;   // where his left edge stands after the shift
static void PawnDrawFigure(const PawnLayout& L) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    float bob = 0, tilt = 0;
    if (settings.uianim) {
        int idleBase = g_LastInputMs > g_MainSinceMs ? g_LastInputMs : g_MainSinceMs;
        bool dozing = g_WasOnMain && !g_Dlg.active && (now - idleBase) > PAWN_DOZE_MS;
        if (dozing) {
            bob = sinf(now * 0.0011f) * 0.012f;
            tilt = 5.0f + sinf(now * 0.0011f) * 2.0f; // the slow nod
        } else {
            bob = sinf(now * 0.0022f) * 0.018f;
            int cyc = now % 6500;
            if (cyc < 340) { float t = cyc / 340.0f; bob += sinf(t * 3.14159f) * 0.10f; } // the occasional hop
        }
    }
    int vx = (int)(L.cellX0 + 0.5f), vy = (int)(L.cellY0 + 0.5f);
    int vw = (int)(L.cellX1 - L.cellX0 + 0.5f), vh = (int)(L.cellY1 - L.cellY0 + 0.5f);
    // the state boundary: every attribute group this pass (or
    // the geometry drawn under it) can touch - viewport, scissor,
    // enables, depth, texture, current colour, lighting, blend -
    // is saved and restored, and the entry matrix mode is saved
    // separately (attributes do not cover it) and put back. The
    // renderer is left in exactly the state the pass found,
    // whatever the caller had set up: no assumed full-window
    // viewport, no unconditional texture disable.
    GLint entryMode = GL_MODELVIEW;
    glGetIntegerv(GL_MATRIX_MODE, &entryMode);
    glPushAttrib(GL_VIEWPORT_BIT | GL_SCISSOR_BIT | GL_ENABLE_BIT | GL_DEPTH_BUFFER_BIT |
                 GL_TEXTURE_BIT | GL_CURRENT_BIT | GL_LIGHTING_BIT | GL_COLOR_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glEnable(GL_SCISSOR_TEST);
    // the placement shift (see the constants above): the viewport
    // moves left, the scissor does not - he stands beside the
    // bubble's tail instead of in the middle of his cell. The
    // shift is proportional to the cell's width (the constants
    // are stated for the 104s cell): a smaller cell - the family
    // top mode's - renders him proportionally smaller, so the
    // same fraction keeps his left edge at the same relative
    // stand. For the 104s cell the value is exactly the old one.
    int shiftPx = (int)((L.cellX1 - L.cellX0) * ((PAWN_SIL_LEFT_S - PAWN_FIG_LEFT_S) / 104.0f) + 0.5f);
    glViewport(vx - shiftPx, vy, vw, vh);
    glScissor(vx, vy, vw, vh);
    glClear(GL_DEPTH_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(38.0, 1.0, 0.1, 20.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    gluLookAt(0.0, 0.80, 2.05, 0.0, 0.38, 0.0, 0.0, 1.0, 0.0);
    float lightPos[4] = { 5.0f, 10.0f, 5.0f, 1.0f };
    glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
    float amb[4] = { 0.25f, 0.25f, 0.25f, 1.0f };
    glLightfv(GL_LIGHT0, GL_AMBIENT, amb);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glPushMatrix();
        glTranslatef(0.0f, bob, 0.0f);
        if (tilt != 0.0f) glRotatef(tilt, 1, 0, 0);
        glRotatef(-22.0f, 0, 1, 0); // turned a little toward the room
        bool savedArm = gMarkersArm;
        gMarkersArm = false; // not a board piece: the instrumentation must not record him
        DrawShapeOnly(PAWN);
        gMarkersArm = savedArm;
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode((GLenum)entryMode);
    glPopAttrib();
}

void PawnDrawPass() {
    if (ui == UI_GAME) {
        // the tour's in-game presence: the game's one exception
        // to menus-only, drawn in the raised corner layout under
        // the strict gate - the moment any of its conditions
        // drops (pause, game over, review, the tour ending) he
        // is simply not there
        if (!PawnTourGate()) { g_BubShownValid = false; g_ChipCount = 0; return; }
        PawnLayout L = ComputePawnLayoutGame(winW, winH);
        PawnDrawFigure(L);
        if (g_Dlg.active) PawnDrawBubble(L, false); // no chips in game - the questions live in the menus
        else { g_BubShownValid = false; g_ChipCount = 0; }
        return;
    }
    if (ui == UI_SETTINGS || ui == UI_GRAPHICS) {
        // the family pages (Phase 3): he presents there only
        // for the guide - its offer, its chapters - under the
        // guide's own eligibility, in the family layout for THIS
        // page (the two pages place him differently)
        if (!PawnFamilyPresent()) { g_BubShownValid = false; g_ChipCount = 0; return; }
        PawnLayout L = ComputePawnLayoutFamily(winW, winH, ui == UI_GRAPHICS ? 1 : 0);
        PawnDrawFigure(L);
        // the show-home boundary (fix round 2): a show carried
        // to the wrong page by a hop no tick has seen yet draws
        // no bubble and no chips here - the figure stands, the
        // show waits for its page (or for the tick that
        // suspends it). A Stage 3 reaction off its home page
        // (§9.6 rule 1) gets the same treatment: no bubble drawn
        // here, and the draw itself clears the shown state so no
        // stale geometry can be clicked - the tick discards it.
        bool showHere = PawnGuideShowAtHome() && (!g_FamReact.active || g_FamReact.homePage == ui);
        bool chipsStep = PawnChipsVisible() && showHere; // the offer's Now/Later chips, when the offer is the show - and this page is its home
        if ((g_Dlg.active && showHere) || chipsStep) PawnDrawBubble(L, chipsStep);
        else { g_BubShownValid = false; g_ChipCount = 0; }
        return;
    }
    if (ui != UI_MENU || menuPage != MenuPage::Main) return;
    PawnLayout L = ComputePawnLayout(winW, winH);
    {   // print-only measured geometry, once per window size (the
        // suite asserts the overlaps against the real shell layout)
        static int doneW = -1, doneH = -1;
        if (doneW != winW || doneH != winH) {
            doneW = winW; doneH = winH;
            printf("[pawn-layout] %dx%d cell [%.0f,%.0f]-[%.0f,%.0f] bubble max [%.0f,%.0f]-[%.0f,%.0f] text width %.0f\n",
                   winW, winH, L.cellX0, L.cellY0, L.cellX1, L.cellY1, L.bubX0, L.bubY0, L.bubX1, L.bubY1, L.bubTextW);
            fflush(stdout);
        }
    }
    if (!PawnPresent()) { g_BubShownValid = false; g_ChipCount = 0; return; }
    // the start marker (owner's addition, 2 Dec): while the
    // tour's first beat is owed, the New Game row wears a gold
    // ring - he points at the button without ever touching it,
    // and the choice stays entirely the player's. The pulse is
    // UI motion, so it freezes with animations off
    if (PawnTourStateOn() && PawnBeatCursor() == 0) {
        float bx0, by0, bx1, by1;
        if (MainMenuNewGameBand(bx0, by0, bx1, by1)) {
            int now = glutGet(GLUT_ELAPSED_TIME);
            float pulse = settings.uianim ? 0.70f + 0.30f * (0.5f + 0.5f * sinf(now * 0.005f)) : 1.0f;
            PawnRoundBorder(bx0 - 3.0f, by0 - 3.0f, bx1 + 3.0f, by1 + 3.0f, 8.0f, 0.85f, 0.68f, 0.35f, 0.90f * pulse);
        }
    }
    PawnDrawFigure(L);
    bool chipsStep = PawnChipsVisible();
    if (g_Dlg.active || chipsStep) PawnDrawBubble(L, chipsStep);
    else { g_BubShownValid = false; g_ChipCount = 0; }
}

// ----------------------------- his hit regions -----------------------------
// The bubble and the pawn only (plus the onboarding chips, which
// live inside the bubble). Menu targets are never inside them -
// the layout keeps the regions disjoint, so testing him first
// cannot shadow a menu control.
bool PawnClickAt(float mx, float gy) {
    if (ui == UI_GAME) {
        // his game-page regions during the tour: the bubble and
        // the pawn's cell, in the raised layout the draw pass
        // used (the hit test consumes exactly what was drawn).
        // The two-click rule works here; pokes do not - in game
        // he is working, not performing
        if (!PawnTourGate()) return false;
        int now = glutGet(GLUT_ELAPSED_TIME);
        PawnNoteInput(now);
        PawnLayout L = ComputePawnLayoutGame(winW, winH);
        bool onBubble = g_BubShownValid && mx >= g_BubShown[0] && mx <= g_BubShown[2] && gy >= g_BubShown[1] && gy <= g_BubShown[3];
        bool onPawn = mx >= L.cellX0 && mx <= L.cellX1 && gy >= L.cellY0 && gy <= L.cellY1;
        if (!onBubble && !onPawn) return false;
        if (g_Dlg.active) {
            if (!g_Dlg.complete) PawnCompleteLine(now);
            else if (g_TourShow == TSHOW_BEAT && g_TourShowId && g_Dlg.line && strcmp(g_Dlg.line->id, g_TourShowId) == 0
                     && PawnBeatCursor() == g_TourShowBeat && PawnTourNudgeFor(g_TourShowBeat)) {
                // an instruction whose action is still owed is
                // never click-dismissed (owner's playtest
                // ruling, 2 Dec - a click before acting used to
                // lose the instruction for good): the poke earns
                // the nudge instead - he comments, repeats the
                // key, and the instruction returns after it
                g_TourNudgeId = PawnTourNudgeFor(g_TourShowBeat);
                PawnDismissLine(now);
            }
            else PawnDismissLine(now);
        }
        return true; // his region: consumed either way, so a click on him never falls through to the board
    }
    if (ui == UI_SETTINGS || ui == UI_GRAPHICS) {
        // his family-page regions (Phase 3): the bubble and the
        // pawn's cell, in the family layout the draw pass used.
        // ui.cpp's mouse paths consult him BEFORE row
        // hit-testing, so a click on him never reaches a row.
        // Dismissal only - no pokes here; on these pages he is
        // working, not performing
        if (!PawnFamilyPresent()) return false;
        int nowF = glutGet(GLUT_ELAPSED_TIME);
        PawnNoteInput(nowF);
        // the show-home boundary (fix round 2): the chips and
        // the bubble a previous page drew may still be standing
        // in g_Chips/g_BubShown - stale geometry from the show's
        // home page. While this page is not the show's home,
        // none of it answers: no chip transaction, no completing
        // or dismissing his line. His cell on THIS page is still
        // his region (consumed below), it just cannot reach the
        // show from here. A Stage 3 reaction off its home page
        // (§9.6 rule 1) is bounded identically: not completable
        // or dismissible from the wrong page, ever.
        bool showHere = PawnGuideShowAtHome() && (!g_FamReact.active || g_FamReact.homePage == ui);
        // the offer's chips first (they live inside the bubble):
        // an answer is a transaction, not a dismissal
        if (showHere) {
            for (int i = 0; i < g_ChipCount; i++) {
                if (mx >= g_Chips[i].x0 && mx <= g_Chips[i].x1 && gy >= g_Chips[i].y0 && gy <= g_Chips[i].y1) {
                    if (g_Chips[i].enabled) {
                        if (g_Chips[i].id == 6) PawnAnswerGuideOffer(true, nowF);
                        else if (g_Chips[i].id == 7) PawnAnswerGuideOffer(false, nowF);
                    }
                    return true; // his chip: consumed either way
                }
            }
        }
        PawnLayout LF = ComputePawnLayoutFamily(winW, winH, ui == UI_GRAPHICS ? 1 : 0);
        bool onBubbleF = showHere && g_BubShownValid && mx >= g_BubShown[0] && mx <= g_BubShown[2] && gy >= g_BubShown[1] && gy <= g_BubShown[3];
        bool onPawnF = mx >= LF.cellX0 && mx <= LF.cellX1 && gy >= LF.cellY0 && gy <= LF.cellY1;
        if (!onBubbleF && !onPawnF) return false;
        if (showHere && g_Dlg.active) {
            if (!g_Dlg.complete) PawnCompleteLine(nowF);
            else PawnDismissLine(nowF);
        }
        return true; // his region: consumed either way
    }
    if (ui != UI_MENU || menuPage != MenuPage::Main) return false;
    if (!PawnPresent()) return false;
    int now = glutGet(GLUT_ELAPSED_TIME);
    PawnNoteInput(now);
    for (int i = 0; i < g_ChipCount; i++) {
        if (mx >= g_Chips[i].x0 && mx <= g_Chips[i].x1 && gy >= g_Chips[i].y0 && gy <= g_Chips[i].y1) {
            if (g_Chips[i].enabled) {
                if (g_Chips[i].id == 0) PawnAnswerLanguage(now);
                else if (g_Chips[i].id == 2) PawnAnswerOptIn(true, now);
                else if (g_Chips[i].id == 3) PawnAnswerOptIn(false, now);
                else if (g_Chips[i].id == 4) PawnAnswerDefer(true, now);
                else if (g_Chips[i].id == 5) PawnAnswerDefer(false, now);
            }
            return true; // even the greyed chip is his region - the click is his, it just does nothing
        }
    }
    PawnLayout L = ComputePawnLayout(winW, winH);
    bool onBubble = g_BubShownValid && mx >= g_BubShown[0] && mx <= g_BubShown[2] && gy >= g_BubShown[1] && gy <= g_BubShown[3];
    bool onPawn = mx >= L.cellX0 && mx <= L.cellX1 && gy >= L.cellY0 && gy <= L.cellY1;
    if (!onBubble && !onPawn) return false;
    if (g_Dlg.active) {
        if (!g_Dlg.complete) PawnCompleteLine(now);
        else PawnDismissLine(now);
        return true;
    }
    if (onPawn && g_Flow == FLOW_NONE && g_Pawn.consent == 1) {
        if (now - g_LastPokeMs >= PAWN_POKE_COOLDOWN_MS) {
            static const char* const pokeIds[3] = { "poke_1", "poke_2", "poke_3" };
            g_LastEventSource = PAWN_SRC_PLAYER;
            if (PawnSpeak(pokeIds[g_PokeIdx % 3], PRIO_POKE, now)) {
                g_PokeIdx++;
                g_LastPokeMs = now;
                g_LastReactionMs[TRIG_POKE] = now;
            }
        }
        return true;
    }
    return true; // his region (the pawn during onboarding, the waiting bubble): consumed, no action
}
