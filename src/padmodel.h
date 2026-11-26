#ifndef CT_PADMODEL_H
#define CT_PADMODEL_H
#include <stdint.h>

/* Buttons readable through PSL1GHT's ioPad. The PS button is
 * intercepted by the system and never delivered to applications,
 * so it is not in this list (the diagram draws it as a static,
 * non-highlighting element). */
enum {
    CT_BTN_SELECT = 0,
    CT_BTN_L3,
    CT_BTN_START,
    CT_BTN_UP,
    CT_BTN_RIGHT,
    CT_BTN_DOWN,
    CT_BTN_LEFT,
    CT_BTN_L2,
    CT_BTN_R2,
    CT_BTN_L1,
    CT_BTN_R1,
    CT_BTN_TRIANGLE,
    CT_BTN_CIRCLE,
    CT_BTN_CROSS,
    CT_BTN_SQUARE,
    CT_BTN_R3,
    CT_BTN_COUNT
};

typedef struct { int id; const char *name; } CtButtonInfo;

const CtButtonInfo *ct_button_info(int id); /* NULL when out of range */
uint32_t ct_button_bit(int id);             /* 1u<<id, 0 when out of range */
int ct_mask_pressed(uint32_t mask, int id);

/* Raw stick byte 0..255 (center ~128) -> normalized -127..127.
 * Out-of-range raw values are clamped first. */
int ct_axis_normalize(unsigned raw);

/* Radial deadzone test on normalized axes. */
int ct_in_deadzone(int x, int y, int dz);

/* Anti-jitter display filter. Snaps to center inside the deadzone
 * (with a +3 hysteresis band on exit so the dot does not flicker on
 * the boundary) and suppresses sub-2-unit movement outside it, so a
 * resting stick does not shimmer on screen. */
typedef struct { int x, y, in_dz; } CtStickFilter;
void ct_stick_filter_init(CtStickFilter *f);
void ct_stick_filter_apply(CtStickFilter *f, int x, int y, int dz);

/* Effective analog trigger value 0..255. Uses the pressure channel
 * when the pad reports one; falls back to full pressure when only
 * the digital bit is set (DS4/DualSense via DS45Pad report no
 * pressure for L2/R2). */
int ct_trigger_value(unsigned pressure, int digital_down);

/* Battery level 0..5 -> percent (0,20,...,100). Returns -1 when the
 * level is unknown/out of range. NOTE: this SDK's ioPad exposes no
 * battery level at all, so the app currently always passes -1; the
 * conversion is here, tested, for when a level source exists. */
int ct_battery_percent(int level);

#endif
