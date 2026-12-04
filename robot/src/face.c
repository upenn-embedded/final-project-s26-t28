// face.c：像素点阵风格的眼睛。两块屏各是一只眼睛，没有鼻子和嘴。
//
// 每块屏 128×160 分成 16×20 个“大像素”（每个 8×8 像素），每个大像素画成带圆角的 7×7 小方块，
// 中间留 1 像素黑缝，看起来像 LED 点阵。
// 表情先按“大像素”算颜色，再整格填充，比逐像素画几何图形快得多。
//
// 四个表情：
//   开心（坐下）    ^ ^ 弯弯的闭眼，外侧有粉色腮红，隔一会儿轻轻往上蹦一下
//   好奇（站立）    大圆眼 + 深蓝瞳孔 + 两个白色高光，定时眨眼，瞳孔偶尔往四周看
//   困（趴下）      ︶ 闭着的眼线随呼吸明暗变化，右眼上方一个个飘出 z
//   哈基米（颜文字）一套 7 个：> <、^ ^、- -、◕ ◕、= =、♡ ♡、^ ^ + 音符，外侧都有三根胡须
//   紧张（被抱起）  大圆眼、小瞳孔乱抖，额头一滴汗往下滑
//   爱心（被摸）    粉色像素爱心眼像心跳一样一大一小，左瓣一格高光，眼睛外侧上下闪小星星
//   电量（ZR）      左眼电池图标按电量填充（绿 / 黄 / 红），右眼显示百分比数字
//   雷电警告（充电）黄色三角警告牌里一道闪电，一闪一闪
//   红色警告        红圈 + 感叹号闪烁（电磁炮充电超时）
// 换表情时每个大像素的颜色在 650 ms 内交叉淡化。

#include <math.h>
#include <string.h>
#include "face.h"

#define PI      3.14159265358979323846f
#define FADE_MS 650.0f

#define CELL   8                    // 一个大像素的边长（像素）
#define GRID_W (FACE_W / CELL)      // 16 列
#define GRID_H (FACE_H_PIX / CELL)  // 20 行
#define EYE_CX 8.0f                 // 眼睛中心（大像素坐标）
#define EYE_CY 10.0f

#define COLOR_EYE    0x5CE1FF   // 眼睛主体：天蓝
#define COLOR_PUPIL  0x1B3A8C   // 瞳孔：深蓝
#define COLOR_SHINE  0xFFFFFF   // 高光
#define COLOR_BLUSH  0xFF7FAE   // 腮红
#define COLOR_SLEEPY 0x5CE1FF
#define COLOR_HEART  0xFF4F8B   // 爱心：粉红
#define COLOR_STAR   0xFFE36E   // 小星星：暖黄
#define COLOR_SWEAT  0xBFF2FF   // 汗滴：很淡的蓝
#define COLOR_KAO    0x9FF3FF   // 哈基米颜文字：淡青色，像 OLED 那种
#define COLOR_FRAME  0xDDEEFF   // 电池外框
#define COLOR_GOOD   0x4CE07A   // 电量 > 50%：绿
#define COLOR_MID    0xFFD23F   // 电量 20..50%：黄
#define COLOR_LOW    0xFF4A3D   // 电量 < 20%：红
#define COLOR_ZAP    0xFFD23F   // 雷电警告牌：黄
#define COLOR_BOLT   0xFFFFFF   // 闪电：白
#define COLOR_ALERT  0xFF3B30   // 红色警告

typedef struct {
    float r, g, b;
} Rgb;

static float from[FACE_COUNT];     // 本次过渡开始时各表情的权重
static float weight[FACE_COUNT];   // 当前权重
static FacePose target;
static uint32_t transition_at;

static const char *const pose_name[FACE_COUNT] = {"happy", "playful", "sleepy", "love", "nervous", "hachimi", "k-smile", "k-sleep", "k-round", "k-meh", "k-heart", "k-music", "battery", "zap", "alert"};

// 每帧算一次的动画参数
static float open_amount;   // 好奇：睁眼程度 0..1（眨眼）
static float look_x;        // 好奇：瞳孔偏移（大像素）
static float look_y;
static int hop;             // 开心：往上蹦几格（0 或 1）
static float breath;        // 困：亮度 0..1
static float beat;          // 爱心：心跳 0..1
static float star_tw[2];    // 爱心：两颗小星星的亮度（交替闪）
static int nerv_px, nerv_py; // 紧张：瞳孔抖动的偏移（大像素）
static int nerv_shake;      // 紧张：整只眼睛左右抖 0 / 1 格
static float sweat_y;       // 紧张：汗滴往下滑的位置
static int kao_squish;      // 哈基米：眼睛挤一下（0 / 1）
static int kao_wiggle;      // 哈基米：胡须左右抖（0 / 1）
static float kao_rise;      // 哈基米：音符 / z 往上飘的进度 0..1
static float t_sec;
static float zap_alpha;     // 雷电警告：亮度 0.35..1
static int alert_on;        // 红色警告：闪烁的亮 / 灭
static float low_blink;     // 低电量：电池填充闪烁
static int batt_pct = -1;   // 电量表情的百分比，-1 = 未知

// 按时间算当前权重：从 from 用 smoothstep 过渡到目标表情 = 1、其他 = 0
static void
Sample(uint32_t now)
{
    float u = (float) (uint32_t) (now - transition_at) / FADE_MS;
    if (u > 1.0f) {
        u = 1.0f;
    }
    u = u * u * (3.0f - 2.0f * u);
    for (int i = 0; i < FACE_COUNT; i++) {
        float to = (i == (int) target) ? 1.0f : 0.0f;
        weight[i] = from[i] + u * (to - from[i]);
    }
}

void
FaceInit(uint32_t now)
{
    target = FACE_HAPPY_SIT;
    transition_at = now;
    for (int i = 0; i < FACE_COUNT; i++) {
        from[i] = weight[i] = (i == FACE_HAPPY_SIT) ? 1.0f : 0.0f;
    }
}

void
FaceSetPose(FacePose p, uint32_t now)
{
    if ((unsigned) p >= FACE_COUNT || p == target) {
        return;
    }
    Sample(now);
    memcpy(from, weight, sizeof from);
    target = p;
    transition_at = now;
}

FacePose
FaceGetPose(void)
{
    return target;
}

const char *
FacePoseName(FacePose p)
{
    return ((unsigned) p < FACE_COUNT) ? pose_name[p] : "?";
}

// ======== 动画参数 ========

static void
Animate(uint32_t now)
{
    t_sec = (float) (now % 1200000U) / 1000.0f;

    // 眨眼：每 3.7 s 一次，闭眼过程 0.22 s；每第 3 次连眨两下
    float period = 3.7f;
    float p = fmodf(t_sec, period);
    int n = (int) (t_sec / period);
    open_amount = 1.0f;
    if (p < 0.22f) {
        open_amount = 1.0f - sinf(PI * p / 0.22f);
    } else if (n % 3 == 2 && p > 0.32f && p < 0.54f) {
        open_amount = 1.0f - sinf(PI * (p - 0.32f) / 0.22f);
    }

    // 瞳孔：每 2.4 s 换一个看的方向，前 0.25 s 平滑移过去
    static const float look[][2] = {{0, 0}, {-1.5f, 0}, {0, 0}, {1.5f, -0.5f}, {0, 0}, {0.5f, 1.0f}, {-1.0f, -1.0f}, {0, 0}};
    const int count = sizeof look / sizeof look[0];
    int k = (int) (t_sec / 2.4f);
    float u = fmodf(t_sec, 2.4f) / 0.25f;
    if (u > 1.0f) {
        u = 1.0f;
    }
    u = u * u * (3.0f - 2.0f * u);
    const float *a = look[(k + count - 1) % count];
    const float *b = look[k % count];
    look_x = a[0] + u * (b[0] - a[0]);
    look_y = a[1] + u * (b[1] - a[1]);

    // 开心：每 1.6 s 往上蹦一格，持续 0.2 s
    hop = (fmodf(t_sec, 1.6f) < 0.2f) ? 1 : 0;

    // 困：4.5 s 一次呼吸
    breath = 0.5f + 0.5f * sinf(t_sec * 2.0f * PI / 4.5f);

    // 爱心：心跳 0.55 s 一次，"咚哒" 两下（第一下大、第二下小），其余时间慢慢回落
    float hb = fmodf(t_sec, 0.55f);
    float b1 = (hb < 0.12f) ? sinf(PI * hb / 0.12f) : 0.0f;
    float b2 = (hb > 0.16f && hb < 0.26f) ? 0.6f * sinf(PI * (hb - 0.16f) / 0.10f) : 0.0f;
    beat = b1 > b2 ? b1 : b2;
    star_tw[0] = sinf(t_sec * 2.0f * PI / 1.2f);
    star_tw[1] = -star_tw[0];

    // 紧张：瞳孔每 90 ms 换一个随机小偏移（-1..1 格），眼睛每 120 ms 左右抖一下，汗滴 1.6 s 滑一次
    unsigned k90 = (unsigned) (t_sec / 0.09f);
    unsigned h = k90 * 2654435761U;
    nerv_px = (int) ((h >> 8) % 3U) - 1;
    nerv_py = (int) ((h >> 16) % 3U) - 1;
    nerv_shake = ((unsigned) (t_sec / 0.12f)) & 1U;
    sweat_y = fmodf(t_sec, 1.6f) / 1.6f;

    // 哈基米：每 1.4 s 挤一下眼（0.18 s），胡须每 0.3 s 抖一下
    kao_squish = fmodf(t_sec, 1.4f) < 0.18f;
    kao_wiggle = ((unsigned) (t_sec / 0.3f)) & 1U;
    kao_rise = fmodf(t_sec, 1.2f) / 1.2f;

    // 雷电警告：2 Hz 呼吸式闪烁；红色警告：亮 0.3 s 灭 0.2 s；低电量：电池填充 1 Hz 闪
    zap_alpha = 0.675f + 0.325f * sinf(t_sec * 2.0f * PI * 2.0f);
    alert_on = fmodf(t_sec, 0.5f) < 0.3f;
    low_blink = 0.55f + 0.45f * sinf(t_sec * 2.0f * PI);
}

void
FaceSetBattery(int pct)
{
    batt_pct = (pct > 100) ? 100 : pct;
}

// ======== 三个表情：给出一个大像素的颜色，不亮返回 0 ========
// (x, y) 是大像素坐标；side 0 = 面对机器人时左边那块屏，1 = 右边；*alpha 是亮度 0..1

static unsigned
CellPlayful(int x, int y, int side, float *alpha)
{
    (void) side;
    float cx = x + 0.5f;
    float cy = y + 0.5f;
    float ry = 8.0f * open_amount;
    if (ry < 0.75f) {
        ry = 0.75f;   // 闭眼时剩一条线
    }
    float dx = (cx - EYE_CX) / 6.5f;
    float dy = (cy - EYE_CY) / ry;
    if (dx * dx + dy * dy > 1.0f) {
        return 0;
    }
    *alpha = 1.0f;
    if (open_amount < 0.35f) {
        return COLOR_EYE;   // 眨眼中：只剩眼睛轮廓的颜色
    }

    // 瞳孔中心，取整到格子上，移动时一格一格跳，更像像素画
    int px = (int) floorf(EYE_CX + look_x + 0.5f);
    int py = (int) floorf(EYE_CY + 0.5f + look_y * open_amount + 0.5f);
    float pdx = (cx - px) / 3.6f;
    float pdy = (cy - py) / (4.6f * open_amount);
    if (pdx * pdx + pdy * pdy > 1.0f) {
        return COLOR_EYE;
    }
    // 两个高光：左上 2×2 大的，右下 1 格小的（两只眼睛光照方向一样，不镜像）
    if (open_amount > 0.6f) {
        if ((x == px - 2 || x == px - 1) && (y == py - 3 || y == py - 2)) {
            return COLOR_SHINE;
        }
        if (x == px + 1 && y == py + 1) {
            return COLOR_SHINE;
        }
    }
    return COLOR_PUPIL;
}

static unsigned
CellHappy(int x, int y, int side, float *alpha)
{
    *alpha = 1.0f;
    float cx = x + 0.5f;
    float cy = y + 0.5f + hop;   // hop = 1 时整体往上移一格

    // ^ 形弯眼：圆心 (8, 13)、半径 5.5 的上半圆弧，弧宽 2 格
    float dx = cx - EYE_CX;
    float dy = cy - 13.0f;
    float d = sqrtf(dx * dx + dy * dy);
    if (dy <= 0.6f && fabsf(d - 5.5f) <= 1.2f) {
        return COLOR_EYE;
    }

    // 腮红：眼睛外下方三道短斜线（左屏在左边，右屏镜像到右边）
    int mx = side ? (GRID_W - 1 - x) : x;
    int my = y + hop;
    for (int i = 0; i < 3; i++) {
        int x0 = 1 + 2 * i;
        if ((mx == x0 && my == 17) || (mx == x0 + 1 && my == 16)) {
            *alpha = 0.9f;
            return COLOR_BLUSH;
        }
    }
    return 0;
}

// 像素字形 z：大的 5×5，小的 4×4
static const char *const z_big[5] = {"#####", "...#.", "..#..", ".#...", "#####"};
static const char *const z_small[4] = {"####", "..#.", ".#..", "####"};

// 闭着的眼睛：两端微微上翘的一条线（︶），每行写出亮的列
static const char *const sleepy_eye[2] = {
    "..##........##..",   // 第 11 行
    "....########....",   // 第 12 行
};

static unsigned
CellSleepy(int x, int y, int side, float *alpha)
{
    float cx = x + 0.5f;
    float cy = y + 0.5f;

    (void) cx;
    (void) cy;
    if ((y == 11 || y == 12) && sleepy_eye[y - 11][x] == '#') {
        *alpha = 0.45f + 0.55f * breath;
        return COLOR_SLEEPY;
    }

    // 右屏：眼睛上方飘出 z，一次一个，2 s 一个，大小交替；往右上飘，淡入淡出
    if (side) {
        int k = (int) (t_sec / 2.0f);
        float p = fmodf(t_sec, 2.0f) / 2.0f;   // 0..1
        int size = (k % 2) ? 4 : 5;
        int ox = 9 + (int) (p * 2.99f);
        int oy = 9 - size - (int) (p * 4.99f);   // 从眼睛上方往上飘，不碰眼线
        int gx = x - ox;
        int gy = y - oy;
        if (gx >= 0 && gx < size && gy >= 0 && gy < size) {
            char c = (size == 5) ? z_big[gy][gx] : z_small[gy][gx];
            if (c == '#') {
                *alpha = sinf(PI * p);
                return COLOR_EYE;
            }
        }
    }
    return 0;
}

// 爱心眼：两张像素画爱心，心跳时换成大的那张
static const char *const heart_small[11] = {
    "..###...###..",
    ".#####.#####.",
    "#############",
    "#############",
    "#############",
    ".###########.",
    "..#########..",
    "...#######...",
    "....#####....",
    ".....###.....",
    "......#......",
};
static const char *const heart_big[13] = {
    "..####...####..",
    ".######.######.",
    "###############",
    "###############",
    "###############",
    "###############",
    ".#############.",
    "..###########..",
    "...#########...",
    "....#######....",
    ".....#####.....",
    "......###......",
    ".......#.......",
};

static unsigned
CellLove(int x, int y, int side, float *alpha)
{
    int big = beat > 0.45f;
    int w = big ? 15 : 13;
    int h = big ? 13 : 11;
    int x0 = big ? 1 : 2;   // 两张图的中心都在第 8 列
    int y0 = big ? 3 : 4;
    int gx = x - x0;
    int gy = y - y0;
    if (gx >= 0 && gx < w && gy >= 0 && gy < h && (big ? heart_big[gy][gx] : heart_small[gy][gx]) == '#') {
        *alpha = 1.0f;
        // 高光：左边那一瓣上的一格（两只眼睛同一个光照方向）
        if (gx == 2 && gy == 2) {
            return COLOR_SHINE;
        }
        return COLOR_HEART;
    }

    // 小星星：眼睛外侧上方和下方各一个 "+" 形，交替闪烁（左屏在左边，右屏镜像）
    int mx = side ? (GRID_W - 1 - x) : x;
    static const int star[2][2] = {{1, 1}, {2, 18}};
    for (int i = 0; i < 2; i++) {
        float tw = star_tw[i];
        if (tw <= 0.0f) {
            continue;
        }
        int sx = star[i][0];
        int sy = star[i][1];
        int dx = mx - sx;
        int dy = y - sy;
        if ((dx == 0 && dy >= -1 && dy <= 1) || (dy == 0 && dx >= -1 && dx <= 1)) {
            *alpha = (dx == 0 && dy == 0) ? tw : 0.6f * tw;
            return COLOR_STAR;
        }
    }
    return 0;
}

// 紧张（被抱起来）：大圆眼、小瞳孔乱抖、眼睛轻微发抖、外侧额头一滴汗往下滑
static unsigned
CellNervous(int x, int y, int side, float *alpha)
{
    int mx = side ? (GRID_W - 1 - x) : x;   // 汗滴在外侧，左右屏镜像

    // 汗滴：外侧上方，一个 2×3 的小水滴，从第 1 行滑到第 6 行
    int sy = 1 + (int) (sweat_y * 5.0f);
    if (mx >= 0 && mx <= 1 && y >= sy && y <= sy + 2) {
        if (!(y == sy && mx == 0)) {   // 顶上尖一点
            *alpha = 1.0f - 0.6f * sweat_y;
            return COLOR_SWEAT;
        }
    }

    float cx = x + 0.5f - nerv_shake * 0.6f;
    float cy = y + 0.5f;
    float dx = (cx - EYE_CX) / 6.8f;
    float dy = (cy - EYE_CY) / 8.4f;
    if (dx * dx + dy * dy > 1.0f) {
        return 0;
    }
    *alpha = 1.0f;
    int px = (int) EYE_CX + nerv_px;
    int py = (int) EYE_CY + nerv_py;
    float pdx = (x + 0.5f - (px + 0.5f)) / 1.7f;
    float pdy = (y + 0.5f - (py + 0.5f)) / 2.0f;
    if (pdx * pdx + pdy * pdy <= 1.0f) {
        return COLOR_PUPIL;   // 缩得很小的瞳孔
    }
    if (x == px - 2 && y == py - 2) {
        return COLOR_SHINE;
    }
    return COLOR_EYE;
}

// ======== 哈基米模式：一套颜文字脸 ========
// 都按左屏画（内侧 = 右边，外侧 = 左边），右屏左右镜像。眼睛画在第 4..15 列，外侧第 0..2 列是三根胡须。

static const char *const kao_smile[5] = {   // ^ 笑眯眯（倒 U）
    "...#####...",
    ".#########.",
    "###.....###",
    "##.......##",
    "#.........#",
};
static const char *const kao_note[6] = {    // ♪ 音符
    "..##",
    "..#.",
    "..#.",
    "###.",
    "###.",
    ".#..",
};
static const char *const kao_z[4] = {       // z
    "###",
    "..#",
    ".#.",
    "###",
};

// 在 (x0, y0) 放一张小图，命中返回 1
static int
Stamp(const char *const *img, int rows, int x0, int y0, int x, int y)
{
    int gx = x - x0;
    int gy = y - y0;
    if (gy < 0 || gy >= rows || gx < 0) {
        return 0;
    }
    const char *row = img[gy];
    for (int i = 0; i <= gx; i++) {
        if (row[i] == 0) {
            return 0;
        }
    }
    return row[gx] == '#';
}

static int
InHeart(int gx, int gy, int big)
{
    int w = big ? 15 : 13;
    int h = big ? 13 : 11;
    if (gx < 0 || gy < 0 || gx >= w || gy >= h) {
        return 0;
    }
    return (big ? heart_big[gy][gx] : heart_small[gy][gx]) == '#';
}

static unsigned
CellKao(FacePose which, int x, int y, int side, float *alpha)
{
    int mx = side ? (GRID_W - 1 - x) : x;   // 换算成左屏坐标
    *alpha = 1.0f;

    // 胡须：外侧三根短横线，中间那根更往外；抖的时候整体挪 1 格（所有颜文字脸共用）
    static const int wy[3] = {12, 14, 16};
    for (int i = 0; i < 3; i++) {
        int wx0 = (i == 1 ? 0 : 1) - kao_wiggle;
        if (y == wy[i] && mx >= wx0 && mx <= wx0 + 2 && mx >= 0) {
            return COLOR_KAO;
        }
    }

    switch (which) {
    case FACE_HACHIMI: {   // > 挤眼：3 格粗的折线，尖头朝内侧；挤眼时上下各收 2 行
        int top = kao_squish ? 6 : 4;
        int bot = kao_squish ? 13 : 15;
        if (y >= top && y <= bot) {
            int half = (bot - top + 1) / 2;
            int k = (y - top < half) ? (y - top) : (bot - y);
            int step = kao_squish ? 7 : 5;
            int x0 = 5 + (k * 5) / step;
            if (mx >= x0 && mx <= x0 + 2) {
                return COLOR_KAO;
            }
        }
        return 0;
    }
    case FACE_K_SMILE:
    case FACE_K_MUSIC: {   // ^ ^，笑的时候每 1.4 s 往上蹦 1 格
        int up = kao_squish ? 1 : 0;
        if (Stamp(kao_smile, 5, 4, 8 - up, mx, y)) {
            return COLOR_KAO;
        }
        if (which == FACE_K_MUSIC) {   // 外侧上方一个音符往上飘
            int ny = 6 - (int) (kao_rise * 6.0f);
            if (Stamp(kao_note, 6, 0, ny, mx, y)) {
                *alpha = 1.0f - 0.7f * kao_rise;
                return COLOR_STAR;
            }
        }
        return 0;
    }
    case FACE_K_SLEEP: {   // - 闭眼：两格粗的横线；内侧上方一个 z 往上飘
        if ((y == 9 || y == 10) && mx >= 4 && mx <= 13) {
            return COLOR_KAO;
        }
        int zy = 6 - (int) (kao_rise * 5.0f);
        if (Stamp(kao_z, 4, 12, zy, mx, y)) {
            *alpha = 1.0f - 0.8f * kao_rise;
            return COLOR_KAO;
        }
        return 0;
    }
    case FACE_K_ROUND: {   // ◕ 圆眼睛：一圈轮廓 + 偏下偏内的实心瞳孔 + 一格高光
        float cx = mx + 0.5f - 9.0f;
        float cy = y + 0.5f - 10.0f;
        float r2 = cx * cx + cy * cy;
        if (r2 <= 5.6f * 5.6f && r2 >= 4.4f * 4.4f) {
            return COLOR_KAO;
        }
        float px = cx - 0.8f;
        float py = cy - 1.2f;
        if (px * px + py * py <= 2.6f * 2.6f) {
            if (mx == 8 && y == 10) {
                return COLOR_SHINE;
            }
            return COLOR_KAO;
        }
        return 0;
    }
    case FACE_K_MEH: {     // = = 无语：两条横线，上面那条短一点（眼皮耷拉着）
        if ((y == 8 && mx >= 6 && mx <= 13) || (y == 11 && mx >= 4 && mx <= 13)) {
            return COLOR_KAO;
        }
        return 0;
    }
    case FACE_K_HEART: {   // ♡ 粉色空心爱心，随心跳一大一小
        int big = beat > 0.45f;
        int gx = mx - (big ? 2 : 3);
        int gy = y - (big ? 4 : 5);
        if (InHeart(gx, gy, big) &&
            (!InHeart(gx - 1, gy, big) || !InHeart(gx + 1, gy, big) || !InHeart(gx, gy - 1, big) || !InHeart(gx, gy + 1, big))) {
            return COLOR_HEART;
        }
        return 0;
    }
    default:
        return 0;
    }
}

// ======== 电量、雷电警告、红色警告 ========

static const char *const font3x5[11][5] = {   // 0..9，第 10 个是 '-'
    {"###", "#.#", "#.#", "#.#", "###"}, {".#.", "##.", ".#.", ".#.", "###"}, {"###", "..#", "###", "#..", "###"},
    {"###", "..#", "###", "..#", "###"}, {"#.#", "#.#", "###", "..#", "..#"}, {"###", "#..", "###", "..#", "###"},
    {"###", "#..", "###", "#.#", "###"}, {"###", "..#", ".#.", ".#.", ".#."}, {"###", "#.#", "###", "#.#", "###"},
    {"###", "#.#", "###", "..#", "###"}, {"...", "...", "###", "...", "..."},
};
static const char *const glyph_pct[5] = {"##..#", "##.#.", "..#..", ".#.##", "#..##"};

// 3×5 字符放大 s 倍画在 (x0, y0)，命中返回 1
static int
Glyph(int g, int s, int x0, int y0, int x, int y)
{
    int gx = x - x0;
    int gy = y - y0;
    if (gx < 0 || gy < 0 || gx >= 3 * s || gy >= 5 * s) {
        return 0;
    }
    return font3x5[g][gy / s][gx / s] == '#';
}

static unsigned
BattColor(void)
{
    if (batt_pct < 0) {
        return COLOR_FRAME;
    }
    return batt_pct > 50 ? COLOR_GOOD : (batt_pct >= 20 ? COLOR_MID : COLOR_LOW);
}

static unsigned
CellBattery(int x, int y, int side, float *alpha)
{
    *alpha = 1.0f;
    unsigned col = BattColor();
    if (side == 0) {   // 左眼：竖着的电池，外框 + 从下往上的填充（第 6..15 行，共 10 格）
        if (y >= 2 && y <= 3 && x >= 6 && x <= 9) {
            return COLOR_FRAME;   // 正极帽
        }
        if (y >= 4 && y <= 17 && x >= 3 && x <= 12) {
            if (y == 4 || y == 17 || x == 3 || x == 12) {
                return COLOR_FRAME;
            }
            int level = (batt_pct < 0) ? 0 : (batt_pct * 10 + 50) / 100;
            if (batt_pct > 0 && level == 0) {
                level = 1;
            }
            // 填充和外框之间留一圈黑缝：填充只在第 5..10 列、第 6..15 行
            if (x >= 5 && x <= 10 && y <= 15 && y >= 16 - level) {
                if (batt_pct < 20) {
                    *alpha = low_blink;
                }
                return col;
            }
        }
        return 0;
    }
    // 右眼：百分比数字。两位数放大 2 倍，100 用原大小，下面一个 %
    if (batt_pct < 0) {
        return (Glyph(10, 2, 1, 4, x, y) || Glyph(10, 2, 9, 4, x, y)) ? COLOR_FRAME : 0;
    }
    if (batt_pct == 100) {
        if (Glyph(1, 1, 2, 6, x, y) || Glyph(0, 1, 6, 6, x, y) || Glyph(0, 1, 10, 6, x, y)) {
            return col;
        }
    } else if (batt_pct >= 10) {
        if (Glyph(batt_pct / 10, 2, 1, 3, x, y) || Glyph(batt_pct % 10, 2, 9, 3, x, y)) {
            return col;
        }
    } else if (Glyph(batt_pct, 2, 5, 3, x, y)) {
        return col;
    }
    return Stamp(glyph_pct, 5, 5, 14, x, y) ? col : 0;
}

static const char *const bolt[9] = {   // 闪电（粗）
    "...###",
    "..###.",
    ".###..",
    "######",
    "..###.",
    ".###..",
    "###...",
    "##....",
    "#.....",
};

static unsigned
CellZap(int x, int y, int side, float *alpha)
{
    (void) side;
    *alpha = zap_alpha;
    // 三角形：顶点在第 2 行中间，底边在第 17 行，铺满 16 列
    if (y < 2 || y > 17) {
        return 0;
    }
    float hw = (float) (y - 2) * 8.0f / 15.0f + 0.6f;
    float d = fabsf((float) x + 0.5f - 8.0f);
    if (d > hw) {
        return 0;
    }
    if (y >= 17 || d > hw - 1.2f) {
        return COLOR_ZAP;   // 一格多粗的边
    }
    if (Stamp(bolt, 9, 5, 7, x, y)) {
        *alpha = 1.0f;
        return COLOR_BOLT;
    }
    return 0;
}

static unsigned
CellAlert(int x, int y, int side, float *alpha)
{
    (void) side;
    if (!alert_on) {
        return 0;
    }
    *alpha = 1.0f;
    float cx = (float) x + 0.5f - 8.0f;
    float cy = (float) y + 0.5f - 10.0f;
    float r2 = cx * cx + cy * cy;
    if (r2 <= 7.6f * 7.6f && r2 >= 6.2f * 6.2f) {
        return COLOR_ALERT;   // 红圈
    }
    if ((x == 7 || x == 8) && ((y >= 5 && y <= 11) || (y >= 13 && y <= 14))) {
        return COLOR_ALERT;   // 感叹号
    }
    return 0;
}

// ======== 绘制 ========

static void
Add(Rgb *acc, unsigned color, float k)
{
    acc->r += ((color >> 16) & 255) * k;
    acc->g += ((color >> 8) & 255) * k;
    acc->b += (color & 255) * k;
}

static uint16_t
ToRgb565(const Rgb *c)
{
    unsigned r = (unsigned) (c->r > 255.0f ? 255.0f : c->r);
    unsigned g = (unsigned) (c->g > 255.0f ? 255.0f : c->g);
    unsigned b = (unsigned) (c->b > 255.0f ? 255.0f : c->b);
    return (uint16_t) (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

// 一个大像素画成 7×7 的圆角小方块（去掉四个角），只画 [y0, y1) 范围内的行
static void
FillCell(uint16_t *buf, int x, int y, uint16_t color, int y0, int y1)
{
    for (int r = 0; r < CELL - 1; r++) {
        int py = y * CELL + r;
        if (py < y0 || py >= y1) {
            continue;
        }
        uint16_t *row = buf + py * FACE_W + x * CELL;
        for (int c = 0; c < CELL - 1; c++) {
            int corner = (r == 0 || r == CELL - 2) && (c == 0 || c == CELL - 2);
            if (!corner) {
                row[c] = color;
            }
        }
    }
}

void
FaceRenderRows(uint32_t now, uint8_t side, uint16_t *buf, uint16_t y0, uint16_t y1)
{
    if (y1 > FACE_H_PIX) {
        y1 = FACE_H_PIX;
    }
    if (y0 >= y1) {
        return;
    }
    Sample(now);
    Animate(now);
    memset(buf + y0 * FACE_W, 0, (size_t) (y1 - y0) * FACE_W * sizeof(uint16_t));

    for (int y = y0 / CELL; y <= (y1 - 1) / CELL; y++) {
        for (int x = 0; x < GRID_W; x++) {
            Rgb acc = {0, 0, 0};
            float a;
            unsigned c;
            if (weight[FACE_HAPPY_SIT] > 0.002f && (c = CellHappy(x, y, side, &a)) != 0) {
                Add(&acc, c, a * weight[FACE_HAPPY_SIT]);
            }
            if (weight[FACE_PLAYFUL_STAND] > 0.002f && (c = CellPlayful(x, y, side, &a)) != 0) {
                Add(&acc, c, a * weight[FACE_PLAYFUL_STAND]);
            }
            if (weight[FACE_SLEEPY_LIE] > 0.002f && (c = CellSleepy(x, y, side, &a)) != 0) {
                Add(&acc, c, a * weight[FACE_SLEEPY_LIE]);
            }
            if (weight[FACE_LOVE] > 0.002f && (c = CellLove(x, y, side, &a)) != 0) {
                Add(&acc, c, a * weight[FACE_LOVE]);
            }
            if (weight[FACE_NERVOUS] > 0.002f && (c = CellNervous(x, y, side, &a)) != 0) {
                Add(&acc, c, a * weight[FACE_NERVOUS]);
            }
            for (int k = FACE_HACHIMI; k <= FACE_K_MUSIC; k++) {
                if (weight[k] > 0.002f && (c = CellKao((FacePose) k, x, y, side, &a)) != 0) {
                    Add(&acc, c, a * weight[k]);
                }
            }
            if (weight[FACE_BATTERY] > 0.002f && (c = CellBattery(x, y, side, &a)) != 0) {
                Add(&acc, c, a * weight[FACE_BATTERY]);
            }
            if (weight[FACE_ZAP] > 0.002f && (c = CellZap(x, y, side, &a)) != 0) {
                Add(&acc, c, a * weight[FACE_ZAP]);
            }
            if (weight[FACE_ALERT] > 0.002f && (c = CellAlert(x, y, side, &a)) != 0) {
                Add(&acc, c, a * weight[FACE_ALERT]);
            }
            if (acc.r + acc.g + acc.b > 3.0f) {
                FillCell(buf, x, y, ToRgb565(&acc), y0, y1);
            }
        }
    }
}
