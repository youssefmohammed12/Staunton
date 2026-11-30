// Staunton - audio.cpp (split from the single-file build in v1.23)
#include "Staunton.h"

// ----------------------------- audio engine (waveOut) -----------------------------
// Music and effects both play through waveOut on separate streams:
// the music is one looping buffer, effects are volume-scaled copies
// played through a small pool of voices. PlaySound above remains as
// the fallback when a WAV file is missing.
bool musicOn = true;
#ifdef _WIN32
struct MusWfx {
    unsigned short wFormatTag, nChannels;
    unsigned long nSamplesPerSec, nAvgBytesPerSec;
    unsigned short nBlockAlign, wBitsPerSample, cbSize;
};
struct MusHdr {
    char* lpData;
    unsigned long dwBufferLength, dwBytesRecorded;
    void* dwUser;
    unsigned long dwFlags, dwLoops;
    void* lpNext;
    void* reserved;
};
typedef unsigned int (WINAPI *WoOpenFn)(void**, unsigned int, const MusWfx*, void*, void*, unsigned long);
typedef unsigned int (WINAPI *WoHdrFn)(void*, MusHdr*, unsigned int);
typedef unsigned int (WINAPI *WoSimpleFn)(void*);
typedef unsigned int (WINAPI *WoVolFn)(void*, unsigned long);
static WoOpenFn g_WoOpen = nullptr;
static WoHdrFn g_WoPrepare = nullptr, g_WoWrite = nullptr, g_WoUnprepare = nullptr;
static WoSimpleFn g_WoPause = nullptr, g_WoRestart = nullptr, g_WoReset = nullptr;
static WoSimpleFn g_WoClose = nullptr; // v1.61: for cleaning up a partially initialised music voice
static WoVolFn g_WoSetVol = nullptr;
static bool g_AudioTried = false, g_AudioOk = false;

static bool AudioInitFns() {
    if (g_AudioTried) return g_AudioOk;
    g_AudioTried = true;
    HMODULE h = LoadLibraryA("winmm.dll");
    if (!h) return false;
    g_WoOpen = (WoOpenFn)GetProcAddress(h, "waveOutOpen");
    g_WoPrepare = (WoHdrFn)GetProcAddress(h, "waveOutPrepareHeader");
    g_WoWrite = (WoHdrFn)GetProcAddress(h, "waveOutWrite");
    g_WoUnprepare = (WoHdrFn)GetProcAddress(h, "waveOutUnprepareHeader");
    g_WoPause = (WoSimpleFn)GetProcAddress(h, "waveOutPause");
    g_WoRestart = (WoSimpleFn)GetProcAddress(h, "waveOutRestart");
    g_WoReset = (WoSimpleFn)GetProcAddress(h, "waveOutReset");
    g_WoClose = (WoSimpleFn)GetProcAddress(h, "waveOutClose");
    g_WoSetVol = (WoVolFn)GetProcAddress(h, "waveOutSetVolume");
    g_AudioOk = (g_WoOpen && g_WoPrepare && g_WoWrite);
    return g_AudioOk;
}

static bool ParseWavFile(const char* path, MusWfx& wfx, char*& data, unsigned long& len) {
    data = nullptr; len = 0;
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 44) { fclose(f); return false; }
    char* raw = new char[size];
    if (fread(raw, 1, size, f) != (size_t)size) { fclose(f); delete[] raw; return false; }
    fclose(f);
    if (memcmp(raw, "RIFF", 4) != 0 || memcmp(raw + 8, "WAVE", 4) != 0) { delete[] raw; return false; }
    memset(&wfx, 0, sizeof(wfx));
    char* dataPtr = nullptr;
    unsigned long dataLen = 0;
    bool haveFmt = false;
    // v1.61 (audit): every chunk is bounds-checked against the real file
    // size before it is read or skipped - the old walk trusted each
    // chunk's declared size, so a truncated or malformed file could walk
    // the fmt copy (and the walk itself) past the end of the buffer.
    // v1.61.1 (review follow-up): the walk runs in 64-bit throughout. The
    // v1.61 check cast the declared size to long - 32-bit on Windows - so
    // a chunk claiming more than INT_MAX wrapped negative, read as
    // "fits", and the data branch would copy far past the buffer.
    unsigned long long fsize = (unsigned long long)size;
    unsigned long long pos = 12;
    while (pos + 8 <= fsize) {
        unsigned long long chunkSize = (unsigned long long)(unsigned char)raw[pos + 4]
            | ((unsigned long long)(unsigned char)raw[pos + 5] << 8)
            | ((unsigned long long)(unsigned char)raw[pos + 6] << 16)
            | ((unsigned long long)(unsigned char)raw[pos + 7] << 24);
        bool overrun = (pos + 8 + chunkSize > fsize); // no narrowing anywhere: the declared size is validated before any use
        if (memcmp(raw + pos, "fmt ", 4) == 0) {
            if (chunkSize < 16 || pos + 8 + 16 > fsize) { delete[] raw; return false; }
            memcpy(&wfx, raw + pos + 8, 16);
            wfx.cbSize = 0;
            haveFmt = true;
        } else if (memcmp(raw + pos, "data", 4) == 0) {
            dataPtr = raw + pos + 8;
            dataLen = (unsigned long)(overrun ? (fsize - (pos + 8)) : chunkSize); // both branches are <= the real file size
            break; // the data chunk is the last one we need
        } else if (overrun) {
            break; // a trailing chunk claiming more than the file holds: stop, keep what parsed cleanly
        }
        pos += 8 + chunkSize + (chunkSize & 1);
    }
    if (!haveFmt || !dataPtr || dataLen == 0) { delete[] raw; return false; }
    // structural sanity the rest of the engine relies on: a real sample
    // rate, 1-2 channels, a block alignment that matches the format, and
    // a data length that ends on a whole frame
    if (wfx.nSamplesPerSec == 0 || wfx.nChannels < 1 || wfx.nChannels > 2) { delete[] raw; return false; }
    if (wfx.wBitsPerSample == 8 || wfx.wBitsPerSample == 16) {
        unsigned short wantAlign = (unsigned short)(wfx.nChannels * (wfx.wBitsPerSample / 8));
        if (wfx.nBlockAlign != wantAlign) { delete[] raw; return false; }
        dataLen -= dataLen % wantAlign;
        if (dataLen == 0) { delete[] raw; return false; }
    }
    data = new char[dataLen];
    memcpy(data, dataPtr, dataLen);
    len = dataLen;
    delete[] raw;
    return true;
}

// --- music: one looping buffer ---
static void* g_WoHandle = nullptr;
static MusHdr g_WoHdr;
static char* g_MusData = nullptr;
static bool g_MusReady = false;

static unsigned long MusicVolPacked() {
    unsigned long v = (unsigned long)(settings.musicVol * 65535 / 100);
    return (v << 16) | v;
}

// v1.61 (audit): unwind a music load that failed partway - the old code
// returned with the handle open and the sample buffer owned, so a later
// retry leaked both and stacked a second open on top of the first.
// v1.61.1 (review follow-up): the unwind honoured unprepare's result
// nowhere - if the device still owned the buffer, closing and freeing
// raced it. Now the buffer is released only when unprepare proves the
// device has let go; if it refuses, handle and buffer are deliberately
// left in place (a bounded leak on an already-failed path) and the
// loader is blocked from stacking a second open on top.
static bool g_MusBlocked = false;
static bool g_MusPrepared = false;
static void MusicCleanupFailedLoad(bool prepared) {
    if (g_WoHandle) {
        if (g_WoReset) g_WoReset(g_WoHandle);
        bool released = !prepared
            || (g_WoUnprepare && g_WoUnprepare(g_WoHandle, &g_WoHdr, sizeof(g_WoHdr)) == 0);
        if (!released) { g_MusBlocked = true; return; }
        g_MusPrepared = false;
        if (g_WoClose) g_WoClose(g_WoHandle);
        g_WoHandle = nullptr;
    }
    delete[] g_MusData;
    g_MusData = nullptr;
}

static bool MusicLoadWin32() {
    if (g_MusReady) return true;
    if (g_MusBlocked) return false; // v1.61.1: a previous failed load could not prove ownership was released
    MusWfx wfx;
    unsigned long len = 0;
    if (!ParseWavFile("sounds/music.wav", wfx, g_MusData, len)) return false;
    if (!AudioInitFns()) { delete[] g_MusData; g_MusData = nullptr; return false; }
    void* handle = nullptr;
    if (g_WoOpen(&handle, 0xFFFFFFFFu, &wfx, nullptr, nullptr, 0) != 0) { delete[] g_MusData; g_MusData = nullptr; return false; }
    g_WoHandle = handle;
    if (g_WoSetVol) g_WoSetVol(g_WoHandle, MusicVolPacked());
    memset(&g_WoHdr, 0, sizeof(g_WoHdr));
    g_WoHdr.lpData = g_MusData;
    g_WoHdr.dwBufferLength = len;
    g_WoHdr.dwFlags = 0x00000004ul | 0x00000008ul; // WHDR_BEGINLOOP | WHDR_ENDLOOP
    g_WoHdr.dwLoops = 0xFFFFFFFFul;
    if (g_WoPrepare(g_WoHandle, &g_WoHdr, sizeof(g_WoHdr)) != 0) { MusicCleanupFailedLoad(false); return false; }
    g_MusPrepared = true;
    if (g_WoWrite(g_WoHandle, &g_WoHdr, sizeof(g_WoHdr)) != 0) { MusicCleanupFailedLoad(true); return false; }
    g_MusReady = true;
    return true;
}

// --- effects: clips + a pool of voices, samples scaled by volume ---
struct WavClip { MusWfx fmt; char* data = nullptr; unsigned long len = 0; bool ok = false; };
static WavClip g_Clips[4];
static bool g_ClipsTried = false;
struct SfxVoice { void* handle = nullptr; MusWfx fmt = {}; MusHdr hdr; char* buf = nullptr; unsigned long bufCap = 0; bool started = false; bool prepared = false; }; // v1.61.1: prepared is tracked separately - a written voice is both, a prepare-then-failed-write voice is prepared only
static SfxVoice g_Voices[6];
static int g_VoiceNext = 0;

static void SfxLoadClips() {
    if (g_ClipsTried) return;
    g_ClipsTried = true;
    const char* files[4] = {"sounds/move.wav", "sounds/capture.wav", "sounds/end.wav", "sounds/check.wav"};
    for (int i = 0; i < 4; i++) {
        // v1.61 (audit): the voice path scales samples as 16-bit PCM -
        // verify the format tag as well as the depth, so a non-PCM file
        // is rejected here instead of being reinterpreted as samples
        bool parsed = ParseWavFile(files[i], g_Clips[i].fmt, g_Clips[i].data, g_Clips[i].len);
        g_Clips[i].ok = parsed && g_Clips[i].fmt.wFormatTag == 1 && g_Clips[i].fmt.wBitsPerSample == 16;
        if (parsed && !g_Clips[i].ok) {
            delete[] g_Clips[i].data;
            g_Clips[i].data = nullptr;
            g_Clips[i].len = 0;
        }
    }
}

static bool PlaySfxWaveOut(int kind) {
    if (kind < 0 || kind > 3) return false;
    if (!AudioInitFns()) return false;
    SfxLoadClips();
    WavClip& c = g_Clips[kind];
    if (!c.ok) return false;
    SfxVoice& v = g_Voices[g_VoiceNext];
    g_VoiceNext = (g_VoiceNext + 1) % 6;
    if (v.handle) {
        if (v.started) { if (g_WoReset) g_WoReset(v.handle); v.started = false; }
        // v1.61 (audit): the buffer is freed and replaced below, so the
        // device must confirm it has released the header first. The old
        // code ignored unprepare's result and freed unconditionally -
        // if the buffer was still playing, that freed memory the device
        // was still reading. On refusal, skip this voice instead (the
        // caller falls back to the PlaySound path for this effect).
        // v1.61.1 (review follow-up): this keys on PREPARED, not started -
        // a voice whose write failed in v1.61 was prepared but never
        // marked started, so its still-prepared header survived into
        // this reuse and its buffer was freed underneath it.
        if (v.prepared) {
            if (!g_WoUnprepare || g_WoUnprepare(v.handle, &v.hdr, sizeof(v.hdr)) != 0) return false;
            v.prepared = false;
        }
        if (memcmp(&v.fmt, &c.fmt, sizeof(MusWfx)) != 0) {
            if (g_WoClose) g_WoClose(v.handle);
            v.handle = nullptr;
        }
    }
    if (!v.handle) {
        if (g_WoOpen(&v.handle, 0xFFFFFFFFu, &c.fmt, nullptr, nullptr, 0) != 0 || !v.handle) return false;
        v.fmt = c.fmt;
    }
    if (c.len > v.bufCap) {
        delete[] v.buf;
        v.buf = new char[c.len];
        v.bufCap = c.len;
    }
    float vol = settings.sfxVol / 100.0f;
    const short* in = (const short*)c.data;
    short* out = (short*)v.buf;
    unsigned long n = c.len / 2;
    for (unsigned long i = 0; i < n; i++) {
        int s = (int)(in[i] * vol);
        if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
        out[i] = (short)s;
    }
    memset(&v.hdr, 0, sizeof(v.hdr));
    v.hdr.lpData = v.buf;
    v.hdr.dwBufferLength = c.len;
    if (g_WoPrepare(v.handle, &v.hdr, sizeof(v.hdr)) != 0) return false;
    v.prepared = true; // v1.61.1: from here the header is the device's until the reuse path unprepares it - including when the write fails
    if (g_WoWrite(v.handle, &v.hdr, sizeof(v.hdr)) != 0) return false;
    v.started = true;
    return true;
}
#endif

void MusicStart() {
#ifdef _WIN32
    if (MusicLoadWin32() && !musicOn && g_WoPause) g_WoPause(g_WoHandle);
#endif
}
void MusicToggle() {
    musicOn = !musicOn;
#ifdef _WIN32
    if (g_MusReady) {
        if (musicOn) { if (g_WoRestart) g_WoRestart(g_WoHandle); }
        else if (g_WoPause) g_WoPause(g_WoHandle);
    }
#endif
    glutPostRedisplay();
}
void MusicApplyVolume() {
#ifdef _WIN32
    if (g_MusReady && g_WoSetVol) g_WoSetVol(g_WoHandle, MusicVolPacked());
#endif
}
void AudioShutdown() {
#ifdef _WIN32
    if (g_WoHandle) {
        if (g_WoReset) g_WoReset(g_WoHandle);
        bool released = !g_MusPrepared || (g_WoUnprepare && g_WoUnprepare(g_WoHandle, &g_WoHdr, sizeof(g_WoHdr)) == 0);
        if (released) {
            g_MusPrepared = false;
            if (g_WoClose) g_WoClose(g_WoHandle);
            delete[] g_MusData;
            g_MusData = nullptr;
        }
        g_WoHandle = nullptr;
        g_MusReady = false;
    }
    for (int i = 0; i < 6; i++) {
        SfxVoice& v = g_Voices[i];
        if (v.handle) {
            if (g_WoReset) g_WoReset(v.handle);
            bool released = !v.prepared || (g_WoUnprepare && g_WoUnprepare(v.handle, &v.hdr, sizeof(v.hdr)) == 0);
            if (released) {
                if (g_WoClose) g_WoClose(v.handle);
                delete[] v.buf;
                v.buf = nullptr;
            }
            v.handle = nullptr;
            v.started = false;
            v.prepared = false;
        }
    }
    for (int i = 0; i < 4; i++) {
        delete[] g_Clips[i].data;
        g_Clips[i].data = nullptr;
        g_Clips[i].ok = false;
    }
#endif
}

void Snd(int kind) {
    if (settings.sfxVol <= 0) return;
#ifdef _WIN32
    if (PlaySfxWaveOut(kind)) return;
    const char* files[4] = {"sounds/move.wav", "sounds/capture.wav", "sounds/end.wav", "sounds/check.wav"};
    if (kind >= 0 && kind < 4 && PlayWav(files[kind])) return;
    if (kind == 2) MessageBeep(MB_ICONEXCLAMATION);
    else if (kind == 1) MessageBeep(MB_ICONASTERISK);
    else MessageBeep(MB_OK);
#else
    (void)kind;
#endif
}

