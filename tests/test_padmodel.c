/* Host tests for the controller tester's pure pad model:
 * axis normalization, deadzone math, the anti-jitter filter,
 * the button table, trigger fallback, and battery conversion. */
#include "padmodel.h"
#include <stdio.h>
#include <string.h>

static int failures;

#define CHECK(cond) do { \
        if (!(cond)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } \
    } while (0)

static void test_axis(void) {
    CHECK(ct_axis_normalize(0) == -127);   /* raw 0 would be -128, clamped */
    CHECK(ct_axis_normalize(255) == 127);
    CHECK(ct_axis_normalize(128) == 0);
    CHECK(ct_axis_normalize(127) == -1);
    CHECK(ct_axis_normalize(129) == 1);
    CHECK(ct_axis_normalize(64) == -64);
    CHECK(ct_axis_normalize(192) == 64);
    CHECK(ct_axis_normalize(256) == 127);  /* out-of-range raw clamped */
    CHECK(ct_axis_normalize(100000) == 127);
}

static void test_deadzone(void) {
    CHECK(ct_in_deadzone(0, 0, 14));
    CHECK(ct_in_deadzone(14, 0, 14));      /* boundary counts as inside */
    CHECK(!ct_in_deadzone(15, 0, 14));
    CHECK(ct_in_deadzone(9, 9, 14));       /* 162 <= 196 */
    CHECK(!ct_in_deadzone(10, 10, 14));    /* 200 > 196 */
    CHECK(ct_in_deadzone(-14, 0, 14));     /* sign does not matter */
    CHECK(!ct_in_deadzone(-127, 0, 14));
    CHECK(ct_in_deadzone(0, 0, 0));
    CHECK(!ct_in_deadzone(1, 0, 0));
}

static void test_filter(void) {
    CtStickFilter f;
    ct_stick_filter_init(&f);
    CHECK(f.x == 0 && f.y == 0 && f.in_dz == 1);

    /* jitter inside the deadzone: display stays pinned to center */
    ct_stick_filter_apply(&f, 5, -3, 14);
    CHECK(f.x == 0 && f.y == 0 && f.in_dz == 1);
    ct_stick_filter_apply(&f, -8, 6, 14);
    CHECK(f.x == 0 && f.y == 0 && f.in_dz == 1);

    /* inside the +3 hysteresis band (dist 16, dz 14): still centered */
    ct_stick_filter_apply(&f, 16, 0, 14);
    CHECK(f.x == 0 && f.y == 0 && f.in_dz == 1);

    /* clearly out: dot jumps to the real position */
    ct_stick_filter_apply(&f, 40, 0, 14);
    CHECK(f.x == 40 && f.y == 0 && f.in_dz == 0);

    /* 1-unit jitter outside the deadzone is suppressed */
    ct_stick_filter_apply(&f, 41, 0, 14);
    CHECK(f.x == 40 && f.y == 0);
    ct_stick_filter_apply(&f, 40, 1, 14);
    CHECK(f.x == 40 && f.y == 0);

    /* a real move of 2+ units lands */
    ct_stick_filter_apply(&f, 42, 0, 14);
    CHECK(f.x == 42 && f.y == 0);

    /* back inside the deadzone: snap to center, re-arm hysteresis */
    ct_stick_filter_apply(&f, 3, 3, 14);
    CHECK(f.x == 0 && f.y == 0 && f.in_dz == 1);
    ct_stick_filter_apply(&f, 17, 0, 14);  /* 17 <= 14+3: stays centered */
    CHECK(f.x == 0 && f.y == 0 && f.in_dz == 1);
    ct_stick_filter_apply(&f, 18, 0, 14);  /* 18 > 17: exits */
    CHECK(f.x == 18 && f.y == 0 && f.in_dz == 0);
}

static void test_buttons(void) {
    int i, j;
    CHECK(CT_BTN_COUNT == 16);
    for (i = 0; i < CT_BTN_COUNT; i++) {
        const CtButtonInfo *a = ct_button_info(i);
        CHECK(a != NULL);
        CHECK(a->id == i);
        CHECK(a->name != NULL && a->name[0] != '\0');
        CHECK(ct_button_bit(i) == ((uint32_t)1u << i));
        CHECK(ct_mask_pressed(ct_button_bit(i), i));
        CHECK(!ct_mask_pressed(0, i));
        for (j = i + 1; j < CT_BTN_COUNT; j++) {
            const CtButtonInfo *b = ct_button_info(j);
            CHECK(strcmp(a->name, b->name) != 0);       /* unique names */
            CHECK((ct_button_bit(i) & ct_button_bit(j)) == 0); /* unique bits */
            CHECK(!ct_mask_pressed(ct_button_bit(i), j));
        }
    }
    CHECK(ct_button_info(-1) == NULL);
    CHECK(ct_button_info(CT_BTN_COUNT) == NULL);
    CHECK(ct_button_bit(-1) == 0);
    CHECK(ct_button_bit(CT_BTN_COUNT) == 0);
    /* a combined mask reads back per-button */
    {
        uint32_t m = ct_button_bit(CT_BTN_CROSS) | ct_button_bit(CT_BTN_L2);
        CHECK(ct_mask_pressed(m, CT_BTN_CROSS));
        CHECK(ct_mask_pressed(m, CT_BTN_L2));
        CHECK(!ct_mask_pressed(m, CT_BTN_CIRCLE));
    }
}

static void test_trigger(void) {
    CHECK(ct_trigger_value(0, 0) == 0);
    CHECK(ct_trigger_value(0, 1) == 255);   /* digital-only pad fallback */
    CHECK(ct_trigger_value(100, 0) == 100); /* real pressure wins */
    CHECK(ct_trigger_value(100, 1) == 100);
    CHECK(ct_trigger_value(255, 1) == 255);
    CHECK(ct_trigger_value(300, 0) == 255); /* over-range clamped */
    CHECK(ct_trigger_value(1, 0) == 1);     /* faintest touch registers */
}

static void test_battery(void) {
    CHECK(ct_battery_percent(-1) == -1);    /* unknown */
    CHECK(ct_battery_percent(0) == 0);
    CHECK(ct_battery_percent(1) == 20);
    CHECK(ct_battery_percent(3) == 60);
    CHECK(ct_battery_percent(5) == 100);
    CHECK(ct_battery_percent(6) == -1);     /* out of range */
    CHECK(ct_battery_percent(0xEE) == -1);  /* charging sentinel: not a level */
}

int main(void) {
    test_axis();
    test_deadzone();
    test_filter();
    test_buttons();
    test_trigger();
    test_battery();
    if (failures) {
        printf("test_padmodel: %d FAILURES\n", failures);
        return 1;
    }
    printf("test_padmodel: OK\n");
    return 0;
}
