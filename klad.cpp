// KLAD ("Treasure") - Linux terminal port
//
// Original: Radio-86RK, 8080 assembler, Riga 1987, version 1.4,
// author E.I. Puisis-Puishe. This port was produced by disassembling KLAD.RK
// and re-implementing every routine one-to-one; comments give the original
// addresses so behaviour can be checked against the binary.
//
// Build:  g++ -std=c++17 -O2 -o klad klad.cpp
// Run:    ./klad [--ascii] [--color] [--sticky] [--level N] [--hold MS] [--repeat-delay MS]

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <chrono>
#include <thread>
#include <csignal>
#include <termios.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <sys/select.h>

#include "levels.inc"
#include "title.inc"
#include "title_en.inc"

// ---------------------------------------------------------------------------
// Tile indices (the values stored in the level map at 0x0243)
// ---------------------------------------------------------------------------
enum : uint8_t {
    T_EMPTY = 0x00, T_CONCRETE = 0x01, T_LADDER = 0x02, T_DOOR_L = 0x03,
    T_DOOR_R = 0x04, T_WATER = 0x05, T_BRIDGE = 0x06, T_CHEST = 0x07,
    T_CHEST_KEY = 0x08, T_LOCK_L = 0x09, T_LOCK_R = 0x0A, T_WOOD = 0x0B,
    T_WOOD_HIT1 = 0x0C, T_WOOD_HIT2 = 0x0D, T_HOLE = 0x0E, T_HOLE_2 = 0x0F,
    T_HOLE_3 = 0x10, T_OPEN_DOOR = 0x11, T_KEY = 0x12, T_PLAYER = 0x13,
    T_CANNIBAL = 0x14, T_SHOT = 0x15
};

// ---------------------------------------------------------------------------
// Display: Radio-86RK character code -> terminal glyph and colour
// ---------------------------------------------------------------------------
static bool g_ascii = false, g_color = false;   // black and white by default

struct Glyph { const char* u; const char* a; int fg; bool bold; };

static Glyph rkGlyph(uint8_t ch) {
    switch (ch) {
    case 0x20: return {" ", " ", 7, false};
    case 0x68: return {"X", "X", 1, false};             // concrete wall (Cyrillic Х)
    case 0x23: return {"#", "#", 3, false};             // ladder
    case 0x5D: return {"]", "]", 6, true};              // door
    case 0x5B: return {"[", "[", 6, true};              // door
    case 0x5E: return {"≈", "^", 4, true};         // water
    case 0x1C: return {"═", "=", 3, true};         // bridge
    case 0x14: return {"▫", "$", 3, false};        // chest
    case 0x25: return {"%", "%", 1, false};             // wooden wall
    case 0x3A: return {":", ":", 1, false};
    case 0x2E: return {".", ".", 1, false};
    case 0x11: return {"¦", "'", 6, false};        // opened door
    case 0x1E: return {"♦", "k", 3, true};         // treasure / key
    case 0x09: return {"ጰ", "@", 2, true};         // you (single-width human figure)
    case 0x0B: return {"Ϯ", "&", 1, true};         // cannibal (Ж in the original)
    case 0x2D: return {"-", "-", 5, true};              // shot
    case 0x3D: return {"~", "~", 4, false};             // decorative (under water)
    default: {
        static char buf[256][2];
        buf[ch][0] = (ch >= 0x20 && ch < 0x7F) ? (char)ch : '?';
        buf[ch][1] = 0;
        return {buf[ch], buf[ch], 7, false};
    }
    }
}

static std::string glyphStr(uint8_t tile) {
    Glyph g = rkGlyph(tile < 30 ? kTileChar[tile] : 0x3F);
    std::string s;
    if (g_color) {
        char b[24];
        snprintf(b, sizeof b, "\x1b[%d;3%dm", g.bold ? 1 : 0, g.fg);
        s += b;
    }
    s += g_ascii ? g.a : g.u;
    return s;
}

// ---------------------------------------------------------------------------
// Terminal
// ---------------------------------------------------------------------------
static termios g_oldTerm;
static bool g_termSet = false;

static void termRestore() {
    if (!g_termSet) return;
    fputs("\x1b[0m\x1b[?25h\x1b[?1049l", stdout);
    fflush(stdout);
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &g_oldTerm);
    g_termSet = false;
}
static void onSignal(int sig) { termRestore(); signal(sig, SIG_DFL); raise(sig); }

static void termInit() {
    tcgetattr(STDIN_FILENO, &g_oldTerm);
    termios t = g_oldTerm;
    t.c_lflag &= ~(ICANON | ECHO);
    t.c_cc[VMIN] = 0; t.c_cc[VTIME] = 0;
    tcsetattr(STDIN_FILENO, TCSAFLUSH, &t);
    g_termSet = true;
    atexit(termRestore);
    signal(SIGINT, onSignal); signal(SIGTERM, onSignal);
    signal(SIGHUP, onSignal); signal(SIGQUIT, onSignal);
    fputs("\x1b[?1049h\x1b[?25l\x1b[0m\x1b[2J", stdout);
    fflush(stdout);
}

// Radio-86RK keyboard codes produced by the monitor routine F81B
enum : uint8_t {
    K_NONE = 0xFF, K_LEFT = 0x08, K_RIGHT = 0x18, K_UP = 0x19, K_DOWN = 0x1A,
    K_FIRE_L = 0x51 /* Q */, K_FIRE_R = 0x5E /* ^ */, K_NEXT = 0x2E /* . */,
    K_QUIT = 0x3A /* : */, K_STOP = 0xFE /* port-only: space (sticky mode) */
};

static std::vector<uint8_t> g_inbuf;

static bool waitInput(int ms) {
    fd_set fs; FD_ZERO(&fs); FD_SET(STDIN_FILENO, &fs);
    timeval tv{ms / 1000, (ms % 1000) * 1000};
    return select(STDIN_FILENO + 1, &fs, nullptr, nullptr, &tv) > 0;
}
static bool waitInputUs(long long us) {
    fd_set fs; FD_ZERO(&fs); FD_SET(STDIN_FILENO, &fs);
    timeval tv{(time_t)(us / 1000000), (suseconds_t)(us % 1000000)};
    return select(STDIN_FILENO + 1, &fs, nullptr, nullptr, &tv) > 0;
}
static void fillInput() {
    unsigned char b[256];
    for (;;) {
        ssize_t n = read(STDIN_FILENO, b, sizeof b);
        if (n <= 0) break;
        g_inbuf.insert(g_inbuf.end(), b, b + n);
    }
}

// Translate raw terminal bytes into RK key codes.
static void pollKeys(std::vector<uint8_t>& out) {
    fillInput();
    size_t i = 0;
    auto& in = g_inbuf;
    while (i < in.size()) {
        uint8_t c = in[i];
        if (c == 0x1B) {
            if (i + 1 >= in.size()) {            // lone ESC? wait briefly
                if (waitInput(30)) { fillInput(); continue; }
                out.push_back(K_QUIT); i++; continue;
            }
            if (in[i + 1] == '[' || in[i + 1] == 'O') {
                size_t j = i + 2;
                while (j < in.size() && !(in[j] >= 0x40 && in[j] <= 0x7E)) j++;
                if (j >= in.size()) {
                    if (waitInput(30)) { fillInput(); continue; }
                    in.clear(); return;
                }
                switch (in[j]) {
                case 'A': out.push_back(K_UP); break;
                case 'B': out.push_back(K_DOWN); break;
                case 'C': out.push_back(K_RIGHT); break;
                case 'D': out.push_back(K_LEFT); break;
                }
                i = j + 1; continue;
            }
            out.push_back(K_QUIT); i++; continue;
        }
        if (c == 0xD0 || c == 0xD1) {             // Cyrillic keyboard layout
            if (i + 1 >= in.size()) break;
            uint16_t u = (uint16_t)(c << 8 | in[i + 1]);
            switch (u) {
            case 0xD0B9: case 0xD099:             // й Й  (Q key)
            case 0xD18F: case 0xD0AF:             // я Я  (Z key; RK key "Я")
                out.push_back(K_FIRE_L); break;
            case 0xD186: case 0xD0A6:             // ц Ц  (W key)
            case 0xD187: case 0xD0A7:             // ч Ч  (X key; RK key "Ч")
                out.push_back(K_FIRE_R); break;
            }
            i += 2; continue;
        }
        switch (c) {
        case 'q': case 'Q': case 'z': case 'Z': out.push_back(K_FIRE_L); break;
        case '^': case 'w': case 'W': case 'x': case 'X': out.push_back(K_FIRE_R); break;
        case 'h': out.push_back(K_LEFT); break;
        case 'l': out.push_back(K_RIGHT); break;
        case 'k': out.push_back(K_UP); break;
        case 'j': out.push_back(K_DOWN); break;
        case '.': out.push_back(K_NEXT); break;
        case ':': case 3: out.push_back(K_QUIT); break;
        case ' ': out.push_back(K_STOP); break;
        default: if (c >= '0' && c <= '9') out.push_back(c);
        }
        i++;
    }
    in.erase(in.begin(), in.begin() + i);
}

static void waitAnyKey() {            // monitor F803
    for (;;) {
        fillInput();
        if (!g_inbuf.empty()) { g_inbuf.clear(); return; }
        waitInput(100);
    }
}

// ---------------------------------------------------------------------------
// Game state. Names follow the original memory locations.
// ---------------------------------------------------------------------------
static const int ROWS = 25, COLS = 64;

static uint8_t level = 0;              // 0240
static uint8_t mapT[ROWS * COLS];      // 0243..0882
static uint8_t prm[13];                // 08B1..08BD level parameters
static uint8_t prow, pcol;             // 0AD4, 0AD5 player position
static uint8_t pfallCnt = 1;           // 0AD6
static uint8_t pWasFalling = 0;        // 0AD7
static uint8_t key = K_NONE;           // 0AD8
static uint8_t keys = 0;               // 0AD9 number of keys carried

struct Cannibal { uint8_t row, col, flag, cnt; };
static Cannibal slot[4] = {{5, 8, 0, 2}, {0, 0, 0, 1}, {0, 0, 0, 2}, {0, 0, 0, 0}};  // 0FB0
static uint8_t aRow, aCol, aFlag, aCnt, nRow, nCol;   // 0FAA..0FAF (current cannibal)
static uint8_t respawn[4] = {0, 0, 0, 0};             // 1164..1167
static uint8_t restartFlag = 0;                        // 11C3

struct Hole { uint8_t active, timer, row, col; };
static Hole holes[100];                // 120F
static uint8_t holeTick = 0;           // 13A3
static uint8_t shotR = 0, shotL = 0;   // 159B, 159C
static uint8_t shotLRow, shotLCol;     // 159D
static uint8_t shotRRow, shotRCol;     // 159F
static uint8_t delayUnits = 0x29;      // 15C6 (speed 5)

// Video memory (tile index per cell) and what is on the terminal
static uint8_t vram[ROWS][COLS];
static uint8_t shown[ROWS][COLS];
static bool fullRedraw = true;
static bool beepPending = false;

// 08BE: map cell address with the original's clamping
static uint8_t& M(uint8_t b, uint8_t c) {
    if (b >= 0x18) b = 0x18;
    if (c >= 0x3F) c = 0x3F;
    return mapT[b * COLS + c];
}

// 11C4: put a tile on screen at (b,c)
static void draw(uint8_t b, uint8_t c, uint8_t tile) {
    if (b == 0xFF) return;                   // would scribble outside video RAM
    if (b > 24) b = 24;
    if (c > 63) c = 63;
    vram[b][c] = tile;
}

// ---------------------------------------------------------------------------
// Level loading (0100, 088E, 089F)
// ---------------------------------------------------------------------------
static void loadLevel() {
    memset(mapT, 0, sizeof mapT);                    // 088E
    memset(vram, 0, sizeof vram);                    // clear screen (1F)
    const uint8_t* p = kLevels[level];
    while (*p) {
        uint8_t t = p[0], r1 = p[1], r2 = p[2], c1 = p[3], c2 = p[4];
        p += 5;
        for (uint8_t r = r1;; r++) {
            for (uint8_t c = c1;; c++) {
                M(r, c) = t;
                draw(r, c, t);
                if (c == c2) break;
            }
            if (r == r2) break;
        }
    }
    memcpy(prm, p + 1, 13);                          // 089F
}

// 1896: open a chest containing a key
static void takeKey(uint8_t& cell) {
    keys++;
    cell = T_KEY;
    beepPending = true;                              // F809 with 07h
}

static inline bool passable(uint8_t t) { return t >= T_HOLE; }

// ---------------------------------------------------------------------------
// 08EB: player movement
// ---------------------------------------------------------------------------
static void playerFallStep(uint8_t B, uint8_t C) {   // 0919
    B--;
    draw(B, C, M(B, C));
    B++;
    pfallCnt = (pfallCnt + 1) & 3;
    if (pfallCnt == 0) B--;
    prow = B;
    draw(B, C, T_PLAYER);
    pWasFalling = T_PLAYER;
    uint8_t& m = M(B, C);
    if (m == T_CHEST) m = T_EMPTY;
    else if (m == T_CHEST_KEY) { m = T_KEY; keys++; }
}

static void playerMove() {
    uint8_t B = prow, C = pcol;
    if (M(B, C) != T_LADDER) {
        B++;
        uint8_t t = M(B, C);
        if (t == T_EMPTY || t == T_CHEST || t == T_CHEST_KEY || t == T_WATER || passable(t)) {
            playerFallStep(B, C);
            return;
        }
        if (pWasFalling && t == T_BRIDGE) {           // 0953: drop through a bridge
            playerFallStep(B, C);
            return;
        }
        B--;
    }
    pWasFalling = 0;                                 // 0961

    switch (key) {
    case K_LEFT: {                                   // 097F
        C--;
        uint8_t& m = M(B, C);
        uint8_t t = m;
        if (t == T_EMPTY || t == T_LADDER || t == T_BRIDGE || t == T_WATER) {}
        else if (t == T_DOOR_L) m = T_OPEN_DOOR;
        else if (t == T_CHEST) m = T_EMPTY;
        else if (t == T_CHEST_KEY) takeKey(m);
        else if (t == T_LOCK_L) { if (!keys) return; keys--; m = T_OPEN_DOOR; }
        else if (!passable(t)) return;
        C++; draw(B, C, M(B, C)); C--;                 // 09D0
        draw(B, C, T_PLAYER);
        pcol = C;
        return;
    }
    case K_RIGHT: {                                  // 09E3
        C++;
        uint8_t& m = M(B, C);
        uint8_t t = m;
        if (t == T_EMPTY || t == T_LADDER || t == T_BRIDGE || t == T_WATER) {}
        else if (t == T_DOOR_R) m = T_OPEN_DOOR;
        else if (t == T_CHEST) m = T_EMPTY;
        else if (t == T_CHEST_KEY) takeKey(m);
        else if (t == T_LOCK_R) { if (!keys) return; keys--; m = T_OPEN_DOOR; }
        else if (!passable(t)) return;
        C--; draw(B, C, M(B, C)); C++;                 // 0A34
        draw(B, C, T_PLAYER);
        pcol = C;
        return;
    }
    case K_UP: {                                     // 0A49
        if (M(B, C) != T_LADDER) return;
        B--;
        uint8_t& m = M(B, C);
        uint8_t t = m;
        if (t == T_EMPTY || t == T_LADDER || t == T_WATER) {}
        else if (t == T_CHEST) m = T_EMPTY;
        else if (t == T_CHEST_KEY) takeKey(m);
        else if (!passable(t)) return;
        B++; draw(B, C, M(B, C)); B--;
        draw(B, C, T_PLAYER);
        prow = B;
        return;
    }
    case K_DOWN: {                                   // 0A94
        B++;
        uint8_t& m = M(B, C);
        uint8_t t = m;
        if (t == T_EMPTY || t == T_LADDER || t == T_WATER) {}
        else if (t == T_CHEST) m = T_EMPTY;
        else if (t == T_CHEST_KEY) takeKey(m);
        else if (!passable(t)) return;
        B--; draw(B, C, M(B, C)); B++;
        draw(B, C, T_PLAYER);
        prow = B;
        return;
    }
    default: return;
    }
}

// ---------------------------------------------------------------------------
// 0E4A: cannibal AI for the "current" cannibal
// ---------------------------------------------------------------------------
static inline bool canWalk(uint8_t t) {      // used for horizontal moves
    return t == T_EMPTY || t == T_LADDER || t == T_WATER || t == T_BRIDGE ||
           t == T_CHEST || t == T_CHEST_KEY || passable(t);
}
static inline bool canFallOrClimb(uint8_t t) {
    return t == T_EMPTY || t == T_LADDER || t == T_WATER ||
           t == T_CHEST || t == T_CHEST_KEY || passable(t);
}

static void cannibalStep(uint8_t B, uint8_t C) {   // 0ED5 / 0EE2 helpers
    nRow = B; nCol = C;
}

static void cannibalAI() {
    uint8_t B = aRow, C = aCol;
    if (M(B, C) != T_LADDER) {
        B++;
        uint8_t t = M(B, C);
        if (t == T_EMPTY || t == T_WATER || t == T_CHEST || t == T_CHEST_KEY || passable(t)) {
            nRow = B; nCol = C; aFlag = 1;          // 0E8C: falling
            return;
        }
        B--;
        if (aFlag && M(B + 1, C) == T_BRIDGE) {     // fall through a bridge
            nRow = B + 1; nCol = C; aFlag = 1;
            return;
        }
    }
    aFlag = 0;                                       // 0E9A: chase the player
    uint8_t D = prow, E = pcol;

    if (E < C) {                                     // try left
        if (canWalk(M(B, C - 1))) {
            C--;
            aCnt = (aCnt + 1) & 3;
            if (aCnt == 0) C++;
            cannibalStep(B, C);
            return;
        }
    }
    if (C < E) {                                     // 0EEB: try right
        if (canWalk(M(B, C + 1))) {
            C++;
            aCnt = (aCnt + 1) & 3;
            if (aCnt == 0) C--;
            cannibalStep(B, C);
            return;
        }
    }
    if (D < B && M(B, C) == T_LADDER) {              // 0F2B: climb up
        if (canFallOrClimb(M(B - 1, C))) {
            B--;
            aCnt = (aCnt + 1) & 3;
            if (aCnt == 0) B++;
            cannibalStep(B, C);
            return;
        }
    }
    if (B < D) {                                     // 0F6F: go down
        if (canFallOrClimb(M(B + 1, C))) {
            B++;
            aCnt = (aCnt + 1) & 3;
            if (aCnt == 0) B--;
            cannibalStep(B, C);
            return;
        }
    }
    cannibalStep(B, C);
}

// 0FC0: don't walk into another cannibal
static void cannibalCollide() {
    for (auto& s : slot)
        if (s.row == nRow && s.col == nCol) { nRow = aRow; nCol = aCol; return; }
}

// 1039: process the cannibals
static void cannibals() {
    int count = prm[10];
    for (int i = 0; i < 4; i++) {
        if (i > 0 && count < i + 1) return;
        aRow = nRow = slot[i].row;
        aCol = nCol = slot[i].col;
        aFlag = slot[i].flag;
        aCnt = slot[i].cnt;
        if (respawn[i]) { respawn[i]++; continue; }
        cannibalAI();
        cannibalCollide();
        draw(aRow, aCol, M(aRow, aCol));             // 1004
        draw(nRow, nCol, T_CANNIBAL);
        if (M(nRow, nCol) == T_WATER) {              // 1021: drowned
            draw(nRow, nCol, T_WATER);
            respawn[i] = 0xD0;
            slot[i].row = prm[2 + 2 * i];
            slot[i].col = prm[3 + 2 * i];
        } else {
            slot[i] = {nRow, nCol, aFlag, aCnt};
        }
    }
}

// 1181: caught by a cannibal?
static void checkCaught() {
    restartFlag = 0;
    for (auto& s : slot)
        if (s.row == prow && s.col == pcol) { restartFlag = 1; return; }
}

// ---------------------------------------------------------------------------
// Wooden-wall damage table (1460, 13A4)
// ---------------------------------------------------------------------------
static int holeFind(uint8_t B, uint8_t C) {
    for (int i = 0; i < 100; i++)
        if (holes[i].active && holes[i].row == B && holes[i].col == C) return i;
    for (int i = 0; i < 100; i++)
        if (!holes[i].active) { holes[i] = {1, holes[i].timer, B, C}; return i; }
    return -1;
}

static void hitWood(uint8_t B, uint8_t C) {          // 14F8
    int i = holeFind(B, C);
    if (i < 0) return;
    uint8_t a = holes[i].timer + 0x1E;
    if (a >= 0x3B) a = 0x7F;
    holes[i].timer = a;
}

static void holesUpdate() {                          // 13A4
    for (auto& h : holes) {
        if (!h.active) continue;
        uint8_t a = h.timer - 1;
        if (holeTick & 7) a++;
        h.timer = a;
        uint8_t tile;
        if (a & 0x80) {
            a &= 0x7F;
            if (a == 0) tile = 0xFF;
            else if (a < 0x1E) tile = T_HOLE_3;
            else if (a < 0x3C) tile = T_HOLE_2;
            else { h.timer = a | 0x80; tile = T_HOLE; }
        } else {
            if (a == 0) tile = 0xFF;
            else if (a < 0x1E) tile = T_WOOD_HIT1;
            else if (a < 0x3C) tile = T_WOOD_HIT2;
            else { h.timer = a | 0x80; tile = T_HOLE; }
        }
        if (tile == 0xFF) {                          // 13DF: wall grows back
            h.active = 0; h.timer = 0;
            tile = T_WOOD;
        }
        M(h.row, h.col) = tile;
        draw(h.row, h.col, tile);
    }
    draw(prow, pcol, T_PLAYER);
}

// 14B1: move the shot (only one per call; left has priority)
static bool shotStep(uint8_t& row, uint8_t& col, int dir) {
    uint8_t B = row, C = col;
    draw(B, C, M(B, C));
    C += dir;
    row = B; col = C;
    uint8_t t = M(B, C);
    if (t == T_CONCRETE) return false;
    if (t == T_WOOD || t == T_WOOD_HIT1 || t == T_WOOD_HIT2) { hitWood(B, C); return false; }
    draw(B, C, T_SHOT);
    return true;
}

static void shotsUpdate() {
    if (shotL) { if (!shotStep(shotLRow, shotLCol, -1)) shotL = 0; return; }
    if (shotR) { if (!shotStep(shotRRow, shotRCol, +1)) shotR = 0; }
}

static void shotsAndHoles() {                        // 1546
    if (key == K_FIRE_R && !shotR) { shotR = 1; shotRRow = prow; shotRCol = pcol; }
    if (key == K_FIRE_L && !shotL) { shotL = 1; shotLRow = prow; shotLCol = pcol; }
    shotsUpdate();
    holesUpdate();
    holeTick++;
}

// 15C7: level exit, skip key, quit key
static bool g_quit = false;
static void checkExit() {
    if (key == K_QUIT) { g_quit = true; return; }
    if (key == K_NEXT || (prow == prm[11] && pcol == prm[12])) {
        level++;
        if (level >= kNumLevels) level = 0;
        restartFlag = 1;
    }
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------
static int g_originRow = 1, g_originCol = 1;

static void renderStatus() {
    char b[160];
    snprintf(b, sizeof b, "\x1b[%d;%dH\x1b[0m\x1b[K Level %2d/%d   Keys %d   Speed %d",
             g_originRow + ROWS, g_originCol, level + 1, kNumLevels, keys, (delayUnits - 1) / 8);
    fputs(b, stdout);
}

static void render() {
    std::string out;
    int lastR = -1, lastC = -1;
    std::string lastStyle;
    if (fullRedraw) out += "\x1b[0m\x1b[2J";
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++) {
            if (!fullRedraw && vram[r][c] == shown[r][c]) continue;
            shown[r][c] = vram[r][c];
            if (r != lastR || c != lastC) {
                char b[32];
                snprintf(b, sizeof b, "\x1b[%d;%dH", g_originRow + r, g_originCol + c);
                out += b;
            }
            out += glyphStr(vram[r][c]);
            lastR = r; lastC = c + 1;
        }
    fullRedraw = false;
    fputs(out.c_str(), stdout);
    renderStatus();
    if (beepPending) { fputc('\a', stdout); beepPending = false; }
    fflush(stdout);
}

static void layout() {
    winsize ws{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col && ws.ws_row) {
        g_originCol = ws.ws_col > COLS ? (ws.ws_col - COLS) / 2 + 1 : 1;
        g_originRow = ws.ws_row > ROWS + 1 ? (ws.ws_row - ROWS - 1) / 2 + 1 : 1;
    }
}

static void showTitle(const char* const* title) {
    std::string out = "\x1b[0m\x1b[2J";
    for (int r = 0; r < 25; r++) {
        char b[32];
        snprintf(b, sizeof b, "\x1b[%d;%dH", g_originRow + r, g_originCol);
        out += b;
        out += g_color ? "\x1b[0;32m" : "";
        for (const char* p = title[r]; *p;) {
            if (*p == '{') {
                int t = atoi(p + 1);
                out += glyphStr((uint8_t)t);
                out += g_color ? "\x1b[0;32m" : "";
                p = strchr(p, '}') + 1;
            } else if (g_ascii && !strncmp(p, "█", 3)) {
                out += '#'; p += 3;
            } else out += *p++;
        }
    }
    char b[200];
    snprintf(b, sizeof b, "\x1b[%d;%dH\x1b[0m"
             "Arrows - move,  Q/Z - fire left,  W/X/^ - fire right,  0-9 - speed,  Esc - quit",
             g_originRow + ROWS, g_originCol);
    out += b;
    fputs(out.c_str(), stdout);
    fflush(stdout);
}

// ---------------------------------------------------------------------------
// Main loop (0ADA)
// ---------------------------------------------------------------------------
#ifndef KLAD_TEST
static int g_holdMs = 120;//120;
static const auto kMinFrame = std::chrono::milliseconds(30);   // shortest frame after an early key
static bool g_sticky = false;
static int g_repeatDelayMs = -1;      // keyboard auto-repeat delay; -1 = detect
static const int kRepeatMargin = 80;  // slack on top of the repeat delay

// The desktop's keyboard auto-repeat delay (GNOME), or 500 ms, the usual default.
static int detectRepeatDelay() {
    int ms = 0;
    if (FILE* f = popen("gsettings get org.gnome.desktop.peripherals.keyboard delay 2>/dev/null", "r")) {
        char b[64] = {0};
        if (fgets(b, sizeof b, f)) {
            const char* p = b;
            while (*p && !(*p >= '0' && *p <= '9')) p++;
            ms = atoi(p);
        }
        pclose(f);
    }
    return ms >= 50 && ms <= 2000 ? ms : 500;
}

int main(int argc, char** argv) {
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--ascii") g_ascii = true;
        else if (a == "--color" || a == "--colour") g_color = true;
        else if (a == "--sticky") g_sticky = true;
        else if (a == "--level" && i + 1 < argc) {
            int n = atoi(argv[++i]);
            if (n < 1 || n > kNumLevels) { fprintf(stderr, "level must be 1..%d\n", kNumLevels); return 1; }
            level = (uint8_t)(n - 1);
        } else if (a == "--hold" && i + 1 < argc) g_holdMs = atoi(argv[++i]);
        else if (a == "--repeat-delay" && i + 1 < argc) g_repeatDelayMs = atoi(argv[++i]);
        else {
            printf("KLAD (Radio-86RK, Riga 1987) - terminal port\n\n"
                   "Usage: %s [options]\n"
                   "  --ascii     plain ASCII glyphs (close to the original font)\n"
                   "  --color     use colours (default is black and white)\n"
                   "  --sticky    keep moving in the last direction until SPACE/another key\n"
                   "  --level N   start at level N (1..%d)\n"
                   "  --hold MS   how long a key counts as held after a key event (default 120)\n"
                   "  --repeat-delay MS  keyboard auto-repeat delay (default: read from GNOME\n"
                   "              settings, else 500); turning while moving counts as held\n"
                   "              this long so the player does not stall. 0 = off\n\n"
                   "Keys: arrows (or h/j/k/l) move, Q/Z fire left, W/X/^ fire right,\n"
                   "      0-9 speed (0 fastest), '.' skip level, ':' or ESC quit.\n",
                   argv[0], kNumLevels);
            return a == "-h" || a == "--help" ? 0 : 1;
        }
    }
    if (!isatty(STDIN_FILENO) || !isatty(STDOUT_FILENO)) {
        fprintf(stderr, "klad: needs an interactive terminal\n");
        return 1;
    }
    winsize ws{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_col &&
        (ws.ws_col < COLS || ws.ws_row < ROWS + 1)) {
        fprintf(stderr, "klad: terminal is %dx%d, needs at least %dx%d\n",
                ws.ws_col, ws.ws_row, COLS, ROWS + 1);
        return 1;
    }

    if (g_repeatDelayMs < 0) g_repeatDelayMs = detectRepeatDelay();

    termInit();
    layout();
    showTitle(kTitle);      // original Russian title
    waitAnyKey();
    showTitle(kTitleEn);    // English translation
    waitAnyKey();

    using clk = std::chrono::steady_clock;
    uint8_t held = K_NONE;
    clk::time_point heldUntil = clk::now();
    std::vector<uint8_t> ev;

    while (!g_quit) {
        // 0ADA: (re)start the current level
        keys = 0;
        loadLevel();
        prow = prm[0]; pcol = prm[1];
        shotR = shotL = 0;                           // 1586
        memset(holes, 0, sizeof holes);
        for (int i = 0; i < 4; i++) {                // 1168
            slot[i].row = prm[2 + 2 * i];
            slot[i].col = prm[3 + 2 * i];
        }
        layout();
        fullRedraw = true;

        // Read pending keys into ev and update the held direction at the
        // moment they arrive. A direction counts as held for a short window
        // after each event, so a tap is one step and releasing the key stops
        // the player quickly. Exception: when you switch to a new direction
        // while already moving (e.g. right -> up onto a ladder), the keyboard
        // sends one press and then nothing for its auto-repeat delay; that
        // gap is bridged so the player does not stall in the turn.
        auto readKeys = [&]() {
            size_t from = ev.size();
            pollKeys(ev);
            auto now = clk::now();
            for (size_t i = from; i < ev.size(); i++) {
                uint8_t k = ev[i];
                if (k == K_STOP) { held = K_NONE; continue; }
                if (k == K_LEFT || k == K_RIGHT || k == K_UP || k == K_DOWN) {
                    bool turning = held != K_NONE && k != held && now < heldUntil;
                    held = k;
                    heldUntil = now + std::chrono::milliseconds(
                        turning && g_repeatDelayMs > 0 ? g_repeatDelayMs + kRepeatMargin : g_holdMs);
                }
            }
        };

        for (;;) {                                   // 0AF9
            auto frameStart = clk::now();

            // F81B: read keyboard. Terminals only report key presses, so a
            // movement key is treated as held for a short while after its
            // last (auto-repeat) event.
            readKeys();                              // ev may already hold keys read during the last wait
            key = K_NONE;
            for (uint8_t k : ev)
                if (k != K_STOP) key = k;
            ev.clear();
            if (key == K_NONE && held != K_NONE && (g_sticky || clk::now() < heldUntil))
                key = held;

            playerMove();
            cannibals();
            checkCaught();
            if (key >= '0' && key <= '9')            // 15A1
                delayUnits = (uint8_t)(((key & 0x0F) << 3) + 1);
            shotsAndHoles();
            shotsAndHoles();
            checkExit();

            render();
            if (g_quit) break;

            // 15A1 busy-wait: ~2.5 ms per unit on a real RK, plus game logic time.
            // Port addition: keep reading the keyboard while waiting. If a key
            // arrives that changes what the player does (start moving, turn,
            // fire, stop, quit), end the frame early so it takes effect at
            // once instead of up to a whole frame later. Auto-repeat of the
            // key already in use does not shorten the frame, so walking keeps
            // its normal pace. A frame never gets shorter than kMinFrame.
            auto frameLen = std::chrono::microseconds(30000 + 2500 * delayUnits);
            auto deadline = frameStart + frameLen;
            auto earliest = frameStart + kMinFrame;
            for (;;) {
                auto now = clk::now();
                if (now >= deadline) break;
                auto us = std::chrono::duration_cast<std::chrono::microseconds>(deadline - now);
                if (!waitInputUs(us.count())) continue;
                readKeys();
                bool changed = false;
                for (uint8_t k : ev)
                    if (k != key && !(k >= '0' && k <= '9') && k != K_NEXT) changed = true;
                if (changed) { std::this_thread::sleep_until(earliest); break; }
            }

            if (restartFlag) break;
            if (M(prow, pcol) == T_WATER) break;
            if (prow >= 0x18) break;
        }
    }
    termRestore();
    return 0;
}
#endif  // KLAD_TEST
