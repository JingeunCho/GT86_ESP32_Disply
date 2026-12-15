# Toyota 86 RaceChrono & PC BLE CAN Telemetry Guide

This document describes how to configure and stream real-time vehicle telemetry from the **Toyota 86 (ZN6/ZC6/ZN8) ESP32-S3 Logger** to **RaceChrono (Android & iOS)** and PCs via Bluetooth Low Energy (BLE).

---

## 1. BLE Protocol Specification

The logger implements the official **RaceChrono DIY BLE Protocol** using ESP-IDF NimBLE:

| Attribute | UUID / Value | Description |
| :--- | :--- | :--- |
| **Device Name** | `GT86-CAN-Logger` | GAP Advertising Local Name |
| **Base Service UUID** | `00001ff8-0000-1000-8000-00805f9b34fb` (Short `0x1FF8`) | RaceChrono DIY Service |
| **Main Data Characteristic** | `00000001-0000-1000-8000-00805f9b34fb` (Short `0x0001`) | **READ, NOTIFY** (Binary CAN frame stream) |
| **Filter Characteristic** | `00000002-0000-1000-8000-00805f9b34fb` (Short `0x0002`) | **WRITE** (RaceChrono filter commands) |

### Binary Data Format (Characteristic `0x0001`)
Incoming telemetry is packed into batches of 12-byte binary CAN frames:
* **Bytes 0..3:** 32-bit CAN Identifier (*Little-Endian integer*)
* **Bytes 4..11:** 8-byte CAN Data Payload

```
+------------------------------------+----------------------------------------+
| CAN ID (4 Bytes, Little-Endian)    | CAN Payload (8 Bytes, Data 0 .. Data 7)|
+------------------------------------+----------------------------------------+
|<----------- 4 Bytes -------------->|<-------------- 8 Bytes --------------->|
```

The component automatically detects the negotiated **ATT MTU** (typically 247 or 512 bytes on modern smartphones) and batches up to 16~20 frames per notification, minimizing packet overhead and radio wakeups.

---

## 2. Telemetry Channels & RaceChrono Equations

The table below lists all supported telemetry channels, their CAN IDs, byte layouts, and exact RaceChrono equation syntax:

| Channel Name | CAN ID (Hex) | CAN ID (Dec) | Byte Offset | Length | RaceChrono Equation | Units | Broadcast Rate |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **Engine RPM** | `0x140` | 320 | Byte 2 | 2 (LE) | `bytesToUintLe(raw, 2, 2) & 0x3FFF` | rpm | 50 Hz |
| **Throttle Position** | `0x140` | 320 | Byte 0 | 1 | `bytesToUint(raw, 0, 1) * 100 / 255` | % | 50 Hz |
| **Vehicle Speed** | `0x0D1` | 209 | Byte 0 | 2 (LE) | `bytesToUintLe(raw, 0, 2) * 0.015694` | km/h | 50 Hz |
| **Steering Angle** | `0x0D0` | 208 | Byte 0 | 2 (LE Signed)| `bytesToIntLe(raw, 0, 2) * -0.1` | deg | 100 Hz |
| **Brake Pressure** | `0x0D1` | 209 | Byte 2 | 1 | `bytesToUint(raw, 2, 1) * 1.28` | bar | 50 Hz |
| **Coolant Temp (ECT)** | `0x360` | 864 | Byte 0 | 1 | `bytesToUint(raw, 0, 1) - 40` | °C | 10 Hz |
| **Engine Oil Temp (EOT)** | `0x361` | 865 | Byte 0 | 1 | `bytesToUint(raw, 0, 1) - 40` | °C | 10 Hz |
| **Engine Oil Temp (OEM)** | `0x360` | 864 | Byte 2 | 1 | `bytesToUint(raw, 2, 1) - 40` | °C | 10 Hz |
| **Engine Oil Pressure** | `0x361` | 865 | Byte 2 | 2 (LE) | `bytesToUintLe(raw, 2, 2) * 0.01` | bar | 50 Hz |
| **Oil Pressure (2D0)** | `0x2D0` | 720 | Byte 0 | 2 (LE) | `bytesToUintLe(raw, 0, 2) * 0.01` | bar | 50 Hz |
| **Gear Position** | `0x361` | 865 | Byte 4 | 1 | `bytesToUint(raw, 4, 1)` | - | 50 Hz |
| **Fuel Level** | `0x361` | 865 | Byte 1 | 1 | `bytesToUint(raw, 1, 1)` | % | 2 Hz |
| **Battery Voltage** | `0x361` | 865 | Byte 5 | 2 (LE) | `bytesToUintLe(raw, 5, 2) / 1000.0` | V | 2 Hz |
| **Wheel Speed FL** | `0x0D4` | 212 | Byte 0 | 2 (LE) | `bytesToUintLe(raw, 0, 2) * 0.05747` | km/h | 50 Hz |
| **Wheel Speed FR** | `0x0D4` | 212 | Byte 2 | 2 (LE) | `bytesToUintLe(raw, 2, 2) * 0.05747` | km/h | 50 Hz |
| **Wheel Speed RL** | `0x0D4` | 212 | Byte 4 | 2 (LE) | `bytesToUintLe(raw, 4, 2) * 0.05747` | km/h | 50 Hz |
| **Wheel Speed RR** | `0x0D4` | 212 | Byte 6 | 2 (LE) | `bytesToUintLe(raw, 6, 2) * 0.05747` | km/h | 50 Hz |

---

## 3. Oil Pressure & Gear Synthesis

The factory Toyota 86 ECU does not broadcast oil pressure over CAN because the OEM car only has a basic low-oil-pressure threshold switch.

The ESP32-S3 Logger reads the **0.5V~4.5V linear oil pressure sensor** (or aftermarket CAN gauge) and automatically synthesizes it into **CAN frame `0x361` (bytes 2-3 in 0.01 bar)** and **`0x2D0` (bytes 0-1)**. 

### Gear Calculation Logic:
Manual transmission gear position is calculated automatically from vehicle speed ($v$ km/h) and engine RPM ($N$):
$$\text{Ratio} = \frac{\text{RPM}}{\text{Speed (km/h)}}$$
* **Gear 1:** $\text{Ratio} \ge 105$
* **Gear 2:** $68 \le \text{Ratio} < 105$
* **Gear 3:** $48 \le \text{Ratio} < 68$
* **Gear 4:** $38.5 \le \text{Ratio} < 48$
* **Gear 5:** $31.5 \le \text{Ratio} < 38.5$
* **Gear 6:** $20.0 \le \text{Ratio} < 31.5$
* **Neutral (0):** Speed $< 3.0\text{ km/h}$ or clutch pressed / coasting

---

## 4. RaceChrono Quick Setup Guide

### Method A: One-Click Profile Import (Recommended)
1. Copy `tools/gt86_racechrono_profile.rcp` to your smartphone.
2. In RaceChrono, open **Settings** > **Vehicle profiles**.
3. Select your Toyota 86 / BRZ profile (or create a new one).
4. Tap **Import** and select `gt86_racechrono_profile.rcp`.
5. All channels, equations, and units will be configured automatically!

### Method B: Manual Device Connection
1. Power on the GT86 ESP32-S3 Logger.
2. Open RaceChrono on your phone (Android or iOS).
3. Go to **Settings** > **Add other device** > **RaceChrono DIY** > **Bluetooth LE**.
4. Select `GT86-CAN-Logger` from the list of scanned devices.
5. Set device type to **CAN-Bus**.
6. RaceChrono will connect, exchange MTU, and subscribe to notifications on Characteristic `0x0001`.

---

## 5. PC Telemetry Ingestion (Python Example)

For PC data acquisition and real-time logging, use the `bleak` library in Python:

```python
import asyncio
from bleak import BleakClient, BleakScanner

SERVICE_UUID   = "00001ff8-0000-1000-8000-00805f9b34fb"
DATA_CHAR_UUID = "00000001-0000-1000-8000-00805f9b34fb"

def on_can_batch_received(sender, data: bytearray):
    # Each frame is 12 bytes: 4 bytes CAN ID (LE) + 8 bytes payload
    num_frames = len(data) // 12
    for i in range(num_frames):
        chunk = data[i*12 : (i+1)*12]
        can_id = int.from_bytes(chunk[0:4], byteorder='little')
        payload = chunk[4:12]
        
        if can_id == 0x140:
            rpm = int.from_bytes(payload[2:4], byteorder='little') & 0x3FFF
            throttle = payload[0] / 2.55
            print(f"[0x140] RPM: {rpm:4d} | Throttle: {throttle:5.1f}%")
        elif can_id == 0x361:
            oil_press = int.from_bytes(payload[2:4], byteorder='little') * 0.01
            gear = payload[4]
            print(f"[0x361] Oil Press: {oil_press:4.2f} bar | Gear: {gear}")

async def main():
    print("Scanning for GT86-CAN-Logger...")
    device = await BleakScanner.find_device_by_name("GT86-CAN-Logger")
    if not device:
        print("Device not found!")
        return

    async with BleakClient(device) as client:
        print(f"Connected to {device.name}. Subscribing to telemetry stream...")
        await client.start_notify(DATA_CHAR_UUID, on_can_batch_received)
        print("Streaming active. Press Ctrl+C to stop.")
        while True:
            await asyncio.sleep(1)

if __name__ == "__main__":
    asyncio.run(main())
```

---

## 6. Architecture & Performance Notes
* **Non-Blocking Operation:** The CAN RX task never blocks if the BLE buffer fills; frames are dropped gracefully with metrics logged in `gt86_ble_stats_t`.
* **Zero Overhead when Disconnected:** If no phone or PC is connected, incoming CAN frames bypass the queue immediately without allocating memory.
* **Core Affinity:** The BLE stack and TX streaming task run pinned to **Core 0**, completely isolating them from the **Core 1** 60 FPS LVGL display renderer.
