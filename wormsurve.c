#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <stdbool.h>

/* ============================================================================
 * WORMSURVE (Worm Survival) - Queue (FIFO) Data Structure Game in C (Win32 GDI)
 * ============================================================================ */

#define GRID_SIZE       14
#define CELL_SIZE       38
#define ARENA_PX        (GRID_SIZE * CELL_SIZE)
#define MAX_QUEUE       (GRID_SIZE * GRID_SIZE)
#define INITIAL_BALLS   3
#define MOVE_INTERVAL_MS 170
#define ANIM_INTERVAL_MS 50

/* Window & Layout Constants */
#define WIN_W           860
#define WIN_H           660
#define ARENA_X         42
#define ARENA_Y         92
#define STATUS_X        (ARENA_X + ARENA_PX + 32)
#define STATUS_Y        92
#define STATUS_W        228
#define STATUS_H        ARENA_PX

/* Colors */
#define COL_BG_LIME     RGB(217, 242, 139)
#define COL_NAVY        RGB(26, 27, 65)
#define COL_ORANGE      RGB(249, 115, 22)
#define COL_ORANGE_LT   RGB(251, 146, 60)
#define COL_YELLOW      RGB(250, 204, 21)
#define COL_CREAM       RGB(255, 248, 240)
#define COL_WOOD        RGB(139, 69, 19)
#define COL_GRASS_LT    RGB(156, 240, 178)
#define COL_GRASS_DK    RGB(111, 227, 147)
#define COL_WALL        RGB(180, 62, 12)
#define COL_WALL_MORTAR RGB(230, 170, 120)
#define COL_BALL_RED    RGB(239, 68, 68)
#define COL_RED_PILL    RGB(220, 38, 38)
#define COL_WHITE       RGB(255, 255, 255)

typedef enum {
    STATE_HOME,
    STATE_PLAYING,
    STATE_GAMEOVER
} GameState;

typedef enum {
    DIR_UP,
    DIR_DOWN,
    DIR_LEFT,
    DIR_RIGHT
} Direction;

typedef struct {
    int x;
    int y;
} Point;

/* ============================================================================
 * QUEUE (FIFO) DATA STRUCTURE FOR WORM BODY
 * - front: index of oldest segment (tail)
 * - rear:  index of newest segment (head)
 * ============================================================================ */
typedef struct {
    Point items[MAX_QUEUE];
    int front;
    int rear;
    int count;
} WormQueue;

static void queue_init(WormQueue *q) {
    q->front = 0;
    q->rear = -1;
    q->count = 0;
}

static bool queue_is_empty(const WormQueue *q) {
    return q->count == 0;
}

static bool queue_is_full(const WormQueue *q) {
    return q->count == MAX_QUEUE;
}

static void queue_enqueue(WormQueue *q, Point p) {
    if (queue_is_full(q)) return;
    q->rear = (q->rear + 1) % MAX_QUEUE;
    q->items[q->rear] = p;
    q->count++;
}

static Point queue_dequeue(WormQueue *q) {
    Point empty = {-1, -1};
    if (queue_is_empty(q)) return empty;
    Point p = q->items[q->front];
    q->front = (q->front + 1) % MAX_QUEUE;
    q->count--;
    return p;
}

static Point queue_get_at(const WormQueue *q, int offset_from_front) {
    int idx = (q->front + offset_from_front) % MAX_QUEUE;
    return q->items[idx];
}

static Point queue_peek_rear(const WormQueue *q) {
    if (queue_is_empty(q)) {
        Point empty = {-1, -1};
        return empty;
    }
    return q->items[q->rear];
}

/* ============================================================================
 * GAME STATE
 * ============================================================================ */
static GameState g_state = STATE_HOME;
static WormQueue g_worm;
static Direction g_dir = DIR_RIGHT;
static Direction g_next_dir = DIR_RIGHT;

static bool g_walls[GRID_SIZE][GRID_SIZE];
static bool g_balls[GRID_SIZE][GRID_SIZE];

static int g_balls_eaten = 0;
static DWORD g_start_tick = 0;
static DWORD g_elapsed_sec = 0;
static DWORD g_last_move_tick = 0;
static int g_anim_frame = 0;
static int g_wall_hit_flash = 0;

/* UI Hitboxes */
static RECT g_btn_home = {42, 26, 182, 64};
static RECT g_btn_start = {ARENA_X + ARENA_PX / 2 - 100, ARENA_Y + ARENA_PX / 2 + 40,
                           ARENA_X + ARENA_PX / 2 + 100, ARENA_Y + ARENA_PX / 2 + 92};

static bool is_cell_occupied_by_worm(int x, int y) {
    for (int i = 0; i < g_worm.count; i++) {
        Point p = queue_get_at(&g_worm, i);
        if (p.x == x && p.y == y) return true;
    }
    return false;
}

static void spawn_random_ball(void) {
    int attempts = 0;
    while (attempts < 300) {
        int x = rand() % GRID_SIZE;
        int y = rand() % GRID_SIZE;
        if (!g_walls[y][x] && !g_balls[y][x] && !is_cell_occupied_by_worm(x, y)) {
            g_balls[y][x] = true;
            return;
        }
        attempts++;
    }
}

static void spawn_random_wall(void) {
    Point head = queue_peek_rear(&g_worm);
    int attempts = 0;
    while (attempts < 300) {
        int x = rand() % GRID_SIZE;
        int y = rand() % GRID_SIZE;
        int dist = abs(x - head.x) + abs(y - head.y);
        if (dist > 2 && !g_walls[y][x] && !g_balls[y][x] && !is_cell_occupied_by_worm(x, y)) {
            g_walls[y][x] = true;
            return;
        }
        attempts++;
    }
}

static void start_new_game(void) {
    queue_init(&g_worm);
    /* Start with 3 segments in the center */
    int cy = GRID_SIZE / 2;
    int cx = GRID_SIZE / 2 - 1;
    queue_enqueue(&g_worm, (Point){cx - 2, cy});
    queue_enqueue(&g_worm, (Point){cx - 1, cy});
    queue_enqueue(&g_worm, (Point){cx, cy});

    g_dir = DIR_RIGHT;
    g_next_dir = DIR_RIGHT;

    for (int y = 0; y < GRID_SIZE; y++) {
        for (int x = 0; x < GRID_SIZE; x++) {
            g_walls[y][x] = false;
            g_balls[y][x] = false;
        }
    }

    for (int i = 0; i < INITIAL_BALLS; i++) {
        spawn_random_ball();
    }

    g_balls_eaten = 0;
    g_start_tick = GetTickCount();
    g_elapsed_sec = 0;
    g_last_move_tick = GetTickCount();
    g_wall_hit_flash = 0;
    g_state = STATE_PLAYING;
}

static void step_game(void) {
    if (g_state != STATE_PLAYING) return;
    if (queue_is_empty(&g_worm)) {
        g_state = STATE_GAMEOVER;
        return;
    }

    g_dir = g_next_dir;
    Point head = queue_peek_rear(&g_worm);
    Point next = head;

    switch (g_dir) {
        case DIR_UP:    next.y--; break;
        case DIR_DOWN:  next.y++; break;
        case DIR_LEFT:  next.x--; break;
        case DIR_RIGHT: next.x++; break;
    }

    /* Check boundary or wall collision */
    bool hit_wall = (next.x < 0 || next.x >= GRID_SIZE ||
                     next.y < 0 || next.y >= GRID_SIZE ||
                     g_walls[next.y][next.x]);

    if (hit_wall) {
        /* Rule 4: If the worm hits a wall, the first (oldest) segment vanishes (dequeue, FIFO) */
        queue_dequeue(&g_worm);
        g_wall_hit_flash = 6;
        if (queue_is_empty(&g_worm)) {
            g_state = STATE_GAMEOVER;
        }
        return;
    }

    /* Rule 1: Each move, the new head cell is ENQUEUED */
    queue_enqueue(&g_worm, next);

    if (g_balls[next.y][next.x]) {
        /* Rule 2: When the worm eats a ball, nothing is dequeued (grows by 1) */
        g_balls[next.y][next.x] = false;
        g_balls_eaten++;
        spawn_random_ball();
        /* Rule 3: Each time a ball is eaten, a new wall appears in the arena */
        spawn_random_wall();
    } else {
        /* Rule 1: If no ball was eaten, the oldest segment is DEQUEUED */
        queue_dequeue(&g_worm);
    }
}

/* ============================================================================
 * GDI DRAWING HELPERS
 * ============================================================================ */
static void draw_round_rect(HDC hdc, RECT r, int radius, COLORREF fill, COLORREF border, int border_w) {
    HBRUSH hBrush = CreateSolidBrush(fill);
    HPEN hPen = CreatePen(PS_SOLID, border_w, border);
    HGDIOBJ oldB = SelectObject(hdc, hBrush);
    HGDIOBJ oldP = SelectObject(hdc, hPen);
    RoundRect(hdc, r.left, r.top, r.right, r.bottom, radius, radius);
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(hBrush);
    DeleteObject(hPen);
}

static void draw_circle(HDC hdc, int cx, int cy, int r, COLORREF fill, COLORREF border, int border_w) {
    HBRUSH hBrush = CreateSolidBrush(fill);
    HPEN hPen = CreatePen(PS_SOLID, border_w, border);
    HGDIOBJ oldB = SelectObject(hdc, hBrush);
    HGDIOBJ oldP = SelectObject(hdc, hPen);
    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(hdc, oldB);
    SelectObject(hdc, oldP);
    DeleteObject(hBrush);
    DeleteObject(hPen);
}

static void draw_text_centered(HDC hdc, RECT r, const char *text, HFONT font, COLORREF color) {
    HGDIOBJ oldF = SelectObject(hdc, font);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextA(hdc, text, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldF);
}

static void render_scene(HDC hdc) {
    HFONT fTitle  = CreateFontA(28, 0, 0, 0, FW_EXTRABOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
    HFONT fHeader = CreateFontA(18, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
    HFONT fTimer  = CreateFontA(34, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Consolas");
    HFONT fBody   = CreateFontA(16, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");
    HFONT fSmall  = CreateFontA(13, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, "Segoe UI");

    /* 1. Outer Background */
    RECT full = {0, 0, WIN_W, WIN_H};
    HBRUSH bgBrush = CreateSolidBrush(COL_NAVY);
    FillRect(hdc, &full, bgBrush);
    DeleteObject(bgBrush);

    RECT frame = {10, 10, WIN_W - 10, WIN_H - 10};
    draw_round_rect(hdc, frame, 28, COL_BG_LIME, COL_NAVY, 4);

    /* 2. Top Bar: HOME SCREEN button & WORMSURVE banner */
    draw_round_rect(hdc, g_btn_home, 24, COL_WHITE, COL_NAVY, 2);
    draw_text_centered(hdc, g_btn_home, "HOME SCREEN", fSmall, COL_NAVY);

    RECT banner = {230, 18, 560, 70};
    draw_round_rect(hdc, banner, 32, COL_ORANGE, COL_NAVY, 3);
    draw_text_centered(hdc, banner, "WORMSURVE", fTitle, COL_WHITE);

    /* 3. Arena Wooden Frame & Checkerboard */
    RECT wood = {ARENA_X - 14, ARENA_Y - 14, ARENA_X + ARENA_PX + 14, ARENA_Y + ARENA_PX + 14};
    draw_round_rect(hdc, wood, 16, g_wall_hit_flash > 0 ? COL_RED_PILL : COL_WOOD, COL_NAVY, 3);
    if (g_wall_hit_flash > 0) g_wall_hit_flash--;

    for (int y = 0; y < GRID_SIZE; y++) {
        for (int x = 0; x < GRID_SIZE; x++) {
            RECT cell = {
                ARENA_X + x * CELL_SIZE,
                ARENA_Y + y * CELL_SIZE,
                ARENA_X + (x + 1) * CELL_SIZE,
                ARENA_Y + (y + 1) * CELL_SIZE
            };
            COLORREF c = ((x + y) % 2 == 0) ? COL_GRASS_LT : COL_GRASS_DK;
            HBRUSH cb = CreateSolidBrush(c);
            FillRect(hdc, &cell, cb);
            DeleteObject(cb);

            /* Draw Walls */
            if (g_walls[y][x]) {
                RECT wr = {cell.left + 2, cell.top + 2, cell.right - 2, cell.bottom - 2};
                draw_round_rect(hdc, wr, 6, COL_WALL, COL_NAVY, 2);
                HPEN mortar = CreatePen(PS_SOLID, 2, COL_WALL_MORTAR);
                HGDIOBJ oldP = SelectObject(hdc, mortar);
                MoveToEx(hdc, wr.left + 2, (wr.top + wr.bottom) / 2, NULL);
                LineTo(hdc, wr.right - 2, (wr.top + wr.bottom) / 2);
                SelectObject(hdc, oldP);
                DeleteObject(mortar);
            }

            /* Draw Food Balls (Cherries) */
            if (g_balls[y][x]) {
                int cx = (cell.left + cell.right) / 2;
                int cy = (cell.top + cell.bottom) / 2 + 2;
                int pulse = (g_anim_frame % 12 < 6) ? 0 : 1;
                draw_circle(hdc, cx, cy, 11 + pulse, COL_BALL_RED, COL_NAVY, 2);
                /* Shine */
                draw_circle(hdc, cx - 3, cy - 3, 2, COL_WHITE, COL_WHITE, 1);
                /* Stem */
                HPEN stem = CreatePen(PS_SOLID, 2, COL_NAVY);
                HGDIOBJ oldP = SelectObject(hdc, stem);
                MoveToEx(hdc, cx, cy - 10, NULL);
                LineTo(hdc, cx + 5, cy - 16);
                SelectObject(hdc, oldP);
                DeleteObject(stem);
            }
        }
    }

    /* 4. Draw Worm (Queue: front = oldest tail, rear = head) */
    for (int i = 0; i < g_worm.count; i++) {
        Point p = queue_get_at(&g_worm, i);
        int cx = ARENA_X + p.x * CELL_SIZE + CELL_SIZE / 2;
        int cy = ARENA_Y + p.y * CELL_SIZE + CELL_SIZE / 2;
        bool is_head = (i == g_worm.count - 1);

        if (!is_head) {
            COLORREF segCol = (i % 2 == 0) ? COL_YELLOW : COL_ORANGE_LT;
            draw_circle(hdc, cx, cy, 14, segCol, COL_NAVY, 2);
        } else {
            /* Animated Worm Head */
            draw_circle(hdc, cx, cy, 16, COL_ORANGE, COL_NAVY, 2);

            /* Animated Tongue */
            if ((g_anim_frame / 4) % 2 == 0) {
                HPEN tPen = CreatePen(PS_SOLID, 2, COL_RED_PILL);
                HGDIOBJ oldP = SelectObject(hdc, tPen);
                int dx = (g_dir == DIR_RIGHT) ? 1 : (g_dir == DIR_LEFT) ? -1 : 0;
                int dy = (g_dir == DIR_DOWN)  ? 1 : (g_dir == DIR_UP)   ? -1 : 0;
                int tx = cx + dx * 16;
                int ty = cy + dy * 16;
                MoveToEx(hdc, tx, ty, NULL);
                LineTo(hdc, tx + dx * 7, ty + dy * 7);
                SelectObject(hdc, oldP);
                DeleteObject(tPen);
            }

            /* Eyes */
            int ex1 = cx - 5, ey1 = cy - 5, ex2 = cx + 5, ey2 = cy - 5;
            if (g_dir == DIR_RIGHT) { ex1 = cx + 4; ey1 = cy - 6; ex2 = cx + 4; ey2 = cy + 6; }
            else if (g_dir == DIR_LEFT) { ex1 = cx - 4; ey1 = cy - 6; ex2 = cx - 4; ey2 = cy + 6; }
            else if (g_dir == DIR_DOWN) { ex1 = cx - 6; ey1 = cy + 4; ex2 = cx + 6; ey2 = cy + 4; }
            draw_circle(hdc, ex1, ey1, 4, COL_WHITE, COL_NAVY, 1);
            draw_circle(hdc, ex2, ey2, 4, COL_WHITE, COL_NAVY, 1);
            draw_circle(hdc, ex1, ey1, 2, COL_NAVY, COL_NAVY, 1);
            draw_circle(hdc, ex2, ey2, 2, COL_NAVY, COL_NAVY, 1);
        }
    }

    /* 5. Right Status Panel */
    RECT statusBox = {STATUS_X, STATUS_Y, STATUS_X + STATUS_W, STATUS_Y + STATUS_H};
    draw_round_rect(hdc, statusBox, 20, COL_CREAM, COL_NAVY, 3);

    RECT statusHdr = {STATUS_X + 20, STATUS_Y - 18, STATUS_X + STATUS_W - 20, STATUS_Y + 20};
    draw_round_rect(hdc, statusHdr, 18, COL_ORANGE, COL_NAVY, 2);
    draw_text_centered(hdc, statusHdr, "STATUS", fHeader, COL_WHITE);

    /* Timer Display */
    RECT timerBox = {STATUS_X + 22, STATUS_Y + 42, STATUS_X + STATUS_W - 22, STATUS_Y + 102};
    draw_round_rect(hdc, timerBox, 14, COL_NAVY, COL_NAVY, 1);
    char timeBuf[16];
    sprintf(timeBuf, "%02lu:%02lu", g_elapsed_sec / 60, g_elapsed_sec % 60);
    draw_text_centered(hdc, timerBox, timeBuf, fTimer, COL_YELLOW);

    /* Balls Eaten */
    draw_circle(hdc, STATUS_X + 44, STATUS_Y + 145, 11, COL_BALL_RED, COL_NAVY, 2);
    char ballsBuf[32];
    sprintf(ballsBuf, "Balls: %d", g_balls_eaten);
    RECT rBalls = {STATUS_X + 66, STATUS_Y + 130, STATUS_X + STATUS_W - 10, STATUS_Y + 160};
    HGDIOBJ oldF = SelectObject(hdc, fBody);
    SetTextColor(hdc, COL_NAVY);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextA(hdc, ballsBuf, -1, &rBalls, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* Worm Length */
    draw_circle(hdc, STATUS_X + 44, STATUS_Y + 190, 11, COL_YELLOW, COL_NAVY, 2);
    char lenBuf[32];
    sprintf(lenBuf, "Length: %d", g_worm.count);
    RECT rLen = {STATUS_X + 66, STATUS_Y + 175, STATUS_X + STATUS_W - 10, STATUS_Y + 205};
    DrawTextA(hdc, lenBuf, -1, &rLen, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldF);

    /* Body Queue Visualizer */
    RECT rQTitle = {STATUS_X + 10, STATUS_Y + 235, STATUS_X + STATUS_W - 10, STATUS_Y + 260};
    draw_text_centered(hdc, rQTitle, "BODY QUEUE (FIFO)", fSmall, COL_WOOD);

    int max_vis = (g_worm.count < 8) ? g_worm.count : 8;
    int start_x = STATUS_X + 26;
    for (int i = 0; i < max_vis; i++) {
        COLORREF qc = (i % 2 == 0) ? COL_YELLOW : COL_ORANGE_LT;
        draw_circle(hdc, start_x + i * 24, STATUS_Y + 286, 10, qc, COL_NAVY, 2);
    }
    RECT rFront = {STATUS_X + 16, STATUS_Y + 302, STATUS_X + 70, STATUS_Y + 320};
    RECT rRear  = {STATUS_X + STATUS_W - 70, STATUS_Y + 302, STATUS_X + STATUS_W - 16, STATUS_Y + 320};
    draw_text_centered(hdc, rFront, "front", fSmall, COL_NAVY);
    draw_text_centered(hdc, rRear, "rear", fSmall, COL_NAVY);

    /* Warning Pill */
    RECT rWarn = {STATUS_X + 18, STATUS_Y + STATUS_H - 54, STATUS_X + STATUS_W - 18, STATUS_Y + STATUS_H - 22};
    draw_round_rect(hdc, rWarn, 16, COL_RED_PILL, COL_NAVY, 2);
    draw_text_centered(hdc, rWarn, "Wall hit = lose oldest", fSmall, COL_WHITE);

    /* 6. Overlays for HOME and GAME OVER */
    if (g_state == STATE_HOME || g_state == STATE_GAMEOVER) {
        RECT overlay = {ARENA_X + 40, ARENA_Y + 110, ARENA_X + ARENA_PX - 40, ARENA_Y + ARENA_PX - 110};
        draw_round_rect(hdc, overlay, 24, COL_CREAM, COL_NAVY, 4);

        if (g_state == STATE_HOME) {
            RECT t = {overlay.left, overlay.top + 30, overlay.right, overlay.top + 80};
            draw_text_centered(hdc, t, "WORMSURVE", fTitle, COL_ORANGE);

            RECT sub = {overlay.left + 20, overlay.top + 90, overlay.right - 20, overlay.top + 160};
            HGDIOBJ of = SelectObject(hdc, fBody);
            SetTextColor(hdc, COL_NAVY);
            DrawTextA(hdc, "Arrow Keys / WASD to move\nEat balls to grow & spawn walls\nHit a wall = lose oldest segment!", -1, &sub, DT_CENTER | DT_WORDBREAK);
            SelectObject(hdc, of);

            draw_round_rect(hdc, g_btn_start, 20, COL_ORANGE, COL_NAVY, 3);
            draw_text_centered(hdc, g_btn_start, "START GAME", fHeader, COL_WHITE);
        } else {
            RECT t = {overlay.left, overlay.top + 28, overlay.right, overlay.top + 78};
            draw_text_centered(hdc, t, "GAME OVER", fTitle, COL_RED_PILL);

            char stats[128];
            sprintf(stats, "Survival Time: %02lu:%02lu\nBalls Eaten: %d", g_elapsed_sec / 60, g_elapsed_sec % 60, g_balls_eaten);
            RECT sub = {overlay.left + 20, overlay.top + 92, overlay.right - 20, overlay.top + 155};
            HGDIOBJ of = SelectObject(hdc, fHeader);
            SetTextColor(hdc, COL_NAVY);
            DrawTextA(hdc, stats, -1, &sub, DT_CENTER | DT_WORDBREAK);
            SelectObject(hdc, of);

            draw_round_rect(hdc, g_btn_start, 20, COL_ORANGE, COL_NAVY, 3);
            draw_text_centered(hdc, g_btn_start, "PLAY AGAIN", fHeader, COL_WHITE);
        }
    }

    DeleteObject(fTitle);
    DeleteObject(fHeader);
    DeleteObject(fTimer);
    DeleteObject(fBody);
    DeleteObject(fSmall);
}

/* ============================================================================
 * WIN32 WINDOW PROCEDURE
 * ============================================================================ */
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE:
            SetTimer(hwnd, 1, ANIM_INTERVAL_MS, NULL);
            return 0;

        case WM_TIMER:
            g_anim_frame++;
            if (g_state == STATE_PLAYING) {
                DWORD now = GetTickCount();
                g_elapsed_sec = (now - g_start_tick) / 1000;
                if (now - g_last_move_tick >= MOVE_INTERVAL_MS) {
                    g_last_move_tick = now;
                    step_game();
                }
            }
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;

        case WM_KEYDOWN:
            if (g_state == STATE_PLAYING) {
                switch (wParam) {
                    case VK_UP:    case 'W': if (g_dir != DIR_DOWN)  g_next_dir = DIR_UP;    break;
                    case VK_DOWN:  case 'S': if (g_dir != DIR_UP)    g_next_dir = DIR_DOWN;  break;
                    case VK_LEFT:  case 'A': if (g_dir != DIR_RIGHT) g_next_dir = DIR_LEFT;  break;
                    case VK_RIGHT: case 'D': if (g_dir != DIR_LEFT)  g_next_dir = DIR_RIGHT; break;
                }
            } else if (wParam == VK_SPACE || wParam == VK_RETURN) {
                start_new_game();
            }
            return 0;

        case WM_LBUTTONDOWN: {
            POINT pt = {LOWORD(lParam), HIWORD(lParam)};
            if (PtInRect(&g_btn_home, pt)) {
                g_state = STATE_HOME;
                InvalidateRect(hwnd, NULL, FALSE);
            } else if ((g_state == STATE_HOME || g_state == STATE_GAMEOVER) && PtInRect(&g_btn_start, pt)) {
                start_new_game();
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        }

        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            HDC memDC = CreateCompatibleDC(hdc);
            HBITMAP memBmp = CreateCompatibleBitmap(hdc, WIN_W, WIN_H);
            HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

            render_scene(memDC);
            BitBlt(hdc, 0, 0, WIN_W, WIN_H, memDC, 0, 0, SRCCOPY);

            SelectObject(memDC, oldBmp);
            DeleteObject(memBmp);
            DeleteDC(memDC);
            EndPaint(hwnd, &ps);
            return 0;
        }

        case WM_DESTROY:
            KillTimer(hwnd, 1);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance; (void)lpCmdLine;
    srand((unsigned int)time(NULL));

    WNDCLASSA wc = {0};
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.lpszClassName = "WormsurveClass";
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);

    if (!RegisterClassA(&wc)) return 1;

    RECT wr = {0, 0, WIN_W, WIN_H};
    AdjustWindowRect(&wr, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE);

    HWND hwnd = CreateWindowA(
        "WormsurveClass",
        "Wormsurve - Queue (FIFO) Survival Game",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT,
        wr.right - wr.left, wr.bottom - wr.top,
        NULL, NULL, hInstance, NULL
    );

    if (!hwnd) return 1;
    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return (int)msg.wParam;
}
