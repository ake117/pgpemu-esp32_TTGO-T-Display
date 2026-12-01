# pgpemu-esp32 (TTGO T-Display)

Cloned from https://github.com/gameofyou/pgpemu with TTGO T-Display TFT status UI, battery monitoring, and hardware button controls.

## Features
- Event-driven TFT status UI with a top-left connection status circle (Red: `DISCONNECTED`, Orange: `ADVERTISING`, Green: `CONNECTED`) and separate activity text on the right (`DISCONNECTED`, `ADVERTISING`, `CONNECTED`, `CONNECTING...`, `CATCHING...`)
- Battery voltage readout with a separate progress bar & percentage row (ADC1 CH6 / GPIO14 `ADC_EN`) + live BLE Battery Level Service updates
- Hardware button controls (debounced):
  - **Button 1 (GPIO0)**: Toggle TFT backlight ON/OFF
  - **Button 2 (GPIO35) short press**: Manual Pokemon GO Plus button push
  - **Button 2 (GPIO35) long press (>= 800 ms)**: Toggle `MODE: AUTO` / `MODE: MANUAL`

## Setup & Build (ESP-IDF v4.0)
1. Ensure the project folder path has **no spaces** (ESP-IDF v4.0 CMake/linker fails on spaces in paths).
2. Configure your real `MAC`, `BLOB`, and `DEVICE_KEY` in `main/secrets.c` (see `main/secrets.c.example`) and remove the `#error` directive. **Note:** `MAC`, `BLOB`, and `DEVICE_KEY` must be obtained from a genuine physical Pokémon GO Plus.
3. Build & flash from the **project root directory** (the folder containing `CMakeLists.txt`):
   ```bash
   # Load ESP-IDF environment (from your ESP-IDF install path)
   source ~/esp/esp-idf/export.sh

   # Navigate to the project root directory (where CMakeLists.txt is located)
   cd /path/to/pgpemu-esp32_TTGO-T-Display_v2

   # Configure, build, and flash from the project root
   idf.py menuconfig
   idf.py build
   idf.py flash monitor
   ```
4. In the Pokémon GO app, turn on **Adventure Sync** in order to successfully connect.

## Host Crypto Unit Tests
```bash
make -f Makefile.test test
make -f Makefile.test clean
```
