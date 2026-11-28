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

float WoodHash(float x, float y) {
    float v = sinf(x * 12.9898f + y * 78.233f) * 43758.5453f;
    return v - floorf(v);
}

void MakeWoodTexture(GLuint& tex, float baseR, float baseG, float baseB, float darkR, float darkG, float darkB) {
    const int S = 256;
    static unsigned char img[256 * 256 * 3];
    for (int y = 0; y < S; y++) {
        for (int x = 0; x < S; x++) {
            float u = x / (float)S, v = y / (float)S;
            float warp = 0.5f * WoodHash(u * 6, v * 6) + 0.25f * WoodHash(u * 24, v * 24);
            float rings = sinf(6.28318f * (u * 14.0f + warp * 1.2f + 0.3f * sinf(v * 18.8496f)));
            float g = powf(0.5f + 0.5f * rings, 1.6f);
            float fine = 0.92f + 0.08f * WoodHash(u * 90, v * 90);
            int idx = (y * S + x) * 3;
            img[idx + 0] = (unsigned char)(255 * (darkR + (baseR - darkR) * g) * fine);
            img[idx + 1] = (unsigned char)(255 * (darkG + (baseG - darkG) * g) * fine);
            img[idx + 2] = (unsigned char)(255 * (darkB + (baseB - darkB) * g) * fine);
        }
    }
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, S, S, 0, GL_RGB, GL_UNSIGNED_BYTE, img);
}

// minimal 24-bit BMP reader (textures ship as .bmp - no decoder needed)
void MakeGrassTexture() {
    const int S = 256;
    static unsigned char img[256 * 256 * 3];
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
    glGenTextures(1, &grassTex);
    glBindTexture(GL_TEXTURE_2D, grassTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, S, S, 0, GL_RGB, GL_UNSIGNED_BYTE, img);
}

GLuint LoadBmpTexture(const char* path) {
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
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    return tex;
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
    bool grain = (settings.quality >= 1 && grainTex != 0);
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
                    glutSolidCube(1.0);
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
                if (currentLegal[i].from == selectedFrom && currentLegal[i].to == hoverSq) { MarkerQuad(hx, hz, 0.5f, my + 0.001f, 1.0f, 0.95f, 0.85f, 0.10f); break; }
        } else if (state.b[hoverSq] != 0 && (state.b[hoverSq] > 0) == state.wt) {
            for (size_t i = 0; i < currentLegal.size(); i++)
                if (currentLegal[i].from == hoverSq) { MarkerQuad(hx, hz, 0.5f, my + 0.001f, 1.0f, 0.95f, 0.85f, 0.07f); break; }
        }
    }
    if (selectedFrom >= 0 && !gameOver && !anim.active) {
        for (size_t i = 0; i < currentLegal.size(); i++) {
            const Move& m = currentLegal[i];
            if (m.from != selectedFrom) continue;
            float cx = m.to % 8 - 4 + 0.5f, cz = m.to / 8 - 4 + 0.5f;
            bool capture = state.b[m.to] != 0 || m.isEP;
            if (capture) GlowRing(cx, cz, my, 1.0f, 0.72f, 0.32f, 0.85f);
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

