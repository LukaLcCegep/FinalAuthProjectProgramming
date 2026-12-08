/**
 * @file io_hal.h
 * @brief GPIO Hardware Abstraction Layer: 4x4 matrix keypad + RGB LED.
 *
 * Programming 3 (243-CD3-HR) - Final Project - Smart Authentication System
 * Board: ESP32-S3-DevKitC-1, ESP-IDF (C / FreeRTOS)
 */
#ifndef IO_HAL_H
#define IO_HAL_H

#include <stdbool.h>
#include "driver/gpio.h"

/* ------------------------------------------------------------------ */
/* Pin assignment (safe GPIOs, no strapping / USB pins)                */
/* ------------------------------------------------------------------ */

/* RGB LED - one 220-330 ohm resistor on EACH colour leg */
#define RGB_PIN_RED     GPIO_NUM_6
#define RGB_PIN_GREEN   GPIO_NUM_5
#define RGB_PIN_BLUE    GPIO_NUM_4

/* Set to 1 for a Common ANODE LED (common -> 3.3 V, LOW = ON).
 * Set to 0 for a Common CATHODE LED (common -> GND, HIGH = ON). */
#define RGB_COMMON_ANODE 0

/* 4x4 keypad: rows are driven (outputs), columns are read (inputs w/ pull-up).
 * Keypad connector, left to right with keys facing you: R1 R2 R3 R4 C1 C2 C3 C4 */
#define KEYPAD_ROW1     GPIO_NUM_10
#define KEYPAD_ROW2     GPIO_NUM_11
#define KEYPAD_ROW3     GPIO_NUM_12
#define KEYPAD_ROW4     GPIO_NUM_13
#define KEYPAD_COL1     GPIO_NUM_14
#define KEYPAD_COL2     GPIO_NUM_15
#define KEYPAD_COL3     GPIO_NUM_16
#define KEYPAD_COL4     GPIO_NUM_17

/** Value returned by keypad_get_key() when no key is pressed. */
#define KEY_NONE        '\0'

/* ------------------------------------------------------------------ */
/* RGB LED API                                                         */
/* ------------------------------------------------------------------ */

/** Configure the 3 RGB pins as outputs and turn the LED off. */
void rgb_init(void);

/** Set each colour channel on (true) or off (false). */
void rgb_set(bool red, bool green, bool blue);

void rgb_red(void);    /**< Access Denied  */
void rgb_green(void);  /**< Access Granted */
void rgb_blue(void);   /**< Idle / Ready   */
void rgb_off(void);    /**< All channels off */

/* ------------------------------------------------------------------ */
/* Keypad API                                                          */
/* ------------------------------------------------------------------ */

/** Configure row pins as outputs (idle HIGH) and column pins as pulled-up inputs. */
void keypad_init(void);

/**
 * @brief Non-blocking poll of the keypad (with debounce).
 *
 * If a key is pressed, it is debounced, the function waits until the key is
 * released, then returns its character ('0'-'9', 'A'-'D', '*', '#').
 * If no key is pressed it returns KEY_NONE immediately.
 */
char keypad_get_key(void);

#endif /* IO_HAL_H */
