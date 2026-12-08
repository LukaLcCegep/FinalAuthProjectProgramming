/**
 * @file main.c
 * @brief Smart Authentication System - application logic.
 *
 * Programming 3 (243-CD3-HR) - Final Project - Fall 2026
 * Board: ESP32-S3-DevKitC-1, ESP-IDF (C / FreeRTOS)
 *
 * Flow (see firmware_flowchart.png):
 *   Init HAL -> Idle (BLUE, "Enter Key Code:") -> collect 4 digits
 *     '*'           -> "Cleared!" 1 s           -> Idle
 *     wrong PIN     -> RED 2 s, "Access Denied!" -> Idle
 *     correct PIN   -> GREEN 5 s, "Access Granted!"
 *                      -> Accel 3 s -> Gyro 3 s -> Temp 3 s (LCD + Serial) -> Idle
 */
#include <stdio.h>
#include <string.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#include "io_hal.h"
#include "i2c_devices.h"

static const char *TAG = "main";

/* ------------------------------------------------------------------ */
/* Application settings                                                */
/* ------------------------------------------------------------------ */
#define PIN_LENGTH              4
#define CORRECT_PIN             "1234"     /* <-- change to your own 4-digit PIN */

#define GRANTED_TIME_MS         5000       /* GREEN LED + "Access Granted!" */
#define DENIED_TIME_MS          2000       /* RED LED + "Access Denied!"   */
#define CLEARED_TIME_MS         1000       /* "Cleared!" message           */
#define SENSOR_PAGE_MS          3000       /* each of Accel / Gyro / Temp  */
#define SENSOR_REFRESH_MS       500        /* live refresh inside a page   */
#define KEY_POLL_MS             20         /* keypad polling period        */
#define IDLE_MSG_PERIOD_MS      1000       /* "System running..." period   */

typedef enum {
    PAGE_ACCEL,
    PAGE_GYRO,
    PAGE_TEMP,
} sensor_page_t;

/* PIN entry buffer (+1 for the string terminator) */
static char s_pin[PIN_LENGTH + 1];
static int  s_pin_count = 0;

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

/** Reset the PIN buffer and the digit counter. */
static void pin_clear(void)
{
    memset(s_pin, 0, sizeof(s_pin));
    s_pin_count = 0;
}

/** Power-Up / Idle prompt: BLUE LED, clear buffer, LCD prompt. */
static void show_idle(void)
{
    pin_clear();
    rgb_blue();
    lcd_show("Enter Key Code:", NULL);
    lcd_set_cursor(0, 1);                       /* '*' per digit goes on line 2 */
    printf("System running...\n");
}

/** '*' key: wipe current entry, show "Cleared!" for 1 s (LED stays BLUE). */
static void handle_clear(void)
{
    printf("PIN entry cleared.\n");
    pin_clear();
    rgb_blue();
    lcd_show("Cleared!", NULL);
    vTaskDelay(pdMS_TO_TICKS(CLEARED_TIME_MS));
}

/** Wrong PIN: RED LED + "Access Denied!" for 2 s. */
static void handle_denied(void)
{
    printf("Access Denied\n");
    rgb_red();
    lcd_show("Access Denied!", NULL);
    vTaskDelay(pdMS_TO_TICKS(DENIED_TIME_MS));
}

/** Draw one sensor page on the LCD (16x2) and print the same values on Serial. */
static void show_sensor_page(sensor_page_t page, const mpu6050_data_t *d)
{
    char l1[32];                                /* text itself is <= 16 chars */
    char l2[32];

    switch (page) {
    case PAGE_ACCEL:
        snprintf(l1, sizeof(l1), "Accel g X%+5.2f", d->accel_x_g);
        snprintf(l2, sizeof(l2), "Y%+5.2f Z%+5.2f", d->accel_y_g, d->accel_z_g);
        printf("Accel (g):   X=%+6.2f  Y=%+6.2f  Z=%+6.2f\n",
               d->accel_x_g, d->accel_y_g, d->accel_z_g);
        break;

    case PAGE_GYRO:
        snprintf(l1, sizeof(l1), "Gyro dps X%+6.1f", d->gyro_x_dps);
        snprintf(l2, sizeof(l2), "Y%+6.1f Z%+6.1f", d->gyro_y_dps, d->gyro_z_dps);
        printf("Gyro (dps):  X=%+7.2f  Y=%+7.2f  Z=%+7.2f\n",
               d->gyro_x_dps, d->gyro_y_dps, d->gyro_z_dps);
        break;

    case PAGE_TEMP:
    default:
        snprintf(l1, sizeof(l1), "Temperature:");
        snprintf(l2, sizeof(l2), "%.2f %cC", d->temp_c, LCD_DEGREE_CHAR);
        printf("Temp: %.2f C\n", d->temp_c);
        break;
    }
    lcd_show(l1, l2);
}

/** Show one page for SENSOR_PAGE_MS, refreshing the live values. */
static void run_sensor_page(sensor_page_t page)
{
    static const char *names[] = { "Accelerometer", "Gyroscope", "Temperature" };
    printf("--- %s ---\n", names[page]);

    for (int t = 0; t < SENSOR_PAGE_MS; t += SENSOR_REFRESH_MS) {
        mpu6050_data_t d;
        if (mpu6050_read(&d) == ESP_OK) {
            show_sensor_page(page, &d);
        } else {
            printf("MPU-6050 read error!\n");
            lcd_show("MPU-6050 Error", "Check I2C wires");
        }
        vTaskDelay(pdMS_TO_TICKS(SENSOR_REFRESH_MS));
    }
}

/** Correct PIN: GREEN 5 s + "Access Granted!", then Accel -> Gyro -> Temp. */
static void handle_granted(void)
{
    printf("Access Granted\n");
    rgb_green();
    lcd_show("Access Granted!", NULL);
    vTaskDelay(pdMS_TO_TICKS(GRANTED_TIME_MS));
    rgb_off();                                  /* GREEN lasts 5 s, then readout */

    run_sensor_page(PAGE_ACCEL);
    run_sensor_page(PAGE_GYRO);
    run_sensor_page(PAGE_TEMP);
}

/* ------------------------------------------------------------------ */
/* Entry point                                                         */
/* ------------------------------------------------------------------ */
void app_main(void)
{
    /* ---- 1. Initialize HAL & peripherals ---- */
    rgb_init();

    keypad_init();

    if (i2c_bus_init() == ESP_OK) {
        i2c_bus_scan();                         /* expect 0x68 and 0x27 (or 0x3F) */
        if (mpu6050_init() != ESP_OK) {
            ESP_LOGW(TAG, "Continuing without MPU-6050");
        }
        if (lcd_init() != ESP_OK) {
            ESP_LOGW(TAG, "Continuing without LCD (Serial output still works)");
        }
    }

    /* ---- 2. Power-Up / Idle prompt ---- */
    show_idle();

    TickType_t last_idle_msg = xTaskGetTickCount();

    /* ---- 3. Main authentication loop ---- */
    while (1) {
        char key = keypad_get_key();

        if (key == KEY_NONE) {
            /* No input: keep printing the heartbeat without blocking */
            if ((xTaskGetTickCount() - last_idle_msg) >= pdMS_TO_TICKS(IDLE_MSG_PERIOD_MS)) {
                printf("System running...\n");
                last_idle_msg = xTaskGetTickCount();
            }
            vTaskDelay(pdMS_TO_TICKS(KEY_POLL_MS));
            continue;
        }

        printf("Key pressed: %c\n", key);

        if (key == '*') {
            /* Clear / reset current entry */
            handle_clear();
            show_idle();
        } else if (key >= '0' && key <= '9') {
            /* Store digit, show '*' on LCD line 2 (never show the real digit) */
            s_pin[s_pin_count] = key;
            lcd_set_cursor(s_pin_count, 1);
            lcd_print("*");
            s_pin_count++;

            if (s_pin_count == PIN_LENGTH) {
                s_pin[PIN_LENGTH] = '\0';
                vTaskDelay(pdMS_TO_TICKS(300)); /* let the 4th '*' be seen */

                if (strcmp(s_pin, CORRECT_PIN) == 0) {
                    handle_granted();
                } else {
                    handle_denied();
                }
                show_idle();                    /* buffer cleared, back to BLUE */
            }
        } else {
            /* 'A'-'D' and '#' are not used in this project */
            printf("Key '%c' ignored (only 0-9 and '*').\n", key);
        }

        last_idle_msg = xTaskGetTickCount();
    }
}
