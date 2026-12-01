// Staunton - pawn.cpp
// Pawn the Guider: the menu companion. This unit owns his one
// persisted state object, the narrow settings interface main.cpp
// serialises through, the line table, the dialogue/typewriter
// runtime with its blip voice and music ducking, the first-launch
// consent flow, the presence pass, and the one-shot reset.
// Everything here is menu-only: nothing draws or speaks during
// active play and no new duck begins there - an already-active
// duck may only complete its short release (see PawnTick). Every
// activity gate checks consent AND enablement together.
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
static const int PAWN_IDLE_SPEAK_MS = 45000; // menu idle before menu_idle_long may fire
static const int PAWN_IDLE_COOLDOWN_MS = 120000; // and at most once per this span (plus once per visit)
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
    if (sscanf(line, "pawntour=%d", &v) == 1) { g_Pawn.tour = v < 0 ? 0 : v > 2 ? 2 : v; return true; }
    if (sscanf(line, "pawnbeat=%d", &v) == 1) { g_Pawn.beat = v < 0 ? 0 : v; return true; }
    if (sscanf(line, "pawnreset=%d", &v) == 1) { g_Pawn.resetArmed = v ? 1 : 0; return true; }
    return false;
}

int PawnSettingsWrite(FILE* f) {
    return fprintf(f, "pawnconsent=%d\npawnenabled=%d\npawndefer=%d\npawnlang=%d\npawntour=%d\npawnbeat=%d\npawnreset=%d\n",
                   g_Pawn.consent, g_Pawn.enabled, g_Pawn.defer, g_Pawn.lang, g_Pawn.tour, g_Pawn.beat, g_Pawn.resetArmed);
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
    { "tour_coming",     MOOD_SMUG,    "The grand tour is still being built - even a Guider needs something to guide you through. When it opens, I will show you everything. Personally." },
    { "poke_1",          MOOD_WOUNDED, "Hey. Careful. I am fragile. I am also the guide. Show some respect." },
    { "poke_2",          MOOD_FLAT,    "Again? I am not a button. I am a personality." },
    { "poke_3",          MOOD_SMUG,    "Okay, that's three. I am telling the king about this." },
    { "off_back",        MOOD_SMUG,    "I'm back! Did you miss me? Don't answer that. I already know." },
    { "menu_idle_long",  MOOD_FLAT,    "Take your time. I'm a pawn. Standing still is my entire profession." },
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
enum { PRIO_IDLE = 10, PRIO_POKE = 30, PRIO_OFFBACK = 50, PRIO_ONBOARD = 100 };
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
enum { PAWN_SRC_PLAYER = 0, PAWN_SRC_TUTORIAL = 1, PAWN_SRC_SYSTEM = 2 };
struct PawnReactionDef { int trigger; const char* lineId; int priority; int cooldownMs; bool oncePerVisit; };
static const PawnReactionDef kReactions[] = {
    { TRIG_OFF_BACK,  "off_back",       PRIO_OFFBACK, 0,                    false },
    { TRIG_IDLE_LONG, "menu_idle_long", PRIO_IDLE,    PAWN_IDLE_COOLDOWN_MS, true  },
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

// ----------------------------- the first-launch flow -----------------------------
// greeting -> language -> opt-in, at the first safe Main-menu
// visit while consent is Unasked. The flow step is the source of
// truth; the dialogue is just its current line. Dismissing a
// step's line advances the narration steps; the language and
// opt-in steps advance only on an explicit chip answer -
// dismissing optin_ask's bubble is not an answer.
enum PawnFlowStep {
    FLOW_NONE = 0, FLOW_GREET, FLOW_LANGUAGE, FLOW_AFTER_PICK,
    FLOW_NAME_JOKE, FLOW_OPTIN, FLOW_YES, FLOW_NO, FLOW_TOUR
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
        case FLOW_TOUR: return "tour_coming";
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
            case FLOW_YES: PawnFlowSetStep(FLOW_TOUR); break;
            case FLOW_NO: PawnFlowSetStep(FLOW_NONE); break; // optin_no was the final word; presence ends with it
            case FLOW_TOUR: PawnFlowSetStep(FLOW_NONE); break;
            default: break; // FLOW_LANGUAGE / FLOW_OPTIN: no advance without an answer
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

// ----------------------------- presence + the frame tick -----------------------------
static bool g_WasOnMain = false;
static int g_Visit = 0;          // increments on each arrival at the Main page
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

// Silence everything, immediately: dialogue stopped (blips via
// the safe release), duck released smoothly. Presence itself is
// the caller's business (the state gate already covers it).
static void PawnSilence(int nowMs) {
    PawnDialogueStop();
    PawnDuckForceRelease(nowMs);
}

void PawnTick(int nowMs) {
    g_LastTickMs = nowMs;
    bool onMain = (ui == UI_MENU && menuPage == MenuPage::Main);
    if (onMain && !g_WasOnMain) {
        g_Visit++;
        g_MainSinceMs = nowMs;
        g_LastInputMs = nowMs;
    }
    if (!onMain && g_WasOnMain) {
        // leaving the Main page ends any delivery where it stands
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
    g_WasOnMain = onMain;

    if (onMain) {
        if (g_Pawn.consent == 0 && g_Flow == FLOW_NONE) {
            // a safe Main-menu visit with consent Unasked starts
            // (or resumes) onboarding; a saved language resumes at
            // the question, never a replayed greeting
            PawnFlowSetStep(g_Pawn.lang == 0 ? FLOW_OPTIN : FLOW_GREET);
        }
        PawnFlowService(nowMs);
        if (g_OffBackPending && g_Flow == FLOW_NONE && !g_Dlg.active && PawnPresent()) {
            if (PawnPostReaction(TRIG_OFF_BACK, PAWN_SRC_SYSTEM, nowMs, g_Visit)) g_OffBackPending = false;
        }
        // the long-idle speech reaction: a delayed SPEECH event
        // with its own once-per-visit + cooldown policy - the
        // silent idle animation below is a separate, visual thing
        if (g_Flow == FLOW_NONE && !g_Dlg.active && PawnPresent()) {
            int idleSince = g_LastInputMs > g_MainSinceMs ? g_LastInputMs : g_MainSinceMs;
            if (g_LastLineEndMs > idleSince) idleSince = g_LastLineEndMs;
            if (nowMs - idleSince >= PAWN_IDLE_SPEAK_MS)
                PawnPostReaction(TRIG_IDLE_LONG, PAWN_SRC_SYSTEM, nowMs, g_Visit);
        }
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
    PawnDialogueStop();
    g_Flow = FLOW_NONE;
    g_FlowLineUp = false;
    g_StepSpoken = false;
    g_StepInterrupted = false;
    g_StepWasComplete = false;
    g_OffBackPending = false;
    g_PokeIdx = 0;
    g_LastPokeMs = -100000;
    for (int i = 0; i < 4; i++) { g_LastReactionMs[i] = -100000; g_ReactionVisit[i] = -1; }
}

// Verify the saved file holds the complete reset state: every
// pawn key present, at its initial value. A key that is missing
// is a failed verification, never a pass.
static bool PawnResetVerifySaved() {
    static const struct { const char* key; int want; } kWant[7] = {
        { "pawnconsent", 0 }, { "pawnenabled", 1 }, { "pawndefer", 0 }, { "pawnlang", -1 },
        { "pawntour", 0 }, { "pawnbeat", 0 }, { "pawnreset", 0 },
    };
    FILE* f = fopen("settings.txt", "r");
    if (!f) return false;
    bool found[7] = { false, false, false, false, false, false, false };
    char line[64];
    while (fgets(line, sizeof(line), f)) {
        for (int i = 0; i < 7; i++) {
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
    for (int i = 0; i < 7; i++) if (!found[i]) return false;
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
// and the tour row is an honest non-interactive "Coming soon".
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
    if (i == 8) return "Guider's tour - Coming soon";
    return "";
}

const char* PawnSettingsRowDesc(int i) {
    if (i == 6) return "The Guider. When off, he disappears completely - no comments, no tutorial, no appearances - until you turn him back on. His progress and memory are kept.";
    return "";
}

bool PawnSettingsRowAdjustable(int i) {
    if (i == 6) return g_Pawn.consent == 1; // subordinate to consent: Unasked non-interactive, Declined locked
    return false; // Reset is an action row, the tour row is inert - neither draws as a value
}

void PawnSettingsRowAdjust(int i, int dir) {
    if (i != 6 || dir == 0) return;
    if (g_Pawn.consent != 1) return; // an enable attempt after Declined (or before asking) changes nothing
    bool was = g_Pawn.enabled != 0;
    g_Pawn.enabled = was ? 0 : 1;
    if (!SaveSettings()) {
        // the music-volume row's rule: a failed save reverts the
        // value - what the player sees stays what is in effect -
        // and the status line says so
        g_Pawn.enabled = was ? 1 : 0;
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

// The bubble's word wrap: greedy, at most four lines, measured
// through the same explicit-height helper the other layouts use.
int PawnWrapLine(const char* text, int w, int h, string out[4]) {
    PawnLayout L = ComputePawnLayout(w, h);
    float maxW = L.bubTextW;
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

bool PawnChipsVisible() { return g_Flow == FLOW_LANGUAGE || g_Flow == FLOW_OPTIN; }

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
        nLines = PawnWrapLine(g_Dlg.line->text, winW, winH, lines);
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
    // the tail: a small triangle on the bubble's right edge,
    // pointing at the pawn - centred on the bubble's mid-height,
    // which is the pawn's own centre height
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.055f, 0.060f, 0.055f, 0.88f);
    float tailCy = y0 + hgt * 0.5f;
    glBegin(GL_TRIANGLES);
        glVertex2f(x1 - 1.0f, tailCy + 8.0f * s);
        glVertex2f(x1 - 1.0f, tailCy - 8.0f * s);
        glVertex2f(x1 + 12.0f * s, tailCy);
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
    // bubble's tail instead of in the middle of his cell
    int shiftPx = (int)((PAWN_SIL_LEFT_S - PAWN_FIG_LEFT_S) * L.s + 0.5f);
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
