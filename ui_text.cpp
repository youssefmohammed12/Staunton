// Staunton - ui_text.cpp (v1.85, UI remake Phase 0): the UI text backend.
//
// One module owns fonts so the screens never do: it loads the two
// bundled Manrope weights, bakes them into texture atlases and draws
// UI text through one of three explicitly reported backends -
//   UI_TEXT_SDF     signed-distance-field atlas + a small GLSL 120
//                   shader (the preferred path, capability-gated and
//                   independent of the Rich renderer),
//   UI_TEXT_BITMAP  baked antialiased atlases at 16/24/48 px, drawn
//                   with plain fixed-function textured quads,
//   UI_TEXT_GLUT    the original GLUT bitmap behaviour, reproduced
//                   here so the game always has text.
// A shader failure with a working bitmap bake is BITMAP, not GLUT.
// Nothing in this file knows about menus, rows or screens; drawing
// and UITextWidth share the same metrics in every backend, which is
// the property the screens' layout math relies on.
#include "Staunton.h"
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <algorithm>
#include <unordered_map>

using std::vector;
using std::unordered_map;

// GL tokens beyond the 1.1 baseline this project builds against -
// values supplied locally, functions only ever called through the
// loaded pointers below (the v1.70 rule).
#ifndef GL_VERTEX_SHADER
#define GL_VERTEX_SHADER 0x8B31
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#endif
#ifndef GL_COMPILE_STATUS
#define GL_COMPILE_STATUS 0x8B81
#endif
#ifndef GL_LINK_STATUS
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_CURRENT_PROGRAM
#define GL_CURRENT_PROGRAM 0x8B8D
#endif
#ifndef GL_ACTIVE_TEXTURE
#define GL_ACTIVE_TEXTURE 0x84E0
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif

namespace {

// ---------------- configuration (Phase 0 brief, review s9) --------
const int   kFirstChar    = 32;
const int   kNumChars     = 95;              // printable ASCII 32..126
const float kSdfHeight    = 48.0f;           // SDF reference bake height
const int   kSdfPadding   = 6;
const unsigned char kSdfEdge = 128;
const float kSdfDistScale = 127.0f / 6.0f;   // ~21.17
const int   kAtlasSize    = 1024;
const int   kBitmapSizes[3] = { 16, 24, 48 };
const char* kFontPaths[2] = { "fonts/Manrope-Regular.ttf", "fonts/Manrope-SemiBold.ttf" };
const int   kWeights = 2;

// ---------------- shader entry points (loaded, never direct) ------
typedef GLuint (*PFNCREATESHADER)(GLenum);
typedef void   (*PFNSHADERSOURCE)(GLuint, GLsizei, const char* const*, const GLint*);
typedef void   (*PFNCOMPILESHADER)(GLuint);
typedef void   (*PFNGETSHADERIV)(GLuint, GLenum, GLint*);
typedef void   (*PFNGETSHADERINFOLOG)(GLuint, GLsizei, GLsizei*, char*);
typedef GLuint (*PFNCREATEPROGRAM)(void);
typedef void   (*PFNATTACHSHADER)(GLuint, GLuint);
typedef void   (*PFNLINKPROGRAM)(GLuint);
typedef void   (*PFNGETPROGRAMIV)(GLuint, GLenum, GLint*);
typedef void   (*PFNGETPROGRAMINFOLOG)(GLuint, GLsizei, GLsizei*, char*);
typedef void   (*PFNUSEPROGRAM)(GLuint);
typedef GLint  (*PFNGETUNIFORMLOCATION)(GLuint, const char*);
typedef void   (*PFNUNIFORM1I)(GLint, GLint);
typedef void   (*PFNUNIFORM1F)(GLint, float);
typedef void   (*PFNUNIFORM4F)(GLint, float, float, float, float);
typedef void   (*PFNDELETESHADER)(GLuint);
typedef void   (*PFNDELETEPROGRAM)(GLuint);
typedef void   (*PFNUIACTIVETEXTURE)(GLenum);

PFNCREATESHADER        pCreateShader = nullptr;
PFNSHADERSOURCE        pShaderSource = nullptr;
PFNCOMPILESHADER       pCompileShader = nullptr;
PFNGETSHADERIV         pGetShaderiv = nullptr;
PFNGETSHADERINFOLOG    pGetShaderInfoLog = nullptr;
PFNCREATEPROGRAM       pCreateProgram = nullptr;
PFNATTACHSHADER        pAttachShader = nullptr;
PFNLINKPROGRAM         pLinkProgram = nullptr;
PFNGETPROGRAMIV        pGetProgramiv = nullptr;
PFNGETPROGRAMINFOLOG   pGetProgramInfoLog = nullptr;
PFNUSEPROGRAM          pUseProgram = nullptr;
PFNGETUNIFORMLOCATION  pGetUniformLocation = nullptr;
PFNUNIFORM1I           pUniform1i = nullptr;
PFNUNIFORM1F           pUniform1f = nullptr;
PFNUNIFORM4F           pUniform4f = nullptr;
PFNDELETESHADER        pDeleteShader = nullptr;
PFNDELETEPROGRAM       pDeleteProgram = nullptr;
// Module-private active-texture pointer (v1.85 review correction):
// the project's shared pActiveTexture is loaded by Rich's loader,
// which does not reject the wgl sentinel values - a non-null check
// there does not prove the pointer callable. This module loads its
// own through the strict loader below and never touches Rich's.
PFNUIACTIVETEXTURE     uiTextActiveTexture = nullptr;

void* TextGetProc(const char* name) {
#ifdef _WIN32
    void* p = (void*)wglGetProcAddress(name);
    // wglGetProcAddress reports failure with sentinel values as well
    // as NULL (the review's loader-strictness condition) - reject all.
    if (p == (void*)1 || p == (void*)2 || p == (void*)3 || p == (void*)-1) return nullptr;
    return p;
#else
    return (void*)glXGetProcAddress((const GLubyte*)name);
#endif
}

bool LoadShaderProcs() {
    pCreateShader       = (PFNCREATESHADER)TextGetProc("glCreateShader");
    pShaderSource       = (PFNSHADERSOURCE)TextGetProc("glShaderSource");
    pCompileShader      = (PFNCOMPILESHADER)TextGetProc("glCompileShader");
    pGetShaderiv        = (PFNGETSHADERIV)TextGetProc("glGetShaderiv");
    pGetShaderInfoLog   = (PFNGETSHADERINFOLOG)TextGetProc("glGetShaderInfoLog");
    pCreateProgram      = (PFNCREATEPROGRAM)TextGetProc("glCreateProgram");
    pAttachShader       = (PFNATTACHSHADER)TextGetProc("glAttachShader");
    pLinkProgram        = (PFNLINKPROGRAM)TextGetProc("glLinkProgram");
    pGetProgramiv       = (PFNGETPROGRAMIV)TextGetProc("glGetProgramiv");
    pGetProgramInfoLog  = (PFNGETPROGRAMINFOLOG)TextGetProc("glGetProgramInfoLog");
    pUseProgram         = (PFNUSEPROGRAM)TextGetProc("glUseProgram");
    pGetUniformLocation = (PFNGETUNIFORMLOCATION)TextGetProc("glGetUniformLocation");
    pUniform1i          = (PFNUNIFORM1I)TextGetProc("glUniform1i");
    pUniform1f          = (PFNUNIFORM1F)TextGetProc("glUniform1f");
    pUniform4f          = (PFNUNIFORM4F)TextGetProc("glUniform4f");
    pDeleteShader       = (PFNDELETESHADER)TextGetProc("glDeleteShader");
    pDeleteProgram      = (PFNDELETEPROGRAM)TextGetProc("glDeleteProgram");
    uiTextActiveTexture = (PFNUIACTIVETEXTURE)TextGetProc("glActiveTexture");
    return pCreateShader && pShaderSource && pCompileShader && pGetShaderiv &&
           pCreateProgram && pAttachShader && pLinkProgram && pGetProgramiv &&
           pUseProgram && pGetUniformLocation && pUniform1i && pUniform1f &&
           pUniform4f && uiTextActiveTexture;
    // the info-log and delete entry points are used only when non-null;
    // a missing one degrades diagnostics and cleanup, not the path
}

// ---------------- font data ---------------------------------------
struct SdfGlyph {
    float u0 = 0, v0 = 0, u1 = 0, v1 = 0; // v0 is the glyph's TOP edge
    int w = 0, h = 0, xoff = 0, yoff = 0; // bake pixels (48 px reference)
    float adv = 0;                        // bake pixels
};
struct FontFace {
    SdfGlyph sdf[128];
    stbtt_bakedchar baked[3][kNumChars];  // [size index][codepoint - 32]
    unordered_map<int, float> kern48;     // (codepoint1 << 8) | codepoint2 -> advance at the 48 px reference
};
FontFace g_faces[kWeights];

UITextBackend g_backend = UI_TEXT_GLUT;
bool g_bitmapReady = false; // v1.86 review fix: in SDF mode the bitmap atlases may ALSO be built, as the small-text fallback (see UITextInit)
bool g_initDone = false;
bool g_shutdownDone = false;
GLuint g_sdfTex = 0;
GLuint g_bmpTex[kWeights][3] = {};
GLuint g_program = 0;
GLint  g_locAtlas = -1, g_locEdge = -1, g_locColor = -1;

int MapChar(int cp) { return (cp >= kFirstChar && cp < kFirstChar + kNumChars) ? cp : '?'; }

// Decodes ONE character from a UTF-8 string and advances p past
// it. A valid multi-byte sequence yields its codepoint; MapChar
// then maps anything outside printable ASCII to a single '?', so
// one unsupported character costs exactly one replacement glyph
// in BOTH measuring and drawing (v1.85.1: the first version
// iterated raw bytes, so a two-byte character drew and measured
// as "??" - and the review noted the two could drift apart;
// every consumer now shares this one iterator). A malformed or
// stray byte yields one out-of-range value and consumes 1 byte.
int NextChar(const char*& p) {
    unsigned char c = (unsigned char)*p;
    if (c < 0x80) { p++; return c; }
    int extra = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
    if (extra < 0) { p++; return 0x110000; }
    int cp = c & (0x7F >> (extra + 1));
    for (int i = 1; i <= extra; i++) {
        unsigned char cc = (unsigned char)p[i];
        if ((cc & 0xC0) != 0x80) { p++; return 0x110000; }
        cp = (cp << 6) | (cc & 0x3F);
    }
    p += extra + 1;
    // Reject the well-formed but invalid decodings (v1.85.2):
    // overlong forms (a value encoded in more bytes than it
    // needs - C1 A1 would otherwise decode to a real 'a' and
    // PRINT as one), UTF-16 surrogates, and values past the
    // Unicode range. All become the single replacement '?'.
    int minCp = extra == 1 ? 0x80 : extra == 2 ? 0x800 : 0x10000;
    if (cp < minCp || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return 0x110000;
    return cp;
}

float Kern48(const FontFace& face, int cp1, int cp2) {
    int key = (MapChar(cp1) << 8) | MapChar(cp2);
    auto it = face.kern48.find(key);
    return it == face.kern48.end() ? 0.0f : it->second;
}

unsigned char* ReadWholeFile(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return nullptr;
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0) { fclose(f); return nullptr; }
    unsigned char* buf = (unsigned char*)malloc((size_t)size);
    if (!buf) { fclose(f); return nullptr; }
    if (fread(buf, 1, (size_t)size, f) != (size_t)size) { free(buf); fclose(f); return nullptr; }
    fclose(f);
    return buf;
}

// Kerning is extracted into the module's own table while the font
// data is alive; after init nothing references stbtt_fontinfo.
// The pairs are queried with stbtt_GetCodepointKernAdvance, which
// consults GPOS first and the legacy kern table second - the
// stbtt_GetKerningTable query exposes ONLY the legacy table (empty
// in these Manrope builds) and would report no kerning where 763
// GPOS pairs per weight actually exist (v1.85 review correction;
// the first implementation made exactly that mistake).
int BuildKern(const stbtt_fontinfo& info, FontFace& face) {
    float scale = stbtt_ScaleForPixelHeight(&info, kSdfHeight);
    int count = 0;
    for (int a = kFirstChar; a < kFirstChar + kNumChars; a++) {
        for (int b = kFirstChar; b < kFirstChar + kNumChars; b++) {
            float k = stbtt_GetCodepointKernAdvance(&info, a, b) * scale;
            if (k != 0.0f) { face.kern48[(a << 8) | b] = k; count++; }
        }
    }
    return count;
}

GLuint UploadAtlas(const unsigned char* pixels, int size, bool mipmaps) {
    GLint prevAlign = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevAlign);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, size, size, 0, GL_ALPHA, GL_UNSIGNED_BYTE, pixels);
    if (mipmaps) {
        // v1.86: the SDF atlas gets a CPU box-filtered mip chain
        // (pure GL 1.1 calls - no glGenerateMipmap anywhere).
        // It improves minified SDF at display sizes. It does
        // NOT cure the small-size breakup (12-19 px thin strokes
        // under some renderers) - that is what the hybrid bitmap
        // path in UITextDraw/UITextWidth is for; the two fixes
        // are separate, and this one alone was tried first and
        // measured insufficient. Averaging a distance field is
        // approximate but sound at these scales, and the 6 px
        // glyph padding keeps neighbours out of each other
        // until the deep levels.
        std::vector<unsigned char> cur(pixels, pixels + (size_t)size * size), nxt;
        int level = 1, w = size;
        while (w > 1) {
            int nw = w / 2;
            nxt.assign((size_t)nw * nw, 0);
            for (int y = 0; y < nw; y++)
                for (int x = 0; x < nw; x++) {
                    int sum = cur[(2 * y) * w + 2 * x] + cur[(2 * y) * w + 2 * x + 1]
                            + cur[(2 * y + 1) * w + 2 * x] + cur[(2 * y + 1) * w + 2 * x + 1];
                    nxt[y * nw + x] = (unsigned char)((sum + 2) / 4);
                }
            glTexImage2D(GL_TEXTURE_2D, level, GL_ALPHA, nw, nw, 0, GL_ALPHA, GL_UNSIGNED_BYTE, nxt.data());
            cur.swap(nxt);
            w = nw; level++;
        }
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    } else {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP);
    glBindTexture(GL_TEXTURE_2D, 0);
    glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlign);
    return tex;
}

// ---------------- SDF backend -------------------------------------
struct SdfItem {
    int face, cp, w, h, xoff, yoff;
    unsigned char* bmp;
    float adv;
};

// Packs BOTH weights into the one shared 1024x1024 atlas in a single
// shelf pass (glyphs sorted by height, 2 px gutters). The packer is
// authoritative: any overflow fails the backend outright.
bool BakeSDF(const stbtt_fontinfo infos[kWeights], int& glyphCount, int& usedPct) {
    vector<SdfItem> items;
    items.reserve(kWeights * kNumChars);
    for (int f = 0; f < kWeights; f++) {
        float scale = stbtt_ScaleForPixelHeight(&infos[f], kSdfHeight);
        for (int cp = kFirstChar; cp < kFirstChar + kNumChars; cp++) {
            SdfItem it; it.face = f; it.cp = cp;
            int advW = 0, lsb = 0;
            stbtt_GetCodepointHMetrics(&infos[f], cp, &advW, &lsb);
            it.adv = advW * scale;
            it.bmp = stbtt_GetCodepointSDF(&infos[f], scale, cp, kSdfPadding, kSdfEdge,
                                           kSdfDistScale, &it.w, &it.h, &it.xoff, &it.yoff);
            if (!it.bmp) { it.w = 0; it.h = 0; it.xoff = 0; it.yoff = 0; } // e.g. the space glyph
            items.push_back(it);
        }
    }
    vector<SdfItem*> order;
    for (auto& it : items) order.push_back(&it);
    std::sort(order.begin(), order.end(),
              [](const SdfItem* a, const SdfItem* b) { return a->h > b->h; });
    unsigned char* atlas = (unsigned char*)calloc((size_t)kAtlasSize * kAtlasSize, 1);
    bool ok = atlas != nullptr;
    const int GUT = 2;
    int x = 0, y = 0, rowH = 0;
    long used = 0;
    glyphCount = 0;
    if (ok) {
        for (SdfItem* it : order) {
            SdfGlyph& g = g_faces[it->face].sdf[it->cp];
            g.adv = it->adv; g.xoff = it->xoff; g.yoff = it->yoff; g.w = it->w; g.h = it->h;
            if (it->w == 0 || it->h == 0) continue; // metrics only, no pixels
            if (x + it->w + GUT > kAtlasSize) { x = 0; y += rowH + GUT; rowH = 0; }
            if (y + it->h > kAtlasSize) { ok = false; break; }
            for (int row = 0; row < it->h; row++)
                memcpy(atlas + (size_t)(y + row) * kAtlasSize + (size_t)x,
                       it->bmp + (size_t)row * (size_t)it->w, (size_t)it->w);
            g.u0 = (float)x / kAtlasSize;           g.v0 = (float)y / kAtlasSize;
            g.u1 = (float)(x + it->w) / kAtlasSize; g.v1 = (float)(y + it->h) / kAtlasSize;
            used += (long)it->w * it->h;
            glyphCount++;
            x += it->w + GUT;
            if (it->h > rowH) rowH = it->h;
        }
    }
    for (auto& it : items) if (it.bmp) stbtt_FreeSDF(it.bmp, nullptr);
    if (!ok) { free(atlas); return false; }
    GLint maxTex = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
    if (maxTex < kAtlasSize) { free(atlas); return false; }
    g_sdfTex = UploadAtlas(atlas, kAtlasSize, true);
    free(atlas);
    usedPct = (int)(100 * used / ((long)kAtlasSize * kAtlasSize));
    return g_sdfTex != 0;
}

GLuint CompileShaderSrc(GLenum type, const char* src) {
    GLuint sh = pCreateShader(type);
    if (!sh) return 0;
    pShaderSource(sh, 1, &src, nullptr);
    pCompileShader(sh);
    GLint status = 0;
    pGetShaderiv(sh, GL_COMPILE_STATUS, &status);
    if (status != GL_TRUE) {
        if (pDeleteShader) pDeleteShader(sh);
        return 0;
    }
    return sh;
}

bool TryInitSDF(const stbtt_fontinfo infos[kWeights], int& glyphCount, int& usedPct) {
    if (!LoadShaderProcs()) return false;
    const char* vsrc =
        "varying vec2 vUv;\n"
        "void main() { vUv = gl_MultiTexCoord0.xy; gl_Position = gl_ModelViewProjectionMatrix * gl_Vertex; }\n";
    const char* fsrc =
        "uniform sampler2D uAtlas;\n"
        "uniform float uEdge;\n"
        "uniform vec4 uColor;\n"
        "varying vec2 vUv;\n"
        "void main() {\n"
        "    float d = texture2D(uAtlas, vUv).a;\n"
        "    float w = fwidth(d);\n"
        "    float a = smoothstep(uEdge - w, uEdge + w, d);\n"
        "    gl_FragColor = vec4(uColor.rgb, uColor.a * a);\n"
        "}\n";
    GLuint vs = CompileShaderSrc(GL_VERTEX_SHADER, vsrc);
    GLuint fs = vs ? CompileShaderSrc(GL_FRAGMENT_SHADER, fsrc) : 0;
    if (!vs || !fs) {
        if (vs && pDeleteShader) pDeleteShader(vs);
        if (fs && pDeleteShader) pDeleteShader(fs);
        return false;
    }
    GLuint prog = pCreateProgram();
    bool linked = false;
    if (prog) {
        pAttachShader(prog, vs);
        pAttachShader(prog, fs);
        pLinkProgram(prog);
        GLint status = 0;
        pGetProgramiv(prog, GL_LINK_STATUS, &status);
        linked = (status == GL_TRUE);
    }
    if (pDeleteShader) { pDeleteShader(vs); pDeleteShader(fs); }
    if (!linked) {
        if (prog && pDeleteProgram) pDeleteProgram(prog);
        return false;
    }
    g_locAtlas = pGetUniformLocation(prog, "uAtlas");
    g_locEdge  = pGetUniformLocation(prog, "uEdge");
    g_locColor = pGetUniformLocation(prog, "uColor");
    if (g_locAtlas < 0 || g_locEdge < 0 || g_locColor < 0) {
        if (pDeleteProgram) pDeleteProgram(prog);
        return false;
    }
    if (!BakeSDF(infos, glyphCount, usedPct)) {
        if (pDeleteProgram) pDeleteProgram(prog);
        return false;
    }
    g_program = prog;
    return true;
}

// ---------------- bitmap backend ----------------------------------
bool TryInitBitmap(const unsigned char* ttfData[kWeights]) {
    unsigned char* pixels = (unsigned char*)malloc((size_t)kAtlasSize * kAtlasSize);
    if (!pixels) return false;
    bool ok = true;
    for (int f = 0; f < kWeights && ok; f++) {
        for (int s = 0; s < 3 && ok; s++) {
            int ret = stbtt_BakeFontBitmap(ttfData[f], 0, (float)kBitmapSizes[s], pixels,
                                           kAtlasSize, kAtlasSize, kFirstChar, kNumChars,
                                           g_faces[f].baked[s]);
            if (ret <= 0) { ok = false; break; } // did not fit: the backend fails whole
            g_bmpTex[f][s] = UploadAtlas(pixels, kAtlasSize, false);
            if (!g_bmpTex[f][s]) ok = false;
        }
    }
    free(pixels);
    if (!ok) {
        for (int f = 0; f < kWeights; f++)
            for (int s = 0; s < 3; s++)
                if (g_bmpTex[f][s]) { glDeleteTextures(1, &g_bmpTex[f][s]); g_bmpTex[f][s] = 0; }
    }
    return ok;
}

// ---------------- shared layout -----------------------------------
// v1.86 review fix: SDF text at small effective sizes breaks up
// on thin strokes on some renderers (reproduced under Mesa).
// The boundary probe set the limit empirically: at 18 px and
// below the bitmap path is clean, and SDF torture strings are
// still broken at 19 px, while SDF headings at 28 px and up
// are clean - so text at or below 24 px effective (the largest
// near-native bitmap bake) goes through the bitmap path, and
// SDF serves display sizes. Measure and draw both consult
// this one predicate, so they cannot disagree.
const float kSmallTextBitmapMaxEff = 24.0f;
bool SmallTextBitmap(float effSize) {
    return g_backend == UI_TEXT_SDF && g_bitmapReady && effSize <= kSmallTextBitmapMaxEff;
}

// Advances in DRAW pixels for one string under one backend. The kern
// contribution is always expressed at the 48 px reference and scaled
// by the effective size, so every backend tells the same width story
// for the same string.
float StringAdvance(const FontFace& face, int weight, const char* text, float effSize, bool useBitmap) {
    float total = 0.0f;
    if (!useBitmap) {
        float us = effSize / kSdfHeight;
        const char* p = text; int prevCp = 0;
        while (*p) {
            int cp = MapChar(NextChar(p));
            if (prevCp) total += Kern48(face, prevCp, cp) * us;
            total += face.sdf[cp].adv * us;
            prevCp = cp;
        }
    } else { // UI_TEXT_BITMAP (GLUT handled by its own caller)
        int s = 2;
        for (int i = 0; i < 3; i++) if (effSize <= (float)kBitmapSizes[i]) { s = i; break; }
        float bs = effSize / (float)kBitmapSizes[s];
        const char* p = text; int prevCp = 0;
        while (*p) {
            int cp = MapChar(NextChar(p));
            if (prevCp) total += Kern48(face, prevCp, cp) * (effSize / kSdfHeight);
            total += face.baked[s][cp - kFirstChar].xadvance * bs;
            prevCp = cp;
        }
    }
    (void)weight;
    return total;
}

void* GlutFontFor(float effSize) {
    if (effSize <= 13.5f) return GLUT_BITMAP_HELVETICA_12;
    if (effSize <= 19.0f) return GLUT_BITMAP_HELVETICA_18;
    return GLUT_BITMAP_TIMES_ROMAN_24;
}

float EffectiveSize(float sizePx) { return sizePx * (winH / 700.0f); }

} // namespace

// ---------------- public API --------------------------------------
UITextBackend UITextInit() {
    if (g_initDone) return g_backend;
    g_initDone = true;
    unsigned char* data[kWeights] = { nullptr, nullptr };
    stbtt_fontinfo infos[kWeights];
    bool loaded = true;
    for (int f = 0; f < kWeights; f++) {
        data[f] = ReadWholeFile(kFontPaths[f]);
        if (!data[f] || !stbtt_InitFont(&infos[f], data[f], 0)) loaded = false;
    }
    if (!loaded) {
        for (int f = 0; f < kWeights; f++) free(data[f]);
        g_backend = UI_TEXT_GLUT;
        printf("[ui-text] font files unavailable - GLUT text backend\n");
        fflush(stdout);
        return g_backend;
    }
    int kernCounts[kWeights] = { 0, 0 };
    for (int f = 0; f < kWeights; f++) kernCounts[f] = BuildKern(infos[f], g_faces[f]);
    printf("[ui-text] kerning: %d pairs (Regular), %d pairs (SemiBold) via the GPOS-aware advance query\n",
           kernCounts[0], kernCounts[1]);
    int glyphCount = 0, usedPct = 0;
    bool forceBitmap = getenv("STAUNTON_UI_TEXT_FORCE_BITMAP") != nullptr;
    if (!forceBitmap && TryInitSDF(infos, glyphCount, usedPct)) {
        g_backend = UI_TEXT_SDF;
        printf("[ui-text] SDF backend: %d glyphs packed, atlas %d%% used (Manrope Regular + SemiBold)\n",
               glyphCount, usedPct);
        // v1.86 review fix: build the bitmap atlases too, as the
        // small-text fallback (SmallTextBitmap). Best-effort: if
        // they fail, small text simply stays on SDF as before.
        const unsigned char* raw[kWeights] = { data[0], data[1] };
        if (TryInitBitmap(raw)) {
            g_bitmapReady = true;
            printf("[ui-text] + bitmap fallback for text <= %.0f px effective (small SDF text breaks up on some renderers)\n",
                   kSmallTextBitmapMaxEff);
        }
    } else {
        const unsigned char* raw[kWeights] = { data[0], data[1] };
        if (TryInitBitmap(raw)) {
            g_backend = UI_TEXT_BITMAP;
            printf("[ui-text] bitmap backend: atlases at 16/24/48 px (Manrope Regular + SemiBold)%s\n",
                   forceBitmap ? " [forced by STAUNTON_UI_TEXT_FORCE_BITMAP]" : " [SDF unavailable]");
        } else {
            g_backend = UI_TEXT_GLUT;
            printf("[ui-text] TTF backends unavailable - GLUT text backend\n");
        }
    }
    fflush(stdout);
    // the bakes and tables are self-contained now - the TTF buffers
    // and the fontinfo views into them end their life here
    for (int f = 0; f < kWeights; f++) free(data[f]);
    return g_backend;
}

void UITextShutdown() {
    if (g_shutdownDone) return; // idempotent: several shutdown routes exist
    g_shutdownDone = true;
    if (g_sdfTex) { glDeleteTextures(1, &g_sdfTex); g_sdfTex = 0; }
    for (int f = 0; f < kWeights; f++)
        for (int s = 0; s < 3; s++)
            if (g_bmpTex[f][s]) { glDeleteTextures(1, &g_bmpTex[f][s]); g_bmpTex[f][s] = 0; }
    if (g_program && pDeleteProgram) { pDeleteProgram(g_program); g_program = 0; }
    g_backend = UI_TEXT_GLUT; // any late draw degrades to GLUT, never to a dead texture
}

UITextBackend UITextActiveBackend() { return g_backend; }

static float WidthAtEff(const char* text, int weight, float eff) {
    if (g_backend == UI_TEXT_GLUT) {
        // measured through the SAME decoded sequence the draw loop
        // emits (v1.85.1: glutBitmapLength on the raw string priced
        // non-ASCII bytes at GLUT's own widths while the draw loop
        // printed '?' for them - centering drifted on such strings)
        void* font = GlutFontFor(eff);
        float total = 0.0f;
        const char* p = text;
        while (*p) total += (float)glutBitmapWidth(font, MapChar(NextChar(p)));
        return total;
    }
    bool useBitmap = g_backend == UI_TEXT_BITMAP || SmallTextBitmap(eff);
    return StringAdvance(g_faces[weight], weight, text, eff, useBitmap);
}

float UITextWidth(const char* text, float sizePx, int weight) {
    if (!text) return 0.0f;
    if (weight < 0 || weight >= kWeights) weight = 0;
    return WidthAtEff(text, weight, EffectiveSize(sizePx));
}

// v1.87 (Phase 2): the same measurement with the effective size
// computed from an explicit window height instead of the live
// winH - for layout code that must measure for a size other
// than the running window (the HUD layout validator). Same
// advance path, same SmallTextBitmap predicate; only the
// height behind the effective size differs.
float UITextWidthAtHeight(const char* text, float sizePx, int weight, int h) {
    if (!text) return 0.0f;
    if (weight < 0 || weight >= kWeights) weight = 0;
    return WidthAtEff(text, weight, sizePx * (h / 700.0f));
}

// v1.89: the Phase 4 fade multiplier. One application point at
// the head of UITextDraw covers all three backends and both
// entry points (DrawCentered delegates here). It multiplies
// the caller's alpha - the caller's own transparency is
// preserved, never replaced.
static float g_alphaMul = 1.0f;
void UITextSetAlphaMul(float m) { g_alphaMul = m; }

void UITextDraw(float x, float baselineY, float sizePx, int weight,
                float r, float g, float b, float a, const char* text) {
    if (!text || !*text) return;
    a *= g_alphaMul;
    if (weight < 0 || weight >= kWeights) weight = 0;
    float eff = EffectiveSize(sizePx);
    const FontFace& face = g_faces[weight];

    if (g_backend == UI_TEXT_GLUT) {
        void* font = GlutFontFor(eff);
        // v1.85.2: blend like the other backends, and restore the
        // state afterwards. The menu's Veil() leaves GL_BLEND
        // disabled, so without this the caller's alpha was dead
        // even after the glColor4f fix. GL_CURRENT_BIT covers the
        // colour AND the raster position the bitmap calls advance.
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(r, g, b, a);
        glRasterPos2f(x, baselineY);
        const char* p = text;
        while (*p)
            glutBitmapCharacter(font, MapChar(NextChar(p)));
        glPopAttrib();
        return;
    }

    if (g_backend == UI_TEXT_SDF && !SmallTextBitmap(eff)) {
        // explicit state save/restore (the review's condition: a
        // bound program is not covered by glPopAttrib). The unit-0
        // binding is saved AFTER switching to unit 0 - saving it
        // before would record the previously active unit's binding
        // and restore THAT into unit 0, losing unit 0's own
        // (v1.85 review correction; the first version saved first).
        GLint prevProgram = 0, prevActive = GL_TEXTURE0, prevBinding0 = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &prevProgram);
        glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT); // CURRENT added v1.85.3: the glyph loop writes glTexCoord2f, which lives in CURRENT state - the last branch still leaking draw state
        if (prevActive != GL_TEXTURE0) uiTextActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevBinding0);
        pUseProgram(g_program);
        pUniform1i(g_locAtlas, 0);
        pUniform1f(g_locEdge, (float)kSdfEdge / 255.0f);
        pUniform4f(g_locColor, r, g, b, a);
        glBindTexture(GL_TEXTURE_2D, g_sdfTex);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        float us = eff / kSdfHeight;
        float penX = x;
        glBegin(GL_QUADS);
        const char* p = text; int prevCp = 0;
        while (*p) {
            int cp = MapChar(NextChar(p));
            if (prevCp) penX += Kern48(face, prevCp, cp) * us;
            const SdfGlyph& gl = face.sdf[cp];
            if (gl.w > 0 && gl.h > 0) {
                float x0 = penX + gl.xoff * us, x1 = x0 + gl.w * us;
                float yT = baselineY - gl.yoff * us, yB = yT - gl.h * us;
                glTexCoord2f(gl.u0, gl.v0); glVertex2f(x0, yT);
                glTexCoord2f(gl.u1, gl.v0); glVertex2f(x1, yT);
                glTexCoord2f(gl.u1, gl.v1); glVertex2f(x1, yB);
                glTexCoord2f(gl.u0, gl.v1); glVertex2f(x0, yB);
            }
            penX += gl.adv * us;
            prevCp = cp;
        }
        glEnd();
        glBindTexture(GL_TEXTURE_2D, (GLuint)prevBinding0);
        if (prevActive != GL_TEXTURE0) uiTextActiveTexture((GLenum)prevActive);
        pUseProgram((GLuint)prevProgram);
        glPopAttrib();
        return;
    }

    // UI_TEXT_BITMAP: fixed-function textured quads. A GL_ALPHA
    // texture under the default MODULATE env modulates only the
    // alpha; the primary colour supplies the RGB.
    {
        int s = 2;
        for (int i = 0; i < 3; i++) if (eff <= (float)kBitmapSizes[i]) { s = i; break; }
        float bs = eff / (float)kBitmapSizes[s];
        GLint prevBinding = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevBinding);
        glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT); // CURRENT added v1.85.2: this branch's glColor4f was likewise unrestored
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glBindTexture(GL_TEXTURE_2D, g_bmpTex[weight][s]);
        glColor4f(r, g, b, a);
        float penX = x;
        glBegin(GL_QUADS);
        const char* p = text; int prevCp = 0;
        while (*p) {
            int cp = MapChar(NextChar(p));
            if (prevCp) penX += Kern48(face, prevCp, cp) * (eff / kSdfHeight);
            const stbtt_bakedchar& c = face.baked[s][cp - kFirstChar];
            float x0 = penX + c.xoff * bs, x1 = x0 + (c.x1 - c.x0) * bs;
            float yT = baselineY - c.yoff * bs, yB = yT - (c.y1 - c.y0) * bs;
            float u0 = c.x0 / (float)kAtlasSize, u1 = c.x1 / (float)kAtlasSize;
            float v0 = c.y0 / (float)kAtlasSize, v1 = c.y1 / (float)kAtlasSize;
            glTexCoord2f(u0, v0); glVertex2f(x0, yT);
            glTexCoord2f(u1, v0); glVertex2f(x1, yT);
            glTexCoord2f(u1, v1); glVertex2f(x1, yB);
            glTexCoord2f(u0, v1); glVertex2f(x0, yB);
            penX += c.xadvance * bs;
            prevCp = cp;
        }
        glEnd();
        glBindTexture(GL_TEXTURE_2D, (GLuint)prevBinding);
        glPopAttrib();
    }
}

void UITextDrawCentered(float cx, float baselineY, float sizePx, int weight,
                        float r, float g, float b, float a, const char* text) {
    if (!text) return;
    float w = UITextWidth(text, sizePx, weight);
    UITextDraw(cx - w / 2.0f, baselineY, sizePx, weight, r, g, b, a, text);
}
