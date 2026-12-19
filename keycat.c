/*
 * KeyCat 桌面宠物 —— C 语言 Win32 程序（单文件，无第三方依赖）
 *
 * 功能：
 *   - 透明、无边框、始终置顶的小猫常驻桌面
 *   - 全局监听键盘：每按一个键，小猫左右爪轮流敲一下，并弹出按下的字母/数字
 *   - 眼睛瞳孔跟着鼠标光标转，会定时眨眼
 *   - 左键按住可拖动小猫
 *   - 右键菜单：小号/中号/大号、始终置顶、回到屏幕中央、退出
 *   - 右下角托盘图标：右键菜单，双击把小猫拉回屏幕中央
 *
 * 编译（MinGW gcc，无控制台窗口）：
 *   gcc -std=c11 -O2 -Wall -Wextra -mwindows keycat.c -o keycat.exe -luser32 -lgdi32 -lshell32
 *
 * 许可：MIT License
 */
#define _WIN32_WINNT 0x0601
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GRID_W 34          /* 窗口方格总宽：左侧 2 格留白 + 24 格小猫 + 右侧气泡区 */
#define GRID_H 32          /* 上面 23 格小猫 + 下面 8 格键盘 + 1 格间隔 */
#define ART_W 24
#define ART_H 23
#define ART_OX 2           /* 小猫像素画在方格中的起始列 */

/* 键盘区域（放在小猫前面的下方） */
#define KB_X 2             /* 键盘左边界（格） */
#define KB_Y 24            /* 键盘上边界（格） */
#define KB_W 30            /* 键盘宽（格） */
#define KB_H 8             /* 键盘高（格，4 行 × 2 格） */

typedef struct {
    int row;               /* 第几行：0 数字行 / 1 QWERTY / 2 ASDF / 3 ZXCV */
    int x;                 /* 起始列（格） */
    int w;                 /* 宽度（格） */
    int vk;                /* 虚拟键码 */
    const char *label;     /* 键帽文字；空格键为 NULL，画一条横杠 */
} KeyDef;

/* 简化版键盘：数字行 + 三行字母 + 空格，够小猫按到对应位置 */
static const KeyDef keyboard_keys[] = {
    {0, 2, 3, '1', "1"}, {0, 5, 3, '2', "2"}, {0, 8, 3, '3', "3"},
    {0, 11, 3, '4', "4"}, {0, 14, 3, '5', "5"}, {0, 17, 3, '6', "6"},
    {0, 20, 3, '7', "7"}, {0, 23, 3, '8', "8"}, {0, 26, 3, '9', "9"},
    {0, 29, 3, '0', "0"},
    {1, 2, 3, 'Q', "Q"}, {1, 5, 3, 'W', "W"}, {1, 8, 3, 'E', "E"},
    {1, 11, 3, 'R', "R"}, {1, 14, 3, 'T', "T"}, {1, 17, 3, 'Y', "Y"},
    {1, 20, 3, 'U', "U"}, {1, 23, 3, 'I', "I"}, {1, 26, 3, 'O', "O"},
    {1, 29, 3, 'P', "P"},
    {2, 3, 3, 'A', "A"}, {2, 6, 3, 'S', "S"}, {2, 9, 3, 'D', "D"},
    {2, 12, 3, 'F', "F"}, {2, 15, 3, 'G', "G"}, {2, 18, 3, 'H', "H"},
    {2, 21, 3, 'J', "J"}, {2, 24, 3, 'K', "K"}, {2, 27, 3, 'L', "L"},
    {3, 3, 3, 'Z', "Z"}, {3, 6, 3, 'X', "X"}, {3, 9, 3, 'C', "C"},
    {3, 12, 3, 'V', "V"}, {3, 15, 3, 'B', "B"}, {3, 18, 3, 'N', "N"},
    {3, 21, 3, 'M', "M"}, {3, 24, 7, VK_SPACE, NULL}
};
#define KEY_COUNT ((int)(sizeof(keyboard_keys) / sizeof(keyboard_keys[0])))
_Static_assert(KEY_COUNT == 37, "keyboard layout changed");
_Static_assert(KB_Y + KB_H == GRID_H, "keyboard must fit inside grid height");
_Static_assert(KB_X + KB_W <= GRID_W, "keyboard must fit inside grid width");

#define WM_TRAY (WM_APP + 1)
#define WM_KEY_HOOK (WM_APP + 2)

#define IDM_SMALL 101
#define IDM_MEDIUM 102
#define IDM_BIG 103
#define IDM_TOPMOST 104
#define IDM_CENTER 105
#define IDM_EXIT 106

#define KEY_COLOR RGB(1, 2, 3)   /* 透明色键，画面里不会用到这个颜色 */

/* 24x23 像素小猫：. 透明  o 描边  b 橘毛  l 肚皮  w 眼白  k 瞳孔  p 粉鼻  c 腮红  e 耳内 */
static const char *cat_art[ART_H] = {
    "......oo........oo......",
    ".....oeeo......oeeo.....",
    "....obbbbo....obbbbo....",
    "....obbbbbbbbbbbbbbo....",
    "....obbbbbbbbbbbbbbo....",
    "....obwwwbbbbbbwwwbo....",
    "....obwkwbbbbbbwkwbo....",
    "....obwwwbbbbbbwwwbo....",
    "....obbbbbbbbbbbbbbo....",
    "....obbbccbppbccbbbo....",
    "....obbbbwwoowwbbbbo....",
    "....obbbbbbbbbbbbbbo....",
    ".....obbbbbbbbbbbbo.....",
    "....obbbbbbbbbbbbbbo....",
    "...obbbbbbbbbbbbbbbbo...",
    "..obbbbbbbbbbbbbbbbbbo..",
    "..obbbbbbbbbbbbbbbbbbo..",
    "..obbbbbbllllllbbbbbbo..",
    "..obbbbbbllllllbbbbbbo..",
    "..obbbbbbllllllbbbbbbo..",
    "...obbbbbllllllbbbbbo...",
    "...obbbbbbbbbbbbbbbbo...",
    "....oooooooooooooooo...."
};

/* 4x4 爪子小图：抬起时往上偏移 2 格 */
static const char *paw_art[4] = {
    ".oo.",
    "ollo",
    "oppo",
    ".oo."
};

static HWND g_hwnd;
static HHOOK g_kb_hook;
static HICON g_tray_icon;
static HFONT g_font;
static HFONT g_keyfont;
static HDC g_memdc;
static HBITMAP g_membmp;
static HGDIOBJ g_mem_old;
static int g_mem_w, g_mem_h;
static int g_cell = 8;            /* 每个方格的像素边长：6 小 / 8 中 / 10 大 */
static int g_topmost = 1;
static int g_dragging = 0;
static RECT g_drag_rect;
static POINT g_drag_cursor;
static int g_paw_side = 0;        /* 0 左爪，1 右爪 */
static ULONGLONG g_paw_until = 0;
static int g_hit_key = -1;        /* 正在敲的键盘键编号，-1 表示没有 */
static char g_key_char = 0;
static ULONGLONG g_key_until = 0;
static ULONGLONG g_blink_until = 0;
static ULONGLONG g_next_blink = 0;
static UINT g_taskbar_created = 0;
static int g_tray_added = 0;

/* 一帧画面的全部可变状态，用来判断是否需要重绘（省 CPU） */
typedef struct {
    int look_x, look_y;
    int blink;
    int paw_left_up, paw_right_up;  /* 按到不在地图上的键时，猫爪原地抬起 */
    int key_hit;                    /* 敲到的键盘键编号，-1 表示没有 */
    int key_side;                   /* 用哪只爪子敲：0 左 1 右 */
    int bubble_on;
    char bubble_ch;
} VisualState;

static VisualState g_last_state;

static COLORREF color_of(char ch)
{
    switch (ch)
    {
    case 'o': return RGB(74, 48, 32);
    case 'b': return RGB(242, 166, 90);
    case 'l': return RGB(255, 230, 194);
    case 'w': return RGB(255, 255, 255);
    case 'k': return RGB(32, 28, 26);
    case 'p': return RGB(245, 130, 150);
    case 'c': return RGB(255, 170, 160);
    case 'e': return RGB(250, 190, 170);
    default: return KEY_COLOR;
    }
}

/* 源码是 UTF-8，Win32 的宽字符接口需要 UTF-16，这里做一次转换避免中文乱码 */
static void to_wide(const char *utf8, wchar_t *out, int cap)
{
    int n, len, need;
    if (out == NULL || cap <= 0) return;
    out[0] = 0;
    if (utf8 == NULL || utf8[0] == '\0' || cap == 1) return;
    len = (int)strlen(utf8);
    need = MultiByteToWideChar(CP_UTF8, 0, utf8, len, NULL, 0);
    if (need <= 0) return;
    if (need > cap - 1)
    {
        /* 缓冲区不够：往回退到完整字符边界，只转换能放下的部分 */
        int b = len;
        while (b > 0)
        {
            int cnt;
            if (b < len && (((unsigned char)utf8[b]) & 0xC0) == 0x80)
            {
                b--;
                continue;
            }
            cnt = MultiByteToWideChar(CP_UTF8, 0, utf8, b, NULL, 0);
            if (cnt > 0 && cnt <= cap - 1) break;
            b--;
        }
        len = b;
    }
    n = MultiByteToWideChar(CP_UTF8, 0, utf8, len, out, cap - 1);
    if (n > 0) out[n] = 0;
    else out[0] = 0;
}

static void append_menu_utf8(HMENU m, UINT flags, UINT_PTR id, const char *text)
{
    wchar_t buf[64];
    to_wide(text, buf, 64);
    AppendMenuW(m, flags, id, buf);
}

static void fill_block(HDC dc, int x, int y, int w, int h, COLORREF c)
{
    RECT r;
    r.left = x;
    r.top = y;
    r.right = x + w;
    r.bottom = y + h;
    SetDCBrushColor(dc, c);
    FillRect(dc, &r, (HBRUSH)GetStockObject(DC_BRUSH));
}

/* 把按键的虚拟键码转成气泡里显示的单字符，不支持的键返回 0 */
static char vk_to_char(WPARAM vk)
{
    if (vk >= 'A' && vk <= 'Z') return (char)vk;
    if (vk >= '0' && vk <= '9') return (char)vk;
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
        return (char)('0' + (vk - VK_NUMPAD0));
    if (vk == VK_SPACE) return '_';
    return 0;
}

static int vk_to_key_index(WPARAM vk)
{
    int i, want = (int)vk;
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9)
        want = '0' + (int)(vk - VK_NUMPAD0);
    for (i = 0; i < KEY_COUNT; i++)
        if (keyboard_keys[i].vk == want) return i;
    return -1;
}

static void draw_art_cell(HDC dc, int col, int row, char ch)
{
    if (ch == '.') return;
    fill_block(dc, (ART_OX + col) * g_cell, row * g_cell,
               g_cell, g_cell, color_of(ch));
}

static void draw_paw(HDC dc, int col, int row)
{
    int pr, pc;
    for (pr = 0; pr < 4; pr++)
        for (pc = 0; pc < 4; pc++)
        {
            char ch = paw_art[pr][pc];
            if (ch == '.') continue;
            fill_block(dc, (ART_OX + col + pc) * g_cell,
                       (row + pr) * g_cell, g_cell, g_cell, color_of(ch));
        }
}

static void draw_cat(HDC dc, const VisualState *vs)
{
    int r, c, eye;
    int left_eye_col[2] = { 6, 15 };

    /* 1. 底图（眼睛区域单独画，跳过） */
    for (r = 0; r < ART_H; r++)
    {
        for (c = 0; c < ART_W; c++)
        {
            if (r >= 5 && r <= 7 &&
                ((c >= 6 && c <= 8) || (c >= 15 && c <= 17)))
                continue;
            draw_art_cell(dc, c, r, cat_art[r][c]);
        }
    }

    /* 2. 眼睛：睁眼时眼白 + 瞳孔跟随鼠标；眨眼时一条线 */
    for (eye = 0; eye < 2; eye++)
    {
        int ex = (ART_OX + left_eye_col[eye]) * g_cell;
        int ey = 5 * g_cell;
        int ew = 3 * g_cell;
        int eh = 3 * g_cell;

        if (vs->blink)
        {
            fill_block(dc, ex, ey, ew, eh, color_of('b'));
            fill_block(dc, ex, ey + g_cell + g_cell / 4, ew, g_cell / 2,
                       color_of('o'));
        }
        else
        {
            fill_block(dc, ex, ey, ew, eh, color_of('w'));
            fill_block(dc,
                       (ART_OX + left_eye_col[eye] + 1 + vs->look_x) * g_cell,
                       (5 + 1 + vs->look_y) * g_cell,
                       g_cell, g_cell, color_of('k'));
        }
    }

    /* 3. 两只爪子：敲到键盘上的键时，对应的爪子移到键帽上；否则留在原地 */
    if (!(vs->key_hit >= 0 && vs->key_side == 0))
        draw_paw(dc, 6, vs->paw_left_up ? 17 : 19);
    if (!(vs->key_hit >= 0 && vs->key_side == 1))
        draw_paw(dc, 14, vs->paw_right_up ? 17 : 19);
}

/* 画小猫前面的迷你键盘；被敲的键会高亮 */
static void draw_keyboard(HDC dc, const VisualState *vs)
{
    int i;
    int gap = g_cell / 8;

    if (gap < 1) gap = 1;
    fill_block(dc, KB_X * g_cell, KB_Y * g_cell,
               KB_W * g_cell, KB_H * g_cell, RGB(52, 54, 62));

    for (i = 0; i < KEY_COUNT; i++)
    {
        const KeyDef *k = &keyboard_keys[i];
        int kx = k->x * g_cell;
        int ky = (KB_Y + k->row * 2) * g_cell;
        int kw = k->w * g_cell;
        int kh = 2 * g_cell;
        int pressed = (vs->key_hit == i) ? 1 : 0;
        HFONT old;

        fill_block(dc, kx + gap, ky + gap, kw - 2 * gap, kh - 2 * gap,
                   pressed ? RGB(255, 196, 92) : RGB(238, 238, 232));

        if (k->label != NULL && k->label[0] != '\0')
        {
            RECT tr;
            tr.left = kx;
            tr.top = ky;
            tr.right = kx + kw;
            tr.bottom = ky + kh;
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, pressed ? RGB(50, 30, 10) : RGB(55, 55, 62));
            old = (HFONT)SelectObject(dc, g_keyfont ? g_keyfont :
                                      (g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT)));
            DrawTextA(dc, k->label, -1, &tr,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOCLIP);
            SelectObject(dc, old);
        }
        else
        {
            /* 空格键：中间画一条横杠 */
            int bw = kw * 2 / 5;
            int bh = g_cell / 2;
            if (bh < 2) bh = 2;
            fill_block(dc, kx + (kw - bw) / 2, ky + (kh - bh) / 2, bw, bh,
                       pressed ? RGB(80, 50, 15) : RGB(125, 125, 130));
        }
    }
}

/* 敲键盘时，在小猫对应的键帽上画一只小爪子 */
static void draw_hit_paw(HDC dc, const VisualState *vs)
{
    const KeyDef *k;
    int u, px, py, pr, pc;

    if (vs->key_hit < 0 || vs->key_hit >= KEY_COUNT) return;
    k = &keyboard_keys[vs->key_hit];
    u = g_cell / 2;
    if (u < 2) u = 2;
    px = k->x * g_cell + (k->w * g_cell - 4 * u) / 2;
    py = (KB_Y + k->row * 2) * g_cell + (2 * g_cell - 4 * u) / 2;

    for (pr = 0; pr < 4; pr++)
    {
        for (pc = 0; pc < 4; pc++)
        {
            char ch = paw_art[pr][pc];
            if (ch == '.') continue;
            fill_block(dc, px + pc * u, py + pr * u, u, u, color_of(ch));
        }
    }
}

static void draw_key_bubble(HDC dc, const VisualState *vs)
{
    int bx, by, bw, bh;
    RECT tr;
    char s[2];
    HFONT old;

    if (!vs->bubble_on || vs->bubble_ch == 0) return;

    bx = 27 * g_cell;
    by = 1 * g_cell;
    bw = 6 * g_cell;
    bh = 4 * g_cell;

    fill_block(dc, bx, by, bw, bh, RGB(60, 40, 25));
    fill_block(dc, bx + 2, by + 2, bw - 4, bh - 4, RGB(255, 246, 214));

    s[0] = vs->bubble_ch;
    s[1] = '\0';
    tr.left = bx;
    tr.top = by;
    tr.right = bx + bw;
    tr.bottom = by + bh;
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(60, 40, 25));
    old = (HFONT)SelectObject(dc, g_font ? g_font : (HFONT)GetStockObject(DEFAULT_GUI_FONT));
    DrawTextA(dc, s, 1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    SelectObject(dc, old);
}

static void release_buffer(void)
{
    if (g_memdc)
    {
        if (g_mem_old) SelectObject(g_memdc, g_mem_old);
        g_mem_old = NULL;
        DeleteDC(g_memdc);
        g_memdc = NULL;
    }
    if (g_membmp)
    {
        DeleteObject(g_membmp);
        g_membmp = NULL;
    }
    g_mem_old = NULL;
    g_mem_w = 0;
    g_mem_h = 0;
}

static int ensure_buffer(HDC ref, int w, int h)
{
    if (g_memdc && g_mem_w == w && g_mem_h == h) return 1;
    release_buffer();
    g_memdc = CreateCompatibleDC(ref);
    if (!g_memdc) return 0;
    g_membmp = CreateCompatibleBitmap(ref, w, h);
    if (!g_membmp)
    {
        release_buffer();
        return 0;
    }
    g_mem_old = SelectObject(g_memdc, g_membmp);
    g_mem_w = w;
    g_mem_h = h;
    return 1;
}

static int state_equal(const VisualState *a, const VisualState *b)
{
    return a->look_x == b->look_x && a->look_y == b->look_y &&
           a->blink == b->blink &&
           a->paw_left_up == b->paw_left_up &&
           a->paw_right_up == b->paw_right_up &&
           a->key_hit == b->key_hit &&
           a->key_side == b->key_side &&
           a->bubble_on == b->bubble_on &&
           a->bubble_ch == b->bubble_ch;
}

/* 根据当前时间、鼠标位置算出这一帧该长什么样 */
static void compute_state(VisualState *vs, ULONGLONG now)
{
    RECT wr;
    POINT pt;
    int cx, cy, dead_x, dead_y;

    memset(vs, 0, sizeof(*vs));
    vs->blink = (now < g_blink_until) ? 1 : 0;
    vs->key_hit = (now < g_paw_until) ? g_hit_key : -1;
    vs->key_side = g_paw_side;
    if (vs->key_hit < 0)
    {
        vs->paw_left_up = (g_paw_side == 0 && now < g_paw_until) ? 1 : 0;
        vs->paw_right_up = (g_paw_side == 1 && now < g_paw_until) ? 1 : 0;
    }
    vs->bubble_on = ((now < g_key_until) && g_key_char != 0) ? 1 : 0;
    vs->bubble_ch = vs->bubble_on ? g_key_char : 0;

    if (g_hwnd == NULL) return;
    /* 瞳孔朝向鼠标：以猫脸中心为原点，偏离死区才转向 */
    if (!GetCursorPos(&pt) || !GetWindowRect(g_hwnd, &wr)) return;
    cx = wr.left + (ART_OX + 12) * g_cell;
    cy = wr.top + 6 * g_cell;
    dead_x = 2 * g_cell;
    dead_y = (g_cell * 3) / 2;
    if (pt.x < cx - dead_x) vs->look_x = -1;
    else if (pt.x > cx + dead_x) vs->look_x = 1;
    if (pt.y < cy - dead_y) vs->look_y = -1;
    else if (pt.y > cy + dead_y) vs->look_y = 1;
}

static void paint(HDC hdc)
{
    RECT rc;
    VisualState vs;
    int w, h;
    ULONGLONG now;

    if (!GetClientRect(g_hwnd, &rc)) return;
    w = rc.right;
    h = rc.bottom;
    if (w <= 0 || h <= 0) return;

    if (!ensure_buffer(hdc, w, h)) return;
    fill_block(g_memdc, 0, 0, w, h, KEY_COLOR);

    now = GetTickCount64();
    compute_state(&vs, now);
    g_last_state = vs;

    draw_cat(g_memdc, &vs);
    draw_key_bubble(g_memdc, &vs);
    draw_keyboard(g_memdc, &vs);
    draw_hit_paw(g_memdc, &vs);

    BitBlt(hdc, 0, 0, w, h, g_memdc, 0, 0, SRCCOPY);
}

/* 用像素小猫生成 32x32 的托盘图标（带 Alpha） */
static HICON make_cat_icon(void)
{
    const int S = 32;
    BITMAPINFO bmi;
    void *bits = NULL;
    HBITMAP color, mask;
    ICONINFO ii;
    HICON ic;
    int r, c;
    unsigned char mask_bits[128];   /* 32 行 × 4 字节（1bpp） */

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = S;
    bmi.bmiHeader.biHeight = -S;        /* 负数 = 从上到下 */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    color = CreateDIBSection(NULL, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!color) return NULL;
    if (!bits)
    {
        DeleteObject(color);
        return NULL;
    }
    memset(bits, 0, (size_t)S * (size_t)S * 4);

    for (r = 0; r < ART_H; r++)
    {
        for (c = 0; c < ART_W; c++)
        {
            char ch = cat_art[r][c];
            int x = 4 + c, y = 4 + r;
            COLORREF col;
            unsigned char *p;
            if (ch == '.') continue;
            col = color_of(ch);
            p = (unsigned char *)bits + ((size_t)y * (size_t)S + (size_t)x) * 4;
            p[0] = GetBValue(col);
            p[1] = GetGValue(col);
            p[2] = GetRValue(col);
            p[3] = 255;
        }
    }

    /* 掩码位图必须清零，否则未初始化的数据会让托盘图标边缘出现杂点 */
    memset(mask_bits, 0, sizeof(mask_bits));
    mask = CreateBitmap(S, S, 1, 1, mask_bits);
    if (!mask)
    {
        DeleteObject(color);
        return NULL;
    }
    memset(&ii, 0, sizeof(ii));
    ii.fIcon = TRUE;
    ii.hbmColor = color;
    ii.hbmMask = mask;
    ic = CreateIconIndirect(&ii);
    DeleteObject(color);
    DeleteObject(mask);
    return ic;
}

static void tray_add(HWND hwnd)
{
    NOTIFYICONDATAW nid;
    if (g_tray_added) return;
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    nid.uCallbackMessage = WM_TRAY;
    nid.hIcon = g_tray_icon ? g_tray_icon : LoadIconA(NULL, IDI_APPLICATION);
    to_wide("KeyCat", nid.szTip,
            (int)(sizeof(nid.szTip) / sizeof(nid.szTip[0])));
    g_tray_added = Shell_NotifyIconW(NIM_ADD, &nid) ? 1 : 0;
}

static void tray_set_tip(HWND hwnd, const char *tip)
{
    NOTIFYICONDATAW nid;
    if (!g_tray_added || hwnd == NULL) return;
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = 1;
    nid.uFlags = NIF_TIP;
    to_wide(tip, nid.szTip,
            (int)(sizeof(nid.szTip) / sizeof(nid.szTip[0])));
    Shell_NotifyIconW(NIM_MODIFY, &nid);
}

static void tray_remove(HWND hwnd)
{
    NOTIFYICONDATAW nid;
    if (!g_tray_added) return;
    memset(&nid, 0, sizeof(nid));
    nid.cbSize = sizeof(nid);
    nid.hWnd = hwnd;
    nid.uID = 1;
    Shell_NotifyIconW(NIM_DELETE, &nid);
    g_tray_added = 0;
}

/* 主显示器工作区；系统调用失败时退回整个屏幕，避免 RECT 未初始化 */
static void primary_workarea(RECT *wa)
{
    if (!SystemParametersInfoA(SPI_GETWORKAREA, 0, wa, 0))
    {
        wa->left = 0;
        wa->top = 0;
        wa->right = GetSystemMetrics(SM_CXSCREEN);
        wa->bottom = GetSystemMetrics(SM_CYSCREEN);
    }
}

/* 取离指定矩形最近那块显示器的工作区（支持多显示器） */
static void workarea_for_rect(const RECT *ref, RECT *wa)
{
    HMONITOR mon = MonitorFromRect(ref, MONITOR_DEFAULTTONEAREST);
    if (mon != NULL)
    {
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoA(mon, &mi))
        {
            *wa = mi.rcWork;
            return;
        }
    }
    primary_workarea(wa);
}

/* 把 (x, y) 为左上角、宽 w 高 h 的窗口钳制在所在显示器的工作区内 */
static void clamp_to_workarea(int *x, int *y, int w, int h)
{
    RECT ref, wa;
    if (w < 0) w = 0;
    if (h < 0) h = 0;
    ref.left = *x;
    ref.top = *y;
    ref.right = *x + w;
    ref.bottom = *y + h;
    workarea_for_rect(&ref, &wa);
    if (*x + w > wa.right) *x = wa.right - w;
    if (*x < wa.left) *x = wa.left;
    if (*y + h > wa.bottom) *y = wa.bottom - h;
    if (*y < wa.top) *y = wa.top;
}

static void keep_window_on_screen(HWND hwnd)
{
    RECT r;
    int x, y, w, h;
    if (!GetWindowRect(hwnd, &r)) return;
    x = r.left;
    y = r.top;
    w = r.right - r.left;
    h = r.bottom - r.top;
    clamp_to_workarea(&x, &y, w, h);
    if (x != r.left || y != r.top)
        SetWindowPos(hwnd, NULL, x, y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

static void center_window(HWND hwnd)
{
    RECT wr, wa;
    int w = GRID_W * g_cell;
    int h = GRID_H * g_cell;
    int x, y;
    if (!GetWindowRect(hwnd, &wr))
    {
        wr.left = 0;
        wr.top = 0;
        wr.right = w;
        wr.bottom = h;
    }
    workarea_for_rect(&wr, &wa);
    x = wa.left + (wa.right - wa.left - w) / 2;
    y = wa.top + (wa.bottom - wa.top - h) / 2;
    clamp_to_workarea(&x, &y, w, h);
    SetWindowPos(hwnd, NULL, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
}

static void make_fonts(int cell)
{
    if (g_font) { DeleteObject(g_font); g_font = NULL; }
    if (g_keyfont) { DeleteObject(g_keyfont); g_keyfont = NULL; }
    g_font = CreateFontA(-(cell * 3), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
                         DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                         CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                         DEFAULT_PITCH | FF_SWISS, "Consolas");
    g_keyfont = CreateFontA(-(cell * 3 / 2), 0, 0, 0, FW_BOLD,
                            FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                            ANTIALIASED_QUALITY, DEFAULT_PITCH | FF_SWISS,
                            "Consolas");
}

static void set_scale(HWND hwnd, int cell)
{
    RECT r;
    int w = GRID_W * cell;
    int h = GRID_H * cell;
    int x, y;
    if (g_cell == cell) return;
    g_cell = cell;
    if (!GetWindowRect(hwnd, &r))
    {
        r.left = 0;
        r.top = 0;
        r.right = GRID_W * cell;
        r.bottom = GRID_H * cell;
    }
    x = r.left;
    y = r.top;
    clamp_to_workarea(&x, &y, w, h);
    SetWindowPos(hwnd, NULL, x, y, w, h,
                 SWP_NOZORDER | SWP_NOACTIVATE);
    make_fonts(cell);
    InvalidateRect(hwnd, NULL, TRUE);
}

static void do_command(HWND hwnd, int cmd)
{
    switch (cmd)
    {
    case IDM_SMALL: set_scale(hwnd, 6); break;
    case IDM_MEDIUM: set_scale(hwnd, 8); break;
    case IDM_BIG: set_scale(hwnd, 10); break;
    case IDM_TOPMOST:
        g_topmost = !g_topmost;
        SetWindowPos(hwnd, g_topmost ? HWND_TOPMOST : HWND_NOTOPMOST,
                     0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        break;
    case IDM_CENTER: center_window(hwnd); break;
    case IDM_EXIT: DestroyWindow(hwnd); break;
    default: break;
    }
}

static void show_menu(HWND hwnd)
{
    HMENU m;
    POINT pt = { 0, 0 };
    int cmd;

    if (!IsWindow(hwnd)) return;
    if (g_dragging)
    {
        g_dragging = 0;
        ReleaseCapture();
    }
    m = CreatePopupMenu();
    if (m == NULL) return;
    append_menu_utf8(m, MF_STRING | (g_cell == 6 ? MF_CHECKED : 0),
                     IDM_SMALL, "小号");
    append_menu_utf8(m, MF_STRING | (g_cell == 8 ? MF_CHECKED : 0),
                     IDM_MEDIUM, "中号");
    append_menu_utf8(m, MF_STRING | (g_cell == 10 ? MF_CHECKED : 0),
                     IDM_BIG, "大号");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    append_menu_utf8(m, MF_STRING | (g_topmost ? MF_CHECKED : 0),
                     IDM_TOPMOST, "始终置顶");
    append_menu_utf8(m, MF_STRING, IDM_CENTER, "回到屏幕中央");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    append_menu_utf8(m, MF_STRING, IDM_EXIT, "退出");

    if (!GetCursorPos(&pt))
    {
        pt.x = 0;
        pt.y = 0;
    }
    SetForegroundWindow(hwnd);
    cmd = TrackPopupMenu(m,
                         TPM_RIGHTBUTTON | TPM_RETURNCMD | TPM_NONOTIFY,
                         pt.x, pt.y, 0, hwnd, NULL);
    DestroyMenu(m);
    if (cmd) do_command(hwnd, cmd);
    if (IsWindow(hwnd))
        PostMessageA(hwnd, WM_NULL, 0, 0);
}

static LRESULT CALLBACK kb_proc(int nCode, WPARAM wParam, LPARAM lParam)
{
    if (nCode == HC_ACTION &&
        (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN))
    {
        KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)lParam;
        if (g_hwnd != NULL && IsWindow(g_hwnd))
            PostMessageA(g_hwnd, WM_KEY_HOOK, (WPARAM)k->vkCode, 0);
    }
    return CallNextHookEx(g_kb_hook, nCode, wParam, lParam);
}

static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    if (g_taskbar_created != 0 && msg == g_taskbar_created)
    {
        /* 资源管理器重启后重新加回托盘图标 */
        g_tray_added = 0;
        tray_add(hwnd);
        if (g_kb_hook == NULL)
            tray_set_tip(hwnd, "KeyCat（键盘监听不可用）");
        return 0;
    }

    switch (msg)
    {
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        paint(hdc);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_TIMER:
    {
        ULONGLONG now = GetTickCount64();
        VisualState vs;
        if (now >= g_next_blink)
        {
            g_blink_until = now + 140;
            g_next_blink = now + 2500 + (ULONGLONG)(rand() % 2800);
        }
        /* 只在画面真的变了才重绘，空闲时几乎不占 CPU */
        compute_state(&vs, now);
        if (!state_equal(&vs, &g_last_state))
            InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_MOUSEACTIVATE:
        /* 点小猫拖动时不要抢走当前程序焦点 */
        return MA_NOACTIVATE;
    case WM_KEY_HOOK:
    {
        ULONGLONG now = GetTickCount64();
        char ch = vk_to_char(wp);
        g_paw_side ^= 1;
        g_paw_until = now + 140;
        g_hit_key = vk_to_key_index(wp);
        if (ch != 0)
        {
            g_key_char = ch;
            g_key_until = now + 550;
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (GetCursorPos(&g_drag_cursor) && GetWindowRect(hwnd, &g_drag_rect))
        {
            g_dragging = 1;
            SetCapture(hwnd);
        }
        return 0;
    case WM_MOUSEMOVE:
        if (g_dragging)
        {
            POINT pt;
            RECT cur;
            int nx, ny;
            if (GetCursorPos(&pt) && GetWindowRect(hwnd, &cur))
            {
                nx = g_drag_rect.left + (pt.x - g_drag_cursor.x);
                ny = g_drag_rect.top + (pt.y - g_drag_cursor.y);
                clamp_to_workarea(&nx, &ny, GRID_W * g_cell, GRID_H * g_cell);
                if (cur.left != nx || cur.top != ny)
                    SetWindowPos(hwnd, NULL, nx, ny, 0, 0,
                                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
        }
        return 0;
    case WM_LBUTTONUP:
        if (g_dragging)
        {
            g_dragging = 0;
            ReleaseCapture();
        }
        return 0;
    case WM_CAPTURECHANGED:
        /* 拖动中途被切走鼠标捕获（Alt+Tab、弹窗等）时结束拖动，
           否则回来移动鼠标小猫会一直粘着光标跑 */
        g_dragging = 0;
        return 0;
    case WM_RBUTTONUP:
        show_menu(hwnd);
        return 0;
    case WM_DISPLAYCHANGE:
        keep_window_on_screen(hwnd);
        InvalidateRect(hwnd, NULL, TRUE);
        return 0;
    case WM_SETTINGCHANGE:
        if (wp == SPI_SETWORKAREA)
        {
            keep_window_on_screen(hwnd);
            InvalidateRect(hwnd, NULL, TRUE);
        }
        return 0;
    case WM_TRAY:
    {
        UINT ev = (UINT)LOWORD(lp);
        if (ev == WM_RBUTTONUP || ev == WM_CONTEXTMENU)
            show_menu(hwnd);
        else if (ev == WM_LBUTTONDBLCLK)
        {
            center_window(hwnd);
            ShowWindow(hwnd, SW_SHOWNOACTIVATE);
        }
        return 0;
    }
    case WM_COMMAND:
        do_command(hwnd, LOWORD(wp));
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, 1);
        if (g_dragging)
        {
            g_dragging = 0;
            ReleaseCapture();
        }
        if (g_kb_hook)
        {
            UnhookWindowsHookEx(g_kb_hook);
            g_kb_hook = NULL;
        }
        if (g_tray_added) tray_remove(hwnd);
        g_hwnd = NULL;
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

#ifndef KEYCAT_NO_MAIN
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev,
                   LPSTR lpCmd, int nShow)
{
    WNDCLASSEXA wc;
    RECT wa;
    MSG msg;
    int w, h, x, y;
    DWORD ex;
    HANDLE mutex;
    wchar_t mutex_name[64];

    memset(&msg, 0, sizeof(msg));
    (void)hPrev;
    (void)lpCmd;
    (void)nShow;

    SetProcessDPIAware();

    /* 单实例：已经有一只小猫在跑时，把旧的拉回屏幕中央并退出 */
    to_wide("Local\\KeyCatSingleInstance", mutex_name, 64);
    mutex = CreateMutexW(NULL, TRUE, mutex_name);
    if (mutex != NULL && GetLastError() == ERROR_ALREADY_EXISTS)
    {
        HWND old = FindWindowA("KeyCatWnd", NULL);
        if (old != NULL)
            PostMessageA(old, WM_COMMAND, IDM_CENTER, 0);
        CloseHandle(mutex);
        return 0;
    }

    srand((unsigned)GetTickCount());
    g_next_blink = GetTickCount64() + 2500;
    g_tray_icon = make_cat_icon();

    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hInst;
    wc.hIcon = g_tray_icon ? g_tray_icon : LoadIconA(NULL, IDI_APPLICATION);
    wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
    wc.lpszClassName = "KeyCatWnd";
    if (!RegisterClassExA(&wc))
    {
        if (g_tray_icon) { DestroyIcon(g_tray_icon); g_tray_icon = NULL; }
        if (mutex)
        {
            ReleaseMutex(mutex);
            CloseHandle(mutex);
        }
        return 1;
    }

    g_taskbar_created = RegisterWindowMessageA("TaskbarCreated");

    primary_workarea(&wa);
    w = GRID_W * g_cell;
    h = GRID_H * g_cell;
    x = wa.right - w - 40;
    if (x < wa.left) x = wa.left;
    y = wa.bottom - h - 30;
    if (y < wa.top) y = wa.top;
    clamp_to_workarea(&x, &y, w, h);

    ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW |
         (g_topmost ? WS_EX_TOPMOST : 0);
    g_hwnd = CreateWindowExA(ex, "KeyCatWnd", "KeyCat",
                             WS_POPUP, x, y, w, h,
                             NULL, NULL, hInst, NULL);
    if (!g_hwnd)
    {
        if (g_tray_icon) { DestroyIcon(g_tray_icon); g_tray_icon = NULL; }
        UnregisterClassA("KeyCatWnd", hInst);
        if (mutex)
        {
            ReleaseMutex(mutex);
            CloseHandle(mutex);
        }
        return 1;
    }

    SetLayeredWindowAttributes(g_hwnd, KEY_COLOR, 0, LWA_COLORKEY);

    g_font = NULL;
    g_keyfont = NULL;
    make_fonts(g_cell);

    g_kb_hook = SetWindowsHookExA(WH_KEYBOARD_LL, kb_proc, hInst, 0);
    tray_add(g_hwnd);
    if (g_kb_hook == NULL)
        tray_set_tip(g_hwnd, "KeyCat（键盘监听不可用）");

    ShowWindow(g_hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(g_hwnd);
    SetTimer(g_hwnd, 1, 33, NULL);

    while (GetMessageA(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    release_buffer();
    if (g_tray_added && g_hwnd != NULL)
        tray_remove(g_hwnd);
    if (g_font) { DeleteObject(g_font); g_font = NULL; }
    if (g_keyfont) { DeleteObject(g_keyfont); g_keyfont = NULL; }
    if (g_tray_icon) { DestroyIcon(g_tray_icon); g_tray_icon = NULL; }
    UnregisterClassA("KeyCatWnd", hInst);
    if (mutex) { ReleaseMutex(mutex); CloseHandle(mutex); }
    return (int)msg.wParam;
}
#endif