# Programming — Smart Authentication System

## 1. Student Information

| Field | Details |
| :--- | :--- |
| **Student Name** | `Luka Labreche-Cadieux` |
| **Course & Semester** | Programming 3 (`243-CD3-HR`) — Fall 2026 |
| **Board & Framework** | ESP32-S3-DevKitC-1 (ESP-IDF in VS Code, C / FreeRTOS) |

---

## 2. Project Overview

This ESP32-S3 project is a 4-digit PIN authentication system: the user types a code on a 4×4 keypad, with `*` clearing the current entry. An RGB LED shows the state: blue = ready, green = access granted (5 s), red = access denied (2 s). A 3.3 V MPU-6050 and a 5 V LCD1602 share one I²C bus on GPIO 1 (SDA) / GPIO 2 (SCL), with a two-channel 2N7000 MOSFET level shifter between the 3.3 V and 5 V sides. After a correct PIN, the MPU-6050 acceleration, gyroscope and temperature readings are shown on the LCD for 3 s each and printed to the Serial Monitor. The firmware is split into multi-file HAL modules (`io_hal`, `i2c_devices`) and the application logic in `main.c`.

---

## 3. Hardware Components & GPIO Pinout

| Component | Pin / Signal | ESP32-S3 GPIO | Power / Notes |
| :--- | :--- | :--- | :--- |
| **Shared I²C Bus** | SDA (3.3 V side) | `GPIO 1` | Shared by MPU-6050 (`0x68`) & 2N7000 Level Shifter (`SDA_3V3`) |
| **Shared I²C Bus** | SCL (3.3 V side) | `GPIO 2` | Shared by MPU-6050 (`0x68`) & 2N7000 Level Shifter (`SCL_3V3`) |
| **MPU-6050 (I²C)** | VCC / GND | — | `3.3 V` / `GND` (Address: `0x68`, AD0 → GND) |
| **LCD1602 (I²C)** | VCC / GND / SDA_5V / SCL_5V | via 2N7000 | `5 V` / `GND` (Address: `0x27` (auto-detects `0x3F`)) |
| **2N7000 Level Shifter** | 2× 2N7000 + 4× 10 kΩ | `GPIO 1 / 2` | Gate → `3.3 V`, Source → `3.3 V` side, Drain → `5 V` side |
| **RGB LED** | Red | `GPIO 6` | 220–330 Ω resistor (`Common Cathode`; set `RGB_COMMON_ANODE 1` in `io_hal.h` for Common Anode) |
| **RGB LED** | Green | `GPIO 5` | 220–330 Ω resistor |
| **RGB LED** | Blue | `GPIO 4` | 220–330 Ω resistor |
| **4×4 Keypad** | Row 1 – Row 4 | `GPIO 10, 11, 12, 13` | Outputs, scanned LOW one at a time |
| **4×4 Keypad** | Col 1 – Col 4 | `GPIO 14, 15, 16, 17` | Inputs with internal pull-ups |

---

## 4. Firmware Architecture (Multi-File HAL)

- `main/main.c` — System startup, main authentication loop, PIN verification, `*` clear, and LCD/Serial/LED timing for every state.
- `main/i2c_devices.h / .c` — Shared I²C master init on GPIO 1/2, bus scan, MPU-6050 wake + 14-byte burst read (Accel/Gyro/Temp), LCD1602 4-bit driver through the PCF8574 (`lcd_init`, `lcd_show`, `lcd_print`, ...).
- `main/io_hal.h / .c` — 4×4 keypad scanning with debounce and wait-for-release, and RGB LED helpers (`rgb_red`, `rgb_green`, `rgb_blue`, `rgb_off`).
- `main/CMakeLists.txt` — Registers all `.c` source files for ESP-IDF compilation.

---

## 5. Circuit Photo

> Upload a clear, well-lit photo of your wired breadboard (showing the ESP32-S3, 2N7000 level shifter, LCD1602, MPU-6050, RGB LED, and Keypad) into an `images/` folder in your repo and update the filename below.

![Working Breadboard Circuit](images/circuit.jpg)

---

## 6. Working Project Demo Video

> Record a short **30–60 second** working video showing:
> 1. Power-up prompt on the bright 5 V LCD (RGB Blue = Ready)
> 2. Incorrect PIN (Red LED + LCD `"Access Denied!"`)
> 3. Correct PIN (Green LED + LCD `"Access Granted!"` + MPU-6050 Accel, Gyro, and Temp readings on LCD & Serial Monitor)
> 4. Clean reset back to `"Enter Key Code:"`
>
> **How to add your video:** Either drag-and-drop a short `.mp4` (≤ 10 MB) straight into the GitHub `README.md` editor, OR upload it to your **Cégep OneDrive** (set sharing to *"People in Cégep Heritage College with the link can view"*) / **Unlisted YouTube** and paste the link below:

- **Demo Video Link:** `[Paste video link here (set permission properly)]`

---

## 7. How to Build & Flash

1. Open this project folder in **VS Code** with the **ESP-IDF Extension**.
2. Use **ESP-IDF v5.2.2** and set target to **`esp32s3`**.
3. Run **Build**, **Flash**, and **Monitor** (`idf.py build flash monitor`).

---

## 8. Quick Test Summary & Reflection

- **Tests Passed:** See the Student Worksheet on Lea.
- **Biggest Challenge Solved:** The LCD was not detected through the level shifter. Connecting it without the shifter showed that the LCD and code worked, which narrowed the problem to the shifter wiring.
- **Key Takeaway:** Testing each part on its own and running an I²C bus scan first makes it much easier to tell wiring problems from code problems.
