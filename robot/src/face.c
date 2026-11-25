// face.c：像素点阵风格的眼睛。两块屏各是一只眼睛，没有鼻子和嘴。
//
// 每块屏 128×160 分成 16×20 个“大像素”（每个 8×8 像素），每个大像素画成带圆角的 7×7 小方块，
// 中间留 1 像素黑缝，看起来像 LED 点阵。
// 表情先按“大像素”算颜色，再整格填充，比逐像素画几何图形快得多。
//
// 三个表情：
//   开心（坐下）    ^ ^ 弯弯的闭眼，外侧有粉色腮红，隔一会儿轻轻往上蹦一下
//   好奇（站立）    大圆眼 + 深蓝瞳孔 + 两个白色高光，定时眨眼，瞳孔偶尔往四周看
//   困（趴下）      ︶ 闭着的眼线随呼吸明暗变化，右眼上方一个个飘出 z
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

typedef struct {
    float r, g, b;
} Rgb;

static float from[3];     // 本次过渡开始时三个表情的权重
static float weight[3];   // 当前权重
static FacePose target;
static uint32_t transition_at;

static const char *const pose_name[] = {"happy", "playful", "sleepy"};

// 每帧算一次的动画参数
static float open_amount;   // 好奇：睁眼程度 0..1（眨眼）
static float look_x;        // 好奇：瞳孔偏移（大像素）
static float look_y;
static int hop;             // 开心：往上蹦几格（0 或 1）
static float breath;        // 困：亮度 0..1
static float t_sec;

// 按时间算当前权重：从 from 用 smoothstep 过渡到目标表情 = 1、其他 = 0
static void
Sample(uint32_t now)
{
    float u = (float) (uint32_t) (now - transition_at) / FADE_MS;
    if (u > 1.0f) {
        u = 1.0f;
    }
    u = u * u * (3.0f - 2.0f * u);
    for (int i = 0; i < 3; i++) {
        float to = (i == (int) target) ? 1.0f : 0.0f;
        weight[i] = from[i] + u * (to - from[i]);
    }
}

void
FaceInit(uint32_t now)
{
    target = FACE_HAPPY_SIT;
    transition_at = now;
    from[0] = weight[0] = 1.0f;
    from[1] = weight[1] = 0.0f;
    from[2] = weight[2] = 0.0f;
}

void
FaceSetPose(FacePose p, uint32_t now)
{
    if ((unsigned) p > FACE_SLEEPY_LIE || p == target) {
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
    return ((unsigned) p <= FACE_SLEEPY_LIE) ? pose_name[p] : "?";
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
            if (acc.r + acc.g + acc.b > 3.0f) {
                FillCell(buf, x, y, ToRgb565(&acc), y0, y1);
            }
        }
    }
}
