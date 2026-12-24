/*
 * taylor.c — 数学可视化工具：泰勒展开 + 矩阵乘法
 *
 * 纯 C + Win32 GDI，不依赖第三方库。
 * 编译：见同目录 build.bat
 *
 * 模块：
 *   - 泰勒展开：sin(x), e^x, ln(1+x), 1/(1-x)，阶数滑块、误差与收敛半径
 *   - 矩阵乘法：输入 A/B 两个 2×2 或 3×3 矩阵，观察 C = B·A 的 2D/3D 连续变换动画
 */

#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#define _CRT_SECURE_NO_WARNINGS

#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <float.h>

#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(linker, "/SUBSYSTEM:WINDOWS")

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define APP_TITLE   L"数学可视化 · 泰勒展开与矩阵变换"
#define WND_CLASS   L"TaylorFitWindow"

#define WIN_W       960
#define WIN_H       640
#define MAX_COEFF   64
#define ANIM_TIMER_ID      1
#define ANIM_SEGMENT_MS    1150.0

/* ---------- 颜色 ---------- */
#define COL_BG          RGB(8, 11, 16)
#define COL_CARD        RGB(15, 21, 31)
#define COL_PLOT        RGB(8, 12, 18)
#define COL_REGION      RGB(15, 30, 45)
#define COL_GRID        RGB(30, 41, 55)
#define COL_AXIS        RGB(93, 111, 132)
#define COL_BORDER      RGB(42, 56, 74)
#define COL_GUIDE       RGB(50, 66, 86)
#define COL_TEXT        RGB(230, 237, 246)
#define COL_MUTED       RGB(125, 143, 163)
#define COL_DIM         RGB(94, 112, 131)
#define COL_TARGET      RGB(246, 248, 252)
#define COL_TAYLOR      RGB(67, 193, 255)
#define COL_TAYLOR_GLOW RGB(16, 57, 82)
#define COL_MARKER      RGB(255, 196, 74)
#define COL_RADIUS      RGB(255, 105, 112)
#define COL_GREEN       RGB(90, 211, 142)
#define COL_TRACK       RGB(28, 39, 53)

/* ---------- 函数预设 ---------- */
enum {
    FN_SIN = 0,
    FN_EXP,
    FN_LOG,
    FN_GEOM,
    FN_COUNT
};

typedef struct {
    const wchar_t *name;
    double xmin, xmax;
    double ymin, ymax;
    double x0;
    int maxOrder;
    int finiteRadius;
} Preset;

static const Preset PRESETS[FN_COUNT] = {
    { L"sin(x)",   -4.0 * M_PI, 4.0 * M_PI, -1.6,  1.6,  0.0, 45, 0 },
    { L"e^x",        -4.0,        4.0,     -2.0, 60.0,  0.0, 22, 0 },
    { L"ln(1+x)",    -0.95,       3.00,    -3.5,  2.5,  0.0, 40, 1 },
    { L"1/(1-x)",    -5.00,       0.90,    -0.5, 11.0,  0.0, 45, 1 }
};

/* ---------- 状态 ---------- */
typedef struct {
    int func;
    double x0;
    int order;
    double coeff[MAX_COEFF];
} AppState;

static AppState g_state;
static int g_dragging = 0;

/* ---------- 模块与线性代数状态 ---------- */
enum {
    MOD_TAYLOR = 0,
    MOD_LINALG = 1
};

static int g_module = MOD_TAYLOR;
static int g_linalg_ready = 0;
static int g_mat_dim = 2;
static int g_mat_stage = 3; /* 0=I, 1=A, 2=B, 3=BA */
static double g_mat_a[3][3];
static double g_mat_b[3][3];
static double g_mat_c[3][3];

static int g_edit_mat = -1; /* -1 不在编辑；0=A，1=B */
static int g_edit_r = 0;
static int g_edit_c = 0;
static int g_edit_replace = 0;
static wchar_t g_edit_buf[32];

/* 线性代数动画：当前显示矩阵在两个目标矩阵之间连续插值 */
static double g_view_mat[3][3];
static double g_view_fit[3][3];
static int g_view_fit_valid = 0;
static double g_anim_from[3][3];
static double g_anim_to[3][3];
static int g_anim_active = 0;
static int g_anim_paused = 0;
static int g_anim_next_stage = -1;
static int g_anim_target_stage = 0;
static int g_anim_sequence = 0;
static ULONGLONG g_anim_start = 0;
static ULONGLONG g_anim_paused_ms = 0;
static int g_linalg_intro_pending = 1;

/* 矩阵视图的手动缩放 / 平移 */
static double g_linalg_zoom = 1.0;
static double g_linalg_pan_x = 0.0;
static double g_linalg_pan_y = 0.0;
static int g_view_dragging = 0;
static int g_view_drag_x = 0;
static int g_view_drag_y = 0;

/* ---------- 窗口与 GDI 资源 ---------- */
static HWND  g_hwnd = NULL;
static double g_scale = 1.0;
static int   g_clientW = 0;
static int   g_clientH = 0;

static HDC     g_memdc = NULL;
static HBITMAP g_backbuf = NULL;
static HBITMAP g_oldbmp = NULL;

static HFONT g_fontTitle = NULL;
static HFONT g_fontSub = NULL;
static HFONT g_fontH1 = NULL;
static HFONT g_fontBig = NULL;
static HFONT g_fontBody = NULL;
static HFONT g_fontSmall = NULL;
static HFONT g_fontTiny = NULL;

static HPEN g_penGrid = NULL;
static HPEN g_penAxis = NULL;
static HPEN g_penGuide = NULL;
static HPEN g_penTarget = NULL;
static HPEN g_penTaylor = NULL;
static HPEN g_penTaylorGlow = NULL;
static HPEN g_penRadius = NULL;
static HPEN g_penDivider = NULL;
static HPEN g_penMarkerEdge = NULL;
static HPEN g_penVec1 = NULL;
static HPEN g_penVec2 = NULL;
static HPEN g_penVec3 = NULL;

static HBRUSH g_brushBg = NULL;
static HBRUSH g_brushCard = NULL;
static HBRUSH g_brushPlot = NULL;
static HBRUSH g_brushRegion = NULL;
static HBRUSH g_brushBorder = NULL;
static HBRUSH g_brushTrack = NULL;
static HBRUSH g_brushFill = NULL;
static HBRUSH g_brushMarker = NULL;
static HBRUSH g_brushKnob = NULL;
static HBRUSH g_brushVec1 = NULL;
static HBRUSH g_brushVec2 = NULL;
static HBRUSH g_brushVec3 = NULL;

/* ---------- 小工具 ---------- */
static int S(double v) {
    return (int)(v * g_scale + 0.5);
}

static int finite_d(double v) {
    return v == v && v <= DBL_MAX && v >= -DBL_MAX;
}

static double clamp_d(double v, double lo, double hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

/* ╔══════════════════════════════════════════════════════════════════════╗
 * ║                        纯计算区（数学核心）                          ║
 * ╠══════════════════════════════════════════════════════════════════════╣
 * ║ 这一整段不涉及窗口、GDI、鼠标或键盘，只负责数学计算：                ║
 * ║   1. 目标函数求值                                                    ║
 * ║   2. 在展开点 x0 处生成泰勒系数 c[k] = f^(k)(x0) / k!               ║
 * ║   3. 用 Horner 法计算 P_n(x)                                         ║
 * ║   4. 收敛半径与数值采样误差                                          ║
 * ║                                                                      ║
 * ║ 泰勒多项式：                                                         ║
 * ║   P_n(x) = Σ(k=0..n) c[k] * (x - x0)^k                               ║
 * ║   c[k]   = f^(k)(x0) / k!                                            ║
 * ╚══════════════════════════════════════════════════════════════════════╝ */

/* 目标函数 f(x) */
static double eval_func(int func, double x) {
    switch (func) {
    case FN_SIN:  return sin(x);
    case FN_EXP:  return exp(x);
    case FN_LOG:  return log(1.0 + x);
    case FN_GEOM: return 1.0 / (1.0 - x);
    default:      return 0.0;
    }
}

/* ┌──────────────────────────────────────────────────────────────────────┐
 * │ 核心：生成泰勒系数                                                   │
 * │   c[k] = f^(k)(x0) / k!                                              │
 * │ 注意：这里只用到展开点 x0 处的导数，不涉及中间点 ξ。                 │
 * └──────────────────────────────────────────────────────────────────────┘ */
static void rebuild_coeffs(void) {
    const Preset *p = &PRESETS[g_state.func];
    int n = p->maxOrder;
    double x0 = g_state.x0;

    if (n >= MAX_COEFF) n = MAX_COEFF - 1;

    if (g_state.func == FN_SIN) {
        /* sin 的 k 阶导数在 x0 处：sin(x0 + k*pi/2) */
        double fact = 1.0;
        for (int k = 0; k <= n; ++k) {
            if (k > 0) fact *= (double)k;
            g_state.coeff[k] = sin(x0 + (double)k * (M_PI / 2.0)) / fact;
        }
    } else if (g_state.func == FN_EXP) {
        /* e^x 的 k 阶导数还是 e^x */
        g_state.coeff[0] = exp(x0);
        for (int k = 1; k <= n; ++k)
            g_state.coeff[k] = g_state.coeff[k - 1] / (double)k;
    } else if (g_state.func == FN_LOG) {
        /* ln(1+x)：先算 c0、c1，再按导数递推 */
        double a = 1.0 + x0;
        g_state.coeff[0] = log(a);
        if (n >= 1) g_state.coeff[1] = 1.0 / a;
        for (int k = 2; k <= n; ++k)
            g_state.coeff[k] = -g_state.coeff[k - 1] * (double)(k - 1) / ((double)k * a);
    } else { /* FN_GEOM */
        /* 1/(1-x)：系数是等比数列 */
        double a = 1.0 - x0;
        g_state.coeff[0] = 1.0 / a;
        for (int k = 1; k <= n; ++k)
            g_state.coeff[k] = g_state.coeff[k - 1] / a;
    }
}

/* ┌──────────────────────────────────────────────────────────────────────┐
 * │ 用 Horner 法计算 P_n(x)                                              │
 * │   ((c[n]·t + c[n-1])·t + ...)·t + c[0],  t = x - x0                  │
 * └──────────────────────────────────────────────────────────────────────┘ */
static double eval_poly(double x, int order) {
    const Preset *p = &PRESETS[g_state.func];
    if (order < 0) order = 0;
    if (order > p->maxOrder) order = p->maxOrder;

    double t = x - g_state.x0;
    double r = g_state.coeff[order];
    for (int k = order - 1; k >= 0; --k)
        r = r * t + g_state.coeff[k];
    return r;
}

/* 收敛半径 */
static double current_radius(void) {
    if (g_state.func == FN_LOG)  return 1.0 + g_state.x0;
    if (g_state.func == FN_GEOM) return 1.0 - g_state.x0;
    return 0.0; /* sin / e^x 的收敛半径是无穷大 */
}

static int has_finite_radius(void) {
    return PRESETS[g_state.func].finiteRadius;
}

/* ┌──────────────────────────────────────────────────────────────────────┐
 * │ 数值采样误差：max |f(x) - P_n(x)|                                    │
 * │ 不是拉格朗日余项，也不是严格上界；仅在可见区间取 1201 个点采样。     │
 * └──────────────────────────────────────────────────────────────────────┘ */
static double max_error(void) {
    const Preset *p = &PRESETS[g_state.func];
    const int samples = 1200;
    double mx = 0.0;

    for (int i = 0; i <= samples; ++i) {
        double x = p->xmin + (p->xmax - p->xmin) * (double)i / (double)samples;
        double f = eval_func(g_state.func, x);
        double q = eval_poly(x, g_state.order);
        double e = fabs(f - q);
        if (!finite_d(e)) return HUGE_VAL;
        if (e > mx) mx = e;
    }
    return mx;
}

/* ╔══════════════════════════════════════════════════════════════════════╗
 * ║                        纯计算区结束                                  ║
 * ╚══════════════════════════════════════════════════════════════════════╝ */

static void reset_state(int func) {
    const Preset *p = &PRESETS[func];
    g_state.func = func;
    g_state.x0 = p->x0;
    g_state.order = 0;
    rebuild_coeffs();
}

/* ---------- 坐标映射 ---------- */
static double map_x(const RECT *plot, double x) {
    const Preset *p = &PRESETS[g_state.func];
    return (double)plot->left +
           (x - p->xmin) / (p->xmax - p->xmin) * (double)(plot->right - plot->left);
}

static double map_y(const RECT *plot, double y) {
    const Preset *p = &PRESETS[g_state.func];
    return (double)plot->bottom -
           (y - p->ymin) / (p->ymax - p->ymin) * (double)(plot->bottom - plot->top);
}

static double nice_step(double range, int target) {
    if (target < 1) target = 1;
    if (range <= 0.0) return 1.0;

    double raw = range / (double)target;
    double mag = pow(10.0, floor(log10(raw)));
    double norm = raw / mag;
    double mult = 10.0;

    if (norm <= 1.2)      mult = 1.0;
    else if (norm <= 3.0) mult = 2.0;
    else if (norm <= 5.5) mult = 5.0;
    return mult * mag;
}

static void format_tick(wchar_t *buf, size_t n, double v, double step) {
    if (fabs(v) < fabs(step) * 1e-6) v = 0.0;
    if (fabs(step) >= 1.0)
        swprintf(buf, n, L"%.0f", v);
    else if (fabs(step) >= 0.1)
        swprintf(buf, n, L"%.1f", v);
    else
        swprintf(buf, n, L"%.2f", v);
}

/* ---------- 文本 ---------- */
static void draw_text(HDC dc, HFONT font, COLORREF color, int x, int y, const wchar_t *s) {
    HFONT old = (HFONT)SelectObject(dc, font);
    SetTextColor(dc, color);
    TextOutW(dc, S((double)x), S((double)y), s, (int)wcslen(s));
    SelectObject(dc, old);
}

static void draw_text_px(HDC dc, HFONT font, COLORREF color, int x, int y, const wchar_t *s) {
    HFONT old = (HFONT)SelectObject(dc, font);
    SetTextColor(dc, color);
    TextOutW(dc, x, y, s, (int)wcslen(s));
    SelectObject(dc, old);
}

static void draw_text_right(HDC dc, HFONT font, COLORREF color, int x, int y, const wchar_t *s) {
    HFONT old = (HFONT)SelectObject(dc, font);
    SetTextColor(dc, color);
    SetTextAlign(dc, TA_RIGHT | TA_TOP);
    TextOutW(dc, S((double)x), S((double)y), s, (int)wcslen(s));
    SetTextAlign(dc, TA_LEFT | TA_TOP);
    SelectObject(dc, old);
}

static void draw_text_center_rect(HDC dc, HFONT font, COLORREF color, RECT r, const wchar_t *s) {
    HFONT old = (HFONT)SelectObject(dc, font);
    SetTextColor(dc, color);
    SetBkMode(dc, TRANSPARENT);
    DrawTextW(dc, s, (int)wcslen(s), &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
}

static void draw_button(HDC dc, RECT r, const wchar_t *text, int active) {
    HPEN oldPen = (HPEN)SelectObject(dc, active ? g_penTaylor : g_penDivider);
    HBRUSH oldBrush = (HBRUSH)SelectObject(dc, active ? g_brushRegion : g_brushCard);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, S(7), S(7));
    draw_text_center_rect(dc, g_fontSmall, active ? COL_TAYLOR : COL_MUTED, r, text);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
}

/* ---------- 阶数滑块 ---------- */
static RECT slider_track_rect(void) {
    RECT r = { S(80), S(554), S(716), S(562) };
    return r;
}

static int slider_hit_test(int x, int y) {
    RECT r = slider_track_rect();
    int padX = S(14);
    int padY = S(26);
    return x >= r.left - padX && x <= r.right + padX &&
           y >= r.top - padY && y <= r.bottom + padY;
}

static void set_order_from_mouse(int mx) {
    RECT r = slider_track_rect();
    int width = r.right - r.left;
    if (width <= 0) return;

    double f = (double)(mx - r.left) / (double)width;
    f = clamp_d(f, 0.0, 1.0);

    int maxOrder = PRESETS[g_state.func].maxOrder;
    int o = (int)lround(f * (double)maxOrder);
    if (o < 0) o = 0;
    if (o > maxOrder) o = maxOrder;

    if (o != g_state.order) {
        g_state.order = o;
        InvalidateRect(g_hwnd, NULL, FALSE);
    }
}

static void draw_slider(HDC dc) {
    const Preset *p = &PRESETS[g_state.func];
    RECT r = slider_track_rect();
    int cy = (r.top + r.bottom) / 2;
    int knobR = S(10);
    double frac = (p->maxOrder > 0) ? (double)g_state.order / (double)p->maxOrder : 0.0;
    int knobX = r.left + (int)lround((double)(r.right - r.left) * frac);
    wchar_t buf[64];

    draw_text(dc, g_fontSmall, COL_MUTED, 80, 534, L"拖动调节阶数 n");
    swprintf(buf, 64, L"n = %d / %d", g_state.order, p->maxOrder);
    draw_text_right(dc, g_fontSmall, COL_TEXT, 716, 534, buf);

    FillRect(dc, &r, g_brushTrack);
    if (knobX > r.left) {
        RECT fill = r;
        fill.right = knobX;
        FillRect(dc, &fill, g_brushFill);
    }

    HBRUSH oldBrush = (HBRUSH)SelectObject(dc, g_brushKnob);
    HPEN oldPen = (HPEN)SelectObject(dc, g_penTaylor);
    Ellipse(dc, knobX - knobR, cy - knobR, knobX + knobR + 1, cy + knobR + 1);
    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
}

/* ---------- 坐标轴和网格 ---------- */
static void draw_axes_and_grid(HDC dc, const RECT *plot) {
    const Preset *p = &PRESETS[g_state.func];
    double xstep = nice_step(p->xmax - p->xmin, 10);
    double ystep = nice_step(p->ymax - p->ymin, 7);

    wchar_t buf[32];
    long k0, k1;

    /* 网格 */
    SelectObject(dc, g_penGrid);

    k0 = (long)ceil(p->xmin / xstep);
    k1 = (long)floor(p->xmax / xstep);
    for (long k = k0; k <= k1; ++k) {
        double v = (double)k * xstep;
        int x = (int)lround(map_x(plot, v));
        MoveToEx(dc, x, plot->top, NULL);
        LineTo(dc, x, plot->bottom);
    }

    k0 = (long)ceil(p->ymin / ystep);
    k1 = (long)floor(p->ymax / ystep);
    for (long k = k0; k <= k1; ++k) {
        double v = (double)k * ystep;
        int y = (int)lround(map_y(plot, v));
        MoveToEx(dc, plot->left, y, NULL);
        LineTo(dc, plot->right, y);
    }

    /* 坐标轴 */
    SelectObject(dc, g_penAxis);
    if (p->xmin < 0.0 && p->xmax > 0.0) {
        int x = (int)lround(map_x(plot, 0.0));
        MoveToEx(dc, x, plot->top, NULL);
        LineTo(dc, x, plot->bottom);
    }
    if (p->ymin < 0.0 && p->ymax > 0.0) {
        int y = (int)lround(map_y(plot, 0.0));
        MoveToEx(dc, plot->left, y, NULL);
        LineTo(dc, plot->right, y);
    }

    /* 刻度标签 */
    HFONT oldFont = (HFONT)SelectObject(dc, g_fontSmall);
    SetTextColor(dc, COL_MUTED);
    SetBkMode(dc, TRANSPARENT);

    SetTextAlign(dc, TA_CENTER | TA_TOP);
    k0 = (long)ceil(p->xmin / xstep);
    k1 = (long)floor(p->xmax / xstep);
    for (long k = k0; k <= k1; ++k) {
        double v = (double)k * xstep;
        int x = (int)lround(map_x(plot, v));
        format_tick(buf, 32, v, xstep);
        TextOutW(dc, x, plot->bottom + S(8), buf, (int)wcslen(buf));
    }
    SetTextAlign(dc, TA_LEFT | TA_TOP);

    SelectObject(dc, g_penAxis);
    k0 = (long)ceil(p->xmin / xstep);
    k1 = (long)floor(p->xmax / xstep);
    for (long k = k0; k <= k1; ++k) {
        double v = (double)k * xstep;
        int x = (int)lround(map_x(plot, v));
        MoveToEx(dc, x, plot->bottom, NULL);
        LineTo(dc, x, plot->bottom + S(4));
    }

    SetTextAlign(dc, TA_RIGHT | TA_TOP);
    k0 = (long)ceil(p->ymin / ystep);
    k1 = (long)floor(p->ymax / ystep);
    for (long k = k0; k <= k1; ++k) {
        double v = (double)k * ystep;
        int y = (int)lround(map_y(plot, v));
        format_tick(buf, 32, v, ystep);
        TextOutW(dc, plot->left - S(9), y - S(7), buf, (int)wcslen(buf));
    }
    SetTextAlign(dc, TA_LEFT | TA_TOP);

    k0 = (long)ceil(p->ymin / ystep);
    k1 = (long)floor(p->ymax / ystep);
    for (long k = k0; k <= k1; ++k) {
        double v = (double)k * ystep;
        int y = (int)lround(map_y(plot, v));
        MoveToEx(dc, plot->left - S(4), y, NULL);
        LineTo(dc, plot->left, y);
    }

    SelectObject(dc, oldFont);
}

/* ---------- 收敛区间 ---------- */
static void draw_region(HDC dc, const RECT *plot) {
    if (!has_finite_radius()) return;

    const Preset *p = &PRESETS[g_state.func];
    double R = current_radius();
    double l = g_state.x0 - R;
    double r = g_state.x0 + R;
    if (l < p->xmin) l = p->xmin;
    if (r > p->xmax) r = p->xmax;
    if (r <= l) return;

    RECT rr;
    rr.left = (int)lround(map_x(plot, l));
    rr.right = (int)lround(map_x(plot, r));
    rr.top = plot->top;
    rr.bottom = plot->bottom;
    FillRect(dc, &rr, g_brushRegion);
}

/* ---------- 曲线 ---------- */
static void draw_curve(HDC dc, const RECT *plot, int polynomial, HPEN pen) {
    const Preset *p = &PRESETS[g_state.func];
    int samples = (plot->right - plot->left) * 2;
    if (samples < 64) samples = 64;
    if (samples > 4000) samples = 4000;

    static POINT pts[4096];
    int seg = 0;
    double yr = p->ymax - p->ymin;
    double ylo = p->ymin - 2.0 * yr;
    double yhi = p->ymax + 2.0 * yr;

    SelectObject(dc, pen);

    for (int i = 0; i <= samples; ++i) {
        double x = p->xmin + (p->xmax - p->xmin) * (double)i / (double)samples;
        double y = polynomial ? eval_poly(x, g_state.order) : eval_func(g_state.func, x);

        if (!finite_d(y)) {
            if (seg >= 2) Polyline(dc, pts, seg);
            seg = 0;
            continue;
        }

        y = clamp_d(y, ylo, yhi);
        pts[seg].x = (LONG)lround(map_x(plot, x));
        pts[seg].y = (LONG)lround(map_y(plot, y));
        ++seg;

        if (seg == 4096) {
            Polyline(dc, pts, seg);
            seg = 0;
        }
    }

    if (seg >= 2) Polyline(dc, pts, seg);
}

static void draw_curves(HDC dc, const RECT *plot) {
    const Preset *p = &PRESETS[g_state.func];
    int saved = SaveDC(dc);
    IntersectClipRect(dc, plot->left, plot->top, plot->right, plot->bottom);

    /* 收敛边界 */
    if (has_finite_radius()) {
        double R = current_radius();
        double l = g_state.x0 - R;
        double r = g_state.x0 + R;

        SelectObject(dc, g_penRadius);
        if (l >= p->xmin && l <= p->xmax) {
            int x = (int)lround(map_x(plot, l));
            MoveToEx(dc, x, plot->top, NULL);
            LineTo(dc, x, plot->bottom);
        }
        if (r >= p->xmin && r <= p->xmax) {
            int x = (int)lround(map_x(plot, r));
            MoveToEx(dc, x, plot->top, NULL);
            LineTo(dc, x, plot->bottom);
        }
    }

    /* 展开点所在的竖线 */
    SelectObject(dc, g_penGuide);
    {
        int x = (int)lround(map_x(plot, g_state.x0));
        MoveToEx(dc, x, plot->top, NULL);
        LineTo(dc, x, plot->bottom);
    }

    /* 先画青色光晕，再画白色目标曲线，最后画亮青色多项式，
       这样既能看到目标曲线，也能看到逼近曲线。 */
    draw_curve(dc, plot, 1, g_penTaylorGlow);
    draw_curve(dc, plot, 0, g_penTarget);
    draw_curve(dc, plot, 1, g_penTaylor);

    /* 展开点标记 */
    {
        double fx0 = eval_func(g_state.func, g_state.x0);
        int mx = (int)lround(map_x(plot, g_state.x0));
        int my = (int)lround(map_y(plot, fx0));
        int r = S(5);

        HBRUSH oldBrush = (HBRUSH)SelectObject(dc, g_brushMarker);
        HPEN oldPen = (HPEN)SelectObject(dc, g_penMarkerEdge);
        Ellipse(dc, mx - r, my - r, mx + r + 1, my + r + 1);
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
    }

    RestoreDC(dc, saved);
}

/* ---------- 绘图 ---------- */
static void draw_plot(HDC dc) {
    RECT card = { S(36),  S(84),  S(734), S(586) };
    RECT plot = { S(80),  S(100), S(716), S(504) };

    FillRect(dc, &card, g_brushCard);
    FrameRect(dc, &card, g_brushBorder);

    FillRect(dc, &plot, g_brushPlot);
    draw_region(dc, &plot);
    draw_axes_and_grid(dc, &plot);
    draw_curves(dc, &plot);
    FrameRect(dc, &plot, g_brushBorder);
}

static void legend_line(HDC dc, HPEN pen, int y) {
    SelectObject(dc, pen);
    MoveToEx(dc, S(768), S((double)y + 5.0), NULL);
    LineTo(dc, S(792), S((double)y + 5.0));
}

static void draw_panel(HDC dc) {
    RECT card = { S(750), S(84), S(924), S(586) };
    const Preset *p = &PRESETS[g_state.func];
    wchar_t buf[128];

    FillRect(dc, &card, g_brushCard);
    FrameRect(dc, &card, g_brushBorder);

    draw_text(dc, g_fontSmall, COL_MUTED, 766, 100, L"当前函数");
    draw_text(dc, g_fontH1, COL_TEXT, 766, 113, p->name);

    draw_text(dc, g_fontSmall, COL_MUTED, 766, 156, L"展开点 x0");
    swprintf(buf, 128, L"x0 = %.3f", g_state.x0);
    draw_text(dc, g_fontBody, COL_TEXT, 766, 170, buf);

    draw_text(dc, g_fontSmall, COL_MUTED, 766, 200, L"阶数 n");
    swprintf(buf, 128, L"最高 %d", p->maxOrder);
    draw_text_right(dc, g_fontTiny, COL_DIM, 908, 201, buf);

    swprintf(buf, 128, L"n = %d", g_state.order);
    draw_text(dc, g_fontBig, COL_TAYLOR, 766, 214, buf);

    draw_text(dc, g_fontSmall, COL_MUTED, 766, 250, L"可见区间最大误差");
    {
        double err = max_error();
        if (!finite_d(err)) wcscpy(buf, L"∞");
        else swprintf(buf, 128, L"%.2e", err);
        draw_text(dc, g_fontBody, COL_TEXT, 766, 264, buf);
    }

    draw_text(dc, g_fontSmall, COL_MUTED, 766, 294, L"收敛半径");
    if (has_finite_radius()) swprintf(buf, 128, L"R = %.3f", current_radius());
    else wcscpy(buf, L"R = ∞");
    draw_text(dc, g_fontBody, COL_TEXT, 766, 308, buf);

    /* 分隔线 */
    SelectObject(dc, g_penDivider);
    MoveToEx(dc, S(766), S(338), NULL);
    LineTo(dc, S(908), S(338));

    draw_text(dc, g_fontSmall, COL_MUTED, 766, 350, L"图例");

    legend_line(dc, g_penTarget, 370);
    draw_text(dc, g_fontTiny, COL_TEXT, 800, 370, L"目标函数");

    legend_line(dc, g_penTaylorGlow, 394);
    legend_line(dc, g_penTaylor, 394);
    draw_text(dc, g_fontTiny, COL_TEXT, 800, 394, L"泰勒多项式");

    {
        HBRUSH oldBrush = (HBRUSH)SelectObject(dc, g_brushMarker);
        HPEN oldPen = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, S(770), S(420), S(778), S(428));
        SelectObject(dc, oldPen);
        SelectObject(dc, oldBrush);
    }
    draw_text(dc, g_fontTiny, COL_TEXT, 800, 418, L"展开点");

    if (has_finite_radius()) {
        legend_line(dc, g_penRadius, 442);
        draw_text(dc, g_fontTiny, COL_TEXT, 800, 442, L"收敛边界");
    }

    /* 交互提示 */
    draw_text(dc, g_fontSmall, COL_MUTED, 766, 496, L"操作");
    draw_text(dc, g_fontTiny, COL_DIM, 766, 516, L"拖动滑块调节阶数");
    draw_text(dc, g_fontTiny, COL_DIM, 766, 538, L"Ctrl+←→ 移动展开点");
}

/* ╔══════════════════════════════════════════════════════════════════════╗
 * ║                       线性代数模块：矩阵计算                          ║
 * ╚══════════════════════════════════════════════════════════════════════╝ */

static void mat_zero(double m[3][3]) {
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            m[r][c] = 0.0;
}

static void mat_multiply(double out[3][3], const double left[3][3], const double right[3][3]) {
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            double sum = 0.0;
            for (int k = 0; k < 3; ++k)
                sum += left[r][k] * right[k][c];
            out[r][c] = sum;
        }
    }
}

static void mat_apply3(const double m[3][3], double x, double y, double z,
                       double *ox, double *oy, double *oz) {
    *ox = m[0][0] * x + m[0][1] * y + m[0][2] * z;
    *oy = m[1][0] * x + m[1][1] * y + m[1][2] * z;
    *oz = m[2][0] * x + m[2][1] * y + m[2][2] * z;
}

static void mat_apply2(const double m[3][3], double x, double y,
                       double *ox, double *oy) {
    *ox = m[0][0] * x + m[0][1] * y;
    *oy = m[1][0] * x + m[1][1] * y;
}

static void mat_set_defaults(void) {
    mat_zero(g_mat_a);
    mat_zero(g_mat_b);
    mat_zero(g_mat_c);

    if (g_mat_dim == 2) {
        /* A：剪切；B：逆时针 90° 旋转；C = B·A */
        g_mat_a[0][0] = 1.0;
        g_mat_a[0][1] = 0.5;
        g_mat_a[1][1] = 1.0;

        g_mat_b[0][1] = -1.0;
        g_mat_b[1][0] = 1.0;
    } else {
        /* A：x += z 的剪切；B：绕 z 轴旋转 90° */
        g_mat_a[0][0] = 1.0;
        g_mat_a[0][2] = 0.5;
        g_mat_a[1][1] = 1.0;
        g_mat_a[2][2] = 1.0;

        g_mat_b[0][1] = -1.0;
        g_mat_b[1][0] = 1.0;
        g_mat_b[2][2] = 1.0;
    }

    mat_multiply(g_mat_c, g_mat_b, g_mat_a);
}

static void mat_stage(int stage, double out[3][3]) {
    if (stage == 0) {
        mat_zero(out);
        out[0][0] = 1.0;
        out[1][1] = 1.0;
        out[2][2] = 1.0;
    } else if (stage == 1) {
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                out[r][c] = g_mat_a[r][c];
    } else if (stage == 2) {
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                out[r][c] = g_mat_b[r][c];
    } else {
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                out[r][c] = g_mat_c[r][c];
    }
}

static void linalg_sync_view_to_stage(void) {
    mat_stage(g_mat_stage, g_view_mat);
    g_view_fit_valid = 0;
}

static void linalg_anim_cancel(void) {
    if (g_hwnd && g_anim_active) KillTimer(g_hwnd, ANIM_TIMER_ID);
    g_anim_active = 0;
    g_anim_paused = 0;
    g_anim_next_stage = -1;
    g_anim_sequence = 0;
    g_anim_paused_ms = 0;
    g_view_fit_valid = 0;
}

static void linalg_anim_stop(void) {
    if (g_anim_active) {
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                g_view_mat[r][c] = g_anim_to[r][c];
    }
    linalg_anim_cancel();
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static void linalg_anim_begin_segment(int stage, int nextStage) {
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            g_anim_from[r][c] = g_view_mat[r][c];
    mat_stage(stage, g_anim_to);
    g_anim_target_stage = stage;
    g_anim_next_stage = nextStage;
    g_mat_stage = stage;
    g_anim_paused_ms = 0;
    g_anim_paused = 0;
    g_anim_active = 1;
    g_anim_start = GetTickCount64();
    if (g_hwnd) {
        SetTimer(g_hwnd, ANIM_TIMER_ID, 16, NULL);
        InvalidateRect(g_hwnd, NULL, FALSE);
    }
}

static void linalg_anim_start_stage(int stage) {
    if (stage < 0 || stage > 3) return;
    linalg_anim_cancel();
    mat_stage(stage, g_view_fit);
    g_view_fit_valid = 1;
    linalg_anim_begin_segment(stage, -1);
}

static void linalg_anim_play_full(void) {
    linalg_anim_cancel();
    mat_stage(0, g_view_mat);
    mat_stage(3, g_view_fit);
    g_view_fit_valid = 1;
    g_anim_sequence = 1;
    linalg_anim_begin_segment(1, 3);
}

static void linalg_anim_toggle_play(void) {
    if (g_anim_active) {
        if (g_anim_paused) {
            g_anim_start = GetTickCount64() - g_anim_paused_ms;
            g_anim_paused = 0;
            if (g_hwnd) SetTimer(g_hwnd, ANIM_TIMER_ID, 16, NULL);
        } else {
            g_anim_paused_ms = GetTickCount64() - g_anim_start;
            g_anim_paused = 1;
        }
        if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
    } else {
        linalg_anim_play_full();
    }
}

static void linalg_anim_tick(void) {
    if (!g_anim_active || g_anim_paused) return;
    double t = (double)(GetTickCount64() - g_anim_start) / ANIM_SEGMENT_MS;
    if (t >= 1.0) {
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c)
                g_view_mat[r][c] = g_anim_to[r][c];

        if (g_anim_next_stage >= 0) {
            int next = g_anim_next_stage;
            linalg_anim_begin_segment(next, -1);
        } else {
            g_anim_active = 0;
            g_anim_paused = 0;
            g_anim_next_stage = -1;
            g_anim_sequence = 0;
            g_view_fit_valid = 0;
            if (g_hwnd) {
                KillTimer(g_hwnd, ANIM_TIMER_ID);
                InvalidateRect(g_hwnd, NULL, FALSE);
            }
        }
        return;
    }

    if (t < 0.0) t = 0.0;
    double e = t * t * (3.0 - 2.0 * t);
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) {
            g_view_mat[r][c] =
                g_anim_from[r][c] * (1.0 - e) + g_anim_to[r][c] * e;
        }
    }
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static int mat_parse(const wchar_t *s, double *out) {
    if (!s || !s[0]) return 0;
    wchar_t *end = NULL;
    double v = wcstod(s, &end);
    if (end == s || *end != 0) return 0;
    if (!finite_d(v)) return 0;
    if (v < -1000.0) v = -1000.0;
    if (v > 1000.0) v = 1000.0;
    *out = v;
    return 1;
}

static void mat_commit_edit(void);

static void mat_begin_edit(int which, int r, int c) {
    if (g_edit_mat >= 0) mat_commit_edit();
    g_edit_mat = which;
    g_edit_r = r;
    g_edit_c = c;
    g_edit_replace = 1;
    double value = (which == 0) ? g_mat_a[r][c] : g_mat_b[r][c];
    swprintf(g_edit_buf, 32, L"%.2f", value);
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static void mat_commit_edit(void) {
    if (g_edit_mat < 0) return;
    double v = 0.0;
    if (mat_parse(g_edit_buf, &v)) {
        if (g_edit_mat == 0) g_mat_a[g_edit_r][g_edit_c] = v;
        else g_mat_b[g_edit_r][g_edit_c] = v;
    }
    g_edit_mat = -1;
    mat_multiply(g_mat_c, g_mat_b, g_mat_a);
    if (g_module == MOD_LINALG) {
        if (g_anim_active) linalg_anim_stop();
        linalg_sync_view_to_stage();
    }
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static void mat_cancel_edit(void) {
    if (g_edit_mat < 0) return;
    g_edit_mat = -1;
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static void mat_edit_next(int dir) {
    int dim = g_mat_dim;
    int total = 2 * dim * dim;
    int idx = g_edit_mat * dim * dim + g_edit_r * dim + g_edit_c;
    idx = (idx + dir + total) % total;
    int nextMat = idx / (dim * dim);
    int rem = idx % (dim * dim);
    int nr = rem / dim;
    int nc = rem % dim;
    mat_commit_edit();
    mat_begin_edit(nextMat, nr, nc);
}

static void mat_edit_backspace(void) {
    if (g_edit_mat < 0) return;
    if (g_edit_replace) {
        g_edit_buf[0] = 0;
        g_edit_replace = 0;
    } else {
        size_t len = wcslen(g_edit_buf);
        if (len > 0) g_edit_buf[len - 1] = 0;
    }
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static void mat_edit_insert(wchar_t ch) {
    if (g_edit_mat < 0) return;
    if (g_edit_replace) {
        g_edit_buf[0] = 0;
        g_edit_replace = 0;
    }
    size_t len = wcslen(g_edit_buf);
    if (len < 31) {
        g_edit_buf[len] = ch;
        g_edit_buf[len + 1] = 0;
    }
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static void linalg_view_reset(void) {
    g_linalg_zoom = 1.0;
    g_linalg_pan_x = 0.0;
    g_linalg_pan_y = 0.0;
    if (g_view_dragging) {
        g_view_dragging = 0;
        if (GetCapture() == g_hwnd) ReleaseCapture();
    }
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static void linalg_init(void) {
    if (g_linalg_ready) return;
    g_linalg_ready = 1;
    g_mat_dim = 2;
    g_mat_stage = 3;
    mat_set_defaults();
    mat_stage(g_mat_stage, g_view_mat);
    g_view_fit_valid = 0;
    g_linalg_intro_pending = 1;
    linalg_view_reset();
}

static void linalg_reset(void) {
    if (g_edit_mat >= 0) mat_commit_edit();
    linalg_anim_stop();
    g_mat_stage = 3;
    mat_set_defaults();
    linalg_sync_view_to_stage();
    linalg_view_reset();
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
    linalg_anim_play_full();
}

static void linalg_set_dimension(int dim) {
    if (dim != 2 && dim != 3) return;
    if (g_edit_mat >= 0) mat_commit_edit();
    if (dim == g_mat_dim) return;
    linalg_anim_stop();
    g_mat_dim = dim;
    g_mat_stage = 3;
    mat_set_defaults();
    linalg_sync_view_to_stage();
    linalg_view_reset();
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
    linalg_anim_play_full();
}

/* 线性代数界面布局 */
static RECT la_input_card_rect(void) {
    RECT r = { S(36), S(84), S(340), S(586) };
    return r;
}

static RECT la_view_card_rect(void) {
    RECT r = { S(356), S(84), S(924), S(586) };
    return r;
}

static RECT la_plot_rect(void) {
    RECT r = { S(372), S(136), S(908), S(566) };
    return r;
}

static RECT la_tab_rect(int index) {
    RECT r = { S(748 + index * 90), S(14), S(748 + index * 90 + 82), S(44) };
    return r;
}

static RECT la_dim_button_rect(int index) {
    RECT r = { S(index == 0 ? 244 : 286), S(92),
               S(index == 0 ? 278 : 320), S(118) };
    return r;
}

static RECT la_stage_button_rect(int index) {
    RECT r = { S(704 + index * 48), S(92), S(744 + index * 48), S(120) };
    return r;
}

static RECT la_play_button_rect(void) {
    RECT r = { S(560), S(92), S(632), S(120) };
    return r;
}

static RECT la_fit_button_rect(void) {
    RECT r = { S(466), S(92), S(530), S(120) };
    return r;
}

static RECT la_cell_rect(int which, int r, int c) {
    int cellW = (g_mat_dim == 2) ? 50 : 36;
    int cellH = (g_mat_dim == 2) ? 34 : 27;
    int x = (which == 0 ? 62 : 196) + c * cellW;
    int y = 152 + r * cellH;
    RECT out = { S(x), S(y), S(x + cellW), S(y + cellH) };
    return out;
}

static RECT la_result_cell_rect(int r, int c) {
    int cellW = (g_mat_dim == 2) ? 50 : 36;
    int cellH = (g_mat_dim == 2) ? 34 : 27;
    int x = 62 + c * cellW;
    int y = 278 + r * cellH;
    RECT out = { S(x), S(y), S(x + cellW), S(y + cellH) };
    return out;
}

static int hit_rect_px(int x, int y, RECT r) {
    return x >= r.left && x <= r.right && y >= r.top && y <= r.bottom;
}

static int la_hit_cell(int x, int y, int *which, int *r, int *c) {
    for (int m = 0; m < 2; ++m) {
        for (int rr = 0; rr < g_mat_dim; ++rr) {
            for (int cc = 0; cc < g_mat_dim; ++cc) {
                if (hit_rect_px(x, y, la_cell_rect(m, rr, cc))) {
                    *which = m;
                    *r = rr;
                    *c = cc;
                    return 1;
                }
            }
        }
    }
    return 0;
}

static int la_hit_any_button(int x, int y) {
    for (int i = 0; i < 2; ++i) {
        if (hit_rect_px(x, y, la_tab_rect(i))) return 1;
        if (hit_rect_px(x, y, la_dim_button_rect(i))) return 1;
    }
    for (int i = 0; i < 4; ++i) {
        if (hit_rect_px(x, y, la_stage_button_rect(i))) return 1;
    }
    if (hit_rect_px(x, y, la_play_button_rect())) return 1;
    if (hit_rect_px(x, y, la_fit_button_rect())) return 1;
    int m, r, c;
    return la_hit_cell(x, y, &m, &r, &c);
}

static void set_module(int module) {
    if (g_edit_mat >= 0) mat_commit_edit();
    if (g_view_dragging) {
        g_view_dragging = 0;
        if (GetCapture() == g_hwnd) ReleaseCapture();
    }
    if (module == g_module) return;
    if (g_module == MOD_LINALG) linalg_anim_stop();
    g_module = module;
    if (module == MOD_LINALG) {
        linalg_init();
        if (g_linalg_intro_pending) {
            g_linalg_intro_pending = 0;
            linalg_anim_play_full();
        }
    }
    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

/* ---------- 线性代数视图：坐标投影与绘制 ---------- */
typedef struct {
    double cx, cy, scale;
} LinView;

static void lv_add(double x, double y, double *minx, double *maxx,
                   double *miny, double *maxy) {
    if (x < *minx) *minx = x;
    if (x > *maxx) *maxx = x;
    if (y < *miny) *miny = y;
    if (y > *maxy) *maxy = y;
}

static void project3(double x, double y, double z, double *ox, double *oy) {
    const double yaw = 0.62;
    const double pitch = 0.42;
    double cy = cos(yaw), sy = sin(yaw);
    double cp = cos(pitch), sp = sin(pitch);
    double X = cy * x - sy * y;
    double Y = sy * x + cy * y;
    double Z = z;
    double Y2 = cp * Y - sp * Z;
    double Z2 = sp * Y + cp * Z;
    *ox = X;
    *oy = -Z2;
}

static void linalg_view_build(const RECT *plot, LinView *view) {
    double minx = 1e300, maxx = -1e300, miny = 1e300, maxy = -1e300;
    double m[3][3];

    const double (*fit)[3] = g_view_fit_valid ? g_view_fit : g_view_mat;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            m[r][c] = fit[r][c];

    if (g_mat_dim == 2) {
        for (int ix = 0; ix < 2; ++ix) {
            for (int iy = 0; iy < 2; ++iy) {
                double x = ix ? 4.0 : -4.0;
                double y = iy ? 4.0 : -4.0;
                double tx, ty;
                mat_apply2(m, x, y, &tx, &ty);
                lv_add(tx, ty, &minx, &maxx, &miny, &maxy);
            }
        }
    } else {
        for (int ix = 0; ix < 2; ++ix) {
            for (int iy = 0; iy < 2; ++iy) {
                for (int iz = 0; iz < 2; ++iz) {
                    double x = ix ? 2.0 : -2.0;
                    double y = iy ? 2.0 : -2.0;
                    double z = iz ? 2.0 : -2.0;
                    double tx, ty, tz, px, py;
                    mat_apply3(m, x, y, z, &tx, &ty, &tz);
                    project3(tx, ty, tz, &px, &py);
                    lv_add(px, py, &minx, &maxx, &miny, &maxy);
                }
            }
        }
    }

    double rx = maxx - minx;
    double ry = maxy - miny;
    if (rx < 1e-6) rx = 1.0;
    if (ry < 1e-6) ry = 1.0;

    double sx = (double)(plot->right - plot->left) / rx;
    double sy = (double)(plot->bottom - plot->top) / ry;
    view->scale = (sx < sy ? sx : sy) * 0.82;
    view->cx = (minx + maxx) / 2.0;
    view->cy = (miny + maxy) / 2.0;
}

static void lv_map(const LinView *view, const RECT *plot, double x, double y,
                   int *px, int *py) {
    double centerX = (plot->left + plot->right) / 2.0 + g_linalg_pan_x;
    double centerY = (plot->top + plot->bottom) / 2.0 + g_linalg_pan_y;
    double scale = view->scale * g_linalg_zoom;
    *px = (int)lround(centerX + (x - view->cx) * scale);
    *py = (int)lround(centerY - (y - view->cy) * scale);
}

static void linalg_view_zoom_at(int sx, int sy, double factor) {
    RECT plot = la_plot_rect();
    LinView view;
    linalg_view_build(&plot, &view);

    double centerX = (plot.left + plot.right) / 2.0;
    double centerY = (plot.top + plot.bottom) / 2.0;
    double oldZoom = g_linalg_zoom;
    double newZoom = oldZoom * factor;
    if (newZoom < 0.2) newZoom = 0.2;
    if (newZoom > 20.0) newZoom = 20.0;
    if (fabs(newZoom - oldZoom) < 1e-9) return;

    double oldScale = view.scale * oldZoom;
    double newScale = view.scale * newZoom;
    if (oldScale <= 0.0) return;

    double wx = view.cx + ((double)sx - centerX - g_linalg_pan_x) / oldScale;
    double wy = view.cy - ((double)sy - centerY - g_linalg_pan_y) / oldScale;

    g_linalg_zoom = newZoom;
    g_linalg_pan_x = (double)sx - centerX - (wx - view.cx) * newScale;
    g_linalg_pan_y = (double)sy - centerY + (wy - view.cy) * newScale;

    if (g_hwnd) InvalidateRect(g_hwnd, NULL, FALSE);
}

static void map2(const double m[3][3], const LinView *view, const RECT *plot,
                 double x, double y, int *px, int *py) {
    double tx, ty;
    mat_apply2(m, x, y, &tx, &ty);
    lv_map(view, plot, tx, ty, px, py);
}

static void map3(const double m[3][3], const LinView *view, const RECT *plot,
                 double x, double y, double z, int *px, int *py) {
    double tx, ty, tz, sx, sy;
    mat_apply3(m, x, y, z, &tx, &ty, &tz);
    project3(tx, ty, tz, &sx, &sy);
    lv_map(view, plot, sx, sy, px, py);
}

static void draw_arrow_px(HDC dc, int x0, int y0, int x1, int y1,
                          HPEN pen, HBRUSH brush) {
    double dx = (double)x1 - x0;
    double dy = (double)y1 - y0;
    double len = sqrt(dx * dx + dy * dy);
    if (len < 2.0) return;

    HPEN oldPen = (HPEN)SelectObject(dc, pen);
    MoveToEx(dc, x0, y0, NULL);
    LineTo(dc, x1, y1);

    double ang = atan2(dy, dx);
    double head = (double)S(11.0);
    double spread = 0.42;
    POINT tri[3];
    tri[0].x = x1;
    tri[0].y = y1;
    tri[1].x = (LONG)lround((double)x1 - head * cos(ang - spread));
    tri[1].y = (LONG)lround((double)y1 - head * sin(ang - spread));
    tri[2].x = (LONG)lround((double)x1 - head * cos(ang + spread));
    tri[2].y = (LONG)lround((double)y1 - head * sin(ang + spread));

    HPEN oldPen2 = (HPEN)SelectObject(dc, GetStockObject(NULL_PEN));
    HBRUSH oldBrush = (HBRUSH)SelectObject(dc, brush);
    Polygon(dc, tri, 3);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen2);
    SelectObject(dc, oldPen);
}

static void draw_vec_label(HDC dc, const RECT *plot, int ox, int oy,
                           int x, int y, COLORREF color, const wchar_t *text) {
    double dx = (double)x - ox;
    double dy = (double)y - oy;
    double len = sqrt(dx * dx + dy * dy);
    double ux = (len > 1.0) ? dx / len : 1.0;
    double uy = (len > 1.0) ? dy / len : 0.0;
    int lx = x + (int)lround(ux * S(10.0)) + S(3);
    int ly = y + (int)lround(uy * S(8.0)) - S(8);
    if (lx > plot->right - S(34)) lx = x - S(32);
    if (lx < plot->left + S(4)) lx = x + S(6);
    if (ly < plot->top + S(2)) ly = y + S(4);
    if (ly > plot->bottom - S(18)) ly = y - S(18);
    draw_text_px(dc, g_fontSmall, color, lx, ly, text);
}

static void draw_linalg_axes(HDC dc, const RECT *plot) {
    double m[3][3];
    LinView view;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            m[r][c] = g_view_mat[r][c];
    linalg_view_build(plot, &view);

    int saved = SaveDC(dc);
    IntersectClipRect(dc, plot->left, plot->top, plot->right, plot->bottom);

    if (g_mat_dim == 2) {
        /* 单位正方形的像 */
        POINT quad[4];
        const double ux[4] = {0, 1, 1, 0};
        const double uy[4] = {0, 0, 1, 1};
        for (int i = 0; i < 4; ++i) {
            int qx, qy;
            map2(m, &view, plot, ux[i], uy[i], &qx, &qy);
            quad[i].x = qx;
            quad[i].y = qy;
        }
        SelectObject(dc, GetStockObject(NULL_PEN));
        SelectObject(dc, g_brushRegion);
        Polygon(dc, quad, 4);

        /* 整数网格 */
        SelectObject(dc, g_penGrid);
        for (int k = -4; k <= 4; ++k) {
            int x0, y0, x1, y1;
            map2(m, &view, plot, (double)k, -4.0, &x0, &y0);
            map2(m, &view, plot, (double)k, 4.0, &x1, &y1);
            MoveToEx(dc, x0, y0, NULL);
            LineTo(dc, x1, y1);
            map2(m, &view, plot, -4.0, (double)k, &x0, &y0);
            map2(m, &view, plot, 4.0, (double)k, &x1, &y1);
            MoveToEx(dc, x0, y0, NULL);
            LineTo(dc, x1, y1);
        }

        int ox, oy, x1, y1;
        map2(m, &view, plot, 0.0, 0.0, &ox, &oy);
        map2(m, &view, plot, 1.0, 0.0, &x1, &y1);
        draw_arrow_px(dc, ox, oy, x1, y1, g_penVec1, g_brushVec1);
        draw_vec_label(dc, plot, ox, oy, x1, y1, COL_MARKER, L"e1");
        map2(m, &view, plot, 0.0, 1.0, &x1, &y1);
        draw_arrow_px(dc, ox, oy, x1, y1, g_penVec2, g_brushVec2);
        draw_vec_label(dc, plot, ox, oy, x1, y1, COL_TAYLOR, L"e2");
    } else {
        /* 三维晶格 */
        SelectObject(dc, g_penGrid);
        for (int a = -2; a <= 2; ++a) {
            for (int b = -2; b <= 2; ++b) {
                int x0, y0, x1, y1;
                map3(m, &view, plot, -2, a, b, &x0, &y0);
                map3(m, &view, plot, 2, a, b, &x1, &y1);
                MoveToEx(dc, x0, y0, NULL);
                LineTo(dc, x1, y1);
                map3(m, &view, plot, a, -2, b, &x0, &y0);
                map3(m, &view, plot, a, 2, b, &x1, &y1);
                MoveToEx(dc, x0, y0, NULL);
                LineTo(dc, x1, y1);
                map3(m, &view, plot, a, b, -2, &x0, &y0);
                map3(m, &view, plot, a, b, 2, &x1, &y1);
                MoveToEx(dc, x0, y0, NULL);
                LineTo(dc, x1, y1);
            }
        }

        int ox, oy, x1, y1;
        map3(m, &view, plot, 0, 0, 0, &ox, &oy);
        map3(m, &view, plot, 1, 0, 0, &x1, &y1);
        draw_arrow_px(dc, ox, oy, x1, y1, g_penVec1, g_brushVec1);
        draw_vec_label(dc, plot, ox, oy, x1, y1, COL_MARKER, L"e1");
        map3(m, &view, plot, 0, 1, 0, &x1, &y1);
        draw_arrow_px(dc, ox, oy, x1, y1, g_penVec2, g_brushVec2);
        draw_vec_label(dc, plot, ox, oy, x1, y1, COL_TAYLOR, L"e2");
        map3(m, &view, plot, 0, 0, 1, &x1, &y1);
        draw_arrow_px(dc, ox, oy, x1, y1, g_penVec3, g_brushVec3);
        draw_vec_label(dc, plot, ox, oy, x1, y1, COL_RADIUS, L"e3");
    }

    RestoreDC(dc, saved);
}

static void draw_matrix_cells(HDC dc, int which, int result) {
    HFONT font = (g_mat_dim == 2) ? g_fontBody : g_fontSmall;
    for (int r = 0; r < g_mat_dim; ++r) {
        for (int c = 0; c < g_mat_dim; ++c) {
            RECT cell = result ? la_result_cell_rect(r, c) : la_cell_rect(which, r, c);
            int active = (!result && g_edit_mat == which &&
                          g_edit_r == r && g_edit_c == c);
            double value;
            if (result) value = g_mat_c[r][c];
            else if (which == 0) value = g_mat_a[r][c];
            else value = g_mat_b[r][c];

            FillRect(dc, &cell, active ? g_brushRegion : (result ? g_brushCard : g_brushPlot));
            FrameRect(dc, &cell, active ? g_brushFill : g_brushBorder);

            wchar_t buf[32];
            if (active) {
                wcsncpy(buf, g_edit_buf, 31);
                buf[31] = 0;
            } else {
                swprintf(buf, 32, L"%.2f", value);
            }
            draw_text_center_rect(dc, font,
                                  active ? COL_TAYLOR : (result ? COL_GREEN : COL_TEXT),
                                  cell, buf);
        }
    }
}

static void draw_linalg_input(HDC dc) {
    RECT card = la_input_card_rect();
    FillRect(dc, &card, g_brushCard);
    FrameRect(dc, &card, g_brushBorder);

    draw_text(dc, g_fontSmall, COL_MUTED, 52, 96, L"输入矩阵");
    draw_button(dc, la_dim_button_rect(0), L"2D", g_mat_dim == 2);
    draw_button(dc, la_dim_button_rect(1), L"3D", g_mat_dim == 3);

    draw_text(dc, g_fontH1, COL_TAYLOR, 62, 120, L"A");
    draw_text(dc, g_fontH1, COL_MARKER, 196, 120, L"B");
    draw_matrix_cells(dc, 0, 0);
    draw_matrix_cells(dc, 1, 0);

    draw_text(dc, g_fontSmall, COL_GREEN, 52, 246, L"C = B · A（先 A 后 B）");
    draw_matrix_cells(dc, 2, 1);

    draw_text(dc, g_fontTiny, COL_MUTED, 52, 386,
              L"点击单元格输入数字");
    draw_text(dc, g_fontTiny, COL_MUTED, 52, 408,
              L"Enter 确认 · Tab 下一格");
    draw_text(dc, g_fontTiny, COL_MUTED, 52, 430,
              L"2/3 切换 2D/3D · R 重置");

    wchar_t status[64];
    if (g_edit_mat >= 0) {
        swprintf(status, 64, L"正在编辑 %c[%d,%d]",
                 g_edit_mat == 0 ? L'A' : L'B', g_edit_r + 1, g_edit_c + 1);
        draw_text(dc, g_fontTiny, COL_MARKER, 52, 466, status);
    } else {
        draw_text(dc, g_fontTiny, COL_DIM, 52, 466,
                  L"修改 A/B 后，C 实时重算");
    }
}

static void draw_linalg_view(HDC dc) {
    RECT card = la_view_card_rect();
    RECT plot = la_plot_rect();
    const wchar_t *stageLabels[4] = { L"I", L"A", L"B", L"BA" };

    FillRect(dc, &card, g_brushCard);
    FrameRect(dc, &card, g_brushBorder);

    draw_text(dc, g_fontSub, COL_MUTED, 372, 96, L"变换视图");
    const wchar_t *playLabel = g_anim_active ? (g_anim_paused ? L"继续" : L"暂停") : L"播放";
    draw_button(dc, la_play_button_rect(), playLabel, g_anim_active);
    int viewModified = fabs(g_linalg_zoom - 1.0) > 1e-4 ||
                       fabs(g_linalg_pan_x) > 0.5 || fabs(g_linalg_pan_y) > 0.5;
    draw_button(dc, la_fit_button_rect(), L"适应", viewModified);
    if (g_anim_active && g_anim_sequence) {
        if (g_mat_stage == 1)
            draw_text(dc, g_fontTiny, COL_DIM, 372, 114, L"I → A");
        else if (g_mat_stage == 3)
            draw_text(dc, g_fontTiny, COL_DIM, 372, 114, L"A → BA");
    }
    draw_text(dc, g_fontTiny, COL_DIM, 650, 100, L"阶段");
    for (int i = 0; i < 4; ++i)
        draw_button(dc, la_stage_button_rect(i), stageLabels[i], g_mat_stage == i);

    FillRect(dc, &plot, g_brushPlot);
    FrameRect(dc, &plot, g_brushBorder);
    draw_linalg_axes(dc, &plot);

    wchar_t zoomText[96];
    swprintf(zoomText, 96, L"缩放 %.0f%% · 滚轮/±缩放 · 拖动平移 · 双击/适应",
             g_linalg_zoom * 100.0);
    draw_text(dc, g_fontTiny, COL_DIM, 372, 570, zoomText);
}

static void draw_linalg(HDC dc) {
    draw_linalg_input(dc);
    draw_linalg_view(dc);
}

static void draw_module_tabs(HDC dc) {
    draw_button(dc, la_tab_rect(0), L"泰勒展开", g_module == MOD_TAYLOR);
    draw_button(dc, la_tab_rect(1), L"矩阵乘法", g_module == MOD_LINALG);
}

static void draw_all(HDC dc) {
    RECT client = { 0, 0, g_clientW, g_clientH };

    FillRect(dc, &client, g_brushBg);
    SetBkMode(dc, TRANSPARENT);
    SetTextAlign(dc, TA_LEFT | TA_TOP);

    /* 顶部标题与模块切换 */
    draw_text(dc, g_fontTitle, COL_TEXT, 38, 12,
              g_module == MOD_TAYLOR ? L"泰勒展开 · 动态拟合" : L"矩阵乘法 · 线性变换");
    draw_text(dc, g_fontSub, COL_MUTED, 40, 50,
              g_module == MOD_TAYLOR
                  ? L"不同阶数的泰勒多项式如何逐步逼近目标曲线"
                  : L"输入两个矩阵，观察线性变换的复合");
    draw_module_tabs(dc);

    SelectObject(dc, g_penTaylor);
    MoveToEx(dc, S(40), S(78), NULL);
    LineTo(dc, S(96), S(78));

    if (g_module == MOD_TAYLOR) {
        draw_plot(dc);
        draw_slider(dc);
        draw_panel(dc);

        /* 底部操作提示 */
        draw_text(dc, g_fontTiny, COL_DIM, 40, 602,
                  L"拖动滑块 / ←→ / ↑↓ 调阶数    Ctrl+←→ 展开点    C/1-4 切换函数    滚轮 调阶数    R 重置    Esc 退出");
    } else {
        draw_linalg(dc);

        /* 底部操作提示 */
        draw_text(dc, g_fontTiny, COL_DIM, 40, 602,
                  L"点击单元格输入 · Enter 确认 · Tab 下一格/切模块 · 空格 播放/暂停 · 2/3 切换 2D/3D · R 重置 · Esc 退出");
    }
}

/* ---------- 资源管理 ---------- */
static void destroy_backbuffer(void) {
    if (g_memdc) {
        if (g_oldbmp) SelectObject(g_memdc, g_oldbmp);
        if (g_backbuf) DeleteObject(g_backbuf);
        DeleteDC(g_memdc);
    }
    g_memdc = NULL;
    g_backbuf = NULL;
    g_oldbmp = NULL;
}

static int create_backbuffer(HWND hwnd, int w, int h) {
    destroy_backbuffer();
    if (w <= 0 || h <= 0) return 0;

    HDC screen = GetDC(hwnd);
    if (!screen) return 0;

    g_memdc = CreateCompatibleDC(screen);
    g_backbuf = CreateCompatibleBitmap(screen, w, h);
    if (g_memdc && g_backbuf) {
        g_oldbmp = (HBITMAP)SelectObject(g_memdc, g_backbuf);
    } else {
        if (g_backbuf) { DeleteObject(g_backbuf); g_backbuf = NULL; }
        if (g_memdc) { DeleteDC(g_memdc); g_memdc = NULL; }
    }
    ReleaseDC(hwnd, screen);
    return g_memdc != NULL;
}

static HFONT make_font(int height, int weight) {
    return CreateFontW(-S((double)height), 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS,
                       L"Microsoft YaHei UI");
}

static void create_resources(void) {
    g_fontTitle = make_font(26, FW_BOLD);
    g_fontSub   = make_font(12, FW_NORMAL);
    g_fontH1    = make_font(24, FW_BOLD);
    g_fontBig   = make_font(28, FW_BOLD);
    g_fontBody  = make_font(14, FW_NORMAL);
    g_fontSmall = make_font(11, FW_NORMAL);
    g_fontTiny  = make_font(10, FW_NORMAL);

    g_penGrid       = CreatePen(PS_SOLID, 1, COL_GRID);
    g_penAxis       = CreatePen(PS_SOLID, S(1.3), COL_AXIS);
    g_penGuide      = CreatePen(PS_DOT, 1, COL_GUIDE);
    g_penTarget     = CreatePen(PS_SOLID, S(3.0), COL_TARGET);
    g_penTaylor     = CreatePen(PS_SOLID, S(2.2), COL_TAYLOR);
    g_penTaylorGlow = CreatePen(PS_SOLID, S(6.0), COL_TAYLOR_GLOW);
    g_penRadius     = CreatePen(PS_DASH, 1, COL_RADIUS);
    g_penDivider    = CreatePen(PS_SOLID, 1, COL_BORDER);
    g_penMarkerEdge = CreatePen(PS_SOLID, 2, RGB(20, 20, 20));
    g_penVec1       = CreatePen(PS_SOLID, S(2.6), COL_MARKER);
    g_penVec2       = CreatePen(PS_SOLID, S(2.6), COL_TAYLOR);
    g_penVec3       = CreatePen(PS_SOLID, S(2.6), COL_RADIUS);

    g_brushBg      = CreateSolidBrush(COL_BG);
    g_brushCard    = CreateSolidBrush(COL_CARD);
    g_brushPlot    = CreateSolidBrush(COL_PLOT);
    g_brushRegion  = CreateSolidBrush(COL_REGION);
    g_brushBorder  = CreateSolidBrush(COL_BORDER);
    g_brushTrack   = CreateSolidBrush(COL_TRACK);
    g_brushFill    = CreateSolidBrush(COL_TAYLOR);
    g_brushMarker  = CreateSolidBrush(COL_MARKER);
    g_brushKnob    = CreateSolidBrush(COL_TEXT);
    g_brushVec1    = CreateSolidBrush(COL_MARKER);
    g_brushVec2    = CreateSolidBrush(COL_TAYLOR);
    g_brushVec3    = CreateSolidBrush(COL_RADIUS);
}

static void destroy_resources(void) {
#define DEL_OBJ(o) do { if (o) { DeleteObject(o); o = NULL; } } while (0)
    DEL_OBJ(g_fontTitle);
    DEL_OBJ(g_fontSub);
    DEL_OBJ(g_fontH1);
    DEL_OBJ(g_fontBig);
    DEL_OBJ(g_fontBody);
    DEL_OBJ(g_fontSmall);
    DEL_OBJ(g_fontTiny);
    DEL_OBJ(g_penGrid);
    DEL_OBJ(g_penAxis);
    DEL_OBJ(g_penGuide);
    DEL_OBJ(g_penTarget);
    DEL_OBJ(g_penTaylor);
    DEL_OBJ(g_penTaylorGlow);
    DEL_OBJ(g_penRadius);
    DEL_OBJ(g_penDivider);
    DEL_OBJ(g_penMarkerEdge);
    DEL_OBJ(g_penVec1);
    DEL_OBJ(g_penVec2);
    DEL_OBJ(g_penVec3);
    DEL_OBJ(g_brushBg);
    DEL_OBJ(g_brushCard);
    DEL_OBJ(g_brushPlot);
    DEL_OBJ(g_brushRegion);
    DEL_OBJ(g_brushBorder);
    DEL_OBJ(g_brushTrack);
    DEL_OBJ(g_brushFill);
    DEL_OBJ(g_brushMarker);
    DEL_OBJ(g_brushKnob);
    DEL_OBJ(g_brushVec1);
    DEL_OBJ(g_brushVec2);
    DEL_OBJ(g_brushVec3);
#undef DEL_OBJ
}

/* ---------- 交互 ---------- */
static void move_center(double dir) {
    /* 鼠标正在拖动阶数滑块时，不允许同时改变展开点 x0。 */
    if (g_dragging) return;

    const Preset *p = &PRESETS[g_state.func];
    double range = p->xmax - p->xmin;
    double margin = range * 0.02;
    double step = range / 40.0;
    double x0 = g_state.x0 + dir * step;

    if (x0 < p->xmin + margin) x0 = p->xmin + margin;
    if (x0 > p->xmax - margin) x0 = p->xmax - margin;
    if (x0 == g_state.x0) return;

    g_state.x0 = x0;
    rebuild_coeffs();
}

static void select_function(int func) {
    if (func < 0 || func >= FN_COUNT) return;
    reset_state(func);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_CREATE: {
        g_hwnd = hwnd;
        RECT rc;
        GetClientRect(hwnd, &rc);
        g_clientW = rc.right - rc.left;
        g_clientH = rc.bottom - rc.top;
        create_resources();
        create_backbuffer(hwnd, g_clientW, g_clientH);
        return 0;
    }

    case WM_SIZE: {
        int w = LOWORD(lParam);
        int h = HIWORD(lParam);
        if (w > 0 && h > 0 && (w != g_clientW || h != g_clientH)) {
            g_clientW = w;
            g_clientH = h;
            create_backbuffer(hwnd, w, h);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        if (g_memdc) {
            draw_all(g_memdc);
            BitBlt(hdc, 0, 0, g_clientW, g_clientH, g_memdc, 0, 0, SRCCOPY);
        } else {
            FillRect(hdc, &ps.rcPaint, g_brushBg);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_KEYDOWN: {
        if (g_edit_mat >= 0) {
            switch (wParam) {
            case VK_RETURN:
                mat_commit_edit();
                return 0;
            case VK_ESCAPE:
                mat_cancel_edit();
                return 0;
            case VK_TAB:
                mat_edit_next((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1);
                return 0;
            case VK_BACK:
                mat_edit_backspace();
                return 0;
            default:
                return 0;
            }
        }

        if (wParam == VK_TAB) {
            set_module(g_module == MOD_TAYLOR ? MOD_LINALG : MOD_TAYLOR);
            return 0;
        }
        if (wParam == VK_ESCAPE) {
            DestroyWindow(hwnd);
            return 0;
        }

        if (g_module == MOD_LINALG) {
            switch (wParam) {
            case VK_SPACE:
                linalg_anim_toggle_play();
                return 0;
            case '2':
                linalg_set_dimension(2);
                return 0;
            case '3':
                linalg_set_dimension(3);
                return 0;
            case 'R':
                linalg_reset();
                return 0;
            case '0':
                linalg_view_reset();
                return 0;
            case VK_ADD:
            case VK_OEM_PLUS: {
                RECT p = la_plot_rect();
                linalg_view_zoom_at((p.left + p.right) / 2, (p.top + p.bottom) / 2, 1.15);
                return 0;
            }
            case VK_SUBTRACT:
            case VK_OEM_MINUS: {
                RECT p = la_plot_rect();
                linalg_view_zoom_at((p.left + p.right) / 2, (p.top + p.bottom) / 2, 1.0 / 1.15);
                return 0;
            }
            default:
                return 0;
            }
        }

        switch (wParam) {
        case VK_UP:
            if (g_state.order < PRESETS[g_state.func].maxOrder) g_state.order++;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case VK_DOWN:
            if (g_state.order > 0) g_state.order--;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case VK_LEFT:
        case VK_RIGHT: {
            int dir = (wParam == VK_LEFT) ? -1 : 1;

            /* 普通左右键只调整阶数，和横向滑块的方向一致；
               只有 Ctrl + 左右键才移动展开点 x0，避免误改。 */
            if (GetKeyState(VK_CONTROL) & 0x8000) {
                move_center((double)dir);
            } else if (dir < 0) {
                if (g_state.order > 0) g_state.order--;
            } else {
                if (g_state.order < PRESETS[g_state.func].maxOrder) g_state.order++;
            }
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        case 'C':
            select_function((g_state.func + 1) % FN_COUNT);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case 'R':
            select_function(g_state.func);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case '1': case '2': case '3': case '4':
            select_function((int)(wParam - '1'));
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        default:
            break;
        }
        break;
    }

    case WM_CHAR:
        if (g_edit_mat >= 0) {
            wchar_t ch = (wchar_t)wParam;
            if (ch >= 32 && ch < 127) {
                if ((ch >= L'0' && ch <= L'9') || ch == L'.' ||
                    ch == L'-' || ch == L'+') {
                    mat_edit_insert(ch);
                }
            }
            return 0;
        }
        break;

    case WM_TIMER:
        if (wParam == ANIM_TIMER_ID) {
            linalg_anim_tick();
            return 0;
        }
        break;

    case WM_MOUSEWHEEL: {
        int delta = (int)(short)HIWORD(wParam);
        if (g_module == MOD_TAYLOR) {
            if (delta > 0 && g_state.order < PRESETS[g_state.func].maxOrder) g_state.order++;
            if (delta < 0 && g_state.order > 0) g_state.order--;
            InvalidateRect(hwnd, NULL, FALSE);
        } else if (g_edit_mat < 0) {
            POINT pt;
            pt.x = GET_X_LPARAM(lParam);
            pt.y = GET_Y_LPARAM(lParam);
            ScreenToClient(hwnd, &pt);
            if (hit_rect_px(pt.x, pt.y, la_plot_rect())) {
                if (delta > 0)
                    linalg_view_zoom_at(pt.x, pt.y, 1.15);
                else if (delta < 0)
                    linalg_view_zoom_at(pt.x, pt.y, 1.0 / 1.15);
            }
        }
        return 0;
    }

    case WM_LBUTTONDBLCLK: {
        if (g_module == MOD_LINALG) {
            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);
            if (hit_rect_px(x, y, la_plot_rect())) {
                linalg_view_reset();
                SetFocus(hwnd);
            }
            return 0;
        }
        break;
    }

    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lParam);
        int y = GET_Y_LPARAM(lParam);

        for (int i = 0; i < 2; ++i) {
            if (hit_rect_px(x, y, la_tab_rect(i))) {
                set_module(i);
                SetFocus(hwnd);
                return 0;
            }
        }

        if (g_module == MOD_LINALG) {
            if (hit_rect_px(x, y, la_play_button_rect())) {
                if (g_edit_mat >= 0) mat_commit_edit();
                linalg_anim_toggle_play();
                SetFocus(hwnd);
                return 0;
            }
            if (hit_rect_px(x, y, la_fit_button_rect())) {
                if (g_edit_mat >= 0) mat_commit_edit();
                linalg_view_reset();
                SetFocus(hwnd);
                return 0;
            }
            for (int i = 0; i < 2; ++i) {
                if (hit_rect_px(x, y, la_dim_button_rect(i))) {
                    linalg_set_dimension(i == 0 ? 2 : 3);
                    SetFocus(hwnd);
                    return 0;
                }
            }
            for (int i = 0; i < 4; ++i) {
                if (hit_rect_px(x, y, la_stage_button_rect(i))) {
                    if (g_edit_mat >= 0) mat_commit_edit();
                    if (!g_anim_active && i == g_mat_stage) {
                        SetFocus(hwnd);
                        return 0;
                    }
                    linalg_anim_start_stage(i);
                    SetFocus(hwnd);
                    return 0;
                }
            }
            if (hit_rect_px(x, y, la_plot_rect())) {
                if (g_edit_mat >= 0) mat_commit_edit();
                g_view_dragging = 1;
                g_view_drag_x = x;
                g_view_drag_y = y;
                SetCapture(hwnd);
                SetFocus(hwnd);
                return 0;
            }
            int which, r, c;
            if (la_hit_cell(x, y, &which, &r, &c)) {
                if (g_anim_active) linalg_anim_stop();
                SetFocus(hwnd);
                mat_begin_edit(which, r, c);
                return 0;
            }
            if (g_edit_mat >= 0) mat_commit_edit();
            return 0;
        }

        if (slider_hit_test(x, y)) {
            g_dragging = 1;
            SetFocus(hwnd);
            SetCapture(hwnd);
            set_order_from_mouse(x);
            return 0;
        }
        break;
    }

    case WM_MOUSEMOVE:
        if (g_dragging) {
            set_order_from_mouse(GET_X_LPARAM(lParam));
            return 0;
        }
        if (g_view_dragging) {
            int nx = GET_X_LPARAM(lParam);
            int ny = GET_Y_LPARAM(lParam);
            g_linalg_pan_x += (double)(nx - g_view_drag_x);
            g_linalg_pan_y += (double)(ny - g_view_drag_y);
            g_view_drag_x = nx;
            g_view_drag_y = ny;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        break;

    case WM_LBUTTONUP:
        if (g_dragging) {
            g_dragging = 0;
            ReleaseCapture();
            return 0;
        }
        if (g_view_dragging) {
            g_view_dragging = 0;
            ReleaseCapture();
            return 0;
        }
        break;

    case WM_CAPTURECHANGED:
        g_dragging = 0;
        g_view_dragging = 0;
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lParam) == HTCLIENT) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hwnd, &pt);
            int hot = 0;
            for (int i = 0; i < 2; ++i)
                if (hit_rect_px(pt.x, pt.y, la_tab_rect(i))) hot = 1;
            if (g_module == MOD_TAYLOR) {
                if (slider_hit_test(pt.x, pt.y)) hot = 1;
            } else if (la_hit_any_button(pt.x, pt.y)) {
                hot = 1;
            }
            if (hot) {
                SetCursor(LoadCursorW(NULL, IDC_HAND));
                return TRUE;
            }
            if (g_view_dragging ||
                (g_module == MOD_LINALG && hit_rect_px(pt.x, pt.y, la_plot_rect()))) {
                SetCursor(LoadCursorW(NULL, IDC_SIZEALL));
                return TRUE;
            }
        }
        break;

    case WM_DESTROY:
        KillTimer(hwnd, ANIM_TIMER_ID);
        destroy_backbuffer();
        destroy_resources();
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

/* ---------- 程序入口 ---------- */
static void init_dpi(void) {
    SetProcessDPIAware();

    HDC screen = GetDC(NULL);
    int dpi = screen ? GetDeviceCaps(screen, LOGPIXELSX) : 96;
    if (screen) ReleaseDC(NULL, screen);
    if (dpi <= 0) dpi = 96;

    g_scale = (double)dpi / 96.0;

    /* 如果屏幕不够大，适当缩小窗口，避免超出工作区。 */
    RECT wa;
    if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0)) {
        double w = (double)(wa.right - wa.left) - 32.0;
        double h = (double)(wa.bottom - wa.top) - 48.0;
        double maxScale = w / (double)WIN_W;
        double mh = h / (double)WIN_H;
        if (mh < maxScale) maxScale = mh;
        if (maxScale > 0.6 && g_scale > maxScale) g_scale = maxScale;
    }
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    init_dpi();
    reset_state(FN_SIN);
    linalg_init();

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.hIcon         = LoadIconW(NULL, IDI_APPLICATION);
    wc.hIconSm       = (HICON)LoadImageW(NULL, IDI_APPLICATION, IMAGE_ICON, 0, 0, LR_SHARED);
    wc.hCursor       = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = WND_CLASS;

    if (!RegisterClassExW(&wc)) {
        MessageBoxW(NULL, L"注册窗口类失败。", APP_TITLE, MB_ICONERROR);
        return 1;
    }

    DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    RECT rc = { 0, 0, S((double)WIN_W), S((double)WIN_H) };
    AdjustWindowRectEx(&rc, style, FALSE, 0);

    g_hwnd = CreateWindowExW(
        0, WND_CLASS, APP_TITLE, style,
        CW_USEDEFAULT, CW_USEDEFAULT,
        rc.right - rc.left, rc.bottom - rc.top,
        NULL, NULL, hInstance, NULL);

    if (!g_hwnd) {
        MessageBoxW(NULL, L"窗口创建失败。", APP_TITLE, MB_ICONERROR);
        return 1;
    }

    /* 保证客户区大小精确，不受标题栏/DPI 取整影响。 */
    {
        RECT cr, wr;
        GetClientRect(g_hwnd, &cr);
        GetWindowRect(g_hwnd, &wr);
        int extraW = (wr.right - wr.left) - cr.right;
        int extraH = (wr.bottom - wr.top) - cr.bottom;
        if (cr.right != S((double)WIN_W) || cr.bottom != S((double)WIN_H)) {
            SetWindowPos(g_hwnd, NULL, 0, 0,
                         S((double)WIN_W) + extraW,
                         S((double)WIN_H) + extraH,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }

    /* 居中 */
    {
        RECT wr;
        GetWindowRect(g_hwnd, &wr);
        int sw = GetSystemMetrics(SM_CXSCREEN);
        int sh = GetSystemMetrics(SM_CYSCREEN);
        int ww = wr.right - wr.left;
        int wh = wr.bottom - wr.top;
        SetWindowPos(g_hwnd, NULL, (sw - ww) / 2, (sh - wh) / 2, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    /* 深色标题栏（Windows 10/11；失败则忽略） */
    {
        BOOL dark = TRUE;
        if (FAILED(DwmSetWindowAttribute(g_hwnd, 20, &dark, sizeof(dark)))) {
            DwmSetWindowAttribute(g_hwnd, 19, &dark, sizeof(dark));
        }
    }

    if (nCmdShow == SW_HIDE) nCmdShow = SW_SHOWNORMAL;
    ShowWindow(g_hwnd, nCmdShow);
    SetForegroundWindow(g_hwnd);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}
