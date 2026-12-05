# Distributed Arbitrary Waveform Generator & Bare-Metal DFT Spectrum Analyzer

A dual-microcontroller Digital Signal Processing (DSP) system designed to generate, acquire, and analyze analog signals in real time. The project decouples signal synthesis from spectral analysis across two distinct embedded architectures:

1. **Signal Synthesis & Web Control (ESP32 DevKit v1 / ESP-IDF):** Implements Direct Digital Synthesis (DDS) using a hardware timer interrupt (`gptimer` at 20 kHz) driving an internal 8-bit Digital-to-Analog Converter (`GPIO 25`). Hosts a Wi-Fi SoftAP and embedded HTTP server for real-time waveform, frequency, and amplitude control.
2. **Data Acquisition & Spectral Analysis (STM32 Nucleo-L476RG / Bare-Metal C):** Configured at the register level without HAL/LL dependencies. Uses an ARM Cortex-M4 hardware FPU, `SysTick` precise sampling (2 kHz), calibrated 12-bit `ADC1` (`PA0`), and computes a 128-point Discrete Fourier Transform (DFT) streamed over `USART2` (`115200 bps`) for live visualization in VS Code via **Teleplot**.

## Live Demonstration

Watch the full system in action—controlling waveform shapes, frequencies, and amplitudes from the ESP32 web interface while observing live time-domain and frequency-domain plots from the STM32 in Teleplot:

* **YouTube Demo Video:** `https://youtu.be/Y_kIqlcG4-w`

## System Architecture

```
+-------------------------------------------------------------------+
|                        USER INTERFACE (Wi-Fi)                     |
|         Browser @ http://192.168.4.1 (SSID: ESP32_Generador)      |
+---------------------------------+---------------------------------+
                                  | HTTP GET /set?w=...&f=...&a=...
                                  v
+-------------------------------------------------------------------+
|                     ESP32 DevKit v1 (ESP-IDF)                     |
|  +-----------------------+      +------------------------------+  |
|  |   HTTP Web Server     | ---> |  DDS Engine (LUTs: Sine,     |  |
|  |   & Wi-Fi SoftAP      |      |  Triangle, Square @ 20 kHz)  |  |
|  +-----------------------+      +--------------+---------------+  |
|                                                |                  |
|                                 +--------------v---------------+  |
|                                 |   8-bit DAC1 (GPIO 25)       |  |
|                                 |   0V - 3.3V (1.65V DC Bias)  |  |
|                                 +--------------+---------------+  |
+------------------------------------------------|------------------+
                                                 | Analog Signal
                                                 | + Common GND
+------------------------------------------------|------------------+
|               STM32 Nucleo-L476RG (Bare-Metal C)                  |
|                                 +--------------v---------------+  |
|  +-----------------------+      |   12-bit ADC1_IN5 (PA0 / A0) |  |
|  |   SysTick Timer       | ---> |   Hardware Calibrated        |  |
|  |   fs = 2000 Hz        |      +--------------+---------------+  |
|  +-----------------------+                     |                  |
|                                 +--------------v---------------+  |
|  +-----------------------+      |   DSP Core (Cortex-M4 FPU)   |  |
|  |   LED LD2 (PA5)       | <--- |   DC Removal + 128-pt DFT    |  |
|  |   Heartbeat Toggle    |      |   (df = 15.625 Hz)           |  |
|  +-----------------------+      +--------------+---------------+  |
|                                                |                  |
|                                 +--------------v---------------+  |
|                                 |   USART2 TX (PA2) @ 115200   |  |
|                                 |   ST-LINK Virtual COM Port   |  |
|                                 +--------------+---------------+  |
+------------------------------------------------|------------------+
                                                 | USB Serial
                                                 v
+-------------------------------------------------------------------+
|                   PC WORKSTATION (VS Code + Teleplot)             |
|   Live Telemetry: >Senal_Original | >Espectro_DFT | >Freq_Hz      |
+-------------------------------------------------------------------+
```

## Repository Structure

```
DFT_FFT/
├── README.md                        # Project documentation and setup guide
├── esp32_generador_dac/             # ESP-IDF firmware (Signal Generator)
│   ├── CMakeLists.txt               # Root ESP-IDF CMake configuration
│   └── main/
│       ├── CMakeLists.txt           # Component registration
│       └── main.c                   # DDS DAC driver, gptimer ISR, Wi-Fi AP & Web UI
└── stm32_dft_analyzer/              # STM32CubeIDE CMake bare-metal firmware
    ├── CMakeLists.txt               # ARM Cortex-M4 FPU & newlib float flags
    ├── STM32L476RGTX_FLASH.ld       # Linker script
    ├── Includes/                    # CMSIS device & core headers (stm32l476xx.h)
    ├── Startup/
    │   └── startup_stm32l476rgtx.s  # Reset handler & interrupt vector table
    └── Sources/
        ├── main.c                   # Register-level RCC, GPIO, ADC1, USART2 & DFT
        ├── syscalls.c               # Newlib system call stubs
        └── sysmem.c                 # Heap memory management
```

## Hardware Requirements & Pinout

### Components
* **1x** ESP32 DevKit v1 (30-pin or 38-pin)
* **1x** STMicroelectronics NUCLEO-L476RG
* **2x** Jumper Wires
* **2x** USB Data Cables

### Wiring Diagram
Because both microcontrollers operate at **3.3 V logic and analog reference levels**, no external voltage dividers or level shifters are required.

| ESP32 DevKit v1 | STM32 Nucleo-L476RG | Signal Description |
| :--- | :--- | :--- |
| **`GPIO 25`** (`D25`) | **`A0`** (`PA0` / `ADC1_IN5`) | Analog Waveform Output $\rightarrow$ ADC Input |
| **`GND`** | **`GND`** | Common Ground Reference |

> **Warning:** Never connect `5V` or `VIN` between the boards. Power each board independently via its own USB cable.

## Technical Specifications & Signal Characteristics

### 1. Signal Generator (ESP32)
* **Synthesis Method:** Direct Digital Synthesis (DDS) using a 32-bit phase accumulator and 256-entry Look-Up Tables (LUTs).
* **DAC Update Rate:** $20\text{ kHz}$ ($50\ \mu\text{s}$ hardware timer alarm via `driver/gptimer.h`).
* **Waveforms:** Sine, Triangle, Square.
* **Frequency Range:** $10\text{ Hz}$ to $1000\text{ Hz}$ (adjustable via web slider).
* **Amplitude Range:** $0.13\text{ V}_{pp}$ to $3.30\text{ V}_{pp}$ centered around a $1.65\text{ V}$ DC offset.

### 2. Spectrum Analyzer (STM32L476RG)
* **System Clock (`SYSCLK`):** Internal MSI oscillator configured to $16\text{ MHz}$.
* **Sampling Rate ($f_s$):** $2000\text{ Hz}$ driven by `SysTick` interrupt ($500\ \mu\text{s}$ period).
* **Nyquist Bandwidth:** $0\text{ Hz}$ to $1000\text{ Hz}$.
* **Window Size ($N$):** $128\text{ samples}$ ($64\text{ ms}$ capture window).
* **Frequency Resolution ($\Delta f$):** $\frac{f_s}{N} = \frac{2000}{128} = 15.625\text{ Hz/bin}$.
* **Hardware Acceleration:** Single-precision FPU (`fpv4-sp-d16`) enabled via `SCB->CPACR` in `SystemInit()`.

### Notes on Waveform & Spectral Artifacts
During real-time testing at extreme settings (such as $10\text{ Hz}$ at full $3.30\text{ V}_{pp}$ swing), minor visual imperfections are expected due to physical DSP constraints:
1. **ADC Rail Clipping ($3.30\text{ V}_{pp}$):** At maximum amplitude, peaks touch the $0\text{ V}$ and $3.3\text{ V}$ supply rails; minor voltage regulator tolerances between boards slightly flatten the crests. Operating below $3.0\text{ V}_{pp}$ yields clean peaks.
2. **Window Truncation & Spectral Leakage ($10\text{ Hz}$):** A $128$-sample window at $2\text{ kHz}$ spans $64\text{ ms}$, capturing less than a full cycle of a $10\text{ Hz}$ wave ($100\text{ ms}$ period) and snapping the detected frequency to the nearest bin ($15.625\text{ Hz}$).
3. **UART Telemetry Throttling:** Samples are streamed to Teleplot with a $10\text{ ms}$ pacing delay to avoid saturating the $115200\text{ bps}$ serial link, giving high-frequency curves a piecewise-linear appearance.

## Installation & Build Instructions

### 1. Clone the Repository
```bash
git clone https://github.com/josue6973/embedded-portfolio.git
cd embedded-portfolio/DFT_FFT
```

### 2. Build & Flash the ESP32 Generator (WSL / Linux)
1. **Attach the USB-UART bridge to WSL (Windows users only):**
   Open **PowerShell as Administrator** and bind the CP210x/CH340 device:
   ```powershell
   usbipd list
   usbipd bind --busid <BUSID>
   usbipd attach --wsl --busid <BUSID>
   ```
2. **Load ESP-IDF environment and build:**
   ```bash
   . $HOME/esp/esp-idf/export.sh
   cd esp32_generador_dac
   idf.py set-target esp32
   idf.py build
   ```
3. **Flash and monitor:**
   ```bash
   sudo chmod 666 /dev/ttyUSB0
   idf.py -p /dev/ttyUSB0 flash monitor
   ```
   *(Hold the **BOOT** button for 2 seconds if `esptool` waits on `Connecting...`. Press `Ctrl + ]` to exit the monitor).*

### 3. Build & Flash the STM32 Analyzer (STM32CubeIDE v2.3.0+)
1. Open **STM32CubeIDE** and import the existing CMake project:
   * **File** $\rightarrow$ **Open Projects from File System...** $\rightarrow$ Select `DFT_FFT/stm32_dft_analyzer`.
2. Ensure `CMakeLists.txt` includes the CMSIS headers path (`Includes`) and hardware FPU flags (`-mfloat-abi=hard -mfpu=fpv4-sp-d16 -u _printf_float`).
3. Click **Build Project** (`Ctrl + B`) and then **Run** (`Ctrl + F11`) to flash via the integrated ST-LINK programmer.
   * *Verification:* The green user LED (**LD2** on `PA5`) will toggle once per DFT capture cycle.

## Usage & Telemetry Visualization

1. **Connect to the Generator Web UI:**
   * Connect to the Wi-Fi network **`ESP32_Generador`** (Password: **`12345678`**).
   * Open **`http://192.168.4.1`** in your browser.
   * Select a waveform (e.g., **Senoidal**), set frequency to **`125 Hz`**, and amplitude to **`2.80 Vpp`**.
2. **Visualize Real-Time Plots in VS Code (Teleplot):**
   * Install the **Teleplot** extension in VS Code.
   * Run **`Teleplot: Read a serial port`** (`Ctrl + Shift + P`) and select the **`STMicroelectronics STLink Virtual COM Port`** at **`115200` baud**.