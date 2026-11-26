#include "padmodel.h"
#include <stdlib.h>

static const CtButtonInfo BUTTONS[CT_BTN_COUNT] = {
    { CT_BTN_SELECT,   "SELECT"   },
    { CT_BTN_L3,       "L3"       },
    { CT_BTN_START,    "START"    },
    { CT_BTN_UP,       "UP"       },
    { CT_BTN_RIGHT,    "RIGHT"    },
    { CT_BTN_DOWN,     "DOWN"     },
    { CT_BTN_LEFT,     "LEFT"     },
    { CT_BTN_L2,       "L2"       },
    { CT_BTN_R2,       "R2"       },
    { CT_BTN_L1,       "L1"       },
    { CT_BTN_R1,       "R1"       },
    { CT_BTN_TRIANGLE, "TRIANGLE" },
    { CT_BTN_CIRCLE,   "CIRCLE"   },
    { CT_BTN_CROSS,    "CROSS"    },
    { CT_BTN_SQUARE,   "SQUARE"   },
    { CT_BTN_R3,       "R3"       }
};

const CtButtonInfo *ct_button_info(int id) {
    if (id < 0 || id >= CT_BTN_COUNT) return NULL;
    return &BUTTONS[id];
}

uint32_t ct_button_bit(int id) {
    if (id < 0 || id >= CT_BTN_COUNT) return 0;
    return (uint32_t)1u << id;
}

int ct_mask_pressed(uint32_t mask, int id) {
    return (mask & ct_button_bit(id)) != 0;
}

int ct_axis_normalize(unsigned raw) {
    int v;
    if (raw > 255) raw = 255;
    v = (int)raw - 128;
    if (v < -127) v = -127;
    if (v > 127) v = 127;
    return v;
}

int ct_in_deadzone(int x, int y, int dz) {
    if (dz < 0) dz = 0;
    return x * x + y * y <= dz * dz;
}

void ct_stick_filter_init(CtStickFilter *f) {
    f->x = 0;
    f->y = 0;
    f->in_dz = 1;
}

void ct_stick_filter_apply(CtStickFilter *f, int x, int y, int dz) {
    int d2 = x * x + y * y;
    if (dz < 0) dz = 0;
    if (f->in_dz) {
        int exit_r = dz + 3;
        if (d2 > exit_r * exit_r) {
            f->in_dz = 0;
            f->x = x;
            f->y = y;
        } else {
            f->x = 0;
            f->y = 0;
        }
        return;
    }
    if (d2 <= dz * dz) {
        f->in_dz = 1;
        f->x = 0;
        f->y = 0;
        return;
    }
    if (abs(x - f->x) + abs(y - f->y) >= 2) {
        f->x = x;
        f->y = y;
    }
}

int ct_trigger_value(unsigned pressure, int digital_down) {
    if (pressure > 255) pressure = 255;
    if (pressure) return (int)pressure;
    return digital_down ? 255 : 0;
}

int ct_battery_percent(int level) {
    if (level < 0 || level > 5) return -1;
    return level * 20;
}
