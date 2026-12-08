/**
 * @file i2c_devices.h
 * @brief Shared I2C bus HAL: bus init on GPIO 1/2, MPU-6050 IMU and
 *        LCD1602 (PCF8574 backpack, 5 V side of the 2N7000 level shifter).
 *
 * Bus layout:
 *   ESP32-S3 GPIO1  (SDA) / GPIO2  (SCL) --3.3 V side --+-- MPU-6050 (0x68)
 *                                                        |
 *                                              2x 2N7000 level shifter
 *                                                        |
 *                                       5 V side -- LCD1602 PCF8574 (0x27 / 0x3F)
 */
#ifndef I2C_DEVICES_H
#define I2C_DEVICES_H

#include <stdint.h>
#include "esp_err.h"

/* ------------------------------------------------------------------ */
/* Shared bus configuration                                            */
/* ------------------------------------------------------------------ */
#define I2C_SDA_PIN         1
#define I2C_SCL_PIN         2
#define I2C_BUS_FREQ_HZ     100000   /* 100 kHz: safe with 10k pull-ups + 2N7000 */

#define MPU6050_ADDR        0x68     /* AD0 -> GND */
#define LCD_ADDR_PRIMARY    0x27     /* PCF8574T backpack */
#define LCD_ADDR_ALTERNATE  0x3F     /* PCF8574AT backpack */

#define LCD_COLS            16
#define LCD_ROWS            2
#define LCD_DEGREE_CHAR     ((char)0xDF)  /* degree sign in the HD44780 ROM */

/** One complete MPU-6050 reading, already converted to real units. */
typedef struct {
    float accel_x_g, accel_y_g, accel_z_g;          /* acceleration in g (+/-2 g range) */
    float gyro_x_dps, gyro_y_dps, gyro_z_dps;       /* angular rate in deg/s (+/-250 range) */
    float temp_c;                                   /* die temperature in deg C */
} mpu6050_data_t;

/* ------------------------------------------------------------------ */
/* Shared I2C bus                                                      */
/* ------------------------------------------------------------------ */

/** Create the I2C master bus on GPIO 1 (SDA) / GPIO 2 (SCL). Call first. */
esp_err_t i2c_bus_init(void);

/** Print every address that ACKs on the bus (handy for TC-02). */
void i2c_bus_scan(void);

/* ------------------------------------------------------------------ */
/* MPU-6050                                                            */
/* ------------------------------------------------------------------ */

/** Check WHO_AM_I, wake the sensor and set +/-2 g / +/-250 dps ranges. */
esp_err_t mpu6050_init(void);

/** Burst-read accel, temp and gyro (14 bytes from 0x3B) and convert units. */
esp_err_t mpu6050_read(mpu6050_data_t *out);

/* ------------------------------------------------------------------ */
/* LCD1602 (HD44780 via PCF8574, 4-bit mode)                           */
/* ------------------------------------------------------------------ */

/** Detect the LCD at 0x27 or 0x3F and run the HD44780 4-bit init sequence. */
esp_err_t lcd_init(void);

/** Address the LCD was found at (0 if not found). */
uint8_t lcd_get_address(void);

void lcd_clear(void);
void lcd_set_cursor(uint8_t col, uint8_t row);
void lcd_print(const char *text);

/** Clear the screen and write two lines (either may be NULL). */
void lcd_show(const char *line1, const char *line2);

#endif /* I2C_DEVICES_H */
