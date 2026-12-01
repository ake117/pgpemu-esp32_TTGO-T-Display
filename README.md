# pgpemu-esp32 (TTGO T-Display)

Cloned from https://github.com/gameofyou/pgpemu with TTGO T-Display TFT status UI, battery monitoring, and hardware button controls.

## Features
- Event-driven TFT status UI with a top-left connection status circle (Red: `DISCONNECTED`, Orange: `ADVERTISING`, Cyan: `CONNECTED` [BLE link up, awaiting pairing], Green: `PAIRED`) and separate activity text on the right (`DISCONNECTED`, `ADVERTISING`, `CONNECTED`, `PAIRED`, `CONNECTING...`, `CATCHING...`)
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
   source ~/esp-idf/export.sh

   # Navigate to the project root directory (where CMakeLists.txt is located)
   cd /path/to/pgpemu-esp32

   # Configure, build, and flash from the project root
   idf.py menuconfig
   idf.py build
   idf.py flash monitor
   ```
4. In the Pokémon GO app, turn on **Adventure Sync** in order to successfully connect.
5. **Android / MIUI pairing tip:** When pairing in-game, Android (especially Xiaomi/MIUI with fullscreen or Game Turbo) may place the `"Pairing request: Pokemon GO Plus"` prompt silently in the **top notification shade** instead of showing a modal popup. Pull down the notification bar and tap **Pair** within 30 seconds (before BLE SMP times out). If stale bonds cause repeated pairing timeouts, forget `Pokemon GO Plus` in your phone's Bluetooth settings and run `idf.py erase-flash flash monitor` to clear NVS on the ESP32.

## Host Crypto Unit Tests
```bash
make -f Makefile.test test
make -f Makefile.test clean
```
