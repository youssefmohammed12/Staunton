// Staunton - render.cpp (split from the single-file build in v1.23)
#include "Staunton.h"

// ----------------------------- rendering -----------------------------
float camTheta = 0.0f;
float camPhi = 39.0f;
float camDist = 12.8f;
// camera targets (v1.11.2): input moves the TARGET, the camera
// eases toward it every frame - bursty mouse events become a glide
float camThetaT = 0.0f;
float camPhiT = 39.0f;
float camDistT = 12.8f;
// cinematic camera (v1.18): an OPTION, never the default — a low,
// close, table-level framing in the Chess Ultra mood. Toggling
// eases the camera to the preset; orbiting stays capped low
// while it is on
void ApplyCinematic() {
    if (settings.cine) { camPhiT = 24.0f; camDistT = 10.2f; }
    else { camPhiT = 39.0f; camDistT = 12.8f; }
}
bool leftDown = false;
bool dragging = false;
int pressX = 0, pressY = 0, lastX = 0, lastY = 0;
int winW = 700, winH = 700;
GLUquadric* gQuad;

void SetTransformations() {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(45.0, (double)winW / (double)(winH < 1 ? 1 : winH), 0.1, 100.0); // v1.61 (audit): zero-height guard
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    float phi = camPhi * 3.14159f / 180.0f;
    float theta = camTheta * 3.14159f / 180.0f;
    float ex = camDist * cos(phi) * sin(theta);
    float ey = camDist * sin(phi);
    float ez = camDist * cos(phi) * cos(theta);
    gluLookAt(ex, ey, ez, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0);
}

void Lathe(float pts[][2], int n) {
    for (int i = 0; i < n - 1; i++) {
        float r1 = pts[i][0], y1 = pts[i][1];
        float r2 = pts[i + 1][0], y2 = pts[i + 1][1];
        float h = y2 - y1;
        if (h <= 0.0001f) continue;
        glPushMatrix();
            glTranslatef(0, y1, 0);
            glRotatef(-90.0f, 1, 0, 0);
            gluCylinder(gQuad, r1, r2, h, 36, 1);
        glPopMatrix();
    }
}

void PieceColor(int code) {
    if (code > 0) glColor3f(0.96f, 0.94f, 0.90f);
    else          glColor3f(0.09f, 0.08f, 0.085f);
}

void SetPieceMaterial(int code) {
    PieceColor(code);
    bool hi = (settings.quality == 2); // High: a polished lacquer specular
    if (code > 0) {
        float s = hi ? 0.55f : 0.25f;
        float sp[4] = {s, s, s, 1.0f};
        glMaterialfv(GL_FRONT, GL_SPECULAR, sp);
        glMaterialf(GL_FRONT, GL_SHININESS, hi ? 70.0f : 35.0f);
    } else {
        float s = hi ? 0.95f : 0.65f;
        float sp[4] = {s, s, s, 1.0f};
        glMaterialfv(GL_FRONT, GL_SPECULAR, sp);
        glMaterialf(GL_FRONT, GL_SHININESS, hi ? 100.0f : 60.0f);
    }
}

void PawnShape() {
    float profile[][2] = {
        {0.315f, 0.00f}, {0.315f, 0.025f}, {0.29f, 0.045f}, {0.25f, 0.07f},
        {0.205f, 0.11f}, {0.165f, 0.20f}, {0.155f, 0.28f}, {0.175f, 0.315f},
        {0.20f, 0.34f}, {0.20f, 0.375f}, {0.16f, 0.40f}, {0.125f, 0.42f}
    };
    Lathe(profile, 12);
    glPushMatrix();
        glTranslatef(0, 0.505f, 0);
        glutSolidSphere(0.16, 28, 20);
    glPopMatrix();
}

void RookShape() {
    float profile[][2] = {
        {0.335f, 0.00f}, {0.335f, 0.03f}, {0.305f, 0.055f}, {0.26f, 0.085f},
        {0.215f, 0.14f}, {0.20f, 0.24f}, {0.205f, 0.36f}, {0.235f, 0.42f},
        {0.25f, 0.46f}, {0.25f, 0.58f}, {0.235f, 0.60f}, {0.10f, 0.615f}, {0.0f, 0.62f}
    };
    Lathe(profile, 13);
    for (int i = 0; i < 4; i++) {
        float sx = (i % 2 == 0) ? -0.155f : 0.155f;
        float sz = (i < 2) ? -0.155f : 0.155f;
        glPushMatrix();
            glTranslatef(sx, 0.65f, sz);
            glScalef(0.12f, 0.10f, 0.12f);
            glutSolidCube(1.0);
        glPopMatrix();
    }
}

// The knight's head: a horse-head silhouette in the (forward, up) plane,
// extruded sideways — the flat carved look of a real wooden knight.
void KnightHead() {
    static const float prof[8][2] = {   // (z forward, y up)
        {-0.20f, 0.00f}, {-0.21f, 0.30f}, {-0.14f, 0.47f}, {0.02f, 0.47f},
        {0.14f, 0.33f}, {0.21f, 0.15f}, {0.18f, 0.05f}, {0.05f, 0.00f}
    };
    const float hx = 0.105f;
    glNormal3f(1, 0, 0);
    glBegin(GL_POLYGON);
    for (int i = 0; i < 8; i++) glVertex3f(hx, prof[i][1], prof[i][0]);
    glEnd();
    glNormal3f(-1, 0, 0);
    glBegin(GL_POLYGON);
    for (int i = 7; i >= 0; i--) glVertex3f(-hx, prof[i][1], prof[i][0]);
    glEnd();
    float cz = 0.0f, cy = 0.235f;
    for (int i = 0; i < 8; i++) {
        int j = (i + 1) % 8;
        float z1 = prof[i][0], y1 = prof[i][1], z2 = prof[j][0], y2 = prof[j][1];
        float ez = z2 - z1, ey = y2 - y1;
        float nz = ey, ny = -ez;
        float mz = (z1 + z2) / 2 - cz, my = (y1 + y2) / 2 - cy;
        if (nz * mz + ny * my < 0) { nz = -nz; ny = -ny; }
        float len = sqrt(nz * nz + ny * ny);
        if (len < 1e-6f) continue;
        glNormal3f(0, ny / len, nz / len);
        glBegin(GL_QUADS);
            glVertex3f(-hx, y1, z1);
            glVertex3f(hx, y1, z1);
            glVertex3f(hx, y2, z2);
            glVertex3f(-hx, y2, z2);
        glEnd();
    }
}

void KnightShape(bool white) {
    float profile[][2] = {
        {0.325f, 0.00f}, {0.325f, 0.03f}, {0.295f, 0.055f}, {0.25f, 0.085f},
        {0.205f, 0.14f}, {0.21f, 0.24f}, {0.235f, 0.30f}, {0.225f, 0.33f},
        {0.10f, 0.345f}, {0.0f, 0.35f}
    };
    Lathe(profile, 10);
    glPushMatrix();
        glTranslatef(0, 0.30f, 0);
        if (white) glRotatef(180.0f, 0, 1, 0);   // profile faces +z; white faces -z
        glScalef(0.9f, 0.9f, 0.9f);
        KnightHead();
        // muzzle: a rounded snout so the head also reads from the front
        glPushMatrix();
            glTranslatef(0, 0.10f, 0.16f);
            glScalef(0.075f, 0.065f, 0.13f);
            glutSolidSphere(1.0, 16, 12);
        glPopMatrix();
        // ears
        glPushMatrix();
            glTranslatef(-0.045f, 0.46f, -0.10f);
            glRotatef(-15.0f, 1, 0, 0);
            glutSolidCone(0.032, 0.10, 10, 3);
        glPopMatrix();
        glPushMatrix();
            glTranslatef(0.045f, 0.46f, -0.10f);
            glRotatef(-15.0f, 1, 0, 0);
            glutSolidCone(0.032, 0.10, 10, 3);
        glPopMatrix();
        // eyes
        glColor3f(0.04f, 0.04f, 0.04f);
        glPushMatrix();
            glTranslatef(-0.108f, 0.36f, 0.04f);
            glutSolidSphere(0.018, 10, 8);
        glPopMatrix();
        glPushMatrix();
            glTranslatef(0.108f, 0.36f, 0.04f);
            glutSolidSphere(0.018, 10, 8);
        glPopMatrix();
        PieceColor(white ? 1 : -1);
    glPopMatrix();
}

void BishopShape(bool white) {
    float dir = white ? -1.0f : 1.0f;
    float profile[][2] = {
        {0.325f, 0.00f}, {0.325f, 0.03f}, {0.295f, 0.055f}, {0.25f, 0.085f},
        {0.20f, 0.15f}, {0.175f, 0.24f}, {0.165f, 0.30f}, {0.195f, 0.335f},
        {0.21f, 0.36f}, {0.205f, 0.385f}, {0.19f, 0.41f}, {0.215f, 0.445f},
        {0.22f, 0.47f}, {0.15f, 0.52f}
    };
    Lathe(profile, 14);
    glPushMatrix();
        glTranslatef(0, 0.585f, 0);
        glScalef(0.88f, 1.32f, 0.88f);
        glutSolidSphere(0.15, 28, 20);
    glPopMatrix();
    if (white) glColor3f(0.78f, 0.75f, 0.68f);
    else       glColor3f(0.24f, 0.22f, 0.22f);
    glPushMatrix();
        glTranslatef(0, 0.585f, dir * 0.082f);
        glRotatef(-32.0f, 0, 0, 1);
        glScalef(0.26f, 0.05f, 0.12f);
        glutSolidCube(1.0);
    glPopMatrix();
    PieceColor(white ? 1 : -1);
    glPushMatrix();
        glTranslatef(0, 0.775f, 0);
        glutSolidCone(0.045, 0.07, 14, 3);
    glPopMatrix();
    glPushMatrix();
        glTranslatef(0, 0.855f, 0);
        glutSolidSphere(0.038, 14, 10);
    glPopMatrix();
}

void QueenShape() {
    float profile[][2] = {
        {0.335f, 0.00f}, {0.335f, 0.03f}, {0.305f, 0.055f}, {0.26f, 0.085f},
        {0.21f, 0.15f}, {0.175f, 0.28f}, {0.17f, 0.38f}, {0.215f, 0.45f},
        {0.23f, 0.49f}, {0.225f, 0.53f}, {0.165f, 0.59f}, {0.175f, 0.66f},
        {0.205f, 0.72f}, {0.215f, 0.78f}, {0.14f, 0.795f}, {0.0f, 0.80f}
    };
    Lathe(profile, 16);
    for (int i = 0; i < 8; i++) {
        float a = i * 45.0f * 3.14159f / 180.0f;
        glPushMatrix();
            glTranslatef(0.185f * cos(a), 0.815f, 0.185f * sin(a));
            glutSolidSphere(0.035, 10, 8);
        glPopMatrix();
    }
    glPushMatrix();
        glTranslatef(0, 0.845f, 0);
        glutSolidSphere(0.058, 14, 10);
    glPopMatrix();
}

void KingShape() {
    float profile[][2] = {
        {0.345f, 0.00f}, {0.345f, 0.03f}, {0.315f, 0.055f}, {0.27f, 0.085f},
        {0.22f, 0.15f}, {0.185f, 0.30f}, {0.18f, 0.42f}, {0.225f, 0.49f},
        {0.24f, 0.53f}, {0.235f, 0.57f}, {0.175f, 0.63f}, {0.19f, 0.70f},
        {0.215f, 0.76f}, {0.22f, 0.80f}, {0.12f, 0.815f}, {0.0f, 0.82f}
    };
    Lathe(profile, 16);
    glPushMatrix();
        glTranslatef(0, 0.925f, 0);
        glScalef(0.075f, 0.25f, 0.075f);
        glutSolidCube(1.0);
    glPopMatrix();
    glPushMatrix();
        glTranslatef(0, 0.955f, 0);
        glScalef(0.20f, 0.075f, 0.075f);
        glutSolidCube(1.0);
    glPopMatrix();
}

// ----------------------------- 3D models -----------------------------
// Real Staunton meshes (Grab3D "Chess Pieces", CC0), one OBJ per piece
// in models/. Loaded once into display lists. Any missing file leaves
// that piece on the built-in lathe fallback below.
GLuint pieceLists[7] = {0, 0, 0, 0, 0, 0, 0};
const float MODEL_ROT[7] = {0, 0, 0, 0, 0, 0, 0};   // per-piece facing fix, degrees
// Blob-shadow radius per piece type, matched to each model's measured
// base (the old fixed 0.36 disc was sized for the wider lathe pieces
// and ringed the slimmer models). Lathe fallback keeps 0.36.
const float MODEL_SHADOW_R[7] = {0, 0.21f, 0.27f, 0.24f, 0.24f, 0.26f, 0.27f};

// -------------------- procedural wood (v1.11) --------------------
// No texture files: the grain is generated at startup - vertical
// streaks like lathe-turned wood. Maple for White, walnut for Black
// (and the board frame).
GLuint woodLightTex = 0, woodDarkTex = 0;
GLuint grainTex = 0, grassTex = 0; // v1.13: neutral grain for squares/stone, mottled grass
GLuint boardArmTex = 0, frameArmTex = 0, boardNorTex = 0; // v1.71 (Stage 3): generated at startup (InitGraphics)

float WoodHash(float x, float y) {
    float v = sinf(x * 12.9898f + y * 78.233f) * 43758.5453f;
    return v - floorf(v);
}

// -------------------- v1.70: mipmapped surface textures + anisotropy --------------------
// Graphics-ceiling Stage 2 (brief Rev 4 + approval addendum). Every
// surface texture is uploaded with a full mip chain built on the CPU
// in FLOATING POINT: level 0 is decoded once, each next level is
// filtered from the previous float level with an area-weighted box
// filter over floor-halved dimensions (OpenGL's completeness rule),
// and a level is encoded to bytes (round-to-nearest) only at upload.
// The averaging follows the texture's semantic (TexSemantic): colour
// in linear light (the game's pow-2.2 convention), normals as
// vectors renormalized with a flat fallback, data raw. Hardware
// filtering between the stored levels still works on the stored
// bytes - documented stage limitation; full linear sampling is the
// sRGB rework, out of scope. Anisotropy is capability-checked and
// applied through a registry of every surface texture created here:
// surface textures are created once at startup and never deleted
// (the deletion paths in this codebase are shadow/post/env only),
// so the registry never dangles, and a Graphics-row change re-applies
// live without re-uploading anything.
#ifndef GL_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_TEXTURE_MAX_ANISOTROPY_EXT 0x84FE
#endif
#ifndef GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT
#define GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT 0x84FF
#endif

static bool gAnisoInit = false, gAnisoOK = false;
static float gAnisoMax = 1.0f;
static int gAnisoEff = 1;
static vector<GLuint> gSurfaceTex; // creation order; audited by AnisoAuditRun

static int AnisoComputeEff() {
    if (!gAnisoOK) return 1;
    int eff = 1;
    while (eff * 2 <= settings.aniso && (float)(eff * 2) <= gAnisoMax) eff *= 2;
    return eff;
}

static void AnisoEnsureInit() {
    if (gAnisoInit) return;
    gAnisoInit = true;
    // Capability is established explicitly, never assumed from the
    // token definitions: GL 4.6 core, or the extension by name (ARB
    // and EXT share the token values used here). Lazy by design -
    // the first call happens inside the texture helper, when a GL
    // context exists by construction and settings are loaded.
    const char* ver = (const char*)glGetString(GL_VERSION);
    int major = 0, minor = 0;
    if (ver) sscanf(ver, "%d.%d", &major, &minor);
    bool core = major > 4 || (major == 4 && minor >= 6);
    bool ext = false;
    const char* exts = (const char*)glGetString(GL_EXTENSIONS);
    if (exts) ext = strstr(exts, "GL_ARB_texture_filter_anisotropic") != nullptr || strstr(exts, "GL_EXT_texture_filter_anisotropic") != nullptr;
    gAnisoOK = core || ext;
    if (gAnisoOK) {
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &gAnisoMax);
        if (gAnisoMax < 1.0f) gAnisoMax = 1.0f;
        if (getenv("STAUNTON_ANISO_FORCE_MAX4")) gAnisoMax = 4.0f; // diagnostic: exercise the clamp path on hardware whose max is higher
        gAnisoEff = AnisoComputeEff();
    }
    if (getenv("STAUNTON_ANISO_FORCE_OFF")) { gAnisoOK = false; gAnisoEff = 1; } // diagnostic: exercise the unsupported-hardware path anywhere
}

int AnisoEffective() { AnisoEnsureInit(); return gAnisoEff; }
bool AnisoSupported() { AnisoEnsureInit(); return gAnisoOK; }

void AnisoApplyAll() {
    AnisoEnsureInit();
    gAnisoEff = AnisoComputeEff();
    if (!gAnisoOK) return; // unsupported: the parameter is never touched (it may not exist)
    // v1.70.1: the whole walk stays on the caller's active texture
    // unit - the binding is saved and restored, the unit is never
    // switched. (The first cut restored the unit through
    // glActiveTexture, which the owner's Windows GL headers - GL
    // 1.1 - do not declare; rich.cpp loads that entry point for the
    // same reason. Not switching units at all is simpler and makes
    // unit preservation true by construction.)
    GLint prevBind = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevBind);
    for (GLuint t : gSurfaceTex) {
        glBindTexture(GL_TEXTURE_2D, t);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, (float)gAnisoEff);
    }
    glBindTexture(GL_TEXTURE_2D, (GLuint)prevBind);
}

static void MipDecode(const unsigned char* rgb, size_t n, TexSemantic sem, vector<float>& out) {
    out.resize(n);
    if (sem == TEX_COLOUR) { for (size_t i = 0; i < n; i++) out[i] = powf(rgb[i] / 255.0f, 2.2f); }
    else if (sem == TEX_NORMAL) { for (size_t i = 0; i < n; i++) out[i] = rgb[i] / 255.0f * 2.0f - 1.0f; }
    else { for (size_t i = 0; i < n; i++) out[i] = rgb[i] / 255.0f; }
}

static void MipEncode(const vector<float>& in, TexSemantic sem, vector<unsigned char>& out) {
    out.resize(in.size());
    for (size_t i = 0; i < in.size(); i++) {
        float v = in[i], b;
        if (sem == TEX_COLOUR) { float c = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; b = powf(c, 1.0f / 2.2f) * 255.0f; }
        else if (sem == TEX_NORMAL) b = (v * 0.5f + 0.5f) * 255.0f;
        else b = v * 255.0f;
        int iv = (int)floorf(b + 0.5f); // round-to-nearest in every mode (127.5 -> 128, never 127)
        out[i] = (unsigned char)(iv < 0 ? 0 : iv > 255 ? 255 : iv);
    }
}

static void MipDownsample(const vector<float>& src, int sw, int sh, TexSemantic sem, vector<float>& dst, int& dw, int& dh) {
    dw = sw / 2; if (dw < 1) dw = 1; // floor-halving: OpenGL's mip dimension rule
    dh = sh / 2; if (dh < 1) dh = 1;
    dst.assign((size_t)dw * dh * 3, 0.0f);
    for (int j = 0; j < dh; j++) {
        float y0 = (float)j * sh / dh, y1 = (float)(j + 1) * sh / dh;
        int sy0 = (int)floorf(y0), sy1 = (int)ceilf(y1);
        if (sy1 > sh) sy1 = sh;
        if (sy1 <= sy0) sy1 = sy0 + 1;
        for (int i = 0; i < dw; i++) {
            float x0 = (float)i * sw / dw, x1 = (float)(i + 1) * sw / dw;
            int sx0 = (int)floorf(x0), sx1 = (int)ceilf(x1);
            if (sx1 > sw) sx1 = sw;
            if (sx1 <= sx0) sx1 = sx0 + 1;
            double acc[3] = {0.0, 0.0, 0.0}, wsum = 0.0;
            for (int sy = sy0; sy < sy1; sy++) {
                float wy = (y1 < (float)(sy + 1) ? y1 : (float)(sy + 1)) - (y0 > (float)sy ? y0 : (float)sy);
                if (wy <= 0.0f) continue;
                for (int sx = sx0; sx < sx1; sx++) {
                    float wx = (x1 < (float)(sx + 1) ? x1 : (float)(sx + 1)) - (x0 > (float)sx ? x0 : (float)sx);
                    if (wx <= 0.0f) continue;
                    double wgt = (double)(wx * wy);
                    wsum += wgt;
                    const float* p = &src[((size_t)sy * sw + sx) * 3];
                    acc[0] += p[0] * wgt; acc[1] += p[1] * wgt; acc[2] += p[2] * wgt;
                }
            }
            float* q = &dst[((size_t)j * dw + i) * 3];
            q[0] = (float)(acc[0] / wsum); q[1] = (float)(acc[1] / wsum); q[2] = (float)(acc[2] / wsum);
            if (sem == TEX_NORMAL) {
                float len = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
                if (len < 1e-6f) { q[0] = 0.0f; q[1] = 0.0f; q[2] = 1.0f; } // opposing normals cancelled: the flat normal, never a NaN
                else { q[0] /= len; q[1] /= len; q[2] /= len; }
            }
        }
    }
}

static bool gMipsOff = false, gMipsOffInit = false; // STAUNTON_MIPS_OFF diagnostic: reproduce the pre-stage upload (level 0, GL_LINEAR) for parity captures
static GLuint CreateSurfaceTexture(const unsigned char* rgb, int w, int h, TexSemantic sem) {
    AnisoEnsureInit();
    if (!gMipsOffInit) { gMipsOffInit = true; gMipsOff = getenv("STAUNTON_MIPS_OFF") != nullptr; }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    if (!tex) return 0;
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, gMipsOff ? GL_LINEAR : GL_LINEAR_MIPMAP_LINEAR);
    GLint prevAlign = 4;
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevAlign);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1); // odd-width RGB rows are not 4-byte aligned
    if (gMipsOff) { // diagnostic parity path: exactly the pre-stage upload - the caller's own bytes, one level
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb);
        glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlign);
        if (gAnisoOK) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, (float)gAnisoEff);
        gSurfaceTex.push_back(tex);
        return tex;
    }
    vector<float> cur;
    MipDecode(rgb, (size_t)w * h * 3, sem, cur);
    vector<unsigned char> bytes;
    int cw = w, ch = h, level = 0;
    for (;;) { // stream the chain: only the current float level is held
        MipEncode(cur, sem, bytes);
        glTexImage2D(GL_TEXTURE_2D, level, GL_RGB, cw, ch, 0, GL_RGB, GL_UNSIGNED_BYTE, bytes.data());
        if (cw == 1 && ch == 1) break;
        vector<float> nxt;
        int nw, nh;
        MipDownsample(cur, cw, ch, sem, nxt, nw, nh);
        cur.swap(nxt); cw = nw; ch = nh; level++;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlign);
    if (gAnisoOK) glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, (float)gAnisoEff); // applied at creation; the registry re-applies on change
    gSurfaceTex.push_back(tex);
    return tex;
}

// Magnification parity probe (v1.70 verification addendum, run
// under STAUNTON_MIP_TEST): draws the board texture MAGNIFIED - a
// 256x256-texel region stretched over 600x600 pixels, about 2.3x -
// head-on through the fixed-function path, reads the pixels back
// and prints an FNV-1a hash. Run once with the mipmapped upload and
// once with STAUNTON_MIPS_OFF (the pre-stage level-0 upload): the
// hashes must be identical, because a magnified sample reads level
// 0 either way. This is the brief's close head-on parity capture,
// made exact instead of approximate.
void MipRenderParityProbe() {
    extern GLuint boardTex;
    int winW = glutGet(GLUT_WINDOW_WIDTH), winH = glutGet(GLUT_WINDOW_HEIGHT);
    if (!boardTex || winW < 660 || winH < 660) { fprintf(stderr, "[mipprobe] skipped (window %dx%d)\n", winW, winH); return; }
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); glOrtho(0, winW, 0, winH, -1, 1);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST); glDisable(GL_FOG);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, boardTex);
    glColor3f(1, 1, 1);
    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(50, 50);
    glTexCoord2f(0.25f, 0.0f); glVertex2f(650, 50);
    glTexCoord2f(0.25f, 0.25f); glVertex2f(650, 650);
    glTexCoord2f(0.0f, 0.25f); glVertex2f(50, 650);
    glEnd();
    glFlush();
    static unsigned char px[600 * 600 * 3];
    glReadPixels(50, 50, 600, 600, GL_RGB, GL_UNSIGNED_BYTE, px);
    unsigned long long hsh = 1469598103934665603ULL;
    for (size_t i = 0; i < sizeof(px); i++) { hsh ^= px[i]; hsh *= 1099511628211ULL; }
    fprintf(stderr, "[mipprobe] magnified board region hash: %llu\n", hsh);
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glPopAttrib();
}

// The brief's numeric tests, run against the shipped functions
// (STAUNTON_MIP_TEST=1): colour checker -> 186 (linear average, not
// the byte average 128), data checker -> 128 (plain average, the
// discriminating test), normal uniform field exact, the opposing
// pair (255,127,127)/(0,128,128) cancelling to EXACTLY zero -> the
// flat fallback (128,128,255), and the NPOT chain 5x3 -> 2x1 -> 1x1
// conserving the total average exactly (float chain, round once).
bool MipSelfTest() {
    int fails = 0;
    auto check = [&fails](const char* name, bool ok, const char* detail) {
        fprintf(stderr, "[miptest] %s: %s (%s)\n", name, ok ? "PASS" : "FAIL", detail);
        if (!ok) fails++;
    };
    vector<float> f, g; vector<unsigned char> b; int dw, dh;
    const unsigned char checker[12] = {0,0,0, 255,255,255, 255,255,255, 0,0,0};
    MipDecode(checker, 12, TEX_COLOUR, f); MipDownsample(f, 2, 2, TEX_COLOUR, g, dw, dh); MipEncode(g, TEX_COLOUR, b);
    check("colour checker", dw == 1 && dh == 1 && b[0] == 186 && b[1] == 186 && b[2] == 186, "want 186");
    MipDecode(checker, 12, TEX_DATA, f); MipDownsample(f, 2, 2, TEX_DATA, g, dw, dh); MipEncode(g, TEX_DATA, b);
    check("data checker", b[0] == 128 && b[1] == 128 && b[2] == 128, "want 128");
    const unsigned char flat[12] = {128,128,255, 128,128,255, 128,128,255, 128,128,255};
    MipDecode(flat, 12, TEX_NORMAL, f); MipDownsample(f, 2, 2, TEX_NORMAL, g, dw, dh); MipEncode(g, TEX_NORMAL, b);
    check("normal uniform", b[0] == 128 && b[1] == 128 && b[2] == 255, "want (128,128,255)");
    const unsigned char opp[12] = {255,127,127, 0,128,128, 0,128,128, 255,127,127};
    MipDecode(opp, 12, TEX_NORMAL, f); MipDownsample(f, 2, 2, TEX_NORMAL, g, dw, dh); MipEncode(g, TEX_NORMAL, b);
    check("normal opposing -> fallback", b[0] == 128 && b[1] == 128 && b[2] == 255, "want flat (128,128,255)");
    unsigned char grad[45];
    for (int i = 0; i < 15; i++) { grad[i * 3] = grad[i * 3 + 1] = grad[i * 3 + 2] = (unsigned char)i; } // 5x3, values 0..14, mean exactly 7
    MipDecode(grad, 45, TEX_DATA, f); MipDownsample(f, 5, 3, TEX_DATA, g, dw, dh);
    bool dims = (dw == 2 && dh == 1);
    int w1 = dw, h1 = dh;
    MipDownsample(g, w1, h1, TEX_DATA, f, dw, dh); MipEncode(f, TEX_DATA, b);
    check("npot 5x3 -> 2x1 -> 1x1", dims && dw == 1 && dh == 1 && b[0] == 7, "want dims 2x1 then 1x1, mean 7");
    fprintf(stderr, "[miptest] %s (%d failures)\n", fails ? "FAILED" : "ALL PASS", fails);
    return fails == 0;
}

// STAUNTON_ANISO_AUDIT=1: prove every registered surface texture
// carries the effective value. Two paths (approval addendum): on
// supported hardware the driver is asked per texture; on unsupported
// hardware the extension parameter is never queried or set - the
// assertion is effective == 1 and a clean error state instead.
void AnisoAuditRun() {
    AnisoEnsureInit();
    while (glGetError() != GL_NO_ERROR) {} // drain: the audit judges its own path only
    // Direct state-preservation assertion (v1.70 verification
    // addendum): the current unit's 2D binding must be identical
    // immediately before and after a registry re-apply. The active
    // unit itself is preserved by construction - AnisoApplyAll
    // never switches units (v1.70.1).
    {
        GLint b0 = 0, b1 = 0;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &b0);
        AnisoApplyAll();
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &b1);
        fprintf(stderr, "[anisoaudit] state preservation: binding %d->%d, %s\n",
                (int)b0, (int)b1, b0 == b1 ? "PRESERVED" : "CHANGED");
    }
    if (!gAnisoOK) {
        bool clean = glGetError() == GL_NO_ERROR;
        fprintf(stderr, "[anisoaudit] UNSUPPORTED path: effective=%d (want 1), errors clean=%s, registered=%d\n",
                gAnisoEff, clean ? "yes" : "NO", (int)gSurfaceTex.size());
        return;
    }
    GLint prevBind = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevBind);
    int bad = 0;
    for (GLuint t : gSurfaceTex) {
        glBindTexture(GL_TEXTURE_2D, t);
        GLfloat v = 0.0f;
        glGetTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, &v);
        if ((int)v != gAnisoEff) bad++;
    }
    glBindTexture(GL_TEXTURE_2D, (GLuint)prevBind);
    fprintf(stderr, "[anisoaudit] supported: %d textures, effective=%d, mismatches=%d, errors=%s\n",
            (int)gSurfaceTex.size(), gAnisoEff, bad, glGetError() == GL_NO_ERROR ? "none" : "PRESENT");
}

// ------------------------------------------------------------------
// v1.71 (Stage 3): grain-derived roughness + the wood detail normal.
// The brief (Stage3_Grain_Roughness_Brief.md Rev 5) governs; the short
// version: the board and frame stop using flat roughness overrides in
// Rich and instead sample generated ARM maps whose G channel is the
// game's own grain pattern, centred on the flat values they replace
// (board 0.85, frame 0.38), so the grazing sheen breaks up along the
// grain. A shared detail normal, derived from the same pattern, is
// the owner's experiment (settings.boarddetail). Classic never sees
// any of it.
// ------------------------------------------------------------------

// The grain ring computation, extracted verbatim from MakeWoodTexture
// (which now calls this; its output is unchanged - Classic byte-parity
// in the stage verification is the proof).
static float GrainPattern(float u, float v) {
    float warp = 0.5f * WoodHash(u * 6, v * 6) + 0.25f * WoodHash(u * 24, v * 24);
    float rings = sinf(6.28318f * (u * 14.0f + warp * 1.2f + 0.3f * sinf(v * 18.8496f)));
    return powf(0.5f + 0.5f * rings, 1.6f);
}

// The pattern is not periodic (WoodHash), and the generated maps
// repeat, so the generators sample it through the standard four-
// corner wrap blend: tileable by construction. MakeWoodTexture keeps
// the RAW pattern - the blend exists only here (brief section 3.4).
static float BlendedGrainAt(float u, float v) {
    float w00 = (1.0f - u) * (1.0f - v), w10 = u * (1.0f - v);
    float w01 = (1.0f - u) * v,         w11 = u * v;
    return w00 * GrainPattern(u, v)         + w10 * GrainPattern(u - 1.0f, v)
         + w01 * GrainPattern(u, v - 1.0f)  + w11 * GrainPattern(u - 1.0f, v - 1.0f);
}

static const int ROUGH_S = 512;
static float gBlendField[ROUGH_S * ROUGH_S];       // the blended pattern, computed once
static bool  gBlendReady = false;
static float gBlendMean = 0.0f;
static float gBlurTmp[ROUGH_S * ROUGH_S];
static void BuildBlendField() {
    if (gBlendReady) return;
    for (int y = 0; y < ROUGH_S; y++)
        for (int x = 0; x < ROUGH_S; x++)
            gBlendField[y * ROUGH_S + x] = BlendedGrainAt(x / (float)ROUGH_S, y / (float)ROUGH_S);
    // The raw pattern carries texel-scale hash noise (the warp terms) -
    // measured at build time: interior adjacent steps in G up to ~50
    // bytes and normal steps past 90 degrees, i.e. speckle, not relief.
    // A wrap-aware separable box blur (radius 4, two passes) removes
    // the texel noise and keeps the ring structure (period ~36 texels),
    // so the generated maps vary at the grain's own scale. DEVIATION
    // from the brief's raw-pattern wording, forced by measurement and
    // disclosed in the stage report: the brief's absolute 2-byte seam
    // bound is unsatisfiable for this pattern (its interior steps are
    // larger); the seam criterion becomes relative - the wrap step no
    // larger than the interior's own steps - the same form the brief
    // already uses for the normal seam.
    const int S = ROUGH_S, R = 4;
    for (int pass = 0; pass < 2; pass++) {
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
            float s = 0.0f; for (int k = -R; k <= R; k++) s += gBlendField[y * S + (x + k + S) % S];
            gBlurTmp[y * S + x] = s / (2 * R + 1);
        }
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
            float s = 0.0f; for (int k = -R; k <= R; k++) s += gBlurTmp[((y + k + S) % S) * S + x];
            gBlendField[y * S + x] = s / (2 * R + 1);
        }
    }
    double sum = 0.0;
    for (int i = 0; i < S * S; i++) sum += gBlendField[i];
    gBlendMean = (float)(sum / (S * S));
    gBlendReady = true;
}

// Kept after generation so STAUNTON_ROUGH_TEST can verify content
// without a GPU readback.
static unsigned char gArmBoardBytes[ROUGH_S * ROUGH_S * 3];
static unsigned char gArmFrameBytes[ROUGH_S * ROUGH_S * 3];
static unsigned char gNorBytes[ROUGH_S * ROUGH_S * 3];
static float         gNorGrad[ROUGH_S * ROUGH_S * 2]; // (dp/du, dp/dv) in normalized-UV units

static bool UvCheckEnv() { static int c = -1; if (c < 0) { const char* e = getenv("STAUNTON_UV_CHECK"); c = (e && e[0] == '1') ? 1 : 0; } return c == 1; }

void MakeGrainArmTexture(GLuint& tex, float base, float amp, bool boardMap) {
    BuildBlendField();
    unsigned char* img = boardMap ? gArmBoardBytes : gArmFrameBytes;
    bool uvCheck = boardMap && UvCheckEnv(); // diagnostic: G becomes a UV checkerboard (brief section 5.5b)
    for (int y = 0; y < ROUGH_S; y++) {
        for (int x = 0; x < ROUGH_S; x++) {
            int i = y * ROUGH_S + x;
            float g;
            if (uvCheck) g = (((x >> 5) + (y >> 5)) & 1) ? 235.0f / 255.0f : 20.0f / 255.0f;
            else {
                g = base + (gBlendField[i] - gBlendMean) * amp;
                if (g < 0.02f) g = 0.02f; if (g > 1.0f) g = 1.0f;
            }
            img[i * 3 + 0] = 255; // AO: neutral (the frame/board have no authored AO)
            img[i * 3 + 1] = (unsigned char)(g * 255.0f + 0.5f);
            img[i * 3 + 2] = 0;   // metal: none
        }
    }
    tex = CreateSurfaceTexture(img, ROUGH_S, ROUGH_S, TEX_DATA); // v1.70 helper: plain-average chain, never colour-decoded
}

void MakeGrainNormalTexture(GLuint& tex, float strength) {
    BuildBlendField();
    const int S = ROUGH_S;
    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            int xm = (x + S - 1) % S, xp = (x + 1) % S;
            int ym = (y + S - 1) % S, yp = (y + 1) % S;
            // The gradient in NORMALIZED UV units (brief section 3.5):
            // dp/du ~ (p[i+1] - p[i-1]) * N/2, indices wrapping.
            float du = (gBlendField[y * S + xp] - gBlendField[y * S + xm]) * (S * 0.5f);
            float dv = (gBlendField[yp * S + x] - gBlendField[ym * S + x]) * (S * 0.5f);
            gNorGrad[(y * S + x) * 2 + 0] = du;
            gNorGrad[(y * S + x) * 2 + 1] = dv;
            float nx = -strength * du, ny = -strength * dv, nz = 1.0f;
            float il = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz);
            int i = (y * S + x) * 3;
            gNorBytes[i + 0] = (unsigned char)((nx * il * 0.5f + 0.5f) * 255.0f + 0.5f);
            gNorBytes[i + 1] = (unsigned char)((ny * il * 0.5f + 0.5f) * 255.0f + 0.5f);
            gNorBytes[i + 2] = (unsigned char)((nz * il * 0.5f + 0.5f) * 255.0f + 0.5f);
        }
    }
    tex = CreateSurfaceTexture(gNorBytes, S, S, TEX_NORMAL); // v1.70 helper: vector-average chain with renormalize + flat fallback
}

// STAUNTON_ROUGH_TEST: content, tileability, seam and tilt evidence
// for the generated maps, computed from the kept CPU buffers.
void RoughSelfTest() {
    const int S = ROUGH_S;
    struct ArmStat { const char* name; const unsigned char* b; float base; };
    const ArmStat arms[2] = {{"board", gArmBoardBytes, 0.85f}, {"frame", gArmFrameBytes, 0.38f}};
    for (int a = 0; a < 2; a++) {
        long sum = 0; int mn = 255, mx = 0, badRB = 0, seam = 0;
        for (int i = 0; i < S * S; i++) {
            int g = arms[a].b[i * 3 + 1];
            sum += g; if (g < mn) mn = g; if (g > mx) mx = g;
            if (arms[a].b[i * 3 + 0] != 255 || arms[a].b[i * 3 + 2] != 0) badRB++;
        }
        int interiorMax = 0;
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
            int g0 = arms[a].b[(y * S + x) * 3 + 1];
            int d1 = abs(g0 - arms[a].b[(y * S + (x + 1) % S) * 3 + 1]);
            int d2 = abs(g0 - arms[a].b[(((y + 1) % S) * S + x) * 3 + 1]);
            if (d1 > interiorMax) interiorMax = d1; if (d2 > interiorMax) interiorMax = d2;
        }
        for (int k = 0; k < S; k++) {
            int d1 = abs(arms[a].b[(k * S + 0) * 3 + 1] - arms[a].b[(k * S + S - 1) * 3 + 1]);
            int d2 = abs(arms[a].b[(0 * S + k) * 3 + 1] - arms[a].b[((S - 1) * S + k) * 3 + 1]);
            if (d1 > seam) seam = d1; if (d2 > seam) seam = d2;
        }
        fprintf(stderr, "[roughtest] ARM %s: mean G %.2f (target %.2f, tol 1.5), range [%d, %d], R/B violations %d, wrap-edge max delta %d, interior max step %d (relative seam criterion: wrap <= interior)\n",
                arms[a].name, sum / (double)(S * S), arms[a].base * 255.0, mn, mx, badRB, seam, interiorMax);
    }
    // Normal map: tilt distribution from the gradient field, the
    // strength table (tilt is monotone in s, so the calibration can
    // be read off one run), and seam continuity from the ENCODED
    // normals across the wrap vs the interior step distribution.
    {
        static float steps[ROUGH_S * ROUGH_S];
        int nSteps = 0;
        double tiltSum = 0.0; float tiltMax = 0.0f;
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
            int i = y * S + x;
            tiltSum += sqrtf(gNorGrad[i * 2] * gNorGrad[i * 2] + gNorGrad[i * 2 + 1] * gNorGrad[i * 2 + 1]);
        }
        double meanGrad = tiltSum / (S * S);
        fprintf(stderr, "[roughtest] normal gradient |dp/duv| mean %.3f; mean tilt by strength:", meanGrad);
        const float ss[7] = {0.004f, 0.006f, 0.008f, 0.010f, 0.012f, 0.016f, 0.020f};
        for (int k = 0; k < 7; k++) {
            double t = 0.0; int cnt = 0;
            for (int i = 0; i < S * S; i += 7) { // sampled: tilt stats do not need every texel
                float g = sqrtf(gNorGrad[i * 2] * gNorGrad[i * 2] + gNorGrad[i * 2 + 1] * gNorGrad[i * 2 + 1]);
                t += atanf(ss[k] * g) * 57.29578f; cnt++;
            }
            fprintf(stderr, " s=%.3f -> %.2f deg;", ss[k], t / cnt);
        }
        fprintf(stderr, "\n");
        // encoded-normal step angles: interior vs across the wrap
        auto nAt = [&](int x, int y, float& nx, float& ny, float& nz) {
            const unsigned char* p = &gNorBytes[(y * S + x) * 3];
            nx = p[0] / 255.0f * 2.0f - 1.0f; ny = p[1] / 255.0f * 2.0f - 1.0f; nz = p[2] / 255.0f * 2.0f - 1.0f;
            float il = 1.0f / sqrtf(nx * nx + ny * ny + nz * nz); nx *= il; ny *= il; nz *= il;
        };
        for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
            float ax, ay, az, bx, by, bz;
            nAt(x, y, ax, ay, az); nAt((x + 1) % S, y, bx, by, bz);
            float d = ax * bx + ay * by + az * bz; if (d > 1.0f) d = 1.0f;
            steps[nSteps++] = acosf(d) * 57.29578f;
        }
        // interior steps only in the array above includes wrap steps too
        // (they are S of S*S); percentiles over all steps are interior-
        // dominated, and the wrap maximum is extracted separately:
        float wrapMax = 0.0f;
        for (int k = 0; k < S; k++) {
            float ax, ay, az, bx, by, bz;
            nAt(S - 1, k, ax, ay, az); nAt(0, k, bx, by, bz);
            float d = ax * bx + ay * by + az * bz; if (d > 1.0f) d = 1.0f;
            float ang = acosf(d) * 57.29578f; if (ang > wrapMax) wrapMax = ang;
            nAt(k, S - 1, ax, ay, az); nAt(k, 0, bx, by, bz);
            d = ax * bx + ay * by + az * bz; if (d > 1.0f) d = 1.0f;
            ang = acosf(d) * 57.29578f; if (ang > wrapMax) wrapMax = ang;
        }
        // simple percentile via nth_element on a copy
        static float sorted[ROUGH_S * ROUGH_S];
        memcpy(sorted, steps, sizeof(float) * nSteps);
        std::nth_element(sorted, sorted + (int)(nSteps * 0.95), sorted + nSteps);
        float p95 = sorted[(int)(nSteps * 0.95)];
        std::nth_element(sorted, sorted + (int)(nSteps * 0.99), sorted + nSteps);
        float p99 = sorted[(int)(nSteps * 0.99)];
        fprintf(stderr, "[roughtest] normal steps: interior p95 %.3f deg, p99 %.3f deg, wrap max %.3f deg (acceptance: <= 2x p99 = %.3f)\n",
                p95, p99, wrapMax, 2.0f * p99);
        (void)tiltMax;
    }
}

// A unit cube with explicit per-face normals and texture coordinates
// (glutSolidCube emits no UVs). The top face maps 0..1 across the
// tile, matching DrawBoard's flat branch (u along +x, v along +z).
void TexturedCube() {
    static const float F[6][4][5] = {
        // +Y (top): u = x + .5, v = z + .5
        {{-0.5f, 0.5f, -0.5f, 0, 0}, {0.5f, 0.5f, -0.5f, 1, 0}, {0.5f, 0.5f, 0.5f, 1, 1}, {-0.5f, 0.5f, 0.5f, 0, 1}},
        // -Y
        {{-0.5f, -0.5f, 0.5f, 0, 0}, {0.5f, -0.5f, 0.5f, 1, 0}, {0.5f, -0.5f, -0.5f, 1, 1}, {-0.5f, -0.5f, -0.5f, 0, 1}},
        // +Z
        {{-0.5f, -0.5f, 0.5f, 0, 0}, {-0.5f, 0.5f, 0.5f, 0, 1}, {0.5f, 0.5f, 0.5f, 1, 1}, {0.5f, -0.5f, 0.5f, 1, 0}},
        // -Z
        {{0.5f, -0.5f, -0.5f, 0, 0}, {0.5f, 0.5f, -0.5f, 0, 1}, {-0.5f, 0.5f, -0.5f, 1, 1}, {-0.5f, -0.5f, -0.5f, 1, 0}},
        // +X
        {{0.5f, -0.5f, 0.5f, 0, 0}, {0.5f, 0.5f, 0.5f, 0, 1}, {0.5f, 0.5f, -0.5f, 1, 1}, {0.5f, -0.5f, -0.5f, 1, 0}},
        // -X
        {{-0.5f, -0.5f, -0.5f, 0, 0}, {-0.5f, 0.5f, -0.5f, 0, 1}, {-0.5f, 0.5f, 0.5f, 1, 1}, {-0.5f, -0.5f, 0.5f, 1, 0}},
    };
    static const float N[6][3] = {{0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {1, 0, 0}, {-1, 0, 0}};
    glBegin(GL_QUADS);
    for (int f = 0; f < 6; f++) {
        glNormal3f(N[f][0], N[f][1], N[f][2]);
        for (int vtx = 0; vtx < 4; vtx++) {
            glTexCoord2f(F[f][vtx][3], F[f][vtx][4]);
            glVertex3f(F[f][vtx][0], F[f][vtx][1], F[f][vtx][2]);
        }
    }
    glEnd();
}

// STAUNTON_ROUGH_FLAT in render.cpp's half: the geometry half of the
// diagnostic (the material half lives in main.cpp's board block).
static bool RoughFlatDiag() { static int c = -1; if (c < 0) { const char* e = getenv("STAUNTON_ROUGH_FLAT"); c = (e && e[0] == '1') ? 1 : 0; } return c == 1; }

void MakeWoodTexture(GLuint& tex, int S, float baseR, float baseG, float baseB, float darkR, float darkG, float darkB) {
    static unsigned char img[512 * 512 * 3]; // v1.70: sized for the largest caller (grain at 512); the board woods still generate at 256
    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            float u = x / (float)S, v = y / (float)S;
            float g = GrainPattern(u, v); // v1.71: the ring computation, extracted verbatim (Stage 3 brief section 3.4)
            float fine = 0.92f + 0.08f * WoodHash(u * 90, v * 90);
            int idx = (y * S + x) * 3;
            img[idx + 0] = (unsigned char)(255 * (darkR + (baseR - darkR) * g) * fine);
            img[idx + 1] = (unsigned char)(255 * (darkG + (baseG - darkG) * g) * fine);
            img[idx + 2] = (unsigned char)(255 * (darkB + (baseB - darkB) * g) * fine);
        }
    }
    tex = CreateSurfaceTexture(img, S, S, TEX_COLOUR); // v1.70: mipmapped upload (was a bare level-0 GL_LINEAR upload)
}

// minimal 24-bit BMP reader (textures ship as .bmp - no decoder needed)
void MakeGrassTexture() {
    const int S = 512; // v1.70: 256 -> 512 (the worst minification case in the game gets the resolution with the mip chain)
    static unsigned char img[512 * 512 * 3];
    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            float u = x / (float)S, v = y / (float)S;
            float mottle = 0.55f * WoodHash(u * 10, v * 10) + 0.45f * WoodHash(u * 40, v * 40);
            float blade = 0.90f + 0.10f * WoodHash(u * 160, v * 160);
            int idx = (y * S + x) * 3;
            img[idx + 0] = (unsigned char)(255 * (0.25f + 0.13f * mottle) * blade);
            img[idx + 1] = (unsigned char)(255 * (0.55f + 0.06f * mottle) * blade);
            img[idx + 2] = (unsigned char)(255 * (0.23f + 0.02f * mottle) * blade);
        }
    }
    grassTex = CreateSurfaceTexture(img, S, S, TEX_COLOUR); // v1.70: mipmapped upload
}

GLuint LoadBmpTexture(const char* path, TexSemantic sem) {
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    unsigned char hdr[54];
    if (fread(hdr, 1, 54, f) != 54) { fclose(f); return 0; }
    int dataOff = *(int*)(hdr + 10);
    int w = *(int*)(hdr + 18);
    int h = *(int*)(hdr + 22);
    short bpp = *(short*)(hdr + 28);
    if (bpp != 24 || w <= 0 || h == 0) { fclose(f); return 0; }
    bool flip = h > 0;
    if (h < 0) h = -h;
    int rowSize = ((w * 3 + 3) / 4) * 4;
    vector<unsigned char> data((size_t)rowSize * h);
    fseek(f, dataOff, SEEK_SET);
    if (fread(data.data(), 1, data.size(), f) != data.size()) { fclose(f); return 0; }
    fclose(f);
    vector<unsigned char> rgb((size_t)w * h * 3);
    for (int y = 0; y < h; y++) {
        int sy = flip ? (h - 1 - y) : y;
        for (int x = 0; x < w; x++) {
            const unsigned char* px = &data[(size_t)sy * rowSize + x * 3];
            unsigned char* dst = &rgb[((size_t)y * w + x) * 3];
            dst[0] = px[2]; dst[1] = px[1]; dst[2] = px[0];
        }
    }
    return CreateSurfaceTexture(rgb.data(), w, h, sem); // v1.70: mipmapped upload, semantic-aware (Kd colour / nor vectors / arm data)
}


// ---------------- OBJ loading: fast parse + binary cache (v1.12.2) ----------

const char* ScanFloat(const char* p, float& out) {
    while (*p == ' ' || *p == '\t') p++;
    out = strtof(p, (char**)&p);
    return p;
}
const char* ScanInt(const char* p, int& out) {
    while (*p == ' ' || *p == '\t') p++;
    out = (int)strtol(p, (char**)&p, 10);
    return p;
}

bool ParseObjFast(const char* path, vector<ObjCorner>& out) {
    out.clear(); // v1.61 (audit): the parser owns the output - a caller recovering from a failed cache load must never see stale or partial entries appended to
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    vector<char> buf((size_t)sz + 1);
    if (sz > 0 && fread(buf.data(), 1, (size_t)sz, f) != (size_t)sz) { fclose(f); return false; }
    fclose(f);
    buf[(size_t)sz] = '\0';
    vector<array<float, 3> > vs, ns;
    vector<array<float, 2> > ts;
    struct Idx { int v, t, n; };
    vector<array<Idx, 3> > tris;
    vs.reserve(60000); ns.reserve(60000); tris.reserve(60000);
    const char* p = buf.data();
    const char* end = p + sz;
    while (p < end) {
        if (p[0] == 'v' && p + 1 < end && p[1] == ' ') {
            array<float, 3> a; p += 2;
            p = ScanFloat(p, a[0]); p = ScanFloat(p, a[1]); p = ScanFloat(p, a[2]);
            vs.push_back(a);
        } else if (p[0] == 'v' && p + 2 < end && p[1] == 't' && p[2] == ' ') {
            array<float, 2> a; p += 3;
            p = ScanFloat(p, a[0]); p = ScanFloat(p, a[1]);
            ts.push_back(a);
        } else if (p[0] == 'v' && p + 2 < end && p[1] == 'n' && p[2] == ' ') {
            array<float, 3> a; p += 3;
            p = ScanFloat(p, a[0]); p = ScanFloat(p, a[1]); p = ScanFloat(p, a[2]);
            ns.push_back(a);
        } else if (p[0] == 'f' && p + 1 < end && p[1] == ' ') {
            p += 2;
            Idx cs[16]; int nc = 0;
            while (p < end && *p != '\n' && nc < 16) {
                while (p < end && (*p == ' ' || *p == '\t')) p++;
                if (p >= end || *p == '\n' || *p == '\r') break;
                Idx c; c.t = -1; c.n = -1;
                p = ScanInt(p, c.v); c.v--;
                if (p < end && *p == '/') {
                    p++;
                    if (p < end && *p != '/') { p = ScanInt(p, c.t); c.t--; }
                    if (p < end && *p == '/') { p++; p = ScanInt(p, c.n); c.n--; }
                }
                cs[nc++] = c;
            }
            for (int i = 1; i + 1 < nc; i++) {
                array<Idx, 3> tri = {cs[0], cs[i], cs[i + 1]};
                tris.push_back(tri);
            }
        }
        while (p < end && *p != '\n') p++;
        if (p < end) p++;
    }
    if (vs.empty() || tris.empty()) return false;
    float maxY = 0.001f;
    for (size_t i = 0; i < vs.size(); i++) if (vs[i][1] > maxY) maxY = vs[i][1];
    out.reserve(tris.size() * 3);
    for (size_t i = 0; i < tris.size(); i++) {
        for (int k = 0; k < 3; k++) {
            const Idx& c = tris[i][k];
            if (c.v < 0 || c.v >= (int)vs.size()) continue;
            ObjCorner oc;
            oc.px = vs[c.v][0]; oc.py = vs[c.v][1]; oc.pz = vs[c.v][2];
            if (c.n >= 0 && c.n < (int)ns.size()) { oc.nx = ns[c.n][0]; oc.ny = ns[c.n][1]; oc.nz = ns[c.n][2]; }
            else { oc.nx = 0; oc.ny = 1; oc.nz = 0; }
            if (c.t >= 0 && c.t < (int)ts.size()) { oc.tu = ts[c.t][0]; oc.tv = ts[c.t][1]; }
            else { oc.tu = (atan2f(oc.pz, oc.px) / 6.28318f + 0.5f) * 3.0f; oc.tv = (oc.py / maxY) * 1.5f; }
            out.push_back(oc);
        }
    }
    return !out.empty();
}


bool LoadObjCache(const char* path, vector<ObjCorner>& out) {
    // v1.61 (audit): load into a temporary and publish only on a complete,
    // size-validated read. The old code resized the caller's vector from
    // the header before reading, so a truncated cache left partial entries
    // behind - and the fallback parse then appended valid geometry after
    // them, corrupting the display list even though the OBJ was fine.
    struct stat st;
    if (stat(path, &st) != 0) return false;
    string cp = string(path) + ".bin";
    struct stat cst;
    if (stat(cp.c_str(), &cst) != 0) return false;
    FILE* f = fopen(cp.c_str(), "rb");
    if (!f) return false;
    ObjCacheHdr h;
    bool ok = fread(&h, sizeof(h), 1, f) == 1 && memcmp(h.magic, "STNC", 4) == 0 && h.ver == 2
              && h.recSize == (unsigned)sizeof(ObjCorner)
              && h.objSize == (long long)st.st_size && h.objMtime == (long long)st.st_mtime && h.corners > 0
              && h.corners <= 4000000u // v1.61.1: sanity cap before the resize - the largest shipped model is ~176k corners; a length-matched file claiming millions would otherwise force a huge allocation on a corrupt or hostile cache
              && (long long)cst.st_size == (long long)sizeof(h) + (long long)h.corners * (long long)sizeof(ObjCorner);
    vector<ObjCorner> tmp;
    if (ok) {
        tmp.resize(h.corners);
        ok = fread(tmp.data(), sizeof(ObjCorner), h.corners, f) == h.corners;
    }
    fclose(f);
    if (!ok) return false;
    out.swap(tmp);
    return true;
}

void SaveObjCache(const char* path, const vector<ObjCorner>& corners) {
    struct stat st;
    if (stat(path, &st) != 0 || corners.empty()) return;
    string cp = string(path) + ".bin";
    string tp = cp + ".tmp";
    FILE* f = fopen(tp.c_str(), "wb");
    if (!f) return;
    ObjCacheHdr h;
    memcpy(h.magic, "STNC", 4); h.ver = 2;
    h.objSize = (long long)st.st_size; h.objMtime = (long long)st.st_mtime;
    h.corners = (unsigned)corners.size();
    h.recSize = (unsigned)sizeof(ObjCorner);
    bool ok = fwrite(&h, sizeof(h), 1, f) == 1
              && fwrite(corners.data(), sizeof(ObjCorner), corners.size(), f) == corners.size();
    if (fclose(f) != 0) ok = false;
    // v1.61 (audit): publish atomically - a crash mid-write must leave the
    // previous cache (or none), never a torn file at the final path.
    // v1.61.1: the publish is the checked FileReplace (v1.61 removed the
    // old cache before renaming, unchecked - a crash or a failed rename
    // in between lost the good cache and kept the temp).
    if (!ok) { remove(tp.c_str()); return; }
    if (!FileReplace(tp.c_str(), cp.c_str())) remove(tp.c_str());
}

bool LoadObjAsList(const char* path, GLuint list) {
    vector<ObjCorner> corners;
    if (!LoadObjCache(path, corners)) {
        if (!ParseObjFast(path, corners)) return false;
        SaveObjCache(path, corners);
    }
    glNewList(list, GL_COMPILE);
    glBegin(GL_TRIANGLES);
    for (size_t i = 0; i < corners.size(); i++) {
        const ObjCorner& c = corners[i];
        glNormal3f(c.nx, c.ny, c.nz);
        glTexCoord2f(c.tu, c.tv);
        glVertex3f(c.px, c.py, c.pz);
    }
    glEnd();
    glEndList();
    return true;
}


void DrawBoard() {
    int checkSq = -1;
    if (InCheck(state, state.wt)) checkSq = FindKing(state, state.wt);
    bool hintActive = (hintTo >= 0 && glutGet(GLUT_ELAPSED_TIME) < hintUntilMs);
    bool grain = (grainTex != 0); // v1.80: the grain is the board's albedo, not a quality economy - gating it off below Medium (the pre-v1.80 condition) left the tiles at flat white, harness-measured at +43% luminance on empty squares (Low vs Medium), which is the washed-out shining Low the owner reported. The shadow system was measured innocent (a shadows-off pair showed the identical gap). Low's economies are the map size, MSAA, the model tier and the shadow filtering - not the board's surface.
    if (grain) { glEnable(GL_TEXTURE_2D); glBindTexture(GL_TEXTURE_2D, grainTex); }
    else RichBindWhite();
    if (settings.quality == 2) { // lacquered tiles catch the light
        float spec[4] = {0.35f, 0.35f, 0.35f, 1.0f};
        glMaterialfv(GL_FRONT, GL_SPECULAR, spec);
        glMaterialf(GL_FRONT, GL_SHININESS, 42.0f);
    }
    glNormal3f(0.0f, 1.0f, 0.0f);
    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            bool lightSq = ((row + col) % 2 == 0);
            if (lightSq) { const Theme& th = THEMES[themeIndex]; glColor3f(th.light[0], th.light[1], th.light[2]); }
            else { const Theme& th = THEMES[themeIndex]; glColor3f(th.dark[0], th.dark[1], th.dark[2]); }
            float x = col - 4.0f;
            float z = row - 4.0f;
            if (settings.quality == 2) { // an inlaid tile, not a flat plane
                glPushMatrix();
                    glTranslatef(x + 0.5f, -0.013f, z + 0.5f);
                    glScalef(0.97f, 0.05f, 0.97f);
                    if (RichActive() && !RoughFlatDiag()) TexturedCube(); else glutSolidCube(1.0); // v1.71 (Stage 3): UVs for the Rich material maps at High - Classic and the ROUGH_FLAT diagnostic keep the original cube (brief section 3.1)
                glPopMatrix();
            } else {
                glBegin(GL_QUADS);
                    glTexCoord2f(0, 0); glVertex3f(x,     0, z);
                    glTexCoord2f(1, 0); glVertex3f(x + 1, 0, z);
                    glTexCoord2f(1, 1); glVertex3f(x + 1, 0, z + 1);
                    glTexCoord2f(0, 1); glVertex3f(x,     0, z + 1);
                glEnd();
            }
        }
    }
    if (grain) glDisable(GL_TEXTURE_2D);
    if (settings.quality == 2) {
        float spec0[4] = {0, 0, 0, 1};
        glMaterialfv(GL_FRONT, GL_SPECULAR, spec0);
        glMaterialf(GL_FRONT, GL_SHININESS, 0.0f);
    }
    // ---- flat overlays: last move, check, selection, move hints ----
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    ShaderFlat();
    glDepthMask(GL_FALSE);
    float my = (settings.quality == 2) ? 0.016f : 0.004f;
    // v1.17: every marker is light, not paint — warm gold glows pooled
    // on the squares (Chess Ultra language), feathered at the edges
    if (lastMoveFrom >= 0) {
        GlowSquare(lastMoveFrom % 8 - 4 + 0.5f, lastMoveFrom / 8 - 4 + 0.5f, my, 1.0f, 0.80f, 0.42f, 0.34f);
        GlowSquare(lastMoveTo % 8 - 4 + 0.5f, lastMoveTo / 8 - 4 + 0.5f, my, 1.0f, 0.80f, 0.42f, 0.34f);
    }
    if (checkSq >= 0) { // the red glow stays: it was already light, not paint
        float kx = checkSq % 8 - 4 + 0.5f, kz = checkSq / 8 - 4 + 0.5f;
        GlowDisc(kx, kz, 0.56f, my, 0.92f, 0.10f, 0.05f, 0.95f);
    }
    if (selectedFrom >= 0) {
        float sx = selectedFrom % 8 - 4 + 0.5f, sz = selectedFrom / 8 - 4 + 0.5f;
        GlowDisc(sx, sz, 0.64f, my, 1.0f, 0.78f, 0.36f, 0.90f);
    }
    if (hoverSq >= 0 && ui == UI_GAME && !paused && !gameOver && !anim.active && !(aiEnabled && state.wt == aiPlaysWhite)) {
        float hx = hoverSq % 8 - 4 + 0.5f, hz = hoverSq / 8 - 4 + 0.5f;
        if (selectedFrom >= 0) {
            for (size_t i = 0; i < currentLegal.size(); i++)
                if (currentLegal[i].from == selectedFrom && currentLegal[i].to == hoverSq) { GlowDisc(hx, hz, 0.46f, my + 0.001f, 1.0f, 0.95f, 0.85f, 0.18f); break; } // v1.87: the hover joins the glow language (was a flat MarkerQuad)
        } else if (state.b[hoverSq] != 0 && (state.b[hoverSq] > 0) == state.wt) {
            for (size_t i = 0; i < currentLegal.size(); i++)
                if (currentLegal[i].from == hoverSq) { GlowDisc(hx, hz, 0.46f, my + 0.001f, 1.0f, 0.95f, 0.85f, 0.12f); break; } // v1.87: glow, as above
        }
    }
    if (selectedFrom >= 0 && !gameOver && !anim.active) {
        for (size_t i = 0; i < currentLegal.size(); i++) {
            const Move& m = currentLegal[i];
            if (m.from != selectedFrom) continue;
            float cx = m.to % 8 - 4 + 0.5f, cz = m.to / 8 - 4 + 0.5f;
            bool capture = state.b[m.to] != 0 || m.isEP;
            if (capture) GlowRing(cx, cz, my, 0.92f, 0.10f, 0.05f, 0.85f); // v1.87 (Phase 2 ruling): captures take the colour law's deep red; the ring geometry keeps them distinct from the check disc
            else GlowDisc(cx, cz, 0.30f, my, 1.0f, 0.82f, 0.45f, 0.60f);
        }
    }
    if (hintActive) { // the hint keeps its own cool tint: a suggestion, not a move
        float hx = hintTo % 8 - 4 + 0.5f, hz = hintTo / 8 - 4 + 0.5f;
        GlowRing(hx, hz, my, 0.62f, 0.85f, 0.90f, 0.80f);
        float fx = hintFrom % 8 - 4 + 0.5f, fz = hintFrom / 8 - 4 + 0.5f;
        GlowDisc(fx, fz, 0.26f, my, 0.62f, 0.85f, 0.90f, 0.55f);
    }
    ShaderLit();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

void DrawCapturedTrays() {
    const int initCount[7] = {0, 8, 2, 2, 2, 1, 1};
    int curW[7] = {0}, curB[7] = {0};
    for (int i = 0; i < 64; i++) {
        int p = state.b[i];
        if (p > 0) curW[p]++; else if (p < 0) curB[-p]++;
    }
    int missW[7], missB[7];
    for (int t = 1; t < 7; t++) { missW[t] = initCount[t] - curW[t]; missB[t] = initCount[t] - curB[t]; }
    if (capFlight.active) {
        if (capFlight.code > 0) { if (missW[capFlight.code] > 0) missW[capFlight.code]--; }
        else { int tc = -capFlight.code; if (missB[tc] > 0) missB[tc]--; }
    }
    int totalB = 0, totalW = 0;
    for (int t = 1; t <= 5; t++) { totalB += missB[t]; totalW += missW[t]; }
    int idx = 0;
    for (int t = QUEEN; t >= PAWN; t--) {
        for (int k = 0; k < missB[t]; k++) {
            float z = (idx - (totalB - 1) / 2.0f) * 0.52f;
            DrawPieceWorld(-t, 4.85f, z, 0.6f, 0.0f);
            idx++;
        }
    }
    idx = 0;
    for (int t = QUEEN; t >= PAWN; t--) {
        for (int k = 0; k < missW[t]; k++) {
            float z = (idx - (totalW - 1) / 2.0f) * 0.52f;
            DrawPieceWorld(t, -4.85f, z, 0.6f, 0.0f);
            idx++;
        }
    }
}

// coordinates are PRINTED on the rails (v1.14): stroke glyphs
// lying flat on the wood, one set per player, each reading
// correctly from its own side - not billboard text floating
// above the surface the way bitmap characters did.
void CoordGlyph(char ch, float cx, float cz, bool forBlack, float ox, float oy) {
    float scale = 0.21f / 119.05f;
    float w = glutStrokeWidth(GLUT_STROKE_ROMAN, ch) * scale;
    glPushMatrix();
        glTranslatef(cx, -0.006f, cz);
        if (forBlack) glRotatef(180.0f, 0, 1, 0);
        glRotatef(-90.0f, 1, 0, 0);
        glTranslatef(-w / 2 + ox, -0.105f + oy, 0);
        glScalef(scale, scale, scale);
        glutStrokeCharacter(GLUT_STROKE_ROMAN, ch);
    glPopMatrix();
}

void DrawCoordinates() {
    glDisable(GL_LIGHTING);
    const Theme& th = THEMES[themeIndex];
    // v1.64 (linear inventory, item 5): the glyph colours are display
    // values. When the HDR post target is bound this draw lands inside
    // the world image, so the colours are written linear (pow 2.2) and
    // the composite's gamma restores them; on the direct path nothing
    // changes.
    float und[3] = {0.08f, 0.05f, 0.03f};
    float top[3] = {th.coord[0], th.coord[1], th.coord[2]};
    if (PostTargetActive()) {
        for (int i = 0; i < 3; i++) { und[i] = powf(und[i], 2.2f); top[i] = powf(top[i], 2.2f); }
    }
    glLineWidth(1.6f);
    // two passes: a dark underlay offset a hair down-right (in each
    // reader's own frame) carves the edge, the theme colour prints on top
    for (int pass = 0; pass < 2; pass++) {
        if (pass == 0) glColor3f(und[0], und[1], und[2]);
        else glColor3f(top[0], top[1], top[2]);
        float ox = (pass == 0) ? 0.012f : 0.0f;
        float oy = (pass == 0) ? -0.012f : 0.0f;
        for (int c = 0; c < 8; c++) {
            CoordGlyph('a' + c, c - 4 + 0.5f, 4.3f, false, ox, oy);
            CoordGlyph('a' + c, c - 4 + 0.5f, -4.3f, true, ox, oy);
        }
        for (int r = 0; r < 8; r++) {
            CoordGlyph('8' - r, -4.68f, r - 4 + 0.5f, false, ox, oy);
            CoordGlyph('8' - r, 4.68f, r - 4 + 0.5f, true, ox, oy);
        }
    }
    glLineWidth(1.0f);
    glEnable(GL_LIGHTING);
}

// -------------------- moving light (v1.10) --------------------
// The scene's light is alive: the Garden's sun arcs across the sky
// (a full arc in 180 s, warming as it gets low, sky and fog tint
// with it), Midnight's moon circles slowly (240 s), the Study's
// lamp sways gently. Lighting and shadow projection both read the
// SAME live position every frame, so they can never disagree.
float liveLightPos[3] = {5.0f, 10.0f, 5.0f};


void ComputeLiveScene(LiveScene& L) {
    const SceneDef& sc = SCENES[settings.scene];
    for (int i = 0; i < 3; i++) {
        L.lightPos[i] = sc.lightPos[i];
        L.lightCol[i] = sc.lightCol[i];
        L.amb[i] = sc.amb[i];
        L.bg[i] = sc.bg[i];
        L.fogCol[i] = sc.fogCol[i];
    }
    float t = SceneAnimSeconds(); // v1.66: the scene-animation clock (frozen at phase 0 in benchmark mode)
    if (sc.kind == 1) { // The Study: a hanging lamp's gentle sway
        L.lightPos[0] += 0.45f * sinf(t * 0.34f); // v1.34.1: the sway slowed ~2.6x (period 7s -> ~18s) - at game speed the moving shadows read as a distraction; the swing itself stays
        L.lightPos[2] += 0.30f * sinf(t * 0.34f + 1.3f);
    } else if (sc.kind == 2) { // The Garden: the sun stays fixed at the scene's angle. A moving sun made every projected shadow sweep and shimmer (hard stencil edges, no filtering); a fixed sun keeps the shadows rock steady.
    } else if (sc.kind == 3) { // Midnight: the moon's slow circle
        float a = t * 0.02618f; // 2pi / 240 s
        L.lightPos[0] = 9.0f * sinf(a);
        L.lightPos[1] = 9.5f;
        L.lightPos[2] = -6.0f * cosf(a);
    }
    liveLightPos[0] = L.lightPos[0];
    liveLightPos[1] = L.lightPos[1];
    liveLightPos[2] = L.lightPos[2];
}

// -------------------- projected shadows (v1.9) --------------------
// Shadows = High: every piece's real silhouette is projected from
// the scene's light onto the board plane into the stencil buffer,
// then the marked area is darkened exactly once - true shapes that
// lean away from the light and stretch as a piece hops, with no
// double-dark overlaps. Low keeps the classic blob shadows.
void BuildShadowMatrix(float m[16], float lx, float ly, float lz) {
    float L[4] = {lx, ly, lz, 1.0f};       // positional light
    float P[4] = {0.0f, 1.0f, 0.0f, 0.0f}; // plane y = 0
    float dot = ly;                        // P . L
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++)
            m[j * 4 + i] = (i == j ? dot : 0.0f) - L[i] * P[j];
}

// the same projection onto an arbitrary horizontal plane (v1.24:
// the furniture shadows land on the Study floor, y = planeY)
void BuildShadowMatrixY(float m[16], float lx, float ly, float lz, float planeY) {
    float L[4] = {lx, ly, lz, 1.0f};
    float P[4] = {0.0f, 1.0f, 0.0f, -planeY};
    float dot = ly - planeY;               // P . L
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 4; i++)
            m[j * 4 + i] = (i == j ? dot : 0.0f) - L[i] * P[j];
}

void CastOneShadow(const float m[16], int code, float wx, float wz, float scale, float yOff) {
    glPushMatrix();
        glMultMatrixf(m);
        glTranslatef(wx, 0, wz);
        glTranslatef(0, yOff, 0);
        glScalef(scale, scale, scale);
        // lean caster (v1.12.1): a shadow needs only the silhouette -
        // use the low-poly list when it exists (~13x cheaper than the
        // full-detail one) and skip material/texture state entirely
        int t = abs(code);
        GLuint lst = pieceListsLo[t] != 0 ? pieceListsLo[t] : ActivePieceList(t);
        if (lst != 0) {
            glRotatef(MODEL_ROT[t] + (code > 0 ? 180.0f : 0.0f), 0, 1, 0);
            glCallList(lst);
        } else {
            DrawShapeOnly(code); // lathe fallback has no list to call
        }
    glPopMatrix();
}

// v1.61 (audit): the capture flight's pose - the eased position, scale
// and height of the captured piece between its square and its tray
// slot. One implementation shared by the visible pass and the stencil
// casters: the shadow now follows the same path as the piece itself,
// where the casters previously held the shadow at the capture square
// for part of the flight and then jumped it to the tray.
static void CapFlightPose(float& x, float& z, float& scale, float& y) {
    float ft = capFlight.t > 1.0f ? 1.0f : capFlight.t;
    float fe = ft < 0.18f ? 0.0f : (ft - 0.18f) / 0.82f;
    fe = fe * fe * (3.0f - 2.0f * fe);
    y = sinf(fe * 3.14159f) * 0.85f;
    scale = 1.0f - 0.4f * fe;
    x = capFlight.sx + (capFlight.tx - capFlight.sx) * fe;
    z = capFlight.sz + (capFlight.tz - capFlight.sz) * fe;
}

void DrawShadowCasters(const float m[16], bool includeTrays) {
    for (int sq = 0; sq < 64; sq++) {
        if (state.b[sq] == 0) continue;
        if (anim.active && sq == anim.to) continue;
        if (anim.active && anim.castle && sq == anim.rookTo) continue;
        CastOneShadow(m, state.b[sq], sq % 8 - 4 + 0.5f, sq / 8 - 4 + 0.5f, 1.0f, 0.0f);
    }
    if (anim.active) {
        float t = anim.t > 1.0f ? 1.0f : anim.t;
        float e = t * t * (3.0f - 2.0f * t);
        float fx = anim.from % 8 - 4 + 0.5f, fz = anim.from / 8 - 4 + 0.5f;
        float tx = anim.to % 8 - 4 + 0.5f, tz = anim.to / 8 - 4 + 0.5f;
        float y = sin(3.14159f * t) * anim.hop;
        CastOneShadow(m, anim.code, fx + (tx - fx) * e, fz + (tz - fz) * e, 1.0f, y);
        if (anim.castle) {
            float rfx = anim.rookFrom % 8 - 4 + 0.5f, rz = anim.rookFrom / 8 - 4 + 0.5f;
            float rtx = anim.rookTo % 8 - 4 + 0.5f;
            CastOneShadow(m, anim.rookCode, rfx + (rtx - rfx) * e, rz, 1.0f, sin(3.14159f * t) * 0.15f);
        }
    }
    if (capFlight.active) {   // v1.61 (audit): the captured piece's shadow rides the flight, at the shared pose
        float px, pz, ps, py;
        CapFlightPose(px, pz, ps, py);
        CastOneShadow(m, capFlight.code, px, pz, ps, py);
    }
    if (includeTrays) {   // captured trays - same layout as DrawCapturedTrays
        const int initCount[7] = {0, 8, 2, 2, 2, 1, 1};
        int curW[7] = {0}, curB[7] = {0};
        for (int i = 0; i < 64; i++) {
            int p = state.b[i];
            if (p > 0) curW[p]++; else if (p < 0) curB[-p]++;
        }
        int missW[7], missB[7];
        for (int t = 1; t < 7; t++) { missW[t] = initCount[t] - curW[t]; missB[t] = initCount[t] - curB[t]; }
        // v1.61 (audit): the flying piece leaves the tray for the whole
        // flight - the same condition DrawCapturedTrays uses. The old
        // test keyed on the move animation, which ends before the
        // flight does, so the tray shadow appeared mid-flight.
        if (capFlight.active) {
            if (capFlight.code > 0) { if (missW[capFlight.code] > 0) missW[capFlight.code]--; }
            else { int tc = -capFlight.code; if (missB[tc] > 0) missB[tc]--; }
        }
        int totalB = 0, totalW = 0;
        for (int t = 1; t <= 5; t++) { totalB += missB[t]; totalW += missW[t]; }
        int idx = 0;
        for (int t = QUEEN; t >= PAWN; t--)
            for (int k = 0; k < missB[t]; k++) {
                CastOneShadow(m, -t, 4.85f, (idx - (totalB - 1) / 2.0f) * 0.52f, 0.6f, 0.0f);
                idx++;
            }
        idx = 0;
        for (int t = QUEEN; t >= PAWN; t--)
            for (int k = 0; k < missW[t]; k++) {
                CastOneShadow(m, t, -4.85f, (idx - (totalW - 1) / 2.0f) * 0.52f, 0.6f, 0.0f);
                idx++;
            }
    }
}

// v1.45.1 (S3 review follow-up): THE piece-placement sequence - the static
// pieces, the moving piece, the castling rook, the capture flight and the
// captured trays, exactly as they appear on screen. It exists exactly once:
// OnDisplay calls it to draw the pieces, and the Rich shadow-map casters call
// it to draw them into the map. The design's shared-transform requirement
// (section 5.2) is structural, not a convention - a future change to easing,
// hop or flight height cannot update one pass and forget the other.
void DrawVisiblePieceSet() {
for (int sq = 0; sq < 64; sq++) {
    if (state.b[sq] == 0) continue;
    if (anim.active && sq == anim.to) continue;
    if (anim.active && anim.castle && sq == anim.rookTo) continue;
    DrawPieceAt(state.b[sq], sq / 8, sq % 8);
}
if (anim.active) {
    float t = anim.t > 1.0f ? 1.0f : anim.t;
    float e = t * t * (3.0f - 2.0f * t);
    float fx = anim.from % 8 - 4 + 0.5f, fz = anim.from / 8 - 4 + 0.5f;
    float tx = anim.to % 8 - 4 + 0.5f, tz = anim.to / 8 - 4 + 0.5f;
    float y = sin(3.14159f * t) * anim.hop;
    DrawPieceWorld(anim.code, fx + (tx - fx) * e, fz + (tz - fz) * e, 1.0f, y);
    if (anim.castle) {
        float rfx = anim.rookFrom % 8 - 4 + 0.5f, rz = anim.rookFrom / 8 - 4 + 0.5f;
        float rtx = anim.rookTo % 8 - 4 + 0.5f;
        DrawPieceWorld(anim.rookCode, rfx + (rtx - rfx) * e, rz, 1.0f, sin(3.14159f * t) * 0.15f);
    }
}

if (capFlight.active) {
    float px, pz, ps, py;
    CapFlightPose(px, pz, ps, py); // v1.61: shared with the stencil casters
    DrawPieceWorld(capFlight.code, px, pz, ps, py);
}

DrawCapturedTrays();
}

void DrawProjectedShadows() {
    float m[16];
    BuildShadowMatrix(m, liveLightPos[0], liveLightPos[1], liveLightPos[2]);

    glPushAttrib(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_ENABLE_BIT | GL_STENCIL_BUFFER_BIT);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST); // the stencil only needs the 2D footprint - depth would punch holes in it
    glDisable(GL_LIGHTING);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, 1, 0xff);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    DrawShadowCasters(m, true);

    bool soft = (settings.quality == 2);
    if (soft) { // a second, jittered projection feathers the edge (marked 2)
        float lx = liveLightPos[0], ly = liveLightPos[1], lz = liveLightPos[2];
        float gl2 = sqrtf(lx * lx + lz * lz);
        if (gl2 < 0.001f) gl2 = 1.0f;
        float m2[16];
        BuildShadowMatrix(m2, lx - lz / gl2 * 0.6f, ly, lz + lx / gl2 * 0.6f);
        glStencilFunc(GL_NOTEQUAL, 1, 0xff);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        DrawShadowCasters(m2, false);
    }

    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_DEPTH_TEST); // the darkening must respect what stands in front of the board - with depth off it bled through the temple columns (and any furniture) as piece-shaped marks
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    float shY = (settings.quality == 2) ? 0.016f : 0.004f; // ride on top of the bevelled tiles
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glStencilFunc(GL_EQUAL, 1, 0xff);
    ShaderFlat();
    glColor4f(0.0f, 0.0f, 0.0f, 0.34f);
    glBegin(GL_QUADS);
        glNormal3f(0, 1, 0);
        glVertex3f(-5.3f, shY, -4.6f); glVertex3f(-5.3f, shY, 4.6f);
        glVertex3f(5.3f, shY, 4.6f); glVertex3f(5.3f, shY, -4.6f);
    glEnd();
    if (soft) {
        glStencilFunc(GL_EQUAL, 2, 0xff);
        glColor4f(0.0f, 0.0f, 0.0f, 0.17f);
        glBegin(GL_QUADS);
            glNormal3f(0, 1, 0);
            glVertex3f(-5.3f, shY, -4.6f); glVertex3f(-5.3f, shY, 4.6f);
            glVertex3f(5.3f, shY, 4.6f); glVertex3f(5.3f, shY, -4.6f);
        glEnd();
    }
    ShaderLit();
    glPopAttrib();
}

