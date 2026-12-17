# Wireless Vibration Data Logger – Raspberry Pi Pico 2 W + ADXL345

An energy-efficient, wireless data acquisition system: a **Raspberry Pi Pico 2 W** reads an **ADXL345** 3-axis accelerometer over **SPI** at up to **3200 Hz** and streams the samples over **Wi-Fi (TCP)** to a PC, where Python tools log, analyse and plot the data (statistics, FFT spectrum, peak detection).

Built and tested as my Bachelor's thesis at HTW Berlin (B.Eng. Information and Communication Technology, 2025):
*„Design, Implementierung und Test eines mobilen Messdatenerfassungssystems mit dem Mikrocontroller Raspberry Pi Pico 2W“*.

![Time series of a 1600 Hz recording](docs/images/timeseries_1600hz.png)

---

## Highlights

- **Bare-metal C firmware** on the RP2350 using the official Pico SDK (CMake build)
- **Dual-core design** – core 1 reads the sensor, core 0 handles Wi-Fi transmission
- **ADXL345 driver written from scratch** – SPI mode 3 at 4 MHz, device-ID check, ±16 g full resolution, configurable output data rate (25–3200 Hz)
- **Hardware FIFO in stream mode** with watermark interrupt (28 samples), plus polling fallback so no interrupt is missed
- **Ring buffer** of 37,000 samples (~444 KB) decouples sampling from the network
- **Wi-Fi streaming over TCP** with lwIP (UDP mode with sequence numbers for packet-loss detection is also implemented)
- **Automatic reconnect** and live status output (samples, buffer level, overruns, bytes/packets sent, errors) over USB serial
- **Python host tools** – TCP/UDP logger to CSV or binary, analyser with statistics (mean, RMS, std), FFT spectrum and peak detection, thesis figure script
- **Tested** with recordings at 25, 100, 400, 800, 1600 and 3200 Hz (see [Results](#results-and-testing))

## System architecture

```mermaid
flowchart LR
    S["ADXL345<br/>accelerometer"] -- "SPI, 4 MHz<br/>FIFO + INT1" --> C1
    subgraph Pico ["Raspberry Pi Pico 2 W (RP2350)"]
        C1["Core 1<br/>sensor readout"] --> RB["Ring buffer<br/>37,000 samples"]
        RB --> C0["Core 0<br/>batching + Wi-Fi (lwIP)"]
    end
    C0 -- "Wi-Fi, TCP :5000" --> L["PC: data_logger.py<br/>CSV / binary"]
    L --> A["data_analyzer.py<br/>stats, FFT, plots"]
```

## Hardware

| Part | Notes |
| --- | --- |
| Raspberry Pi Pico 2 W | RP2350 microcontroller, CYW43439 Wi-Fi |
| ADXL345 breakout board | 3-axis accelerometer, SPI interface |
| Jumper wires, USB cable | USB is used for power and the serial status output |

**Wiring (SPI0)**

| ADXL345 pin | Pico 2 W GPIO |
| --- | --- |
| SCL / SCLK | GP18 (SPI0 SCK) |
| SDA / SDI | GP19 (SPI0 TX / MOSI) |
| SDO | GP16 (SPI0 RX / MISO) |
| CS | GP17 |
| INT1 | GP20 |
| VCC | 3V3 |
| GND | GND |

## Data format

Each sample is a 12-byte little-endian record (matches `adxl345_data_t`):

| Field | Type | Description |
| --- | --- | --- |
| x, y, z | int16 | Raw acceleration in LSB (full resolution, ±16 g) |
| padding | 2 bytes | Struct alignment |
| timestamp_us | uint32 | Microseconds since boot (`time_us_32()`) |

The host logger writes CSV with the header `timestamp_us,x,y,z`.

## Build and flash

Requirements: [Pico SDK](https://github.com/raspberrypi/pico-sdk) (with `PICO_SDK_PATH` set), CMake, ARM GCC toolchain, Ninja or Make.

```bash
git clone https://github.com/<your-username>/pico2w-wireless-vibration-logger.git
cd pico2w-wireless-vibration-logger

# Wi-Fi credentials and host IP are passed at configure time - never commit them
cmake -B build -G Ninja \
  -DWIFI_SSID="YourWifi" \
  -DWIFI_PASSWORD="YourPassword" \
  -DHOST_IP="192.168.0.10"
cmake --build build
```

Hold **BOOTSEL** while plugging in the Pico, then copy `build/vibration_logger.uf2` to the `RP2350` drive.

## Run the host tools

```bash
cd host_tools
pip install -r requirements.txt

# 1. Start the logger on the PC (default: TCP port 5000, CSV output)
python data_logger.py --port 5000

# 2. Power the Pico - it connects to Wi-Fi and starts streaming

# 3. Analyse a recording: statistics, time series and FFT spectrum
python data_analyzer.py ../data/sample/sample_1600hz.csv --plot-time --plot-freq --save-plots plots
```

`data_analyzer_simple.py` gives a quick summary without any third-party packages.

## Results and testing

The system was verified with **functional tests** (device-ID check, register configuration, FIFO and interrupt handling, Wi-Fi connect and reconnect) and **data-integrity tests** on the recorded files (sample count, timestamp intervals, value ranges).

Sample spacing measured from the timestamps (median interval between samples):

| Configured rate | Median interval | Equivalent rate |
| --- | --- | --- |
| 100 Hz | 9,816 µs | ≈ 102 Hz |
| 1600 Hz | 611 µs | ≈ 1,637 Hz |
| 3200 Hz | 296 µs | ≈ 3,378 Hz |

Within each capture, the sample spacing is close to the configured output data rate of the sensor.

![FFT spectrum of a 1600 Hz recording](docs/images/spectrum_1600hz.png)

### Known limitation and next steps

In longer recordings at 400 Hz and above, the end-to-end throughput levels off at roughly **310–430 samples/s**. The cause is in the transmit loop on core 0: it sends at most one batch of 32 samples per 100 ms cycle (`sleep_ms(100)`), which caps throughput at about 320 samples/s. Planned improvements:

- Drain the ring buffer completely in each cycle and use packets close to the 1,400-byte limit (~116 samples)
- Replace the fixed delay with event-driven sending (lwIP `tcp_sent` callback / available send buffer)
- Read the FIFO in one SPI burst and timestamp samples from the FIFO read time and the data rate
- Add a battery and power measurement for true mobile operation

## Project structure

```
├── CMakeLists.txt          # Pico SDK build, network settings via -D options
├── src/
│   ├── main.c              # Dual-core main loop, init, status output
│   ├── adxl345.c/.h        # SPI driver for the ADXL345
│   ├── ring_buffer.c/.h    # Sample buffer between the two cores
│   ├── network.c/.h        # Wi-Fi, TCP/UDP transmission (lwIP)
│   └── lwipopts.h          # lwIP configuration
├── host_tools/
│   ├── data_logger.py      # TCP/UDP server, writes CSV or binary
│   ├── data_analyzer.py    # Statistics, FFT, peak detection, plots
│   ├── data_analyzer_simple.py
│   ├── thesis_figures.py   # Script used for the thesis figures
│   └── requirements.txt
├── data/sample/            # Small example recordings
└── docs/images/            # Plots used in this README
```

## Tech stack

C (C11) · Raspberry Pi Pico SDK · RP2350 · CMake · lwIP · SPI · Wi-Fi (CYW43439) · Python (NumPy, pandas, Matplotlib, SciPy)

## Author

**Dipesh Kumar Khadka** – B.Eng. Information and Communication Technology, HTW Berlin
[LinkedIn](https://www.linkedin.com/in/dipesh-khadka)

## License

MIT – see [LICENSE](LICENSE).
