# ESP32 Bluetooth Reliability Test Workspace

This project is organized as a small lab for communication reliability experiments.

## Folder setup

- `experiment-code/`  
  Holds older and side experiments (Wi-Fi tests, earlier sketches, scratch tests).

- `echo/`  
  Holds echo-role sketches.  
  Includes both Bluetooth and HC-12 versions.

- `talk/`  
  Holds talk-role sketches.  
  Includes both Bluetooth and HC-12 versions.

Current role files:
- `talk/main-bt-client.cpp` and `echo/main-bt-echo.cpp` for Bluetooth tests.
- `talk/main-433-client.cpp` and `echo/main-433-echo.cpp` for HC-12 433 MHz tests.

HC-12 notes:
- HC-12 versions use `SoftwareSerial` via `EspSoftwareSerial`.
- RX pin, TX pin, and baud are in one config block near the top of each HC-12 file.
- HC-12 code is written with a small transport abstraction so transport can be swapped later with minimal app logic changes.

- `src/`  
  Build/upload staging area used by PlatformIO.  
  Copy the sketch you want to run into this folder before build/upload.

## Test flow

1. Put the selected echo sketch on one ESP32 board (echo role).
2. Put the matching talk sketch on another ESP32 board (talk role).
3. Run the client and read summary output in serial monitor.
4. Change distance and environment, then compare stats.

## Current serial output from `main-bt-client.cpp`

At startup, the client typically prints:
- `BT client ready`
- `Tests per burst: 100` (or your configured value)
- `Connecting to ESP32_ECHO`
- `Connected` (after successful connection)

During operation, it prints one summary line per burst (not one line per message):

`burst n=100 sent=100 ok=100 timeout=0 mismatch=0 reconnects=1 elapsed_ms=3600 rtt_ms(min/avg/max)=20/36/60`

Field meanings:
- `n`: configured number of test requests in the burst.
- `sent`: how many requests were actually sent in that burst.
- `ok`: replies received that exactly matched the sent payload.
- `timeout`: requests with no reply before timeout.
- `mismatch`: reply was received but content did not match payload.
- `reconnects`: total successful reconnects since boot.
- `elapsed_ms`: total wall-clock time to run that burst.
- `rtt_ms(min/avg/max)`: round-trip latency stats for successful (`ok`) replies.

Quick interpretation:
- Higher `ok` and lower `timeout`/`mismatch` means better reliability.
- Lower `avg`/`max` means lower latency and less jitter.
- `max` is often the first number to increase as link quality gets worse.

## What to expect from Bluetooth behavior

Bluetooth latency is not fixed; it varies over time.

Typical pattern:
- At short range (for example around 1 meter), average and max round-trip times are usually lower and more stable.
- At longer range (for example around 5 meters), average and max round-trip times usually increase and jitter gets wider.

Why this happens:
- Weaker signal at longer distance.
- More packet retries when signal quality drops.
- Interference from nearby radios (Wi-Fi/Bluetooth devices).
- Normal scheduler and buffering effects inside ESP32 + Bluetooth stack.

Use `avg` and `max` (plus timeout count) as the main reliability indicators. `min` can look good even when the link is unstable.
