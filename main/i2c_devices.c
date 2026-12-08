/**
 * @file i2c_devices.c
 * @brief Shared I2C bus + MPU-6050 + LCD1602 implementation (see i2c_devices.h).
 *
 * Uses the ESP-IDF I2C master driver (driver/i2c_master.h, ESP-IDF v5.2+).
 */
#include "i2c_devices.h"

#include <stdio.h>
#include <stdbool.h>
#include "driver/i2c_master.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_rom_sys.h"
#include "esp_log.h"

static const char *TAG = "i2c_dev";

#define I2C_TIMEOUT_MS      100

static i2c_master_bus_handle_t s_bus = NULL;
static i2c_master_dev_handle_t s_mpu = NULL;
static i2c_master_dev_handle_t s_lcd = NULL;
static uint8_t s_lcd_addr = 0;

/* ================================================================== */
/* Shared I2C bus                                                      */
/* ================================================================== */

esp_err_t i2c_bus_init(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = I2C_SDA_PIN,
        .scl_io_num = I2C_SCL_PIN,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        /* External 10 k pull-ups to 3.3 V already exist on the level shifter;
         * the weak internal ones are harmless and help if one is missing. */
        .flags.enable_internal_pullup = true,
    };
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2C bus init failed: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "I2C bus ready (SDA=GPIO%d, SCL=GPIO%d, %d Hz)",
                 I2C_SDA_PIN, I2C_SCL_PIN, I2C_BUS_FREQ_HZ);
    }
    return err;
}

void i2c_bus_scan(void)
{
    if (s_bus == NULL) {
        return;
    }
    printf("I2C scan:");
    int found = 0;
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        if (i2c_master_probe(s_bus, addr, 50) == ESP_OK) {
            printf(" 0x%02X", addr);
            found++;
        }
    }
    fputs(found ? "\n" : " no devices found!\n", stdout);
}

/** Helper: attach one 7-bit device to the shared bus. */
static esp_err_t add_device(uint8_t addr, i2c_master_dev_handle_t *handle)
{
    i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = addr,
        .scl_speed_hz = I2C_BUS_FREQ_HZ,
    };
    return i2c_master_bus_add_device(s_bus, &dev_cfg, handle);
}

/* ================================================================== */
/* MPU-6050                                                            */
/* ================================================================== */

#define MPU_REG_SMPLRT_DIV      0x19
#define MPU_REG_CONFIG          0x1A
#define MPU_REG_GYRO_CONFIG     0x1B
#define MPU_REG_ACCEL_CONFIG    0x1C
#define MPU_REG_ACCEL_XOUT_H    0x3B
#define MPU_REG_PWR_MGMT_1      0x6B
#define MPU_REG_WHO_AM_I        0x75

#define MPU_ACCEL_LSB_PER_G     16384.0f   /* +/-2 g   */
#define MPU_GYRO_LSB_PER_DPS    131.0f     /* +/-250 dps */

static esp_err_t mpu_write_reg(uint8_t reg, uint8_t value)
{
    uint8_t buf[2] = { reg, value };
    return i2c_master_transmit(s_mpu, buf, sizeof(buf), I2C_TIMEOUT_MS);
}

static esp_err_t mpu_read_regs(uint8_t reg, uint8_t *data, size_t len)
{
    return i2c_master_transmit_receive(s_mpu, &reg, 1, data, len, I2C_TIMEOUT_MS);
}

esp_err_t mpu6050_init(void)
{
    esp_err_t err = add_device(MPU6050_ADDR, &s_mpu);
    if (err != ESP_OK) {
        return err;
    }

    uint8_t who = 0;
    err = mpu_read_regs(MPU_REG_WHO_AM_I, &who, 1);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "MPU-6050 not responding at 0x%02X (%s)", MPU6050_ADDR, esp_err_to_name(err));
        return err;
    }
    /* Genuine MPU-6050 returns 0x68; some clones return 0x70/0x72/0x98 but still work */
    ESP_LOGI(TAG, "MPU-6050 WHO_AM_I = 0x%02X", who);

    err  = mpu_write_reg(MPU_REG_PWR_MGMT_1, 0x80);   /* device reset */
    vTaskDelay(pdMS_TO_TICKS(100));
    err |= mpu_write_reg(MPU_REG_PWR_MGMT_1, 0x01);   /* wake up, clock = gyro X PLL */
    vTaskDelay(pdMS_TO_TICKS(10));
    err |= mpu_write_reg(MPU_REG_SMPLRT_DIV, 0x07);   /* 1 kHz / (1+7) = 125 Hz */
    err |= mpu_write_reg(MPU_REG_CONFIG, 0x03);       /* DLPF ~44 Hz (less noise) */
    err |= mpu_write_reg(MPU_REG_GYRO_CONFIG, 0x00);  /* +/-250 deg/s */
    err |= mpu_write_reg(MPU_REG_ACCEL_CONFIG, 0x00); /* +/-2 g */

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "MPU-6050 configuration failed");
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "MPU-6050 awake (+/-2 g, +/-250 dps)");
    return ESP_OK;
}

esp_err_t mpu6050_read(mpu6050_data_t *out)
{
    if (s_mpu == NULL || out == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    /* Registers 0x3B..0x48: AX AY AZ TEMP GX GY GZ, each 16-bit big-endian */
    uint8_t raw[14];
    esp_err_t err = mpu_read_regs(MPU_REG_ACCEL_XOUT_H, raw, sizeof(raw));
    if (err != ESP_OK) {
        return err;
    }

    int16_t ax = (int16_t)((raw[0]  << 8) | raw[1]);
    int16_t ay = (int16_t)((raw[2]  << 8) | raw[3]);
    int16_t az = (int16_t)((raw[4]  << 8) | raw[5]);
    int16_t t  = (int16_t)((raw[6]  << 8) | raw[7]);
    int16_t gx = (int16_t)((raw[8]  << 8) | raw[9]);
    int16_t gy = (int16_t)((raw[10] << 8) | raw[11]);
    int16_t gz = (int16_t)((raw[12] << 8) | raw[13]);

    out->accel_x_g = ax / MPU_ACCEL_LSB_PER_G;
    out->accel_y_g = ay / MPU_ACCEL_LSB_PER_G;
    out->accel_z_g = az / MPU_ACCEL_LSB_PER_G;
    out->gyro_x_dps = gx / MPU_GYRO_LSB_PER_DPS;
    out->gyro_y_dps = gy / MPU_GYRO_LSB_PER_DPS;
    out->gyro_z_dps = gz / MPU_GYRO_LSB_PER_DPS;
    out->temp_c = t / 340.0f + 36.53f;              /* formula from the MPU-6050 datasheet */
    return ESP_OK;
}

/* ================================================================== */
/* LCD1602 via PCF8574 backpack                                        */
/* ================================================================== */
/* PCF8574 bit mapping on the common blue backpack:
 *   P0 = RS, P1 = RW, P2 = EN, P3 = Backlight, P4..P7 = D4..D7       */
#define LCD_RS          0x01
#define LCD_RW          0x02
#define LCD_EN          0x04
#define LCD_BACKLIGHT   0x08

#define LCD_CMD_CLEAR           0x01
#define LCD_CMD_ENTRY_MODE      0x06   /* increment cursor, no shift */
#define LCD_CMD_DISPLAY_ON      0x0C   /* display on, cursor off, blink off */
#define LCD_CMD_FUNCTION_4BIT   0x28   /* 4-bit, 2 lines, 5x8 font */
#define LCD_CMD_SET_DDRAM       0x80

/** Write one raw byte to the PCF8574 expander. */
static esp_err_t pcf_write(uint8_t value)
{
    return i2c_master_transmit(s_lcd, &value, 1, I2C_TIMEOUT_MS);
}

/** Put a 4-bit nibble (in the upper bits) on D4..D7 and pulse EN. */
static void lcd_write_nibble(uint8_t nibble, uint8_t mode)
{
    uint8_t data = (nibble & 0xF0) | mode | LCD_BACKLIGHT;
    pcf_write(data | LCD_EN);   /* EN high */
    esp_rom_delay_us(1);
    pcf_write(data);            /* EN low -> LCD latches the nibble */
    esp_rom_delay_us(50);       /* most commands need ~37 us */
}

/** Send a full byte as two nibbles. mode = 0 for command, LCD_RS for data. */
static void lcd_send(uint8_t value, uint8_t mode)
{
    lcd_write_nibble(value & 0xF0, mode);
    lcd_write_nibble((value << 4) & 0xF0, mode);
}

static void lcd_command(uint8_t cmd)
{
    lcd_send(cmd, 0);
}

esp_err_t lcd_init(void)
{
    /* The backpack is either a PCF8574T (0x27) or PCF8574AT (0x3F) */
    if (i2c_master_probe(s_bus, LCD_ADDR_PRIMARY, 50) == ESP_OK) {
        s_lcd_addr = LCD_ADDR_PRIMARY;
    } else if (i2c_master_probe(s_bus, LCD_ADDR_ALTERNATE, 50) == ESP_OK) {
        s_lcd_addr = LCD_ADDR_ALTERNATE;
    } else {
        ESP_LOGE(TAG, "LCD1602 not found at 0x27 or 0x3F (check 2N7000 shifter / 5 V wiring)");
        return ESP_ERR_NOT_FOUND;
    }

    esp_err_t err = add_device(s_lcd_addr, &s_lcd);
    if (err != ESP_OK) {
        return err;
    }

    /* HD44780 "initialization by instruction" sequence for 4-bit mode */
    vTaskDelay(pdMS_TO_TICKS(50));          /* wait > 40 ms after power-up */
    pcf_write(LCD_BACKLIGHT);
    lcd_write_nibble(0x30, 0);
    vTaskDelay(pdMS_TO_TICKS(5));           /* > 4.1 ms */
    lcd_write_nibble(0x30, 0);
    esp_rom_delay_us(150);                  /* > 100 us */
    lcd_write_nibble(0x30, 0);
    esp_rom_delay_us(150);
    lcd_write_nibble(0x20, 0);              /* switch to 4-bit interface */
    esp_rom_delay_us(150);

    lcd_command(LCD_CMD_FUNCTION_4BIT);
    lcd_command(LCD_CMD_DISPLAY_ON);
    lcd_clear();
    lcd_command(LCD_CMD_ENTRY_MODE);

    ESP_LOGI(TAG, "LCD1602 ready at 0x%02X", s_lcd_addr);
    return ESP_OK;
}

uint8_t lcd_get_address(void)
{
    return s_lcd_addr;
}

void lcd_clear(void)
{
    if (s_lcd == NULL) {
        return;
    }
    lcd_command(LCD_CMD_CLEAR);
    vTaskDelay(pdMS_TO_TICKS(2));           /* clear takes ~1.52 ms */
}

void lcd_set_cursor(uint8_t col, uint8_t row)
{
    if (s_lcd == NULL) {
        return;
    }
    static const uint8_t row_offset[LCD_ROWS] = { 0x00, 0x40 };
    if (row >= LCD_ROWS) {
        row = LCD_ROWS - 1;
    }
    if (col >= LCD_COLS) {
        col = LCD_COLS - 1;
    }
    lcd_command(LCD_CMD_SET_DDRAM | (row_offset[row] + col));
}

void lcd_print(const char *text)
{
    if (s_lcd == NULL || text == NULL) {
        return;
    }
    while (*text) {
        lcd_send((uint8_t)*text++, LCD_RS);
    }
}

void lcd_show(const char *line1, const char *line2)
{
    lcd_clear();
    if (line1) {
        lcd_set_cursor(0, 0);
        lcd_print(line1);
    }
    if (line2) {
        lcd_set_cursor(0, 1);
        lcd_print(line2);
    }
}
