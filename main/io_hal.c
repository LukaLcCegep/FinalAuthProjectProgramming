/**
 * @file io_hal.c
 * @brief Implementation of the keypad + RGB LED HAL (see io_hal.h).
 */
#include "io_hal.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_rom_sys.h"

#define DEBOUNCE_MS     20   /* time a key must stay pressed to count */
#define RELEASE_MS      20   /* time a key must stay released after press */

/* Key layout of a standard 4x4 membrane keypad */
static const char s_keymap[4][4] = {
    { '1', '2', '3', 'A' },
    { '4', '5', '6', 'B' },
    { '7', '8', '9', 'C' },
    { '*', '0', '#', 'D' },
};

static const gpio_num_t s_rows[4] = { KEYPAD_ROW1, KEYPAD_ROW2, KEYPAD_ROW3, KEYPAD_ROW4 };
static const gpio_num_t s_cols[4] = { KEYPAD_COL1, KEYPAD_COL2, KEYPAD_COL3, KEYPAD_COL4 };

/* ================================================================== */
/* RGB LED                                                             */
/* ================================================================== */

/* Converts a logical "on" into the electrical level for the LED type. */
static inline int rgb_level(bool on)
{
#if RGB_COMMON_ANODE
    return on ? 0 : 1;   /* common anode: LOW turns the colour on */
#else
    return on ? 1 : 0;   /* common cathode: HIGH turns the colour on */
#endif
}

void rgb_init(void)
{
    gpio_config_t cfg = {
        .pin_bit_mask = (1ULL << RGB_PIN_RED) | (1ULL << RGB_PIN_GREEN) | (1ULL << RGB_PIN_BLUE),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };

    gpio_config(&cfg);

    /* Startup self-test: cycle through all 8 colour combinations.
     * Bit 0 = red, bit 1 = green, bit 2 = blue. */
    for (int v = 0; v < 8; v++) {
        rgb_set(v & 0x1, v & 0x2, v & 0x4);
        vTaskDelay(pdMS_TO_TICKS(500));   /* long enough to see each colour */
    }
    rgb_off();
}

void rgb_set(bool red, bool green, bool blue)
{
    gpio_set_level(RGB_PIN_RED, rgb_level(red));
    gpio_set_level(RGB_PIN_GREEN, rgb_level(green));
    gpio_set_level(RGB_PIN_BLUE, rgb_level(blue));
}

void rgb_red(void)   { rgb_set(true,  false, false); }
void rgb_green(void) { rgb_set(false, true,  false); }
void rgb_blue(void)  { rgb_set(false, false, true);  }
void rgb_off(void)   { rgb_set(false, false, false); }

/* ================================================================== */
/* 4x4 Keypad                                                          */
/* ================================================================== */

void keypad_init(void)
{
    /* Rows: push-pull outputs, idle HIGH (inactive) */
    gpio_config_t row_cfg = {
        .pin_bit_mask = 0,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    for (int i = 0; i < 4; i++) {
        row_cfg.pin_bit_mask |= (1ULL << s_rows[i]);
    }
    gpio_config(&row_cfg);
    for (int i = 0; i < 4; i++) {
        gpio_set_level(s_rows[i], 1);
    }

    /* Columns: inputs with internal pull-ups (read HIGH when no key pressed) */
    gpio_config_t col_cfg = {
        .pin_bit_mask = 0,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    for (int i = 0; i < 4; i++) {
        col_cfg.pin_bit_mask |= (1ULL << s_cols[i]);
    }
    gpio_config(&col_cfg);
}

/**
 * One raw scan of the matrix: pull each row LOW in turn and look for a
 * column that reads LOW. Returns the key character or KEY_NONE.
 */
static char keypad_scan_raw(void)
{
    char key = KEY_NONE;

    for (int r = 0; r < 4 && key == KEY_NONE; r++) {
        gpio_set_level(s_rows[r], 0);
        esp_rom_delay_us(10);                 /* let the line settle */
        for (int c = 0; c < 4; c++) {
            if (gpio_get_level(s_cols[c]) == 0) {
                key = s_keymap[r][c];
                break;
            }
        }
        gpio_set_level(s_rows[r], 1);
    }
    return key;
}

char keypad_get_key(void)
{
    char key = keypad_scan_raw();
    if (key == KEY_NONE) {
        return KEY_NONE;
    }

    /* Debounce: the same key must still be pressed after DEBOUNCE_MS */
    vTaskDelay(pdMS_TO_TICKS(DEBOUNCE_MS));
    if (keypad_scan_raw() != key) {
        return KEY_NONE;
    }

    /* Wait for release (and make sure it stays released) so one press = one key */
    do {
        while (keypad_scan_raw() != KEY_NONE) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        vTaskDelay(pdMS_TO_TICKS(RELEASE_MS));
    } while (keypad_scan_raw() != KEY_NONE);

    return key;
}
