/* Controller Tester - live PS3 pad diagnostics by Richard (Saber).
 *
 * Draws a controller diagram that lights up as buttons are pressed,
 * shows both sticks as dots inside deadzone rings with numeric
 * readouts, analog trigger bars, and per-pad connection state for
 * pads 1-4. Works with DS3 natively and with DS4/DualSense through
 * DS45Pad (whatever the ioPad layer reports).
 *
 * Rendering: Neon Lounge's display stack (native RSX flip of a
 * 1280x720 SDL canvas) and its ui.c primitives, reused unchanged.
 */
#include <SDL.h>
#include <io/pad.h>
#include <sysutil/sysutil.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "display.h"
#include "ui.h"
#include "padmodel.h"
#include "runtime_ps3.h"
#include "version.h"

#define ASSETS "/dev_hdd0/game/PADT00001/USRDIR/"
#define CT_PORTS 4
#define CT_DEADZONE 14

#define COL_BG        0x0a0c10
#define COL_PANEL     0x171c26
#define COL_PANEL2    0x11151c
#define COL_EDGE      0x2e3646
#define COL_BTN       0x232b38
#define COL_BTN_EDGE  0x46536b
#define COL_TEXT      0xe9eef5
#define COL_DIM       0x8b96a5
#define COL_FAINT     0x565f6d
#define COL_ACCENT    0x58a6ff
#define COL_ON_ACCENT 0x0a0c10
#define COL_DZ        0xffb84d
#define COL_DZ_FILL   0x3a2c14

static FILE *g_log;

static void ct_logf(const char *fmt, ...) {
    char line[256];
    va_list ap;
    if (!g_log) return;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    fputs(line, g_log);
    fputc('\n', g_log);
    fflush(g_log);
}

typedef struct {
    int connected;
    int device_type;
    unsigned vendor, product;
    uint32_t mask;
    int lx, ly, rx, ry;                 /* normalized -127..127, live */
    unsigned raw_lx, raw_ly, raw_rx, raw_ry;
    int l2, r2;                         /* trigger values 0..255 */
    CtStickFilter fl, fr;
    int has_data;
} PadState;

static PadState g_pads[CT_PORTS];
static uint32_t g_prev_mask[CT_PORTS];
static Uint32 g_last_activity[CT_PORTS];
static int g_shown;
static Uint32 g_exit_hold_since;

static void pad_state_reset(PadState *s) {
    s->mask = 0;
    s->lx = s->ly = s->rx = s->ry = 0;
    s->raw_lx = s->raw_ly = s->raw_rx = s->raw_ry = 128;
    s->l2 = s->r2 = 0;
    s->has_data = 0;
    ct_stick_filter_init(&s->fl);
    ct_stick_filter_init(&s->fr);
}

static void read_pads(Uint32 now) {
    padInfo2 info2;
    padInfo info;
    int p;

    /* Connection state: only trust a successful read, so a transient
     * ioPadGetInfo2 failure cannot flicker pads to "disconnected". */
    if (ioPadGetInfo2(&info2) == 0) {
        for (p = 0; p < CT_PORTS; p++) {
            int conn = (info2.port_status[p] & 1) != 0;
            if (conn && !g_pads[p].connected) {
                /* Rising edge: fresh state, ask for pressure data. */
                pad_state_reset(&g_pads[p]);
                ioPadSetPressMode((u32)p, PAD_PRESS_MODE_ON);
                ct_logf("pad %d connected (type %d)", p + 1,
                        (int)info2.device_type[p]);
            }
            if (!conn && g_pads[p].connected) {
                /* Falling edge: clear everything so a yanked pad
                 * cannot leave stuck buttons or a pinned stick. */
                pad_state_reset(&g_pads[p]);
                g_last_activity[p] = 0;
                ct_logf("pad %d disconnected", p + 1);
            }
            g_pads[p].connected = conn;
            g_pads[p].device_type = (int)info2.device_type[p];
        }
    }
    if (ioPadGetInfo(&info) == 0) {
        for (p = 0; p < CT_PORTS; p++) {
            g_pads[p].vendor = info.vendor_id[p];
            g_pads[p].product = info.product_id[p];
        }
    }

    for (p = 0; p < CT_PORTS; p++) {
        padData d;
        PadState *s = &g_pads[p];
        uint32_t m = 0;
        if (!s->connected) continue;
        memset(&d, 0, sizeof(d));
        /* ioPadGetData zero-fills the struct when nothing changed
         * (len == 0): keep the last known state in that case, only
         * a successful read with data updates the pad. */
        if (ioPadGetData((u32)p, &d) != 0 || d.len <= 0) continue;

        if (d.BTN_SELECT)   m |= ct_button_bit(CT_BTN_SELECT);
        if (d.BTN_L3)       m |= ct_button_bit(CT_BTN_L3);
        if (d.BTN_START)    m |= ct_button_bit(CT_BTN_START);
        if (d.BTN_UP)       m |= ct_button_bit(CT_BTN_UP);
        if (d.BTN_RIGHT)    m |= ct_button_bit(CT_BTN_RIGHT);
        if (d.BTN_DOWN)     m |= ct_button_bit(CT_BTN_DOWN);
        if (d.BTN_LEFT)     m |= ct_button_bit(CT_BTN_LEFT);
        if (d.BTN_L2)       m |= ct_button_bit(CT_BTN_L2);
        if (d.BTN_R2)       m |= ct_button_bit(CT_BTN_R2);
        if (d.BTN_L1)       m |= ct_button_bit(CT_BTN_L1);
        if (d.BTN_R1)       m |= ct_button_bit(CT_BTN_R1);
        if (d.BTN_TRIANGLE) m |= ct_button_bit(CT_BTN_TRIANGLE);
        if (d.BTN_CIRCLE)   m |= ct_button_bit(CT_BTN_CIRCLE);
        if (d.BTN_CROSS)    m |= ct_button_bit(CT_BTN_CROSS);
        if (d.BTN_SQUARE)   m |= ct_button_bit(CT_BTN_SQUARE);
        if (d.BTN_R3)       m |= ct_button_bit(CT_BTN_R3);
        s->mask = m;

        /* Short reports (some devices/plugins) may not carry the
         * analog or pressure fields; only read what len covers.
         * Offsets are u16 indices into the report, hence *2. */
        if (d.len >= (PAD_BUTTON_OFFSET_ANALOG_LEFT_Y + 1) * 2) {
            s->raw_lx = d.ANA_L_H > 255 ? 255 : d.ANA_L_H;
            s->raw_ly = d.ANA_L_V > 255 ? 255 : d.ANA_L_V;
            s->raw_rx = d.ANA_R_H > 255 ? 255 : d.ANA_R_H;
            s->raw_ry = d.ANA_R_V > 255 ? 255 : d.ANA_R_V;
            s->lx = ct_axis_normalize(d.ANA_L_H);
            s->ly = ct_axis_normalize(d.ANA_L_V);
            s->rx = ct_axis_normalize(d.ANA_R_H);
            s->ry = ct_axis_normalize(d.ANA_R_V);
            ct_stick_filter_apply(&s->fl, s->lx, s->ly, CT_DEADZONE);
            ct_stick_filter_apply(&s->fr, s->rx, s->ry, CT_DEADZONE);
        }
        if (d.len >= (PAD_BUTTON_OFFSET_PRESS_R2 + 1) * 2) {
            s->l2 = ct_trigger_value(d.PRE_L2, d.BTN_L2);
            s->r2 = ct_trigger_value(d.PRE_R2, d.BTN_R2);
        } else {
            s->l2 = ct_trigger_value(0, d.BTN_L2);
            s->r2 = ct_trigger_value(0, d.BTN_R2);
        }
        s->has_data = 1;

        if (m || !ct_in_deadzone(s->lx, s->ly, CT_DEADZONE) ||
                 !ct_in_deadzone(s->rx, s->ry, CT_DEADZONE))
            g_last_activity[p] = now;
    }
}

static void follow_active_pad(Uint32 now) {
    int p, best = -1;
    /* START pressed on another pad selects it immediately. */
    for (p = 0; p < CT_PORTS; p++) {
        if (p == g_shown || !g_pads[p].connected) continue;
        if ((g_pads[p].mask & ct_button_bit(CT_BTN_START)) &&
            !(g_prev_mask[p] & ct_button_bit(CT_BTN_START))) {
            g_shown = p;
            return;
        }
    }
    /* Shown pad unplugged: fall back to the first connected pad. */
    if (!g_pads[g_shown].connected) {
        for (p = 0; p < CT_PORTS; p++)
            if (g_pads[p].connected) { g_shown = p; return; }
        return;
    }
    /* Shown pad quiet for 600 ms and another pad just acted: follow. */
    if (now - g_last_activity[g_shown] > 600) {
        for (p = 0; p < CT_PORTS; p++) {
            if (p == g_shown || !g_pads[p].connected) continue;
            if (g_last_activity[p] && now - g_last_activity[p] <= 150 &&
                (best < 0 || g_last_activity[p] > g_last_activity[best]))
                best = p;
        }
        if (best >= 0) g_shown = best;
    }
}

static int exit_gesture(Uint32 now) {
    uint32_t need = ct_button_bit(CT_BTN_START) | ct_button_bit(CT_BTN_SELECT);
    if ((g_pads[g_shown].mask & need) == need) {
        if (!g_exit_hold_since) g_exit_hold_since = now;
        return now - g_exit_hold_since >= 1500;
    }
    g_exit_hold_since = 0;
    return 0;
}

/* ---------- drawing ---------- */

static void fill_circle(SDL_Surface *s, int cx, int cy, int r, Uint32 c) {
    int dy;
    if (r <= 0) return;
    for (dy = -r; dy <= r; dy++) {
        int dx = (int)sqrtf((float)(r * r - dy * dy));
        ui_rect(s, cx - dx, cy + dy, dx * 2 + 1, 1, c);
    }
}

static void ring_circle(SDL_Surface *s, int cx, int cy, int r, Uint32 c) {
    int i;
    const int seg = 44;
    for (i = 0; i < seg; i++) {
        float a0 = (float)i * 6.2831853f / (float)seg;
        float a1 = (float)(i + 1) * 6.2831853f / (float)seg;
        ui_line(s, cx + (int)(cosf(a0) * (float)r), cy + (int)(sinf(a0) * (float)r),
                   cx + (int)(cosf(a1) * (float)r), cy + (int)(sinf(a1) * (float)r), c);
    }
}

static void box(SDL_Surface *s, int x, int y, int w, int h, int pressed, const char *label) {
    ui_rect(s, x, y, w, h, pressed ? COL_ACCENT : COL_BTN);
    ui_rect(s, x, y, w, 2, COL_BTN_EDGE);
    ui_rect(s, x, y + h - 2, w, 2, COL_BTN_EDGE);
    ui_rect(s, x, y, 2, h, COL_BTN_EDGE);
    ui_rect(s, x + w - 2, y, 2, h, COL_BTN_EDGE);
    if (label)
        ui_text(s, x + w / 2 - (int)strlen(label) * 7, y + h / 2 - 13, 26,
                pressed ? COL_ON_ACCENT : COL_TEXT, label);
}

static void draw_stick(SDL_Surface *s, int cx, int cy, const CtStickFilter *f,
                       int raw_x, int raw_y, int click, const char *tag) {
    const int R = 54;
    int dzr = R * CT_DEADZONE / 127;
    int dx, dy;
    if (dzr < 4) dzr = 4;
    fill_circle(s, cx, cy, R, COL_BTN);
    ring_circle(s, cx, cy, R, click ? COL_ACCENT : COL_BTN_EDGE);
    if (click) ring_circle(s, cx, cy, R - 3, COL_ACCENT);
    fill_circle(s, cx, cy, dzr, COL_DZ_FILL);
    ring_circle(s, cx, cy, dzr, COL_DZ);
    /* cross hairs */
    ui_rect(s, cx - R + 6, cy, R * 2 - 12, 1, COL_EDGE);
    ui_rect(s, cx, cy - R + 6, 1, R * 2 - 12, COL_EDGE);
    dx = cx + f->x * (R - 8) / 127;
    dy = cy + f->y * (R - 8) / 127;
    fill_circle(s, dx, dy, 7, f->in_dz ? COL_DIM : COL_TEXT);
    ring_circle(s, dx, dy, 7, COL_ACCENT);
    (void)raw_x; (void)raw_y; (void)tag;
}

static void draw_face_button(SDL_Surface *s, int cx, int cy, int pressed, int shape) {
    const int R = 20;
    fill_circle(s, cx, cy, R, pressed ? COL_ACCENT : COL_BTN);
    ring_circle(s, cx, cy, R, COL_BTN_EDGE);
    Uint32 g = pressed ? COL_ON_ACCENT : COL_TEXT;
    switch (shape) {
    case 0: /* triangle */
        ui_line(s, cx, cy - 10, cx + 10, cy + 8, g);
        ui_line(s, cx + 10, cy + 8, cx - 10, cy + 8, g);
        ui_line(s, cx - 10, cy + 8, cx, cy - 10, g);
        break;
    case 1: /* circle */
        ring_circle(s, cx, cy, 10, g);
        break;
    case 2: /* cross */
        ui_line(s, cx - 8, cy - 8, cx + 8, cy + 8, g);
        ui_line(s, cx + 8, cy - 8, cx - 8, cy + 8, g);
        break;
    default: /* square */
        ui_rect(s, cx - 9, cy - 9, 18, 2, g);
        ui_rect(s, cx - 9, cy + 7, 18, 2, g);
        ui_rect(s, cx - 9, cy - 9, 2, 18, g);
        ui_rect(s, cx + 7, cy - 9, 2, 18, g);
        break;
    }
}

static const char *device_type_name(int t) {
    switch (t) {
    case PAD_TYPE_STANDARD: return "STANDARD";
    case PAD_TYPE_REMOTE:   return "BD REMOTE";
    case PAD_TYPE_LDD:      return "CUSTOM";
    default:                return "UNKNOWN";
    }
}

static void draw(SDL_Surface *screen, Uint32 now) {
    const PadState *s = &g_pads[g_shown];
    char line[160];
    int i, p;

    ui_rect(screen, 0, 0, 1280, 720, COL_BG);

    /* header */
    ui_text(screen, 36, 24, 42, COL_TEXT, "CONTROLLER TESTER");
    snprintf(line, sizeof(line), "by %s  -  v%s", CT_AUTHOR, CT_VERSION);
    ui_text(screen, 38, 74, 18, COL_DIM, line);

    /* pad tabs */
    for (i = 0; i < CT_PORTS; i++) {
        int x = 798 + i * 114;
        snprintf(line, sizeof(line), "PAD %d", i + 1);
        if (i == g_shown) {
            ui_rect(screen, x, 28, 104, 44, COL_ACCENT);
            ui_text(screen, x + 22, 36, 26, COL_ON_ACCENT, line);
        } else if (g_pads[i].connected) {
            ui_rect(screen, x, 28, 104, 44, COL_BTN);
            ui_text(screen, x + 22, 36, 26, COL_TEXT, line);
        } else {
            ui_rect(screen, x, 28, 104, 44, COL_BG);
            ui_rect(screen, x, 28, 104, 2, COL_BTN);
            ui_rect(screen, x, 70, 104, 2, COL_BTN);
            ui_text(screen, x + 22, 36, 26, COL_FAINT, line);
        }
    }

    p = s->connected;
    /* shoulders + trigger bars */
    box(screen, 330, 116, 120, 38, p && ct_mask_pressed(s->mask, CT_BTN_L2), "L2");
    box(screen, 830, 116, 120, 38, p && ct_mask_pressed(s->mask, CT_BTN_R2), "R2");
    ui_rect(screen, 330, 158, 120, 8, COL_BTN);
    ui_rect(screen, 830, 158, 120, 8, COL_BTN);
    if (p && s->l2) ui_rect(screen, 330, 158, 120 * s->l2 / 255, 8, COL_ACCENT);
    if (p && s->r2) ui_rect(screen, 830, 158, 120 * s->r2 / 255, 8, COL_ACCENT);
    box(screen, 330, 182, 120, 36, p && ct_mask_pressed(s->mask, CT_BTN_L1), "L1");
    box(screen, 830, 182, 120, 36, p && ct_mask_pressed(s->mask, CT_BTN_R1), "R1");

    /* body + grips */
    fill_circle(screen, 336, 478, 74, COL_PANEL);
    fill_circle(screen, 944, 478, 74, COL_PANEL);
    ui_rect(screen, 300, 214, 680, 330, COL_PANEL);
    ui_rect(screen, 300, 214, 680, 2, COL_EDGE);
    ui_rect(screen, 300, 542, 680, 2, COL_EDGE);

    /* d-pad (center 452,336) */
    {
        int up = p && ct_mask_pressed(s->mask, CT_BTN_UP);
        int dn = p && ct_mask_pressed(s->mask, CT_BTN_DOWN);
        int lf = p && ct_mask_pressed(s->mask, CT_BTN_LEFT);
        int rt = p && ct_mask_pressed(s->mask, CT_BTN_RIGHT);
        ui_rect(screen, 436, 274, 32, 46, up ? COL_ACCENT : COL_BTN);
        ui_rect(screen, 436, 352, 32, 46, dn ? COL_ACCENT : COL_BTN);
        ui_rect(screen, 390, 320, 46, 32, lf ? COL_ACCENT : COL_BTN);
        ui_rect(screen, 468, 320, 46, 32, rt ? COL_ACCENT : COL_BTN);
        ui_rect(screen, 436, 320, 32, 32, COL_BTN);
        ring_circle(screen, 452, 336, 5, COL_BTN_EDGE);
    }

    /* face buttons (center 828,336) */
    draw_face_button(screen, 828, 286, p && ct_mask_pressed(s->mask, CT_BTN_TRIANGLE), 0);
    draw_face_button(screen, 878, 336, p && ct_mask_pressed(s->mask, CT_BTN_CIRCLE), 1);
    draw_face_button(screen, 828, 386, p && ct_mask_pressed(s->mask, CT_BTN_CROSS), 2);
    draw_face_button(screen, 778, 336, p && ct_mask_pressed(s->mask, CT_BTN_SQUARE), 3);

    /* select / start / PS (PS is system-handled: static, dim) */
    box(screen, 562, 322, 66, 26, p && ct_mask_pressed(s->mask, CT_BTN_SELECT), NULL);
    box(screen, 652, 322, 66, 26, p && ct_mask_pressed(s->mask, CT_BTN_START), NULL);
    ui_text(screen, 566, 352, 18, COL_DIM, "SELECT");
    ui_text(screen, 662, 352, 18, COL_DIM, "START");
    ring_circle(screen, 640, 404, 17, COL_FAINT);
    ui_text(screen, 629, 396, 18, COL_FAINT, "PS");

    /* sticks + readouts (filtered values, so numbers hold still) */
    draw_stick(screen, 548, 446, &s->fl, s->raw_lx, s->raw_ly,
               p && ct_mask_pressed(s->mask, CT_BTN_L3), "L");
    draw_stick(screen, 732, 446, &s->fr, s->raw_rx, s->raw_ry,
               p && ct_mask_pressed(s->mask, CT_BTN_R3), "R");
    if (p) {
        snprintf(line, sizeof(line), "LX %+04d  LY %+04d", s->fl.x, s->fl.y);
        ui_text(screen, 462, 502, 18, COL_TEXT, line);
        snprintf(line, sizeof(line), "RX %+04d  RY %+04d", s->fr.x, s->fr.y);
        ui_text(screen, 646, 502, 18, COL_TEXT, line);
        snprintf(line, sizeof(line), "(%u, %u)", s->raw_lx, s->raw_ly);
        ui_text(screen, 492, 522, 18, COL_DIM, line);
        snprintf(line, sizeof(line), "(%u, %u)", s->raw_rx, s->raw_ry);
        ui_text(screen, 676, 522, 18, COL_DIM, line);
    }

    /* status bar */
    ui_rect(screen, 0, 560, 1280, 44, COL_PANEL2);
    if (s->connected) {
        snprintf(line, sizeof(line), "PAD %d CONNECTED - %s - VID %04X PID %04X",
                 g_shown + 1, device_type_name(s->device_type), s->vendor, s->product);
    } else {
        snprintf(line, sizeof(line), "PAD %d NOT CONNECTED", g_shown + 1);
    }
    ui_text(screen, 36, 572, 18, s->connected ? COL_TEXT : COL_DIM, line);
    {
        int pct = ct_battery_percent(-1); /* SDK exposes no level */
        if (pct >= 0) snprintf(line, sizeof(line), "BATTERY %d%%", pct);
        else snprintf(line, sizeof(line), "BATTERY --");
        ui_text(screen, 1120, 572, 18, COL_DIM, line);
    }

    /* exit-hold progress */
    if (g_exit_hold_since) {
        int w = (int)((now - g_exit_hold_since) * 400 / 1500);
        if (w > 400) w = 400;
        ui_text(screen, 500, 614, 18, COL_ACCENT, "Keep holding START+SELECT to exit");
        ui_rect(screen, 440, 640, 400, 6, COL_BTN);
        ui_rect(screen, 440, 640, w, 6, COL_ACCENT);
    }

    /* footer */
    ui_text(screen, 262, 660, 18, COL_DIM,
            "View follows the active pad - START on any pad selects it - hold START+SELECT to exit");
    ui_text(screen, 330, 684, 18, COL_FAINT,
            "Amber ring = deadzone (14) - triggers show analog pressure when reported");

    /* disconnected overlay */
    if (!s->connected) {
        ui_rect(screen, 400, 296, 480, 100, COL_BG);
        ui_rect(screen, 400, 296, 480, 2, COL_BTN_EDGE);
        ui_rect(screen, 400, 394, 480, 2, COL_BTN_EDGE);
        ui_rect(screen, 400, 296, 2, 100, COL_BTN_EDGE);
        ui_rect(screen, 878, 296, 2, 100, COL_BTN_EDGE);
        snprintf(line, sizeof(line), "PAD %d NOT CONNECTED", g_shown + 1);
        ui_text(screen, 640 - (int)strlen(line) * 7, 318, 26, COL_TEXT, line);
        ui_text(screen, 472, 356, 18, COL_DIM, "Connect a DS3, DS4 or DualSense");
    }
}

int main(int argc, char **argv) {
    SDL_Surface *screen;
    int i, running = 1;
    (void)argc;
    (void)argv;

    if (SDL_Init(display_init_flags() | SDL_INIT_TIMER)) return 1;
    if (runtime_init()) { SDL_Quit(); return 4; }

    g_log = fopen(ASSETS "ct.log", "a");
    ct_logf("--- %s v%s start ---", CT_APP_NAME, CT_VERSION);

    screen = display_open();
    if (!screen) {
        ct_logf("display_open failed");
        display_close(); runtime_shutdown(); SDL_Quit();
        return 2;
    }
    if (ui_font_open(ASSETS "fonts/NotoSans-Regular.ttf")) {
        ct_logf("font open failed");
        display_close(); runtime_shutdown(); SDL_Quit();
        return 3;
    }
    if (ioPadInit(7) != 0) {
        ct_logf("ioPadInit failed");
        ui_font_close(); display_close(); runtime_shutdown(); SDL_Quit();
        return 5;
    }

    for (i = 0; i < CT_PORTS; i++) {
        pad_state_reset(&g_pads[i]);
        g_pads[i].connected = 0;
        g_pads[i].device_type = 0;
        g_pads[i].vendor = g_pads[i].product = 0;
    }

    while (running) {
        Uint32 frame_start = SDL_GetTicks();
        Uint32 elapsed;
        sysUtilCheckCallback();
        if (runtime_exit_requested()) break;
        read_pads(frame_start);
        follow_active_pad(frame_start);
        if (exit_gesture(frame_start)) running = 0;
        draw(screen, frame_start);
        for (i = 0; i < CT_PORTS; i++) g_prev_mask[i] = g_pads[i].mask;
        if (display_present()) break;
        elapsed = SDL_GetTicks() - frame_start;
        if (elapsed < 16) SDL_Delay(16 - elapsed);
    }

    ct_logf("exit");
    ioPadEnd();
    ui_font_close();
    display_close();
    runtime_shutdown();
    SDL_Quit();
    if (g_log) fclose(g_log);
    return 0;
}
