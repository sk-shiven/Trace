# Trace — Architecture & Design Guide

> Companion technical architecture document to [PRD.md](PRD.md). For byte-level specs see [BINARY_FORMAT.md](BINARY_FORMAT.md), [BLE_PROTOCOL.md](BLE_PROTOCOL.md), and [HARDWARE_BOM.md](HARDWARE_BOM.md).

---

## 1. Hardware Overview & Controls

* **MCU + BLE:** `nRF52840` (primary target for ultra-low deep-sleep battery life) or `ESP32-C3` (Arduino/ESP-IDF prototyping target).
* **GPS Module:** `u-blox NEO-M8N` or `Quectel L86` (with ceramic patch antenna).
* **Feedback:** One coin vibration motor (haptic confirmation) + one dual-color LED (status/lock indicator).
* **Power & Storage:** `~300–500 mAh` LiPo battery with USB-C charging, onboard flash memory (4 MB holds ~97 hours of 1 Hz runs), and an optional backup coin cell to retain satellite ephemeris data.
* **Three Physical Buttons:**
  1. **Power / Wake:** Long-press to power on/off; short-press to wake and flash battery status on the LED.
  2. **Start / Stop:** Starts or ends a recording session with distinct haptic patterns (`2 short buzzes` on start, `1 long buzz` on stop).
  3. **Sync:** Wakes the BLE radio for `~60 seconds` to connect with the companion app, push fresh A-GPS/RTC time data before a run, or offload stored run logs after a run.

---

## 2. Firmware State Machine

1. **Deep Sleep:** MCU, GPS, and BLE are off. Only the Power button interrupt is armed.
2. **Standby / Acquiring Fix:** GPS powers on while BLE remains off. LED pulses slowly until a valid 3D satellite fix is achieved, then turns solid (with a brief ready buzz).
3. **Recording:** Logs one point every `1–2 seconds` to flash memory (flushed in 12-point / 12-second batches). Start/Stop ends the session, writes an `8-byte` EOF marker + CRC-32, and returns to Standby (or Deep Sleep after an idle timeout).
4. **BLE Sync:** Triggered solely by the Sync button. Advertises the Trace GATT service, streams pending run files in chunks, deletes verified logs **only** after the companion sends an `ACK` with matching CRC-32, and shuts BLE down automatically on timeout or completion.

```mermaid
stateDiagram-v2
    [*] --> DeepSleep
    DeepSleep --> StandbyAcquiring: Power long-press (wake)
    StandbyAcquiring --> DeepSleep: Power long-press OR 5m idle timeout
    StandbyAcquiring --> Recording: Start/Stop press (with 3D fix)
    Recording --> StandbyAcquiring: Start/Stop press (writes EOF + CRC-32)
    StandbyAcquiring --> BleSync: Sync press (BLE radio on 60s)
    BleSync --> StandbyAcquiring: Sync complete OR 60s timeout
    BleSync --> DeepSleep: Power long-press
```

---

## 3. Architectural Reasoning Guide

| Decision | Chosen Approach | Alternative Considered | Why This Wins Here |
| :--- | :--- | :--- | :--- |
| **Form Factor** | Screenless pocket puck | Wristband | Keeping electronics in a pocket avoids rapid arm-swing shadowing and lets you pack a slightly larger antenna and battery without worrying about wrist comfort or waterproofing around a strap. |
| **Connectivity** | Offline flash logging + on-demand BLE | Live Bluetooth streaming to phone | You don't carry your phone on the run, and turning BLE off during runs avoids constant radio drain and reconnection bugs. |
| **Controls** | 3 dedicated buttons | 1–2 overloaded buttons | Eliminates accidental stop/reset presses from multi-tap confusion when running blind without a screen. |
| **Compute Split** | "Dumb" logger, smart phone app | On-device Kalman filtering & pace math | Offloading smoothing and map geometry to the phone keeps firmware tiny, makes tuning filter thresholds instant (no reflashing hardware), and preserves raw GPS logs so you can re-process old runs if you improve the algorithm later. |
| **Data Format** | Packed 12-byte binary structs | CSV / JSON on device | Smaller flash footprint (`~42 KiB/hr` at 1 Hz) and faster BLE dumps with no string parsing overhead on the microcontroller. |
| **LLM Input** | Structured rolling run metrics | Raw GPS coordinate logs | LLMs are unreliable at arithmetic over raw lat/lon arrays and waste tokens on geometry. Deterministic code computes exact splits; the model handles pattern recognition and coaching phrasing. |

### Key Failure Modes & Mitigations
* **Slow cold-start GPS lock:** Push fresh A-GPS ephemeris data over BLE during a quick pre-run Sync, or include a small backup coin cell to retain satellite almanac data.
* **Dropped BLE connection mid-sync:** Never delete a run file on the device until the companion verifies CRC-32 and sends an explicit `CMD_ACK_SESSION` (`0x03`) command.
* **Battery dying mid-run:** Flush logged points to flash in small periodic batches (every 10–15 seconds) rather than holding the entire run in RAM, so a sudden shutoff loses at most a few seconds of data.

---

## 4. Analogy: Mirroring Strava's Pipeline in the Companion App

Imagine you asked a friend with a slightly shaky hand to trace your exact route across a city map with a marker while riding a bumpy bus.

By the time you get back, the drawing is mostly right, but it has three annoying messes:
1. A couple of wild spikes where the bus hit a pothole and the marker accidentally darted across three blocks.
2. A scribbled ink blot at every traffic light where the hand kept wiggling in place.
3. A slightly jittery, jagged line along straight roads.

Here is how Trace's Strava-style cleanup pipeline (`companion/trace_pipeline/cleanup.py`) fixes that sketch step by step:

* **Step 1 — Outlier Rejection ("Erase the pothole spikes"):** Any jump between two consecutive points that implies an impossible speed (faster than a sprint, `> 9.5 m/s`) is thrown out immediately.
* **Step 2 — Stationary Drift Dead-Zone ("Clean up the traffic-light blots"):** When movement over a 5-second window stays below a slow walking pace (`< 0.5 m/s`), the app assumes you stopped moving and pins the micro-wiggling to an anchor so it doesn't pad your mileage or tank your pace.
* **Step 3 — 2D Kalman Filter ("Smooth the shaky hand"):** Instead of trusting every individual dot blindly, the app blends each new point in local ENU meters with your recent direction and speed (`[x, y, vx, vy]`). You get steady, trustworthy total distance and per-km splits.
* **Step 4 — Ramer–Douglas–Peucker Simplification ("Trace with a clean ruler"):** Once the real distance and splits are already computed from the smoothed track, the app drops redundant middle points along nearly straight segments (`~3–5 m` tolerance) so the final Google Maps encoded polyline looks crisp and clean.

---

## 5. GPS UART Input (`firmware/core/nmea.c`)

The GPS module talks to the MCU over a plain UART: NMEA 0183 text sentences for fixes, speed and time, plus occasional u-blox binary (UBX) frames for configuration, A-GPS acknowledgements and, on modules that support it, `NAV-PVT`. `firmware/core/nmea.c` is the portable, host-tested half of that link: it turns a byte stream into a `TraceGpsFix` and never touches a vendor SDK header.

**Why a streaming parser and not a line reader.** A UART hands the firmware whatever bytes have arrived, so a sentence can be split across reads or arrive with a binary frame in the middle of it. `trace_nmea_feed()` takes any chunk size, resynchronises on the next `$`, drops oversize lines whole instead of half-parsing them, and frames UBX messages (`B5 62`, class, id, length, Fletcher-16 checksum) so a binary frame cannot corrupt the sentence that follows it.

**What it tracks.** `TraceGpsFix` carries the fields the puck actually needs, and each sentence updates the part it owns:

| Sentence | Fields used |
| :--- | :--- |
| `GGA` | fix quality, satellites used, HDOP, MSL altitude, lat/lon |
| `RMC` | lat/lon, speed over ground, course over ground, UTC date + time |
| `GSA` | 2D/3D fix selection (`fix_3d`) |

Talker IDs are ignored (`GPGGA`, `GNGGA`, `GLGGA`, `GAGGA` and `BDGGA` all parse), every sentence is checksum-verified before it is trusted, and the RMC date/time is converted to Unix seconds with a proleptic-Gregorian day count, so no `time.h` or locale dependency enters the firmware core.

**Wiring it to the state machine.** A target's UART ISR or DMA callback feeds received bytes straight into `trace_nmea_feed()`. The `on_sentence` callback is where the target maps state to events:

* `TRACE_EVT_GPS_FIX_3D` / `TRACE_EVT_GPS_FIX_LOST` from `fix.has_position && fix.fix_3d`, so the LED pulse stops on a real 3D fix rather than on the first sentence.
* `TRACE_EVT_GPS_SAMPLE` with `trace_gps_fix_to_point()`, which refuses to build a `GpsPoint` until both a position and a timestamp exist, so a half-initialised RTC cannot stamp samples with `0`.
* `CMD_PUSH_AGPS` payloads are forwarded to the module UART unchanged through `TraceHal::gps_feed_agps`.

**Not in this module.** UBX `NAV-PVT` decoding is left to the target: `on_ubx` hands over the validated class, id and payload, which is enough for a target to enable `NAV-PVT` on a module that reports it and to read fix type, satellite count and 1e-7-degree coordinates without re-deriving framing. Host tests for every sentence type, checksum failure, UBX framing, and byte-at-a-time feeding live in `firmware/tests/test_nmea.c` and run under `make -C firmware test`.
