// Staunton - ui.cpp (split from the single-file build in v1.23)
#include "Staunton.h"

// ----------------------------- HUD -----------------------------
void Text(float x, float y, const string& s, void* font, float r, float g, float b) {
    glColor3f(r, g, b);
    glRasterPos2f(x, y);
    for (size_t i = 0; i < s.size(); i++) glutBitmapCharacter(font, s[i]);
}

int TextWidth(const string& s, void* font) {
    int w = 0;
    for (size_t i = 0; i < s.size(); i++) w += glutBitmapWidth(font, s[i]);
    return w;
}

void TextCentered(float cx, float y, const string& s, void* font, float r, float g, float b) {
    Text(cx - TextWidth(s, font) / 2.0f, y, s, font, r, g, b);
}

string ClockText(float seconds) {
    if (seconds < 0) seconds = 0;
    int t = (int)seconds;
    string s = to_string(t / 60) + ":";
    if (t % 60 < 10) s += "0";
    s += to_string(t % 60);
    return s;
}

int PromoX0() { return (winW - (4 * 64 + 3 * 8)) / 2; }

void DrawHUD() {
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0, winW, 0, winH);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);

    void* big = GLUT_BITMAP_HELVETICA_18;
    void* small = GLUT_BITMAP_HELVETICA_12;

    // v1.17 HUD (Chess Ultra arrangement): two slim plates in the top
    // corners carry name + clock; the game record lives in one side
    // plate; a single status line speaks only when there is news.
    // The board is the interface.
    int eval = EvalBoard(state);

    auto plateRect = [&](float x0, float y0, float x1, float y1, bool active) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0.05f, 0.06f, 0.05f, 0.72f);
        glBegin(GL_QUADS);
            glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
        glDisable(GL_BLEND);
        if (active) glColor3f(1.0f, 0.78f, 0.30f); else glColor3f(0.45f, 0.45f, 0.45f);
        glBegin(GL_LINE_LOOP);
            glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
    };
    auto sideName = [&](bool whiteSide) -> string {
        if (aiEnabled) {
            if (whiteSide == aiPlaysWhite) {
                const char* l = (aiLevel == 0) ? "Easy" : (aiLevel == 1) ? "Medium" : "Hard";
                return string("COMPUTER - ") + l;
            }
            return "YOU";
        }
        return whiteSide ? "WHITE" : "BLACK";
    };
    auto clockPlate = [&](bool leftSide, bool whiteSide) {
        string name = sideName(whiteSide);
        string clk = clocksOn ? ClockText(whiteSide ? state.wc : state.bc) : string("--:--");
        float nw = (float)TextWidth(name, small), cw2 = (float)TextWidth(clk, big);
        float pw = nw + cw2 + 46; if (pw < 176) pw = 176;
        float x0 = leftSide ? 10 : winW - 10 - pw;
        float y1 = winH - 12, y0 = y1 - 38;
        bool active = (state.wt == whiteSide) && !gameOver;
        plateRect(x0, y0, x0 + pw, y1, active);
        double secs = whiteSide ? state.wc : state.bc;
        bool low = clocksOn && secs < 30.0 && !gameOver;
        float r = low ? 1.0f : (active ? 0.98f : 0.72f);
        float g = low ? 0.35f : (active ? 0.95f : 0.72f);
        float b = low ? 0.30f : (active ? 0.88f : 0.72f);
        Text(x0 + 14, y0 + 15, name, small, 0.82f, 0.82f, 0.78f);
        Text(x0 + pw - 14 - cw2, y0 + 11, clk, big, r, g, b);
    };
    clockPlate(true, true);
    clockPlate(false, false);

    if (promoPending) { // dark backdrop behind the promotion picker pieces
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0.10f, 0.12f, 0.10f, 0.88f);
        float x0 = PromoX0() - 12, x1 = PromoX0() + 292;
        float y0 = winH - 124, y1 = winH - 36;
        glBegin(GL_QUADS);
            glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
        glDisable(GL_BLEND);
    }
    // one status line, bottom centre, only when there is something to
    // say — a bare "White to move" stays silent (v1.17)
    {
        string line;
        if (promoPending) line = "Choose your promotion piece";
        else if (!hintText.empty() && glutGet(GLUT_ELAPSED_TIME) < hintUntilMs) line = hintText;
        else if (!gameOver && statusText != "White to move" && statusText != "Black to move") line = statusText;
        if (!line.empty()) {
            float tw = (float)TextWidth(line, big);
            plateRect(winW / 2.0f - tw / 2 - 16, 26, winW / 2.0f + tw / 2 + 16, 58, false);
            TextCentered(winW / 2.0f, 37, line, big, 0.95f, 0.93f, 0.88f);
        }
    }

    // one side plate on the right edge carries the record of the game —
    // eval, material, clock/theme, and the last moves — as a single
    // designed object instead of loose chips in the corners (v1.17).
    // Tab collapses it to the minimal lines (eval + material) and back;
    // expanded, the plate is only as tall as its rows (v1.17.1)
    {
        const int initCount[7] = {0, 8, 2, 2, 2, 1, 1};
        const int val[7] = {0, 100, 320, 330, 500, 900, 0};
        int curW[7] = {0}, curB[7] = {0};
        for (int i = 0; i < 64; i++) {
            int p = state.b[i];
            if (p > 0) curW[p]++; else if (p < 0) curB[-p]++;
        }
        int matDiff = 0;
        for (int t = PAWN; t <= QUEEN; t++)
            matDiff += ((initCount[t] - curB[t]) - (initCount[t] - curW[t])) * val[t];
        char eb[40];
        snprintf(eb, sizeof(eb), "Eval  %+.1f", eval / 100.0);
        string matLine;
        if (matDiff != 0) {
            char mb[48];
            snprintf(mb, sizeof(mb), "Material  %s %+.1f", matDiff > 0 ? "White" : "Black", matDiff / 100.0);
            matLine = mb;
        }
        float px1 = winW - 10, px0 = px1 - 236;
        float py1 = winH - 62;
        float tx = px0 + 14;
        if (!settings.panel) { // collapsed: the minimal lines only
            float ph = matLine.empty() ? 34 : 52;
            plateRect(px0, py1 - ph, px1, py1, false);
            Text(tx, py1 - 22, eb, small, 0.88f, 0.88f, 0.84f);
            Text(px1 - 14 - TextWidth("Tab", small), py1 - 22, "Tab", small, 0.55f, 0.57f, 0.52f);
            if (!matLine.empty()) Text(tx, py1 - 40, matLine, small, 0.78f, 0.78f, 0.74f);
        } else { // expanded: full record, height fitted to the rows
            vector<string> rows;
            rows.push_back(eb);
            if (!matLine.empty()) rows.push_back(matLine);
            rows.push_back(string("Clock  ") + TC_LIST[activeTc].name + "    Theme  " + THEMES[themeIndex].name);
            size_t total = moveLog.size();
            size_t full = (total + 1) / 2;
            size_t firstFull = full > 8 ? full - 8 : 0; // the last 8 full moves
            int moveRows = 0;
            for (size_t f = firstFull; f * 2 < total; f++) {
                string row = to_string(f + 1) + ".  " + moveLog[f * 2];
                if (f * 2 + 1 < total) row += "    " + moveLog[f * 2 + 1];
                rows.push_back(row);
                moveRows++;
            }
            float ph = 16 + (float)rows.size() * 18 + (moveRows > 0 ? 8 : 0) + 20;
            float py0 = py1 - ph; if (py0 < 8) py0 = 8;
            plateRect(px0, py0, px1, py1, false);
            float ty = py1 - 24;
            for (size_t i = 0; i < rows.size(); i++) {
                bool dim = rows[i].rfind("Clock", 0) == 0 || rows[i].rfind("Material", 0) == 0;
                if (dim) Text(tx, ty, rows[i], small, 0.78f, 0.78f, 0.74f);
                else Text(tx, ty, rows[i], small, 0.88f, 0.88f, 0.84f);
                ty -= 18;
                if (rows[i].rfind("Clock", 0) == 0) ty -= 8; // gap before the moves
            }
            Text(tx, py0 + 8, "Tab - collapse", small, 0.55f, 0.57f, 0.52f);
        }
    }

    if (settings.perf && !reviewing) {
        char pb[192];
        static const char* renderer = (const char*)glGetString(GL_RENDERER); // v1.42.2: name the GPU the game actually got, so a wrong-card launch is visible at a glance
        if (aiThinkMs >= 0) snprintf(pb, sizeof(pb), "FPS %.0f - worst frame %d ms - AI think %.2f s - %s", perfFps, perfWorstShown, aiThinkMs / 1000.0f, renderer ? renderer : "?");
        else snprintf(pb, sizeof(pb), "FPS %.0f - worst frame %d ms - %s", perfFps, perfWorstShown, renderer ? renderer : "?");
        int tw = (int)glutBitmapLength(small, (const unsigned char*)pb);
        Text(winW - tw - 12, 46, pb, small, 0.35f, 0.85f, 0.45f);
    }
    if (gameOver && !reviewing) {
        string title, sub;
        GameOverParts(title, sub);
        float x0 = winW / 2.0f - 230, x1 = winW / 2.0f + 230;
        float y0 = winH / 2.0f - 64, y1 = winH / 2.0f + 64;
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glColor4f(0.08f, 0.10f, 0.08f, 0.90f);
        glBegin(GL_QUADS);
            glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
        glEnd();
        glDisable(GL_BLEND);
        TextCentered(winW / 2.0f, winH / 2.0f + 24, title, big, 0.98f, 0.95f, 0.85f);
        TextCentered(winW / 2.0f, winH / 2.0f - 4, sub, small, 0.85f, 0.85f, 0.80f);
        TextCentered(winW / 2.0f, winH / 2.0f - 34, "N: new game   -   arrows: review   -   P: save PGN", small, 0.65f, 0.70f, 0.65f);
    }

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
}

void DrawPromoPicker() {
    if (!promoPending) return;
    int codes[4] = {QUEEN, ROOK, BISHOP, KNIGHT};
    glEnable(GL_SCISSOR_TEST);
    for (int i = 0; i < 4; i++) {
        int vx = PromoX0() + i * 72;
        int vy = winH - 112;
        glViewport(vx, vy, 64, 64);
        glScissor(vx, vy, 64, 64);
        glClear(GL_DEPTH_BUFFER_BIT);
        glMatrixMode(GL_PROJECTION);
        glLoadIdentity();
        gluPerspective(38.0, 1.0, 0.1, 20.0);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        gluLookAt(0.0, 0.80, 2.05, 0.0, 0.38, 0.0, 0.0, 1.0, 0.0);
        float lightPos[4] = {5.0f, 10.0f, 5.0f, 1.0f};
        glLightfv(GL_LIGHT0, GL_POSITION, lightPos);
        float amb[4] = {0.25f, 0.25f, 0.25f, 1.0f};
        glLightfv(GL_LIGHT0, GL_AMBIENT, amb);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_LIGHTING);
        glPushMatrix();
            glRotatef(promoSpin + i * 15.0f, 0, 1, 0);
            DrawShapeOnly(state.wt ? codes[i] : -codes[i]);
        glPopMatrix();
    }
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, winW, winH);
    glDisable(GL_TEXTURE_2D);
}

// ----------------------------- v1.6: menu, controls, pause -----------------------------
const int MENU_ROWS = 12;
const int PAUSE_ROWS = 7;

bool MenuRowIsSetting(int i) { return i >= 3 && i <= 7; }

string MenuRowLabel(int i) {
    switch (i) {
        case 0: return "Play vs AI";
        case 1: return "Two Players";
        case 2: return "Load PGN";
        case 3: return string("Difficulty: ") + (aiLevel == 0 ? "Easy" : aiLevel == 1 ? "Medium" : "Hard");
        case 4: return string("Play as: ") + (playAsBlack ? "Black" : "White");
        case 5: return string("Time control: ") + TC_LIST[tcIndex].name;
        case 6: return string("Theme: ") + THEMES[themeIndex].name;
        case 7: return string("Scene: ") + SCENES[settings.scene].name;
        case 8: return "Settings";
        case 9: return "Graphics";
        case 10: return "Controls";
        case 11: return "Quit";
    }
    return "";
}

void MenuAdjust(int dir) {
    arrowPopRow = menuSel; arrowPopDir = dir; arrowPopStartMs = glutGet(GLUT_ELAPSED_TIME);
    switch (menuSel) {
        case 3: aiLevel = (aiLevel + dir + 3) % 3; break;
        case 4: playAsBlack = !playAsBlack; break;
        case 5: tcIndex = (tcIndex + dir + 6) % 6; break;
        case 6: themeIndex = (themeIndex + dir + 4) % 4; break;
        case 7: settings.scene = (settings.scene + dir + SCENE_COUNT) % SCENE_COUNT; SaveSettings(); break;
    }
    glutPostRedisplay();
}

void StartGame(bool vsAI) {
    aiEnabled = vsAI;
    if (vsAI) aiPlaysWhite = playAsBlack;
    paused = false;
    menuStatus.clear();
    Restart();
    ui = UI_GAME;
    glutPostRedisplay();
}

void MenuActivate() {
    switch (menuSel) {
        case 0: StartGame(true); break;
        case 1: StartGame(false); break;
        case 2:
            aiEnabled = false;
            if (LoadPGN()) { paused = false; menuStatus.clear(); ui = UI_GAME; }
            else menuStatus = "game.pgn not found next to the game";
            break;
        case 3: case 4: case 5: case 6: case 7: MenuAdjust(1); break;
        case 8: settingsReturn = 0; settingsSel = 0; ui = UI_SETTINGS; break;
        case 9: graphicsReturn = 0; graphicsSel = 0; ui = UI_GRAPHICS; break;
        case 10: controlsReturn = 0; ui = UI_CONTROLS; break;
        case 11: AIThinkShutdown(); exit(0); break;
    }
    glutPostRedisplay();
}

string PauseRowLabel(int i) {
    const char* L[PAUSE_ROWS] = {"Resume", "Settings", "Graphics", "Controls", "Restart game", "Main menu", "Quit"};
    return L[i];
}

void PauseActivate() {
    switch (pauseSel) {
        case 0: paused = false; break;
        case 1: settingsReturn = 1; settingsSel = 0; ui = UI_SETTINGS; break;
        case 2: graphicsReturn = 1; graphicsSel = 0; ui = UI_GRAPHICS; break;
        case 3: controlsReturn = 1; ui = UI_CONTROLS; break;
        case 4: Restart(); paused = false; break;
        case 5: paused = false; ui = UI_MENU; break;
        case 6: AIThinkShutdown(); exit(0); break;
    }
    glutPostRedisplay();
}

const int SETTINGS_ROWS = 6;

string SettingsRowLabel(int i) {
    char buf[64];
    switch (i) {
        case 0: snprintf(buf, sizeof(buf), "Music volume: %d%%", settings.musicVol); return buf;
        case 1: snprintf(buf, sizeof(buf), "Effects volume: %d%%", settings.sfxVol); return buf;
        case 2: return string("Camera speed: ") + (settings.camSpeed == 0 ? "Slow" : settings.camSpeed == 1 ? "Normal" : "Fast");
        case 3: return string("Scene: ") + SCENES[settings.scene].name;
        case 4: return string("Board theme: ") + THEMES[themeIndex].name;
        case 5: return "Back";
    }
    return "";
}

void SettingsAdjust(int dir) {
    arrowPopRow = settingsSel; arrowPopDir = dir; arrowPopStartMs = glutGet(GLUT_ELAPSED_TIME);
    switch (settingsSel) {
        case 0: settings.musicVol = max(0, min(100, settings.musicVol + dir * 5)); MusicApplyVolume(); break;
        case 1: settings.sfxVol = max(0, min(100, settings.sfxVol + dir * 5)); break;
        case 2: settings.camSpeed = (settings.camSpeed + dir + 3) % 3; break;
        case 3: settings.scene = (settings.scene + dir + SCENE_COUNT) % SCENE_COUNT; break;
        case 4: themeIndex = (themeIndex + dir + 4) % 4; break;
    }
    SaveSettings();
    glutPostRedisplay();
}

void SettingsBack() {
    ui = (settingsReturn == 1) ? UI_GAME : UI_MENU;
    glutPostRedisplay();
}

// ----------------------------- graphics tab (v1.11) -----------------------------
const int GRAPHICS_ROWS = 11;

// The preset architecture (v1.33): a preset is just a named bundle of
// the four tier options under it. The label is computed live - the
// moment any option diverges from every bundle, the preset reads
// Custom. {shadows, sceneshadow, detail, mapsize index}
static const int PRESET_VALS[3][4] = { {1, 0, 0, 0}, {2, 1, 1, 1}, {2, 1, 2, 2} };
static const int PRESET_MAPSIZE[3] = {512, 1024, 2048};

static int MapSizeIdx() { return settings.mapsize <= 512 ? 0 : settings.mapsize <= 1024 ? 1 : 2; }

static int CurrentPreset() { // 0 Low, 1 Medium, 2 High, -1 Custom
    int cur[4] = {settings.shadows, settings.sceneshadow, settings.quality, MapSizeIdx()};
    for (int p = 0; p < 3; p++) {
        bool match = true;
        for (int k = 0; k < 4; k++) if (cur[k] != PRESET_VALS[p][k]) match = false;
        if (match) return p;
    }
    return -1;
}

static void ApplyPreset(int p) {
    settings.shadows = PRESET_VALS[p][0];
    settings.sceneshadow = PRESET_VALS[p][1];
    settings.quality = PRESET_VALS[p][2];
    settings.mapsize = PRESET_MAPSIZE[PRESET_VALS[p][3]];
}

string GraphicsRowLabel(int i) {
    switch (i) {
        case 0: { int p = CurrentPreset(); return string("Preset: ") + (p == 0 ? "Low" : p == 1 ? "Medium" : p == 2 ? "High" : "Custom"); }
        case 1: return string("Piece shadows: ") + (settings.shadows == 0 ? "Off" : settings.shadows == 1 ? "Blob" : "Projected");
        case 2: return string("Scene shadows: ") + (settings.sceneshadow ? "On" : "Off");
        case 3: return string("Scene detail: ") + (settings.quality == 0 ? "Low" : settings.quality == 1 ? "Medium" : "High");
        case 4: return string("Shadow map: ") + to_string(settings.mapsize);
        case 5: return string("Piece animation: ") + (settings.anim ? "On" : "Off");
        case 6: return string("Performance overlay: ") + (settings.perf ? "On" : "Off");
        case 7: return string("Fullscreen: ") + (fullscreenOn ? "On" : "Off");
        case 8: return string("Cinematic camera: ") + (settings.cine ? "On" : "Off");
        case 9: return string("Renderer: ") + (settings.rich ? (RichReady() ? "Rich (Beta)" : "Rich (unavailable - Classic)") : "Classic"); // v1.41: the label follows the renderer actually in use, not just the setting
        case 10: return "Back";
    }
    return "";
}

void GraphicsBack() {
    ui = (graphicsReturn == 1) ? UI_GAME : UI_MENU;
    glutPostRedisplay();
}

void GraphicsAdjust(int dir) {
    arrowPopRow = graphicsSel; arrowPopDir = dir; arrowPopStartMs = glutGet(GLUT_ELAPSED_TIME);
    switch (graphicsSel) {
        case 0: { int p = CurrentPreset(); int np = (p < 0) ? (dir > 0 ? 0 : 2) : (p + dir + 3) % 3; ApplyPreset(np); break; }
        case 1: settings.shadows = (settings.shadows + dir + 3) % 3; break;
        case 2: if (dir != 0) settings.sceneshadow = settings.sceneshadow ? 0 : 1; break;
        case 3: settings.quality = (settings.quality + dir + 3) % 3; break;
        case 4: settings.mapsize = PRESET_MAPSIZE[(MapSizeIdx() + dir + 3) % 3]; break;
        case 5: if (dir != 0) settings.anim = !settings.anim; break;
        case 6: if (dir != 0) settings.perf = !settings.perf; break;
        case 7: if (dir != 0) ToggleFullscreen(); break;
        case 8: if (dir != 0) { settings.cine = !settings.cine; ApplyCinematic(); } break;
        case 9: if (dir != 0) settings.rich = !settings.rich; break;
    }
    SaveSettings();
    EnsureTiersForSettings();
    glutPostRedisplay();
}

void GraphicsActivate() {
    if (graphicsSel == GRAPHICS_ROWS - 1) GraphicsBack();
    else GraphicsAdjust(1);
}

void SettingsActivate() {
    if (settingsSel == SETTINGS_ROWS - 1) SettingsBack();
    else SettingsAdjust(1);
}

float SettingsTopY() { return winH * 0.62f; }
float MenuTopY() { return winH * 0.56f; }
float PauseTopY() { return winH / 2.0f + 55; }

bool RowAt(int mx, int my, float topY, int rows, int& row) {
    int hy = winH - my;
    for (int i = 0; i < rows; i++) {
        float y = topY - i * 34;
        if (hy >= y - 9 && hy <= y + 24 && mx >= winW / 2 - 190 && mx <= winW / 2 + 190) { row = i; return true; }
    }
    return false;
}

void BeginOverlay() {
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    gluOrtho2D(0, winW, 0, winH);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glDisable(GL_LIGHTING);
    glDisable(GL_DEPTH_TEST);
}

void EndOverlay() {
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_LIGHTING);
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();
}

void Veil(float a) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.04f, 0.05f, 0.04f, a);
    glBegin(GL_QUADS);
        glVertex2f(0, 0); glVertex2f((float)winW, 0); glVertex2f((float)winW, (float)winH); glVertex2f(0, (float)winH);
    glEnd();
    glDisable(GL_BLEND);
}

void RowBar(float cx, float baselineY) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.72f, 0.55f, 0.25f, 0.38f);
    glBegin(GL_QUADS);
        glVertex2f(cx - 185, baselineY - 8); glVertex2f(cx + 185, baselineY - 8);
        glVertex2f(cx + 185, baselineY + 23); glVertex2f(cx - 185, baselineY + 23);
    glEnd();
    glDisable(GL_BLEND);
}

void StrokeTextCentered(float cx, float y, const char* s, float scale, float r, float g, float b, float width) {
    float w = 0;
    for (const char* p = s; *p; p++) w += (float)glutStrokeWidth(GLUT_STROKE_ROMAN, *p);
    w *= scale;
    glColor3f(r, g, b);
    glLineWidth(width);
    glPushMatrix();
    glTranslatef(cx - w / 2, y, 0);
    glScalef(scale, scale, 1);
    for (const char* p = s; *p; p++) glutStrokeCharacter(GLUT_STROKE_ROMAN, *p);
    glPopMatrix();
    glLineWidth(1);
}

void SettingArrowCentres(float cx, const string& label, void* font, float& leftCx, float& rightCx) {
    float wLabel = (float)TextWidth(label, font);
    float wL = (float)TextWidth("<", font), wR = (float)TextWidth(">", font);
    float gap = (float)TextWidth("  ", font);
    float x0 = cx - (wL + gap + wLabel + gap + wR) / 2;
    leftCx = x0 + wL / 2;
    rightCx = x0 + wL + gap + wLabel + gap + wR / 2;
}

// A setting row: the label centred, the < > arrows drawn separately
// so they can move - on the selected row they breathe gently, and
// the pressed arrow pops in its direction (v1.7.2).
void DrawSettingRow(float cx, float y, const string& label, bool selected, int rowIdx, void* font) {
    float leftCx, rightCx;
    SettingArrowCentres(cx, label, font, leftCx, rightCx);
    float wL = (float)TextWidth("<", font);
    int now = glutGet(GLUT_ELAPSED_TIME);
    float nudge = 0, popL = 0, popR = 0;
    if (selected) {
        nudge = sinf(now * 0.006f) * 1.6f;
        if (rowIdx == arrowPopRow && now - arrowPopStartMs < 220) {
            float k = 1.0f - (now - arrowPopStartMs) / 220.0f;
            if (arrowPopDir < 0) popL = -5.0f * k;
            else if (arrowPopDir > 0) popR = 5.0f * k;
        }
        RowBar(cx, y);
    }
    float tr = selected ? 1.0f : 0.72f, tg = selected ? 0.98f : 0.74f, tb = selected ? 0.92f : 0.70f;
    float ar = selected ? 0.92f : 0.72f, ag = selected ? 0.74f : 0.74f, ab = selected ? 0.42f : 0.70f;
    Text(leftCx - wL / 2 - nudge + popL, y, "<", font, ar, ag, ab);
    TextCentered(cx, y, label, font, tr, tg, tb);
    Text(rightCx - wL / 2 + nudge + popR, y, ">", font, ar, ag, ab);
}

void DrawMenu() {
    void* big = GLUT_BITMAP_HELVETICA_18;
    void* small = GLUT_BITMAP_HELVETICA_12;
    BeginOverlay();
    Veil(0.55f);
    StrokeTextCentered(winW / 2.0f, winH * 0.70f, "STAUNTON", 0.55f, 0.98f, 0.95f, 0.85f, 2.5f);
    TextCentered(winW / 2.0f, winH * 0.70f - 30, "a game of chess", small, 0.78f, 0.80f, 0.74f);
    float topY = MenuTopY();
    for (int i = 0; i < MENU_ROWS; i++) {
        float y = topY - i * 34;
        string label = MenuRowLabel(i);
        if (MenuRowIsSetting(i)) {
            DrawSettingRow(winW / 2.0f, y, label, i == menuSel, i, big);
        } else if (i == menuSel) {
            RowBar(winW / 2.0f, y);
            TextCentered(winW / 2.0f, y, label, big, 1.0f, 0.98f, 0.92f);
        } else {
            TextCentered(winW / 2.0f, y, label, big, 0.72f, 0.74f, 0.70f);
        }
    }
    if (!menuStatus.empty())
        TextCentered(winW / 2.0f, topY - MENU_ROWS * 34 - 12, menuStatus, small, 0.95f, 0.55f, 0.45f);
    TextCentered(winW / 2.0f, 28, "Arrows + Enter, or the mouse  -  M: music on/off", small, 0.55f, 0.57f, 0.53f);
    TextCentered(winW / 2.0f, 10, "Staunton v1.48.2", small, 0.40f, 0.42f, 0.38f);
    EndOverlay();
}

void DrawControls() {
    void* small = GLUT_BITMAP_HELVETICA_12;
    struct Row { const char* key; const char* act; };
    const Row left[10] = {
        {"Click", "Select a piece / move it"}, {"Drag", "Orbit the camera"},
        {"Wheel", "Zoom"}, {"Left / Right", "Review the game"},
        {"U", "Undo (in review: back to live)"}, {"F", "Flip the board"},
        {"H", "Hint"}, {"Tab", "Info panel on / off"},
        {"V", "Cinematic camera on / off"}, {"Esc", "Pause / back"}
    };
    const Row right[12] = {
        {"A", "AI on / off"}, {"C", "AI plays the other colour"},
        {"1 / 2 / 3", "Difficulty"}, {"K", "Time control"}, {"T", "Theme"},
        {"D", "Offer a draw"}, {"X", "Resign (press twice)"},
        {"P / L", "Save / load PGN"}, {"M", "Music on / off"}, {"N / R", "New game / restart"},
        {"B", "Scene"}, {"F11", "Fullscreen"}
    };
    BeginOverlay();
    Veil(0.72f);
    StrokeTextCentered(winW / 2.0f, winH * 0.80f, "CONTROLS", 0.30f, 0.98f, 0.95f, 0.85f, 2.0f);
    float y0 = winH * 0.70f;
    for (int c = 0; c < 2; c++) {
        const Row* rows = (c == 0) ? left : right;
        int n = (c == 0) ? 10 : 12;
        float kx = winW / 2.0f + (c == 0 ? -320 : 15);
        for (int i = 0; i < n; i++) {
            float y = y0 - i * 27;
            Text(kx, y, rows[i].key, small, 0.88f, 0.72f, 0.42f);
            Text(kx + 105, y, rows[i].act, small, 0.92f, 0.92f, 0.88f);
        }
    }
    TextCentered(winW / 2.0f, winH * 0.10f, "Esc or click to go back", small, 0.60f, 0.62f, 0.58f);
    EndOverlay();
}

void DrawSettings() {
    void* big = GLUT_BITMAP_HELVETICA_18;
    void* small = GLUT_BITMAP_HELVETICA_12;
    BeginOverlay();
    Veil(0.62f);
    StrokeTextCentered(winW / 2.0f, winH * 0.76f, "SETTINGS", 0.34f, 0.98f, 0.95f, 0.85f, 2.0f);
    float topY = SettingsTopY();
    for (int i = 0; i < SETTINGS_ROWS; i++) {
        float y = topY - i * 34;
        string label = SettingsRowLabel(i);
        if (i < SETTINGS_ROWS - 1) {
            DrawSettingRow(winW / 2.0f, y, label, i == settingsSel, i, big);
        } else if (i == settingsSel) {
            RowBar(winW / 2.0f, y);
            TextCentered(winW / 2.0f, y, label, big, 1.0f, 0.98f, 0.92f);
        } else {
            TextCentered(winW / 2.0f, y, label, big, 0.72f, 0.74f, 0.70f);
        }
    }
    TextCentered(winW / 2.0f, 28, "Left / Right to change a setting - saved automatically", small, 0.55f, 0.57f, 0.53f);
    TextCentered(winW / 2.0f, 10, "Esc to go back", small, 0.40f, 0.42f, 0.38f);
    EndOverlay();
}

void DrawGraphics() {
    void* big = GLUT_BITMAP_HELVETICA_18;
    void* small = GLUT_BITMAP_HELVETICA_12;
    BeginOverlay();
    Veil(0.62f);
    StrokeTextCentered(winW / 2.0f, winH * 0.76f, "GRAPHICS", 0.34f, 0.98f, 0.95f, 0.85f, 2.0f);
    float topY = SettingsTopY();
    for (int i = 0; i < GRAPHICS_ROWS; i++) {
        float y = topY - i * 34;
        string label = GraphicsRowLabel(i);
        if (i < GRAPHICS_ROWS - 1) {
            DrawSettingRow(winW / 2.0f, y, label, i == graphicsSel, i, big);
        } else if (i == graphicsSel) {
            RowBar(winW / 2.0f, y);
            TextCentered(winW / 2.0f, y, label, big, 1.0f, 0.98f, 0.92f);
        } else {
            TextCentered(winW / 2.0f, y, label, big, 0.72f, 0.74f, 0.70f);
        }
    }
    TextCentered(winW / 2.0f, 28, "Left / Right to change a setting - saved automatically", small, 0.55f, 0.57f, 0.53f);
    TextCentered(winW / 2.0f, 10, "Esc to go back", small, 0.40f, 0.42f, 0.38f);
    EndOverlay();
}

void DrawPause() {
    void* big = GLUT_BITMAP_HELVETICA_18;
    BeginOverlay();
    Veil(0.45f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0.08f, 0.10f, 0.08f, 0.88f);
    float x0 = winW / 2.0f - 210, x1 = winW / 2.0f + 210;
    float y0 = winH / 2.0f - 172, y1 = winH / 2.0f + 138;
    glBegin(GL_QUADS);
        glVertex2f(x0, y0); glVertex2f(x1, y0); glVertex2f(x1, y1); glVertex2f(x0, y1);
    glEnd();
    glDisable(GL_BLEND);
    StrokeTextCentered(winW / 2.0f, winH / 2.0f + 92, "PAUSED", 0.30f, 0.98f, 0.95f, 0.85f, 2.0f);
    float topY = PauseTopY();
    for (int i = 0; i < PAUSE_ROWS; i++) {
        float y = topY - i * 34;
        if (i == pauseSel) {
            RowBar(winW / 2.0f, y);
            TextCentered(winW / 2.0f, y, PauseRowLabel(i), big, 1.0f, 0.98f, 0.92f);
        } else {
            TextCentered(winW / 2.0f, y, PauseRowLabel(i), big, 0.72f, 0.74f, 0.70f);
        }
    }
    EndOverlay();
}

// ----------------------------- input -----------------------------
// the board square under a pixel, or -1 (shared by clicks and hover)
int SquareAtPixel(int x, int y) {
    double modelview[16], projection[16];
    int viewport[4];
    glGetDoublev(GL_MODELVIEW_MATRIX, modelview);
    glGetDoublev(GL_PROJECTION_MATRIX, projection);
    glGetIntegerv(GL_VIEWPORT, viewport);
    double winY = viewport[3] - y;
    double x0, y0, z0, x1, y1, z1;
    gluUnProject(x, winY, 0.0, modelview, projection, viewport, &x0, &y0, &z0);
    gluUnProject(x, winY, 1.0, modelview, projection, viewport, &x1, &y1, &z1);
    if (y1 == y0) return -1;
    double t = -y0 / (y1 - y0);
    double hx = x0 + t * (x1 - x0);
    double hz = z0 + t * (z1 - z0);
    int col = (int)floor(hx + 4.0);
    int row = (int)floor(hz + 4.0);
    if (row < 0 || row > 7 || col < 0 || col > 7) return -1;
    return row * 8 + col;
}

void PickSquare(int x, int y) {
    if (ui != UI_GAME || paused) return;
    if (reviewing) return;
    if (gameOver || promoPending || anim.active) return;
    if (aiEnabled && state.wt == aiPlaysWhite) return;
    int sq = SquareAtPixel(x, y);
    if (sq < 0) return;

    if (selectedFrom == -1) {
        if (state.b[sq] != 0 && (state.b[sq] > 0) == state.wt) {
            for (size_t i = 0; i < currentLegal.size(); i++)
                if (currentLegal[i].from == sq) { selectedFrom = sq; break; }
        }
    } else if (sq == selectedFrom) {
        selectedFrom = -1;
    } else {
        bool has = false, isPromo = false;
        Move found = Mk(0, 0);
        for (size_t i = 0; i < currentLegal.size(); i++) {
            if (currentLegal[i].from == selectedFrom && currentLegal[i].to == sq) {
                has = true; found = currentLegal[i];
                if (currentLegal[i].promo != 0) isPromo = true;
                break;
            }
        }
        if (has) {
            if (isPromo) { promoPending = true; promoFrom = selectedFrom; promoTo = sq; }
            else DoMove(found);
        } else if (state.b[sq] != 0 && (state.b[sq] > 0) == state.wt) {
            for (size_t i = 0; i < currentLegal.size(); i++)
                if (currentLegal[i].from == sq) { selectedFrom = sq; break; }
        }
    }
    glutPostRedisplay();
}

void OnMouse(int button, int state_, int x, int y) {
    KickTimer();
    if (button == 3 && state_ == GLUT_DOWN) {
        camDistT -= 1.0f * CamFactor(); if (camDistT < 6.0f) camDistT = 6.0f;
        glutPostRedisplay(); return;
    }
    if (button == 4 && state_ == GLUT_DOWN) {
        camDistT += 1.0f * CamFactor(); if (camDistT > 25.0f) camDistT = 25.0f;
        glutPostRedisplay(); return;
    }
    if (button != GLUT_LEFT_BUTTON) return;
    if (state_ == GLUT_DOWN) {
        leftDown = true; dragging = false;
        pressX = x; pressY = y; lastX = x; lastY = y;
    } else if (state_ == GLUT_UP) {
        if (leftDown && !dragging) {
            if (ui == UI_MENU) {
                int r;
                if (RowAt(x, y, MenuTopY(), MENU_ROWS, r)) {
                    menuSel = r;
                    if (MenuRowIsSetting(r)) {
                        float lc, rc;
                        SettingArrowCentres(winW / 2.0f, MenuRowLabel(r), GLUT_BITMAP_HELVETICA_18, lc, rc);
                        if (fabsf((float)x - lc) <= 26) MenuAdjust(-1);
                        else if (fabsf((float)x - rc) <= 26) MenuAdjust(1);
                    } else MenuActivate();
                }
                leftDown = false; dragging = false;
                return;
            }
            if (ui == UI_CONTROLS) {
                ui = (controlsReturn == 1) ? UI_GAME : UI_MENU;
                glutPostRedisplay();
                leftDown = false; dragging = false;
                return;
            }
            if (ui == UI_SETTINGS) {
                int r;
                if (RowAt(x, y, SettingsTopY(), SETTINGS_ROWS, r)) {
                    settingsSel = r;
                    if (r == SETTINGS_ROWS - 1) SettingsBack();
                    else {
                        float lc, rc;
                        SettingArrowCentres(winW / 2.0f, SettingsRowLabel(r), GLUT_BITMAP_HELVETICA_18, lc, rc);
                        if (fabsf((float)x - lc) <= 26) SettingsAdjust(-1);
                        else if (fabsf((float)x - rc) <= 26) SettingsAdjust(1);
                    }
                }
                leftDown = false; dragging = false;
                return;
            }
            if (ui == UI_GRAPHICS) {
                int r;
                if (RowAt(x, y, SettingsTopY(), GRAPHICS_ROWS, r)) {
                    graphicsSel = r;
                    if (r == GRAPHICS_ROWS - 1) GraphicsBack();
                    else {
                        float lc, rc;
                        SettingArrowCentres(winW / 2.0f, GraphicsRowLabel(r), GLUT_BITMAP_HELVETICA_18, lc, rc);
                        if (fabsf((float)x - lc) <= 26) GraphicsAdjust(-1);
                        else if (fabsf((float)x - rc) <= 26) GraphicsAdjust(1);
                    }
                }
                leftDown = false; dragging = false;
                return;
            }
            if (paused) {
                int r;
                if (RowAt(x, y, PauseTopY(), PAUSE_ROWS, r)) { pauseSel = r; PauseActivate(); }
                leftDown = false; dragging = false;
                return;
            }
            if (promoPending) {
                int codes[4] = {QUEEN, ROOK, BISHOP, KNIGHT};
                for (int i = 0; i < 4; i++) {
                    int bx = PromoX0() + i * 72;
                    if (x >= bx && x < bx + 64 && y >= 48 && y < 112) {
                        for (size_t j = 0; j < currentLegal.size(); j++) {
                            if (currentLegal[j].from == promoFrom && currentLegal[j].to == promoTo
                                && currentLegal[j].promo == codes[i]) {
                                DoMove(currentLegal[j]);
                                break;
                            }
                        }
                        break;
                    }
                }
            } else {
                PickSquare(x, y);
            }
        }
        leftDown = false; dragging = false;
    }
}

void OnPassiveMotion(int x, int y) {
    KickTimer();
    int r;
    if (ui == UI_MENU && RowAt(x, y, MenuTopY(), MENU_ROWS, r)) {
        if (r != menuSel) { menuSel = r; glutPostRedisplay(); }
    } else if (ui == UI_GAME && paused && RowAt(x, y, PauseTopY(), PAUSE_ROWS, r)) {
        if (r != pauseSel) { pauseSel = r; glutPostRedisplay(); }
    } else if (ui == UI_SETTINGS && RowAt(x, y, SettingsTopY(), SETTINGS_ROWS, r)) {
        if (r != settingsSel) { settingsSel = r; glutPostRedisplay(); }
    } else if (ui == UI_GRAPHICS && RowAt(x, y, SettingsTopY(), GRAPHICS_ROWS, r)) {
        if (r != graphicsSel) { graphicsSel = r; glutPostRedisplay(); }
    }
    if (ui == UI_GAME && !paused) {
        int sq = SquareAtPixel(x, y);
        if (sq != hoverSq) { hoverSq = sq; glutPostRedisplay(); }
    }
}

void OnMotion(int x, int y) {
    KickTimer();
    if (!leftDown) return;
    if (!dragging && (abs(x - pressX) > 5 || abs(y - pressY) > 5)) dragging = true;
    if (dragging) {
        camThetaT -= (x - lastX) * 0.4f * CamFactor();
        camPhiT -= (y - lastY) * 0.4f * CamFactor();
        if (camPhiT < 10.0f) camPhiT = 10.0f;
        float phiMax = settings.cine ? 40.0f : 85.0f; // cinematic stays low (v1.18)
        if (camPhiT > phiMax) camPhiT = phiMax;
        glutPostRedisplay();
    }
    lastX = x; lastY = y;
}

void OnKeyboard(unsigned char key, int, int) {
    KickTimer();
    if (ui == UI_CONTROLS) {
        ui = (controlsReturn == 1) ? UI_GAME : UI_MENU;
        glutPostRedisplay();
        return;
    }
    if (ui == UI_MENU) {
        if (key == 13 || key == ' ') MenuActivate();
        else if (tolower(key) == 'm') MusicToggle();
        return;
    }
    if (ui == UI_SETTINGS) {
        if (key == 27) SettingsBack();
        else if (key == 13 || key == ' ') SettingsActivate();
        return;
    }
    if (ui == UI_GRAPHICS) {
        if (key == 27) GraphicsBack();
        else if (key == 13 || key == ' ') GraphicsActivate();
        return;
    }
    if (key == 27) {
        if (!promoPending) { paused = !paused; pauseSel = 0; }
        glutPostRedisplay();
        return;
    }
    if (paused) {
        if (key == 13 || key == ' ') PauseActivate();
        return;
    }
    if (tolower(key) == 'm') { MusicToggle(); return; }
    if (key == '\t') { settings.panel = !settings.panel; SaveSettings(); glutPostRedisplay(); return; }
    if (tolower(key) == 'v') { settings.cine = !settings.cine; ApplyCinematic(); SaveSettings(); glutPostRedisplay(); return; }
    if (promoPending) {
        int promo = 0;
        char k = tolower(key);
        if (k == 'q') promo = QUEEN;
        else if (k == 'r') promo = ROOK;
        else if (k == 'b') promo = BISHOP;
        else if (k == 'n') promo = KNIGHT;
        if (promo != 0) {
            for (size_t i = 0; i < currentLegal.size(); i++) {
                if (currentLegal[i].from == promoFrom && currentLegal[i].to == promoTo
                    && currentLegal[i].promo == promo) {
                    DoMove(currentLegal[i]);
                    break;
                }
            }
        }
        return;
    }
    char k = tolower(key);
    if (k != 'x') resignArmed = false;
    if (reviewing) {
        if (k == 'u') Undo();
        else if (k == 't') { themeIndex = (themeIndex + 1) % 4; glutPostRedisplay(); }
    else if (k == 'b') { settings.scene = (settings.scene + 1) % SCENE_COUNT; SaveSettings(); glutPostRedisplay(); } // v1.41: a duplicated identical branch removed (review finding)
        else if (k == 'f') { camThetaT += 180.0f; glutPostRedisplay(); }
        else if (k == 'n' && gameOver) Restart();
        return;
    }
    if (k == 'u') Undo();
    else if (k == 'x') Resign();
    else if (k == 'd') OfferDraw();
    else if (k == 'n') { if (gameOver) Restart(); }
    else if (k == 'r') Restart();
    else if (k == 'f') { camThetaT += 180.0f; glutPostRedisplay(); }
    else if (k == 'h') ShowHint();
    else if (k == 'a') {
        aiEnabled = !aiEnabled;
        if (aiEnabled && !gameOver && state.wt == aiPlaysWhite) { aiPending = true; aiWait = 0.0f; }
        glutPostRedisplay();
    }
    else if (k == 'c') {
        aiPlaysWhite = !aiPlaysWhite;
        if (aiEnabled && !gameOver && state.wt == aiPlaysWhite) { aiPending = true; aiWait = 0.0f; }
        glutPostRedisplay();
    }
    else if (k == 't') { themeIndex = (themeIndex + 1) % 4; glutPostRedisplay(); }
    else if (k == 'k') {
        tcIndex = (tcIndex + 1) % 6;
        if (!started || gameOver) {
            Restart();
            statusText = string("Time control: ") + TC_LIST[tcIndex].name;
        } else {
            statusText = string("Next game: ") + TC_LIST[tcIndex].name + " - finish this one or press R";
        }
        glutPostRedisplay();
    }
    else if (k == 'p') SavePGN();
    else if (k == 'l') LoadPGN();
    else if (key == '1') { aiLevel = 0; glutPostRedisplay(); }
    else if (key == '2') { aiLevel = 1; glutPostRedisplay(); }
    else if (key == '3') { aiLevel = 2; glutPostRedisplay(); }
}

void OnSpecial(int key, int, int) {
    KickTimer();
    if (key == GLUT_KEY_F11) { ToggleFullscreen(); return; }
    if (ui == UI_MENU) {
        if (key == GLUT_KEY_UP) menuSel = (menuSel + MENU_ROWS - 1) % MENU_ROWS;
        else if (key == GLUT_KEY_DOWN) menuSel = (menuSel + 1) % MENU_ROWS;
        else if (key == GLUT_KEY_LEFT) { if (MenuRowIsSetting(menuSel)) MenuAdjust(-1); }
        else if (key == GLUT_KEY_RIGHT) { if (MenuRowIsSetting(menuSel)) MenuAdjust(1); }
        glutPostRedisplay();
        return;
    }
    if (ui == UI_GAME && paused) {
        if (key == GLUT_KEY_UP) pauseSel = (pauseSel + PAUSE_ROWS - 1) % PAUSE_ROWS;
        else if (key == GLUT_KEY_DOWN) pauseSel = (pauseSel + 1) % PAUSE_ROWS;
        glutPostRedisplay();
        return;
    }
    if (ui == UI_SETTINGS) {
        if (key == GLUT_KEY_UP) settingsSel = (settingsSel + SETTINGS_ROWS - 1) % SETTINGS_ROWS;
        else if (key == GLUT_KEY_DOWN) settingsSel = (settingsSel + 1) % SETTINGS_ROWS;
        else if (key == GLUT_KEY_LEFT) SettingsAdjust(-1);
        else if (key == GLUT_KEY_RIGHT) SettingsAdjust(1);
        glutPostRedisplay();
        return;
    }
    if (ui == UI_GRAPHICS) {
        if (key == GLUT_KEY_UP) graphicsSel = (graphicsSel + GRAPHICS_ROWS - 1) % GRAPHICS_ROWS;
        else if (key == GLUT_KEY_DOWN) graphicsSel = (graphicsSel + 1) % GRAPHICS_ROWS;
        else if (key == GLUT_KEY_LEFT) GraphicsAdjust(-1);
        else if (key == GLUT_KEY_RIGHT) GraphicsAdjust(1);
        glutPostRedisplay();
        return;
    }
    if (ui != UI_GAME) return;
    if (key == GLUT_KEY_LEFT) ReviewStep(-1);
    else if (key == GLUT_KEY_RIGHT) ReviewStep(1);
}

void OnTimer(int);
void OnWindowStatus(int status) {
    if (status == GLUT_FULLY_RETAINED || status == GLUT_PARTIALLY_RETAINED) {
        KickTimer();
        glutPostRedisplay();
    }
}

void OnEntry(int state_) {
    KickTimer();
    if (state_ == GLUT_ENTERED) glutPostRedisplay();
}

// If the one-shot timer chain ever dies (it can when the window
// loses focus to another app), any sign of life - a repaint, the
// mouse moving over the window, a key, regaining focus - restarts
// it. A healthy chain ticks every 16 ms, so this only fires when
// the chain is truly dead.
void KickTimer() {
    int now = glutGet(GLUT_ELAPSED_TIME);
    if (lastTickMs != 0 && now - lastTickMs > 150) OnTimer(0);
}

void OnIdle() {
    // Watchdog: if the timer chain ever stalls (the Alt-Tab freeze),
    // restart it. A healthy chain ticks every ~16 ms and never trips this.
    int now = glutGet(GLUT_ELAPSED_TIME);
    if (lastTickMs != 0 && now - lastTickMs > 150) OnTimer(0);
}

void OnTimer(int) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    float realDt = (lastTickMs == 0) ? 0.016f : (now - lastTickMs) / 1000.0f;
    float dt = realDt;
    if (dt > 0.1f) dt = 0.1f; // animation and camera keep the capped step
    // v1.42: the chess clocks are charged the REAL elapsed time. The old
    // code charged them the capped dt, so a 1.5 s AI think (which froze
    // the timer chain) cost the AI only ~0.1 s of clock. A gap over ten
    // seconds means the process was suspended, not play - it is not charged.
    float clockDt = realDt > 10.0f ? 0.0f : realDt;
    lastTickMs = now;

    {   // camera easing: glide to the target (v1.11.2)
        float k = 1.0f - expf(-dt * 16.0f);
        camTheta += (camThetaT - camTheta) * k;
        camPhi += (camPhiT - camPhi) * k;
        camDist += (camDistT - camDist) * k;
    }
    if (anim.active) {
        anim.t += dt / anim.dur;
        if (anim.t >= 1.0f) {
            anim.active = false;
            if (aiAfterAnim) { aiAfterAnim = false; aiPending = true; aiWait = 0.0f; }
        }
    }
    // With piece animation off, anim.active never runs - hand over
    // to the AI directly, or it would wait forever (v1.7.1 fix).
    if (!anim.active && aiAfterAnim) { aiAfterAnim = false; aiPending = true; aiWait = 0.0f; }
    if (ui == UI_MENU) camThetaT += dt * 5.0f;
    if (capFlight.active) {
        capFlight.t += dt / capFlight.dur;
        if (capFlight.t >= 1.0f) capFlight.active = false;
        glutPostRedisplay();
    }
    promoSpin += dt * 50.0f;
    if (promoSpin > 360.0f) promoSpin -= 360.0f;

    if (started && !gameOver && !promoPending && !reviewing && clocksOn && ui == UI_GAME && !paused) {
        if (state.wt) state.wc -= clockDt; else state.bc -= clockDt;
        if (state.wc <= 0.0f) { gameOver = true; statusText = "Time - Black wins on time"; Snd(2); }
        if (state.bc <= 0.0f) { gameOver = true; statusText = "Time - White wins on time"; Snd(2); }
    }
    // v1.42: the AI thinks on its worker thread (engine.cpp). Thinking
    // starts the moment the turn is owed - overlapping the move animation
    // and the customary half-second pause - and the finished move is
    // applied here, on the main thread, once both are done. The frame
    // loop never blocks on the search.
    AIThinkService();
    // v1.42.1: the think starts when the turn is OWED (aiAfterAnim counts),
    // so the search genuinely overlaps the opponent's move animation; only
    // the APPLICATION of the move waits for the animation and the pause
    if (!reviewing && ui == UI_GAME && !paused && aiEnabled && !gameOver && state.wt == aiPlaysWhite
        && (aiPending || aiAfterAnim)) {
        Move pm; int pms = 0;
        if (!AIPendingMove(pm, pms) && !AIThinkBusy()) AIThinkStart();
    }
    if (aiPending && !reviewing && ui == UI_GAME && !paused) {
        aiWait += dt;
        Move pendingMove; int pendingMs = 0;
        bool haveMove = AIPendingMove(pendingMove, pendingMs);
        if (haveMove && aiWait >= 0.5f && aiEnabled && !gameOver && state.wt == aiPlaysWhite) {
            AIPendingConsume();
            aiPending = false;
            aiThinkMs = pendingMs;
            DoMove(pendingMove);
        }
    }
    glutPostRedisplay();
    glutTimerFunc(16, OnTimer, 0);
}

void OnReshape(int w, int h) {
    winW = w; winH = h;
    glViewport(0, 0, w, h);
}

