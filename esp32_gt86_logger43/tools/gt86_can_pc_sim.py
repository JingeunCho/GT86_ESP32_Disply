#!/usr/bin/env python3
"""
Toyota 86 (ZN6/ZC6/ZN8) High-Speed 500kbps CAN Bus Simulator & Test Harness
Generates realistic CAN traffic and verifies ESP32 parsing & 3-stage warning logic.
"""
import sys
import time
import struct
import math

# ============================================================================
# Toyota 86 CAN Protocol IDs
# ============================================================================
CAN_ID_STEERING_YAW = 0x0D0  # 10ms: Steering angle (-0.1 deg/LSB), Yaw rate
CAN_ID_SPEED_BRAKE  = 0x0D1  # 10ms: Vehicle speed (0.015694 km/h/LSB), Brake press
CAN_ID_WHEEL_SPEEDS = 0x0D4  # 10ms: FL, FR, RL, RR speeds (0.05747 km/h/LSB)
CAN_ID_ENGINE_RPM   = 0x140  # 20ms: Accel pedal (1/2.55 %), Engine RPM (14-bit)
CAN_ID_TEMPS        = 0x360  # 100ms: Oil Temp (Byte 2 - 40 C), Water Temp (Byte 3 - 40 C)
CAN_ID_AUX_SENSORS  = 0x361  # 100ms: Oil Press (0.01 bar/LSB), Fuel Level (%), Battery Volt (0.1V)

def pack_0x0d0(steer_deg: float, yaw_rate: float = 0.0) -> bytes:
    raw_steer = int(-steer_deg / 0.1) & 0xFFFF
    raw_yaw = int(yaw_rate * 100.0) & 0xFFFF
    return struct.pack("<hh4s", raw_steer, raw_yaw, b"\x00\x00\x00\x00")

def pack_0x0d1(speed_kmh: float, brake_bar: float = 0.0) -> bytes:
    raw_spd = int(speed_kmh / 0.015694) & 0xFFFF
    raw_brake = int(min(max(brake_bar / 1.28, 0), 255))
    return struct.pack("<HB5s", raw_spd, raw_brake, b"\x00\x00\x00\x00\x00")

def pack_0x0d4(fl: float, fr: float, rl: float, rr: float) -> bytes:
    raw_fl = int(fl / 0.05747) & 0xFFFF
    raw_fr = int(fr / 0.05747) & 0xFFFF
    raw_rl = int(rl / 0.05747) & 0xFFFF
    raw_rr = int(rr / 0.05747) & 0xFFFF
    return struct.pack("<HHHH", raw_fl, raw_fr, raw_rl, raw_rr)

def pack_0x140(rpm: int, throttle_pct: float) -> bytes:
    raw_throttle = int(min(max(throttle_pct * 2.55, 0), 255))
    raw_rpm = (rpm & 0x3FFF)
    return struct.pack("<BBH4s", raw_throttle, 0x00, raw_rpm, b"\x00\x00\x00\x00")

def pack_0x360(oil_temp_c: float, water_temp_c: float) -> bytes:
    raw_oil = int(min(max(oil_temp_c + 40.0, 0), 255))
    raw_water = int(min(max(water_temp_c + 40.0, 0), 255))
    return bytes([0x00, 0x00, raw_oil, raw_water, 0x00, 0x00, 0x00, 0x00])

def pack_0x361(oil_press_bar: float, fuel_pct: int, volt: float) -> bytes:
    raw_press = int(min(max(oil_press_bar * 100.0, 0), 65535)) & 0xFFFF
    raw_fuel = int(min(max(fuel_pct, 0), 100))
    raw_volt = int(min(max(volt * 10.0, 0), 255))
    return struct.pack("<HBB4s", raw_press, raw_fuel, raw_volt, b"\x00\x00\x00\x00")

def pack_0x630(headlights_on: bool) -> bytes:
    return bytes([0x03 if headlights_on else 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00])

def warn_badge(val, caution, danger, low_warn=False):
    if not low_warn:
        if val >= danger: return "\033[91m🔴 DANGER\033[0m"
        if val >= caution: return "\033[93m🟡 CAUTION\033[0m"
        return "\033[97m⚪ NORMAL\033[0m"
    else:
        if val <= danger: return "\033[91m🔴 DANGER\033[0m"
        if val <= caution: return "\033[93m🟡 CAUTION\033[0m"
        return "\033[97m⚪ NORMAL\033[0m"

SCENARIOS = [
    {
        "name": "1. NORMAL CRUISE (시내 정속 주행)",
        "water": 92.0, "oil_t": 105.0, "oil_p": 5.20,
        "speed": 60.0, "rpm": 2200, "trip": 142.8, "avg": 11.4, "inst": 13.8,
        "fuel": 74, "volt": 14.2, "lights": False
    },
    {
        "name": "2. HIGHWAY WARMUP (고속도로 정속 주행)",
        "water": 99.0, "oil_t": 116.0, "oil_p": 4.60,
        "speed": 110.0, "rpm": 3200, "trip": 185.6, "avg": 12.1, "inst": 14.5,
        "fuel": 48, "volt": 14.1, "lights": False
    },
    {
        "name": "3. CIRCUIT TRACK ATTACK (서킷 고부하 & 오버히트 & 저유압 경고)",
        "water": 108.0, "oil_t": 124.0, "oil_p": 1.10,
        "speed": 172.0, "rpm": 6800, "trip": 220.4, "avg": 6.8, "inst": 4.2,
        "fuel": 28, "volt": 13.8, "lights": False
    },
    {
        "name": "4. LOW FUEL & VOLT ALERT (저연료 & 발전기 경고 & 야간 주행)",
        "water": 90.0, "oil_t": 98.0, "oil_p": 4.20,
        "speed": 45.0, "rpm": 1800, "trip": 275.1, "avg": 10.5, "inst": 12.0,
        "fuel": 8, "volt": 11.8, "lights": True
    }
]

def run_simulation():
    print("=" * 80)
    print(" TOYOTA 86 (ZN6/ZC6/ZN8) ESP32-S3 / ESP32-P4 CAN Bus Telemetry Simulator")
    print("=" * 80)
    for sc in SCENARIOS:
        print(f"\n▶ Scenario: {sc['name']}")
        p360 = pack_0x360(sc['oil_t'], sc['water'])
        p361 = pack_0x361(sc['oil_p'], sc['fuel'], sc['volt'])
        p0d1 = pack_0x0d1(sc['speed'])
        p140 = pack_0x140(sc['rpm'], 25.0)
        p630 = pack_0x630(sc['lights'])

        print(f"  [CAN TX] ID 0x360 : {p360.hex(' ').upper()}")
        print(f"  [CAN TX] ID 0x361 : {p361.hex(' ').upper()}")
        print(f"  [CAN TX] ID 0x0D1 : {p0d1.hex(' ').upper()}")
        print(f"  [CAN TX] ID 0x140 : {p140.hex(' ').upper()}")
        print(f"  [CAN TX] ID 0x630 : {p630.hex(' ').upper()} (Headlights: {'ON [NIGHT]' if sc['lights'] else 'OFF [DAY]'})")

        print("  ┌── 4.3\" LCD Gauge Dashboard Status ──────────────────────────────")
        print(f"  │ [LEFT]  WATER TEMP : {sc['water']:5.1f} °C  {warn_badge(sc['water'], 98, 105)}")
        print(f"  │ [LEFT]  OIL TEMP   : {sc['oil_t']:5.1f} °C  {warn_badge(sc['oil_t'], 115, 122)}")
        print(f"  │ [LEFT]  OIL PRESS  : {sc['oil_p']:5.2f} bar {warn_badge(sc['oil_p'], 1.8, 1.2, True)}")
        print(f"  │ [RIGHT] TRIP DIST  : {sc['trip']:5.1f} km")
        print(f"  │ [RIGHT] AVG FUEL   : {sc['avg']:5.1f} km/L")
        print(f"  │ [RIGHT] INST FUEL  : {sc['inst']:5.1f} km/L")
        print(f"  │ [RIGHT] FUEL TANK  : {sc['fuel']:3d} %    {warn_badge(sc['fuel'], 20, 10, True)}")
        print(f"  │ [RIGHT] BATTERY    : {sc['volt']:5.1f} V")
        mode_str = "🌙 NIGHT MODE (35% Backlight)" if sc['lights'] else "☀️ DAY MODE (85% Backlight)"
        print(f"  │ [SETTING] LIGHTING : {mode_str}")
        print("  └─────────────────────────────────────────────────────────────────")

if __name__ == "__main__":
    run_simulation()
