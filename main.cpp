// ============================================================
//  Brick Breaker  (v2)  -  C++ / OpenGL (FreeGLUT)
//  CSE 402 - Computer Graphics & Image Processing Lab
//  Metropolitan University, Sylhet
//
//  Controls
//    ENTER      : start game / replay after Game Over or Win
//    LEFT/RIGHT : move the bat
//    SPACE      : launch the ball
//    P          : pause / resume
//    M          : mute / unmute sound
//    ESC        : exit
//
//  Rules
//    +10 points per brick, 3 lives, 3 levels (speed rises each level)
//    Power-ups (drop randomly from broken bricks):
//      Heart (pink) : +1 life
//      Blue square  : bat gets wider
//      Red square   : ball gets faster
//
//  Build (Code::Blocks / MinGW) - link in this order:
//      freeglut  opengl32  glu32  winmm  gdi32
//
//  Sound: all sound effects and the background music are generated
//  by the program itself (written as .wav files to the Windows TEMP
//  folder at start-up), so no external audio files are needed.
// ============================================================

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <mmsystem.h>
#endif

#include <GL/glut.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <string>
#include <vector>
#include <algorithm>

// ---------------- constants ----------------
const int   WIN_W = 800;
const int   WIN_H = 600;
const float HUD_H = 62.0f;
const float PLAY_TOP = WIN_H - HUD_H;     // top wall (HUD sits above it)
const float PI = 3.14159265f;

const int   BRICK_COLS = 10;
const float BRICK_W = 70.0f;
const float BRICK_H = 24.0f;
const float BRICK_GAP = 5.0f;

const float BAT_Y = 30.0f;
const float BAT_H = 15.0f;
const float BAT_W_DEFAULT = 100.0f;
const float BAT_W_MAX = 200.0f;
const float BAT_SPEED = 8.5f;

const float BALL_R = 8.0f;
const float POWERUP_FALL = 2.5f;
const float POWERUP_CHANCE = 0.22f;
const int   MAX_LEVEL = 3;

// ball speed (pixels per frame): slow in level 1, faster in 2, fastest in 3
const float LEVEL_SPEED[4] = { 0.0f, 3.4f, 4.8f, 6.2f };
const char* LEVEL_NAME[4]  = { "", "EASY", "MEDIUM", "HARD" };

enum GameState { STATE_START, STATE_PLAYING, STATE_PAUSED, STATE_GAMEOVER, STATE_WIN };
enum PowerType { PU_HEART, PU_BAT, PU_SPEED };

struct Brick {
    float x, y;
    bool  alive;
    float r, g, b;
    float sx[6], sy[6];     // speckle positions (0..1) for the stone texture
    bool  cracked;
    float crackA;
};

struct PowerUp {
    float x, y;
    PowerType type;
};

struct Particle {
    float x, y, vx, vy;
    float life, maxLife, size;
    float r, g, b;
};

struct Flake {
    float x, y, size, speed, phase, alpha;
};

struct Star {
    float x, y, size, phase;
};

// ---------------- game data ----------------
GameState state = STATE_START;

std::vector<Brick>    bricks;
std::vector<PowerUp>  powerups;
std::vector<Particle> particles;
std::vector<Flake>    flakes;
std::vector<Star>     stars;
std::vector<Brick>    menuBricks;

float batX = WIN_W / 2.0f;
float batW = BAT_W_DEFAULT;

float ballX, ballY, ballVX, ballVY;
float ballSpeed;
float baseSpeed;
bool  launched = false;
float trailX[10], trailY[10];

int score = 0;
int bestScore = 0;
int bestAtStart = 0;
bool newBest = false;
int lives = 3;
int level = 1;
int totalBricks = 1;
int bannerTimer = 0;

bool leftHeld = false, rightHeld = false;
float gTime = 0.0f;

// menu demo ball
float menuBX = 300, menuBY = 90, menuVX = 3.0f, menuVY = 2.2f;

bool soundOn = true;

// ============================================================
//                         SOUND
// ============================================================
#ifdef _WIN32

typedef std::vector<short> Samples;
typedef std::vector<float> FBuf;
const int SR = 22050;

std::string tempDir;
std::string musicPath;
std::vector<std::string> sfxFiles;

void writeWav(const std::string& path, const Samples& s) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f || s.empty()) { if (f) fclose(f); return; }
    unsigned int dataBytes = (unsigned int)(s.size() * 2);
    unsigned int chunk = 36 + dataBytes;
    unsigned short fmt = 1, ch = 1, bits = 16, align = 2;
    unsigned int sr = SR, byteRate = SR * 2, fmtLen = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&chunk, 4, 1, f); fwrite("WAVE", 1, 4, f);
    fwrite("fmt ", 1, 4, f); fwrite(&fmtLen, 4, 1, f);
    fwrite(&fmt, 2, 1, f); fwrite(&ch, 2, 1, f);
    fwrite(&sr, 4, 1, f); fwrite(&byteRate, 4, 1, f);
    fwrite(&align, 2, 1, f); fwrite(&bits, 2, 1, f);
    fwrite("data", 1, 4, f); fwrite(&dataBytes, 4, 1, f);
    fwrite(&s[0], 2, s.size(), f);
    fclose(f);
}

// wave: 0 = sine, 1 = triangle, 2 = square
void addTone(FBuf& d, float start, float dur, float f0, float f1, float vol, int wave) {
    int s0 = (int)(start * SR), n = (int)(dur * SR);
    float phase = 0;
    for (int i = 0; i < n; i++) {
        int idx = s0 + i;
        if (idx < 0) continue;
        if (idx >= (int)d.size()) break;
        float t = (float)i / n;
        float f = f0 + (f1 - f0) * t;
        phase += f / SR;
        float ph = phase - floorf(phase);
        float w;
        if (wave == 0)      w = sinf(2 * PI * ph);
        else if (wave == 1) w = 4 * fabsf(ph - 0.5f) - 1;
        else                w = (ph < 0.5f) ? 1.0f : -1.0f;
        float att = std::min(1.0f, i / (0.004f * SR));
        float env = att * (1 - t) * (1 - t);
        d[idx] += w * env * vol;
    }
}

void addNoise(FBuf& d, float start, float dur, float vol) {
    int s0 = (int)(start * SR), n = (int)(dur * SR);
    for (int i = 0; i < n; i++) {
        int idx = s0 + i;
        if (idx < 0) continue;
        if (idx >= (int)d.size()) break;
        float t = (float)i / n;
        float w = (rand() % 2000) / 1000.0f - 1.0f;
        d[idx] += w * vol * (1 - t) * (1 - t) * (1 - t);
    }
}

Samples toPCM(const FBuf& d) {
    Samples s(d.size());
    for (size_t i = 0; i < d.size(); i++) {
        float v = std::max(-1.0f, std::min(1.0f, d[i]));
        s[i] = (short)(v * 30000);
    }
    return s;
}

void registerSfx(const char* name, const FBuf& d) {
    std::string path = tempDir + "bb_" + name + ".wav";
    writeWav(path, toPCM(d));
    sfxFiles.push_back(path);
    std::string cmd = "open \"" + path + "\" type waveaudio alias " + name;
    mciSendStringA(cmd.c_str(), NULL, 0, NULL);
}

void buildMusic() {
    // 16 second "music box" loop in A minor:  Am - F - C - G  (x4)
    FBuf d((int)(16 * SR), 0.0f);
    const float chords[4][4] = {
        { 220.00f, 261.63f, 329.63f, 440.00f },
        { 174.61f, 220.00f, 261.63f, 349.23f },
        { 261.63f, 329.63f, 392.00f, 523.25f },
        { 196.00f, 246.94f, 293.66f, 392.00f }
    };
    const int pat[8] = { 0, 1, 2, 3, 2, 1, 2, 3 };
    const float mel1[16] = { 659.25f, 0, 523.25f, 587.33f,  523.25f, 0, 440.00f, 523.25f,
                             659.25f, 0, 783.99f, 659.25f,  587.33f, 0, 493.88f, 587.33f };
    const float mel2[16] = { 523.25f, 587.33f, 659.25f, 0,  440.00f, 523.25f, 587.33f, 0,
                             783.99f, 659.25f, 523.25f, 0,  587.33f, 493.88f, 392.00f, 0 };

    for (int pass = 0; pass < 2; pass++) {
        for (int c = 0; c < 4; c++) {
            float t0 = (pass * 4 + c) * 2.0f;
            float root = chords[c][0];
            addTone(d, t0, 2.0f, root / 2, root / 2, 0.20f, 1);          // bass
            for (int st = 0; st < 8; st++) {                              // arpeggio
                float f = chords[c][pat[st]];
                addTone(d, t0 + st * 0.25f, 0.45f, f, f, 0.10f, 1);
            }
            for (int k = 0; k < 4; k++) {                                 // melody
                float f = (pass == 0 ? mel1 : mel2)[c * 4 + k];
                if (f > 0) addTone(d, t0 + k * 0.5f, 0.9f, f, f, 0.15f, 0);
            }
        }
    }
    musicPath = tempDir + "bb_music.wav";
    writeWav(musicPath, toPCM(d));
}

void startMusic() {
    if (!soundOn || musicPath.empty()) return;
    PlaySoundA(musicPath.c_str(), NULL, SND_FILENAME | SND_ASYNC | SND_LOOP | SND_NODEFAULT);
}

void stopMusic() {
    PlaySoundA(NULL, NULL, 0);
}

void sfx(const char* name) {
    if (!soundOn) return;
    std::string cmd = std::string("play ") + name + " from 0";
    mciSendStringA(cmd.c_str(), NULL, 0, NULL);
}

void shutdownSound() {
    PlaySoundA(NULL, NULL, 0);
    mciSendStringA("close all", NULL, 0, NULL);
    for (size_t i = 0; i < sfxFiles.size(); i++) remove(sfxFiles[i].c_str());
    if (!musicPath.empty()) remove(musicPath.c_str());
}

void initSound() {
    char tmp[MAX_PATH];
    GetTempPathA(MAX_PATH, tmp);
    tempDir = tmp;

    buildMusic();

    { FBuf d((int)(0.16f * SR), 0.0f);                       // brick break
      addNoise(d, 0, 0.07f, 0.45f);
      addTone(d, 0, 0.14f, 700, 180, 0.30f, 2);
      registerSfx("brick", d); }

    { FBuf d((int)(0.11f * SR), 0.0f);                       // bat hit
      addTone(d, 0, 0.10f, 300, 520, 0.45f, 1);
      registerSfx("bat", d); }

    { FBuf d((int)(0.50f * SR), 0.0f);                       // power-up
      const float f[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
      for (int i = 0; i < 4; i++) addTone(d, i * 0.07f, 0.14f, f[i], f[i], 0.32f, 0);
      registerSfx("power", d); }

    { FBuf d((int)(0.70f * SR), 0.0f);                       // life lost
      addTone(d, 0, 0.65f, 420, 90, 0.33f, 2);
      registerSfx("lose", d); }

    { FBuf d((int)(0.80f * SR), 0.0f);                       // level cleared
      const float f[4] = { 523.25f, 659.25f, 783.99f, 1046.5f };
      for (int i = 0; i < 4; i++) addTone(d, i * 0.1f, 0.28f, f[i], f[i], 0.35f, 1);
      registerSfx("level", d); }

    { FBuf d((int)(3.2f * SR), 0.0f);                        // game over
      const float f[4] = { 392.00f, 349.23f, 311.13f, 261.63f };
      for (int i = 0; i < 4; i++) addTone(d, i * 0.4f, 0.55f, f[i], f[i] * 0.97f, 0.40f, 1);
      addTone(d, 1.6f, 1.5f, 130.81f, 110.0f, 0.40f, 0);
      registerSfx("gameover", d); }

    { FBuf d((int)(2.6f * SR), 0.0f);                        // victory
      const float f[5] = { 523.25f, 659.25f, 783.99f, 1046.5f, 1318.5f };
      for (int i = 0; i < 5; i++) addTone(d, i * 0.15f, 0.35f, f[i], f[i], 0.30f, 0);
      addTone(d, 0.85f, 1.6f, 523.25f, 523.25f, 0.20f, 0);
      addTone(d, 0.85f, 1.6f, 659.25f, 659.25f, 0.20f, 0);
      addTone(d, 0.85f, 1.6f, 783.99f, 783.99f, 0.20f, 0);
      registerSfx("win", d); }

    atexit(shutdownSound);
}

#else   // non-Windows: sound disabled, game still runs
void initSound() {}
void startMusic() {}
void stopMusic() {}
void sfx(const char*) {}
#endif

// ============================================================
//                    DRAWING HELPERS
// ============================================================
std::string toStr(int v) {
    char b[32];
    sprintf(b, "%d", v);
    return std::string(b);
}

std::string pad6(int v) {
    char b[32];
    sprintf(b, "%06d", v);
    return std::string(b);
}

void drawRect(float x, float y, float w, float h) {
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
    glEnd();
}

void drawCircle(float cx, float cy, float r, int seg = 24) {
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(cx, cy);
    for (int i = 0; i <= seg; i++) {
        float a = 2.0f * PI * i / seg;
        glVertex2f(cx + r * cosf(a), cy + r * sinf(a));
    }
    glEnd();
}

void roundRectPts(float x, float y, float w, float h, float r) {
    const int seg = 6;
    if (r > h / 2) r = h / 2;
    if (r > w / 2) r = w / 2;
    float cxs[4] = { x + w - r, x + w - r, x + r, x + r };
    float cys[4] = { y + r, y + h - r, y + h - r, y + r };
    float st[4]  = { -90, 0, 90, 180 };
    for (int c = 0; c < 4; c++)
        for (int i = 0; i <= seg; i++) {
            float a = (st[c] + 90.0f * i / seg) * PI / 180.0f;
            glVertex2f(cxs[c] + r * cosf(a), cys[c] + r * sinf(a));
        }
}

void fillRoundRect(float x, float y, float w, float h, float r) {
    glBegin(GL_POLYGON);
    roundRectPts(x, y, w, h, r);
    glEnd();
}

void strokeRoundRect(float x, float y, float w, float h, float r) {
    glBegin(GL_LINE_LOOP);
    roundRectPts(x, y, w, h, r);
    glEnd();
}

// s = half-width of the heart
void drawHeart(float cx, float cy, float s) {
    drawCircle(cx - s * 0.5f, cy + s * 0.3f, s * 0.55f, 16);
    drawCircle(cx + s * 0.5f, cy + s * 0.3f, s * 0.55f, 16);
    glBegin(GL_TRIANGLES);
    glVertex2f(cx - s * 1.02f, cy + s * 0.1f);
    glVertex2f(cx + s * 1.02f, cy + s * 0.1f);
    glVertex2f(cx, cy - s * 1.0f);
    glEnd();
}

void drawText(const std::string& str, float x, float y, void* font = GLUT_BITMAP_HELVETICA_18) {
    glRasterPos2f(x, y);
    for (size_t i = 0; i < str.size(); i++)
        glutBitmapCharacter(font, str[i]);
}

int textWidth(const std::string& str, void* font) {
    int w = 0;
    for (size_t i = 0; i < str.size(); i++)
        w += glutBitmapWidth(font, str[i]);
    return w;
}

void drawTextCentered(const std::string& str, float y, void* font = GLUT_BITMAP_HELVETICA_18) {
    drawText(str, (WIN_W - textWidth(str, font)) / 2.0f, y, font);
}

void drawStrokeCentered(const std::string& s, float y, float scale, float lineW) {
    float w = 0;
    for (size_t i = 0; i < s.size(); i++)
        w += glutStrokeWidth(GLUT_STROKE_ROMAN, (unsigned char)s[i]) * scale;
    glPushMatrix();
    glTranslatef((WIN_W - w) / 2.0f, y, 0);
    glScalef(scale, scale, 1);
    glLineWidth(lineW);
    for (size_t i = 0; i < s.size(); i++)
        glutStrokeCharacter(GLUT_STROKE_ROMAN, (unsigned char)s[i]);
    glPopMatrix();
    glLineWidth(1.0f);
}

// colour * brightness factor
void colK(float r, float g, float b, float k, float a = 1.0f) {
    glColor4f(std::min(1.0f, r * k), std::min(1.0f, g * k), std::min(1.0f, b * k), a);
}

// ============================================================
//                    BACKGROUND (night sky)
// ============================================================
void initBackground() {
    flakes.clear();
    for (int i = 0; i < 170; i++) {
        Flake f;
        f.x = (float)(rand() % WIN_W);
        f.y = (float)(rand() % WIN_H);
        f.size = 1.2f + (rand() % 100) / 100.0f * 2.8f;
        f.speed = 0.5f + f.size * 0.35f + (rand() % 100) / 150.0f;
        f.phase = (rand() % 628) / 100.0f;
        f.alpha = 0.45f + (rand() % 50) / 100.0f;
        flakes.push_back(f);
    }
    stars.clear();
    for (int i = 0; i < 110; i++) {
        Star s;
        s.x = (float)(rand() % WIN_W);
        s.y = 170.0f + (rand() % (WIN_H - 170));
        s.size = 1.0f + (rand() % 100) / 100.0f * 1.6f;
        s.phase = (rand() % 628) / 100.0f;
        stars.push_back(s);
    }
}

void updateBackground() {
    for (size_t i = 0; i < flakes.size(); i++) {
        Flake& f = flakes[i];
        f.y -= f.speed;
        f.x += sinf(gTime * 0.9f + f.phase) * 0.45f + 0.15f;   // gentle sway + light wind
        if (f.y < -4) {
            f.y = WIN_H + 4;
            f.x = (float)(rand() % WIN_W);
        }
        if (f.x > WIN_W + 4) f.x = -4;
        if (f.x < -4) f.x = WIN_W + 4;
    }
}

void drawSilhouette(const float* pts, int n, float r, float g, float b) {
    glColor3f(r, g, b);
    glBegin(GL_QUADS);
    for (int i = 0; i < n - 1; i++) {
        glVertex2f(pts[i * 2], 0);
        glVertex2f(pts[i * 2], pts[i * 2 + 1]);
        glVertex2f(pts[i * 2 + 2], pts[i * 2 + 3]);
        glVertex2f(pts[i * 2 + 2], 0);
    }
    glEnd();
    // faint rim light along the ridge
    glColor4f(0.6f, 0.7f, 1.0f, 0.25f);
    glLineWidth(1.5f);
    glBegin(GL_LINE_STRIP);
    for (int i = 0; i < n; i++) glVertex2f(pts[i * 2], pts[i * 2 + 1]);
    glEnd();
    glLineWidth(1.0f);
}

void drawPine(float x, float base, float s) {
    glColor3f(0.03f, 0.07f, 0.12f);
    drawRect(x - 2 * s, base - 4 * s, 4 * s, 8 * s);
    for (int k = 0; k < 3; k++) {
        float by = base + 4 * s + k * 14 * s;
        float hw = (20 - k * 5) * s;
        glBegin(GL_TRIANGLES);
        glVertex2f(x - hw, by);
        glVertex2f(x + hw, by);
        glVertex2f(x, by + 24 * s);
        glEnd();
    }
    // a little snow on the tips
    glColor4f(0.9f, 0.95f, 1.0f, 0.75f);
    for (int k = 0; k < 3; k++) {
        float by = base + 4 * s + k * 14 * s;
        float hw = (20 - k * 5) * s;
        float ty = by + 24 * s;
        glBegin(GL_TRIANGLES);
        glVertex2f(x - hw * 0.28f, ty - 7 * s);
        glVertex2f(x + hw * 0.28f, ty - 7 * s);
        glVertex2f(x, ty);
        glEnd();
    }
}

void drawBackground() {
    // sky gradient
    glBegin(GL_QUADS);
    glColor3f(0.20f, 0.27f, 0.48f); glVertex2f(0, 0);        glVertex2f(WIN_W, 0);
    glColor3f(0.11f, 0.15f, 0.33f); glVertex2f(WIN_W, 300);  glVertex2f(0, 300);
    glColor3f(0.11f, 0.15f, 0.33f); glVertex2f(0, 300);      glVertex2f(WIN_W, 300);
    glColor3f(0.015f, 0.025f, 0.09f); glVertex2f(WIN_W, WIN_H); glVertex2f(0, WIN_H);
    glEnd();

    // twinkling stars
    glEnable(GL_POINT_SMOOTH);
    for (size_t i = 0; i < stars.size(); i++) {
        const Star& s = stars[i];
        float a = 0.45f + 0.55f * (0.5f + 0.5f * sinf(gTime * 2.2f + s.phase));
        glColor4f(1.0f, 1.0f, 0.92f, a);
        glPointSize(s.size);
        glBegin(GL_POINTS);
        glVertex2f(s.x, s.y);
        glEnd();
    }

    // moon with soft glow
    float mx = 705, my = 345;
    for (int k = 7; k >= 1; k--) {
        glColor4f(0.8f, 0.85f, 1.0f, 0.035f);
        drawCircle(mx, my, 30 + k * 9.0f, 32);
    }
    glColor3f(0.97f, 0.96f, 0.86f);
    drawCircle(mx, my, 30, 40);
    glColor4f(0.8f, 0.78f, 0.66f, 0.55f);
    drawCircle(mx - 9, my + 8, 6, 16);
    drawCircle(mx + 10, my - 6, 8, 16);
    drawCircle(mx - 2, my - 15, 4, 12);

    // aurora ribbons
    for (int band = 0; band < 2; band++) {
        for (int pass = 0; pass < 2; pass++) {
            glBegin(GL_QUAD_STRIP);
            for (int x = 0; x <= WIN_W; x += 16) {
                float base = 400 + band * 55 + 28 * sinf(x * 0.011f + gTime * 0.35f + band)
                                              + 14 * sinf(x * 0.03f - gTime * 0.6f);
                float h = 90 + 28 * sinf(x * 0.019f + gTime * 0.45f + band * 2);
                float cr = band == 0 ? 0.15f + 0.002f * x * 0.1f : 0.45f;
                float cg = band == 0 ? 0.95f : 0.55f;
                float cb = band == 0 ? 0.55f + 0.0004f * x : 0.95f;
                float yLo = pass == 0 ? base : base + h * 0.4f;
                float yHi = pass == 0 ? base + h * 0.4f : base + h;
                float aLo = pass == 0 ? 0.0f : 0.20f;
                float aHi = pass == 0 ? 0.20f : 0.0f;
                glColor4f(cr, cg, cb, aLo * 0.8f); glVertex2f((float)x, yLo);
                glColor4f(cr, cg, cb, aHi * 0.8f); glVertex2f((float)x, yHi);
            }
            glEnd();
        }
    }

    // far mountains
    static const float far1[] = { 0,150, 70,235, 150,190, 250,300, 350,205, 440,270, 540,175,
                                  640,285, 740,215, 800,245 };
    drawSilhouette(far1, 10, 0.10f, 0.13f, 0.28f);
    // near hills
    static const float near1[] = { 0,75, 110,120, 230,80, 350,130, 470,78, 600,125, 720,85, 800,110 };
    drawSilhouette(near1, 8, 0.06f, 0.09f, 0.20f);

    // pine trees
    drawPine(28, 40, 1.0f);
    drawPine(68, 34, 0.75f);
    drawPine(118, 44, 0.9f);
    drawPine(676, 44, 0.85f);
    drawPine(722, 34, 1.05f);
    drawPine(770, 42, 0.8f);

    // snowy ground
    glBegin(GL_QUADS);
    for (int x = 0; x < WIN_W; x += 10) {
        float t1 = 24 + 4 * sinf(x * 0.035f), t2 = 24 + 4 * sinf((x + 10) * 0.035f);
        glColor3f(0.72f, 0.80f, 0.95f); glVertex2f((float)x, 0);
        glColor3f(0.96f, 0.98f, 1.00f); glVertex2f((float)x, t1);
        glColor3f(0.96f, 0.98f, 1.00f); glVertex2f((float)(x + 10), t2);
        glColor3f(0.72f, 0.80f, 0.95f); glVertex2f((float)(x + 10), 0);
    }
    glEnd();

    // falling snow
    for (size_t i = 0; i < flakes.size(); i++) {
        const Flake& f = flakes[i];
        glColor4f(1.0f, 1.0f, 1.0f, f.alpha);
        glPointSize(f.size);
        glBegin(GL_POINTS);
        glVertex2f(f.x, f.y);
        glEnd();
    }
}

// ============================================================
//                      GAME LOGIC
// ============================================================
void setBallVelocity(float angleFromVertical) {
    ballVX = ballSpeed * sinf(angleFromVertical);
    ballVY = ballSpeed * cosf(angleFromVertical);
}

void resetBallOnBat() {
    launched = false;
    ballX = batX;
    ballY = BAT_Y + BAT_H + BALL_R;
    ballVX = ballVY = 0;
    for (int i = 0; i < 10; i++) { trailX[i] = ballX; trailY[i] = ballY; }
}

void resetPowerEffects() {
    batW = BAT_W_DEFAULT;
    baseSpeed = LEVEL_SPEED[level];
    ballSpeed = baseSpeed;
    powerups.clear();
}

void makeBrick(Brick& b, float x, float y, float r, float g, float bl) {
    b.x = x; b.y = y; b.alive = true;
    b.r = r; b.g = g; b.b = bl;
    for (int i = 0; i < 6; i++) {
        b.sx[i] = (rand() % 100) / 100.0f;
        b.sy[i] = (rand() % 100) / 100.0f;
    }
    b.cracked = (rand() % 100) < 35;
    b.crackA = 0.2f + (rand() % 60) / 100.0f;
}

const float ROW_COLORS[6][3] = {
    { 0.80f, 0.25f, 0.22f }, { 0.90f, 0.52f, 0.18f }, { 0.90f, 0.80f, 0.25f },
    { 0.32f, 0.70f, 0.35f }, { 0.28f, 0.55f, 0.85f }, { 0.60f, 0.38f, 0.80f }
};

void loadLevel(int lvl) {
    bricks.clear();
    int rows = (lvl == 1) ? 4 : (lvl == 2) ? 5 : 6;

    float totalW = BRICK_COLS * (BRICK_W + BRICK_GAP) - BRICK_GAP;
    float left = (WIN_W - totalW) / 2.0f;
    float top = PLAY_TOP - 26.0f;

    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < BRICK_COLS; c++) {
            bool skip = false;
            if (lvl == 2) skip = (r == 2 && c % 2 == 1);
            if (lvl == 3) skip = ((r + c) % 2 == 1);
            if (skip) continue;

            Brick b;
            makeBrick(b, left + c * (BRICK_W + BRICK_GAP), top - (r + 1) * (BRICK_H + BRICK_GAP),
                      ROW_COLORS[r][0], ROW_COLORS[r][1], ROW_COLORS[r][2]);
            bricks.push_back(b);
        }
    }
    totalBricks = (int)bricks.size();

    batX = WIN_W / 2.0f;
    resetPowerEffects();
    resetBallOnBat();
    bannerTimer = 130;
}

void newGame() {
    score = 0;
    lives = 3;
    level = 1;
    bestAtStart = bestScore;
    newBest = false;
    particles.clear();
    loadLevel(level);
    state = STATE_PLAYING;
    startMusic();
}

void launchBall() {
    if (launched) return;
    launched = true;
    float jitter = ((rand() % 21) - 10) * 0.02f;
    setBallVelocity(jitter);
}

void finishGame(bool won) {
    newBest = score > bestAtStart;
    stopMusic();
    if (won) { state = STATE_WIN;      sfx("win"); }
    else     { state = STATE_GAMEOVER; sfx("gameover"); }
}

void loseLife() {
    lives--;
    batW = BAT_W_DEFAULT;
    ballSpeed = baseSpeed;
    powerups.clear();
    if (lives <= 0) {
        finishGame(false);
    } else {
        sfx("lose");
        resetBallOnBat();
    }
}

int aliveBricks() {
    int n = 0;
    for (size_t i = 0; i < bricks.size(); i++)
        if (bricks[i].alive) n++;
    return n;
}

void spawnPowerUp(float x, float y) {
    if ((rand() % 1000) / 1000.0f > POWERUP_CHANCE) return;
    PowerUp p;
    p.x = x;
    p.y = y;
    int t = rand() % 3;
    p.type = (t == 0) ? PU_HEART : (t == 1) ? PU_BAT : PU_SPEED;
    powerups.push_back(p);
}

void spawnDebris(const Brick& b) {
    for (int i = 0; i < 16; i++) {
        Particle p;
        p.x = b.x + (rand() % 100) / 100.0f * BRICK_W;
        p.y = b.y + (rand() % 100) / 100.0f * BRICK_H;
        p.vx = ((rand() % 200) - 100) / 40.0f;
        p.vy = 1.0f + (rand() % 100) / 25.0f;
        p.maxLife = p.life = 35.0f + rand() % 30;
        p.size = 2.0f + (rand() % 100) / 100.0f * 3.0f;
        float k = 0.75f + (rand() % 50) / 100.0f;
        p.r = std::min(1.0f, b.r * k);
        p.g = std::min(1.0f, b.g * k);
        p.b = std::min(1.0f, b.b * k);
        particles.push_back(p);
    }
}

void updateParticles() {
    for (size_t i = 0; i < particles.size();) {
        Particle& p = particles[i];
        p.x += p.vx;
        p.y += p.vy;
        p.vy -= 0.17f;
        p.life -= 1.0f;
        if (p.life <= 0) particles.erase(particles.begin() + i);
        else i++;
    }
}

void applyPowerUp(PowerType t) {
    if (t == PU_HEART) {
        if (lives < 5) lives++;
    } else if (t == PU_BAT) {
        batW = std::min(batW + 40.0f, BAT_W_MAX);
    } else if (t == PU_SPEED) {
        float maxSpeed = baseSpeed * 1.8f;
        float newSpeed = std::min(ballSpeed * 1.2f, maxSpeed);
        if (launched) {
            float k = newSpeed / ballSpeed;
            ballVX *= k;
            ballVY *= k;
        }
        ballSpeed = newSpeed;
    }
}

void ballBrickCollision() {
    for (size_t i = 0; i < bricks.size(); i++) {
        Brick& b = bricks[i];
        if (!b.alive) continue;

        float cx = std::max(b.x, std::min(ballX, b.x + BRICK_W));
        float cy = std::max(b.y, std::min(ballY, b.y + BRICK_H));
        float dx = ballX - cx;
        float dy = ballY - cy;

        if (dx * dx + dy * dy <= BALL_R * BALL_R) {
            b.alive = false;
            score += 10;
            if (score > bestScore) bestScore = score;
            sfx("brick");
            spawnDebris(b);

            if (fabsf(dx) > fabsf(dy)) {
                ballVX = (dx > 0) ? fabsf(ballVX) : -fabsf(ballVX);
                ballX += (dx > 0 ? 1.0f : -1.0f);
            } else {
                ballVY = (dy > 0) ? fabsf(ballVY) : -fabsf(ballVY);
                ballY += (dy > 0 ? 1.0f : -1.0f);
            }

            spawnPowerUp(b.x + BRICK_W / 2.0f, b.y + BRICK_H / 2.0f);
            return;
        }
    }
}

void updateGame() {
    if (leftHeld)  batX -= BAT_SPEED;
    if (rightHeld) batX += BAT_SPEED;
    batX = std::max(batW / 2.0f, std::min((float)WIN_W - batW / 2.0f, batX));

    if (!launched) {
        ballX = batX;
        ballY = BAT_Y + BAT_H + BALL_R;
        for (int i = 0; i < 10; i++) { trailX[i] = ballX; trailY[i] = ballY; }
    } else {
        for (int i = 9; i > 0; i--) { trailX[i] = trailX[i - 1]; trailY[i] = trailY[i - 1]; }
        trailX[0] = ballX;
        trailY[0] = ballY;

        ballX += ballVX;
        ballY += ballVY;

        if (ballX < BALL_R)            { ballX = BALL_R;            ballVX =  fabsf(ballVX); }
        if (ballX > WIN_W - BALL_R)    { ballX = WIN_W - BALL_R;    ballVX = -fabsf(ballVX); }
        if (ballY > PLAY_TOP - BALL_R) { ballY = PLAY_TOP - BALL_R; ballVY = -fabsf(ballVY); }

        // bat
        if (ballVY < 0 &&
            ballY - BALL_R <= BAT_Y + BAT_H &&
            ballY - BALL_R >= BAT_Y - 6.0f &&
            ballX >= batX - batW / 2.0f - BALL_R &&
            ballX <= batX + batW / 2.0f + BALL_R) {
            float offset = (ballX - batX) / (batW / 2.0f);
            offset = std::max(-1.0f, std::min(1.0f, offset));
            ballY = BAT_Y + BAT_H + BALL_R;
            setBallVelocity(offset * (65.0f * PI / 180.0f));
            sfx("bat");
        }

        ballBrickCollision();

        if (ballY < -BALL_R * 2) {
            loseLife();
            return;
        }
    }

    // power-ups
    for (size_t i = 0; i < powerups.size();) {
        PowerUp& p = powerups[i];
        p.y -= POWERUP_FALL;

        bool caught = (p.y - 10 <= BAT_Y + BAT_H && p.y + 10 >= BAT_Y &&
                       p.x >= batX - batW / 2.0f - 10 && p.x <= batX + batW / 2.0f + 10);
        if (caught) {
            applyPowerUp(p.type);
            sfx("power");
            powerups.erase(powerups.begin() + i);
        } else if (p.y < -20) {
            powerups.erase(powerups.begin() + i);
        } else {
            i++;
        }
    }

    // level complete?
    if (aliveBricks() == 0) {
        level++;
        if (level > MAX_LEVEL) {
            level = MAX_LEVEL;
            finishGame(true);
        } else {
            sfx("level");
            loadLevel(level);
        }
    }
}

// ============================================================
//                      RENDERING
// ============================================================
void drawBrick(const Brick& b) {
    float x = b.x, y = b.y, w = BRICK_W, h = BRICK_H, bv = 4.0f;

    // soft drop shadow + dark outline (mortar line)
    glColor4f(0, 0, 0, 0.35f);
    drawRect(x + 2, y - 2, w, h);
    colK(b.r, b.g, b.b, 0.30f);
    drawRect(x - 1, y - 1, w + 2, h + 2);

    // face with vertical gradient
    glBegin(GL_QUADS);
    colK(b.r, b.g, b.b, 0.82f); glVertex2f(x + bv, y + bv); glVertex2f(x + w - bv, y + bv);
    colK(b.r, b.g, b.b, 1.10f); glVertex2f(x + w - bv, y + h - bv); glVertex2f(x + bv, y + h - bv);

    // bevels: top (lit), left, right, bottom (shadow)
    colK(b.r, b.g, b.b, 1.50f);
    glVertex2f(x, y + h); glVertex2f(x + w, y + h); glVertex2f(x + w - bv, y + h - bv); glVertex2f(x + bv, y + h - bv);
    colK(b.r, b.g, b.b, 1.22f);
    glVertex2f(x, y); glVertex2f(x, y + h); glVertex2f(x + bv, y + h - bv); glVertex2f(x + bv, y + bv);
    colK(b.r, b.g, b.b, 0.68f);
    glVertex2f(x + w, y); glVertex2f(x + w, y + h); glVertex2f(x + w - bv, y + h - bv); glVertex2f(x + w - bv, y + bv);
    colK(b.r, b.g, b.b, 0.48f);
    glVertex2f(x, y); glVertex2f(x + w, y); glVertex2f(x + w - bv, y + bv); glVertex2f(x + bv, y + bv);
    glEnd();

    // stone speckles (dark + light grains)
    glPointSize(1.8f);
    glBegin(GL_POINTS);
    for (int i = 0; i < 6; i++) {
        if (i % 2 == 0) colK(b.r, b.g, b.b, 0.55f);
        else            colK(b.r, b.g, b.b, 1.45f);
        glVertex2f(x + bv + 2 + b.sx[i] * (w - 2 * bv - 4), y + bv + 2 + b.sy[i] * (h - 2 * bv - 4));
    }
    glEnd();

    // hairline crack on some bricks
    if (b.cracked) {
        float cx = x + w * b.crackA;
        glColor4f(0, 0, 0, 0.40f);
        glLineWidth(1.0f);
        glBegin(GL_LINE_STRIP);
        glVertex2f(cx, y + h - bv);
        glVertex2f(cx + 3, y + h * 0.62f);
        glVertex2f(cx - 2, y + h * 0.42f);
        glVertex2f(cx + 2, y + bv);
        glEnd();
    }

    // glossy highlight
    glColor4f(1, 1, 1, 0.20f);
    drawRect(x + bv + 3, y + h - bv - 6, w * 0.32f, 2.5f);
}

void drawPowerUp(const PowerUp& p) {
    float bob = sinf(gTime * 6.0f + p.x) * 1.5f;
    if (p.type == PU_HEART) {
        glColor4f(1.0f, 0.4f, 0.6f, 0.25f);
        drawCircle(p.x, p.y + bob, 17, 20);
        glColor3f(1.0f, 0.4f, 0.6f);
        drawHeart(p.x, p.y + 2 + bob, 11);
        glColor4f(1, 1, 1, 0.6f);
        drawCircle(p.x - 6, p.y + 7 + bob, 2.2f, 8);
    } else if (p.type == PU_BAT) {
        glColor4f(0.2f, 0.45f, 1.0f, 0.25f);
        drawCircle(p.x, p.y + bob, 18, 20);
        glColor3f(0.12f, 0.35f, 0.95f);
        fillRoundRect(p.x - 10, p.y - 10 + bob, 20, 20, 4);
        glColor4f(1, 1, 1, 0.35f);
        fillRoundRect(p.x - 8, p.y + bob, 16, 8, 3);
        glColor3f(1, 1, 1);
        drawRect(p.x - 6, p.y - 1.5f + bob, 12, 3);
        drawRect(p.x - 1.5f, p.y - 6 + bob, 3, 12);
    } else {
        glColor4f(1.0f, 0.2f, 0.2f, 0.25f);
        drawCircle(p.x, p.y + bob, 18, 20);
        glColor3f(0.95f, 0.1f, 0.1f);
        fillRoundRect(p.x - 10, p.y - 10 + bob, 20, 20, 4);
        glColor4f(1, 1, 1, 0.35f);
        fillRoundRect(p.x - 8, p.y + bob, 16, 8, 3);
        glColor3f(1, 1, 1);
        glBegin(GL_TRIANGLES);
        glVertex2f(p.x - 5, p.y + 6 + bob);
        glVertex2f(p.x - 5, p.y - 6 + bob);
        glVertex2f(p.x + 6, p.y + bob);
        glEnd();
    }
}

void drawBatAt(float cx, float w) {
    float x = cx - w / 2.0f, y = BAT_Y, h = BAT_H;
    glColor4f(0.3f, 0.75f, 1.0f, 0.14f);
    fillRoundRect(x - 7, y - 5, w + 14, h + 10, 10);
    glColor3f(0.14f, 0.16f, 0.24f);
    fillRoundRect(x, y, w, h, 6);

    glBegin(GL_QUADS);
    glColor3f(0.42f, 0.47f, 0.60f); glVertex2f(x + 4, y + 2); glVertex2f(x + w - 4, y + 2);
    glColor3f(0.93f, 0.96f, 1.00f); glVertex2f(x + w - 4, y + h - 2); glVertex2f(x + 4, y + h - 2);
    glEnd();

    glColor3f(0.15f, 0.78f, 1.0f);                     // glowing end caps
    fillRoundRect(x, y, 14, h, 6);
    fillRoundRect(x + w - 14, y, 14, h, 6);
    glColor4f(1, 1, 1, 0.55f);
    drawRect(x + 17, y + h - 5, w - 34, 1.6f);
}

void drawBall() {
    // motion trail
    if (launched) {
        for (int i = 9; i >= 0; i--) {
            float a = 0.28f * (1.0f - i / 10.0f);
            glColor4f(1.0f, 0.9f, 0.35f, a);
            drawCircle(trailX[i], trailY[i], BALL_R * (1.0f - i * 0.06f), 14);
        }
    }
    glColor4f(1.0f, 0.9f, 0.3f, 0.10f);
    drawCircle(ballX, ballY, BALL_R * 2.6f, 24);
    glColor4f(1.0f, 0.9f, 0.3f, 0.18f);
    drawCircle(ballX, ballY, BALL_R * 1.7f, 24);
    glColor3f(1.0f, 0.82f, 0.20f);
    drawCircle(ballX, ballY, BALL_R, 24);
    glColor3f(1.0f, 0.95f, 0.65f);
    drawCircle(ballX - 1.5f, ballY + 1.5f, BALL_R * 0.65f, 18);
    glColor4f(1, 1, 1, 0.9f);
    drawCircle(ballX - 3, ballY + 3, BALL_R * 0.28f, 10);
}

void drawParticles() {
    for (size_t i = 0; i < particles.size(); i++) {
        const Particle& p = particles[i];
        glColor4f(p.r, p.g, p.b, std::min(1.0f, p.life / p.maxLife * 1.3f));
        drawRect(p.x - p.size / 2, p.y - p.size / 2, p.size, p.size);
    }
}

// ---------- scoreboard ----------
void drawPanel(float x, float y, float w, float h, const std::string& title) {
    glColor4f(0, 0, 0, 0.45f);
    fillRoundRect(x + 2, y - 2, w, h, 8);
    glColor4f(0.06f, 0.08f, 0.19f, 0.96f);
    fillRoundRect(x, y, w, h, 8);
    glColor4f(1, 1, 1, 0.07f);
    fillRoundRect(x + 3, y + h / 2, w - 6, h / 2 - 3, 6);
    glLineWidth(1.6f);
    glColor3f(0.88f, 0.72f, 0.26f);
    strokeRoundRect(x, y, w, h, 8);
    glLineWidth(1.0f);
    glColor3f(1.0f, 0.85f, 0.35f);
    drawText(title, x + 10, y + h - 14, GLUT_BITMAP_HELVETICA_10);
}

void drawHUD() {
    // bar background
    glBegin(GL_QUADS);
    glColor4f(0.03f, 0.04f, 0.11f, 0.97f); glVertex2f(0, PLAY_TOP); glVertex2f(WIN_W, PLAY_TOP);
    glColor4f(0.09f, 0.11f, 0.24f, 0.97f); glVertex2f(WIN_W, WIN_H); glVertex2f(0, WIN_H);
    glEnd();
    glLineWidth(2.0f);
    glColor3f(0.88f, 0.72f, 0.26f);
    glBegin(GL_LINES);
    glVertex2f(0, PLAY_TOP);
    glVertex2f(WIN_W, PLAY_TOP);
    glEnd();
    glLineWidth(1.0f);

    float py = PLAY_TOP + 8, ph = 46;

    // --- SCORE ---
    drawPanel(10, py, 172, ph, "SCORE");
    glColor3f(1, 1, 1);
    drawText(pad6(score), 20, py + 9, GLUT_BITMAP_TIMES_ROMAN_24);
    glColor3f(1.0f, 0.85f, 0.35f);
    drawText("pts", 142, py + 11, GLUT_BITMAP_HELVETICA_12);

    // --- BEST ---
    drawPanel(190, py, 122, ph, "BEST");
    glColor3f(0.55f, 1.0f, 0.65f);
    drawText(pad6(bestScore), 200, py + 9, GLUT_BITMAP_TIMES_ROMAN_24);

    // --- LEVEL + progress ---
    drawPanel(320, py, 196, ph, "LEVEL " + toStr(level) + " / " + toStr(MAX_LEVEL) + "  -  " + LEVEL_NAME[level]);
    float frac = 1.0f - (float)aliveBricks() / (float)std::max(1, totalBricks);
    float bx = 330, by = py + 9, bw = 140, bh = 12;
    glColor3f(0.02f, 0.03f, 0.08f);
    fillRoundRect(bx, by, bw, bh, 5);
    if (frac > 0.01f) {
        glBegin(GL_QUADS);
        glColor3f(0.15f, 0.65f, 0.30f); glVertex2f(bx + 1, by + 1); glVertex2f(bx + 1, by + bh - 1);
        glColor3f(0.55f, 1.00f, 0.50f); glVertex2f(bx + 1 + (bw - 2) * frac, by + bh - 1); glVertex2f(bx + 1 + (bw - 2) * frac, by + 1);
        glEnd();
    }
    glColor4f(1, 1, 1, 0.25f);
    drawRect(bx + 2, by + bh / 2, (bw - 4) * frac, 2);
    glColor3f(0.88f, 0.72f, 0.26f);
    strokeRoundRect(bx, by, bw, bh, 5);
    glColor3f(1, 1, 1);
    drawText(toStr((int)(frac * 100)) + "%", bx + bw + 6, by + 1, GLUT_BITMAP_HELVETICA_12);

    // --- LIVES ---
    drawPanel(524, py, 160, ph, "LIVES");
    for (int i = 0; i < 5; i++) {
        float hx = 540 + i * 28.0f, hy = py + 17;
        if (i < lives) {
            glColor4f(0.95f, 0.2f, 0.4f, 0.28f);
            drawCircle(hx, hy + 1, 12, 16);
            glColor3f(0.98f, 0.25f, 0.45f);
        } else {
            glColor4f(0.35f, 0.38f, 0.5f, 0.55f);
        }
        drawHeart(hx, hy, 9);
    }

    // --- STATUS ---
    drawPanel(692, py, 98, ph, "STATUS");
    glColor3f(0.85f, 0.88f, 1.0f);
    drawText(soundOn ? "Sound: ON" : "Sound: OFF", 702, py + 17, GLUT_BITMAP_HELVETICA_10);
    bool wide = batW > BAT_W_DEFAULT + 0.5f;
    bool fast = ballSpeed > baseSpeed + 0.01f;
    if (!wide && !fast) {
        glColor3f(0.5f, 0.55f, 0.7f);
        drawText("No bonus", 702, py + 6, GLUT_BITMAP_HELVETICA_10);
    } else {
        if (wide) { glColor3f(0.35f, 0.6f, 1.0f); drawText("WIDE", 702, py + 6, GLUT_BITMAP_HELVETICA_10); }
        if (fast) { glColor3f(1.0f, 0.4f, 0.35f); drawText("FAST", 742, py + 6, GLUT_BITMAP_HELVETICA_10); }
    }
}

void drawGameScene() {
    for (size_t i = 0; i < bricks.size(); i++)
        if (bricks[i].alive) drawBrick(bricks[i]);

    for (size_t i = 0; i < powerups.size(); i++)
        drawPowerUp(powerups[i]);

    drawParticles();
    drawBatAt(batX, batW);
    drawBall();
    drawHUD();

    if (!launched && state == STATE_PLAYING) {
        float a = 0.55f + 0.45f * sinf(gTime * 5.0f);
        glColor4f(1, 1, 1, a);
        drawTextCentered("Press SPACE to launch the ball", 75, GLUT_BITMAP_HELVETICA_12);
    }

    // level banner
    if (bannerTimer > 0 && state == STATE_PLAYING) {
        float a = std::min(1.0f, bannerTimer / 35.0f);
        glColor4f(0.3f, 0.8f, 1.0f, 0.25f * a);
        drawStrokeCentered("LEVEL " + toStr(level), 285, 0.42f, 9.0f);
        glColor4f(1, 1, 1, a);
        drawStrokeCentered("LEVEL " + toStr(level), 285, 0.42f, 2.5f);
        glColor4f(1.0f, 0.85f, 0.35f, a);
        drawTextCentered(std::string("Difficulty: ") + LEVEL_NAME[level], 255, GLUT_BITMAP_HELVETICA_18);
    }
}

void drawDim(float a) {
    glColor4f(0, 0, 0, a);
    drawRect(0, 0, WIN_W, WIN_H);
}

void drawDialog(float w, float h, float r, float g, float b) {
    float x = (WIN_W - w) / 2.0f, y = (WIN_H - h) / 2.0f;
    glColor4f(0, 0, 0, 0.5f);
    fillRoundRect(x + 4, y - 4, w, h, 16);
    glColor4f(0.05f, 0.07f, 0.17f, 0.95f);
    fillRoundRect(x, y, w, h, 16);
    glColor4f(1, 1, 1, 0.05f);
    fillRoundRect(x + 5, y + h / 2, w - 10, h / 2 - 5, 12);
    glLineWidth(2.5f);
    glColor3f(r, g, b);
    strokeRoundRect(x, y, w, h, 16);
    glLineWidth(1.0f);
}

void updateMenuBall() {
    menuBX += menuVX;
    menuBY += menuVY;
    if (menuBX < BALL_R)         { menuBX = BALL_R;         menuVX = fabsf(menuVX); }
    if (menuBX > WIN_W - BALL_R) { menuBX = WIN_W - BALL_R; menuVX = -fabsf(menuVX); }
    if (menuBY > 125)            { menuBY = 125;            menuVY = -fabsf(menuVY); }
    if (menuBY < BAT_Y + BAT_H + BALL_R) { menuBY = BAT_Y + BAT_H + BALL_R; menuVY = fabsf(menuVY); }
}

void drawStartScreen() {
    for (size_t i = 0; i < menuBricks.size(); i++)
        drawBrick(menuBricks[i]);

    // glowing animated title
    float pulse = 0.5f + 0.5f * sinf(gTime * 2.0f);
    glColor4f(0.2f, 0.7f, 1.0f, 0.10f + 0.10f * pulse);
    drawStrokeCentered("BRICK BREAKER", 400, 0.55f, 11.0f);
    glColor4f(0.4f, 0.85f, 1.0f, 0.35f);
    drawStrokeCentered("BRICK BREAKER", 400, 0.55f, 6.0f);
    glColor3f(1, 1, 1);
    drawStrokeCentered("BRICK BREAKER", 400, 0.55f, 2.5f);

    glColor3f(1.0f, 0.85f, 0.35f);
    drawTextCentered("Welcome to Brick Breaker", 362, GLUT_BITMAP_TIMES_ROMAN_24);

    glColor4f(1.0f, 1.0f, 0.5f, 0.55f + 0.45f * sinf(gTime * 4.0f));
    drawTextCentered("Press ENTER to start", 312);

    glColor3f(0.82f, 0.86f, 1.0f);
    drawTextCentered("LEFT / RIGHT : move bat      SPACE : launch ball", 262, GLUT_BITMAP_HELVETICA_12);
    drawTextCentered("P : pause / resume      M : mute      ESC : exit", 243, GLUT_BITMAP_HELVETICA_12);

    glColor3f(1.0f, 0.6f, 0.7f);
    drawTextCentered("Heart = extra life   |   Blue = bigger bat   |   Red = faster ball", 212, GLUT_BITMAP_HELVETICA_12);

    glColor3f(0.7f, 0.78f, 0.95f);
    drawTextCentered("CSE 402 - Computer Graphics & Image Processing Lab", 175, GLUT_BITMAP_HELVETICA_12);
    drawTextCentered("Humayra Akther Khan Rumi   |   Orthi Deb Sithi", 157, GLUT_BITMAP_HELVETICA_12);

    // demo bat + ball
    float savedBX = ballX, savedBY = ballY;
    bool savedL = launched;
    ballX = menuBX; ballY = menuBY; launched = false;
    drawBatAt(menuBX, BAT_W_DEFAULT);
    drawBall();
    ballX = savedBX; ballY = savedBY; launched = savedL;
}

void drawEndScreen(bool won) {
    drawGameScene();
    drawDim(0.55f);

    if (won) drawDialog(460, 250, 0.4f, 1.0f, 0.5f);
    else     drawDialog(460, 250, 1.0f, 0.35f, 0.35f);

    if (won) {
        glColor3f(0.4f, 1.0f, 0.55f);
        drawStrokeCentered("YOU WIN!", 360, 0.5f, 3.0f);
        glColor3f(1, 1, 1);
        drawTextCentered("All 3 levels cleared!", 335, GLUT_BITMAP_HELVETICA_18);
    } else {
        glColor3f(1.0f, 0.35f, 0.35f);
        drawStrokeCentered("GAME OVER", 360, 0.5f, 3.0f);
        glColor3f(1, 1, 1);
        drawTextCentered("You ran out of lives", 335, GLUT_BITMAP_HELVETICA_18);
    }

    glColor3f(1.0f, 0.85f, 0.35f);
    drawTextCentered("Final Score: " + toStr(score), 298, GLUT_BITMAP_TIMES_ROMAN_24);
    glColor3f(0.8f, 0.85f, 1.0f);
    drawTextCentered("Best Score: " + toStr(bestScore), 272, GLUT_BITMAP_HELVETICA_18);
    if (newBest) {
        glColor3f(0.5f, 1.0f, 0.6f);
        drawTextCentered("* NEW HIGH SCORE! *", 248, GLUT_BITMAP_HELVETICA_18);
    }
    glColor4f(1.0f, 1.0f, 0.5f, 0.55f + 0.45f * sinf(gTime * 4.0f));
    drawTextCentered("Press ENTER to play again", 222, GLUT_BITMAP_HELVETICA_18);
}

void display() {
    glClear(GL_COLOR_BUFFER_BIT);
    drawBackground();

    if (state == STATE_START) {
        drawStartScreen();
    } else if (state == STATE_PLAYING) {
        drawGameScene();
    } else if (state == STATE_PAUSED) {
        drawGameScene();
        drawDim(0.55f);
        drawDialog(340, 140, 0.4f, 0.8f, 1.0f);
        glColor3f(1, 1, 1);
        drawStrokeCentered("PAUSED", 310, 0.4f, 2.5f);
        glColor3f(0.8f, 0.85f, 1.0f);
        drawTextCentered("Press P to resume", 276, GLUT_BITMAP_HELVETICA_18);
    } else if (state == STATE_GAMEOVER) {
        drawEndScreen(false);
    } else if (state == STATE_WIN) {
        drawEndScreen(true);
    }

    glutSwapBuffers();
}

// ============================================================
//                    INPUT / MAIN LOOP
// ============================================================
void keyboard(unsigned char key, int, int) {
    switch (key) {
    case 27:
        exit(0);
        break;
    case 13:   // ENTER
        if (state == STATE_START || state == STATE_GAMEOVER || state == STATE_WIN)
            newGame();
        break;
    case 'p':
    case 'P':
        if (state == STATE_PLAYING)      { state = STATE_PAUSED; stopMusic(); }
        else if (state == STATE_PAUSED)  { state = STATE_PLAYING; startMusic(); }
        break;
    case ' ':
        if (state == STATE_PLAYING) launchBall();
        break;
    case 'm':
    case 'M':
        soundOn = !soundOn;
        if (!soundOn) stopMusic();
        else if (state == STATE_PLAYING) startMusic();
        break;
    }
}

void specialDown(int key, int, int) {
    if (key == GLUT_KEY_LEFT)  leftHeld = true;
    if (key == GLUT_KEY_RIGHT) rightHeld = true;
}

void specialUp(int key, int, int) {
    if (key == GLUT_KEY_LEFT)  leftHeld = false;
    if (key == GLUT_KEY_RIGHT) rightHeld = false;
}

void timer(int) {
    gTime += 1.0f / 60.0f;
    updateBackground();
    updateParticles();

    if (state == STATE_PLAYING) {
        updateGame();
        if (bannerTimer > 0) bannerTimer--;
    } else if (state == STATE_START) {
        updateMenuBall();
    }

    glutPostRedisplay();
    glutTimerFunc(16, timer, 0);   // ~60 FPS
}

void reshape(int w, int h) {
    glViewport(0, 0, w, h);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0, WIN_W, 0, WIN_H);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
}

void initMenuBricks() {
    menuBricks.clear();
    float totalW = BRICK_COLS * (BRICK_W + BRICK_GAP) - BRICK_GAP;
    float left = (WIN_W - totalW) / 2.0f;
    for (int r = 0; r < 2; r++)
        for (int c = 0; c < BRICK_COLS; c++) {
            Brick b;
            int ci = (r * 3 + c) % 6;
            makeBrick(b, left + c * (BRICK_W + BRICK_GAP), 540 - r * (BRICK_H + BRICK_GAP),
                      ROW_COLORS[ci][0], ROW_COLORS[ci][1], ROW_COLORS[ci][2]);
            menuBricks.push_back(b);
        }
}

int main(int argc, char** argv) {
    srand((unsigned)time(NULL));

    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB);
    glutInitWindowSize(WIN_W, WIN_H);
    glutInitWindowPosition(200, 60);
    glutCreateWindow("Brick Breaker");

    glClearColor(0.02f, 0.03f, 0.09f, 1.0f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    glEnable(GL_POINT_SMOOTH);
    glHint(GL_LINE_SMOOTH_HINT, GL_NICEST);

    initBackground();
    initMenuBricks();
    initSound();
    startMusic();

    glutIgnoreKeyRepeat(1);
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyboard);
    glutSpecialFunc(specialDown);
    glutSpecialUpFunc(specialUp);
    glutTimerFunc(16, timer, 0);

    glutMainLoop();
    return 0;
}
