#!/usr/bin/env python3
"""
GT86 (ZN6) PC -> USB (COM7) CAN Simulator
Sends realistic Toyota 86 CAN frames over USB-Serial/JTAG to the ESP32-S3 logger.

Usage:
    python tools/pc_can_sim.py --port COM7
"""

import argparse
import math
import struct
import time
import serial


def send_can(ser: serial.Serial, can_id: int, data: bytes) -> None:
    line = f"CAN {can_id:03X} {data.hex().upper()}\n"
    ser.write(line.encode("ascii"))


def clamp(v: float, lo: float, hi: float) -> float:
    return max(lo, min(hi, v))


def main() -> None:
    ap = argparse.ArgumentParser(description="GT86 ZN6 PC -> USB CAN Simulator + Serial Thermal/Log Monitor")
    ap.add_argument("--port", default="COM7", help="Serial port (default: COM7)")
    ap.add_argument("--baud", type=int, default=115200, help="Baud rate (default: 115200)")
    ap.add_argument("--duration", type=float, default=0.0, help="Run duration in seconds (0 = infinite)")
    ap.add_argument("--log-file", default="", help="Optional path to save ESP32 serial output")
    args = ap.parse_args()

    print(f"Connecting to {args.port} @ {args.baud} ...")
    ser = serial.Serial(args.port, args.baud, timeout=0.02)
    print("Connected! Streaming GT86 ZN6 4-Phase Demo (Cold -> Cruise -> WOT/CAT -> DFCO).")
    if args.duration > 0:
        print(f"Soak duration: {args.duration:.0f}s")

    log_fp = open(args.log_file, "w", encoding="utf-8", errors="replace") if args.log_file else None
    rx_buf = bytearray()
    mcu_temps: list[tuple[float, float]] = []
    err_lines: list[str] = []

    t0 = time.monotonic()
    tick = 0
    last_phase_idx = -1
    try:
        while True:
            t = time.monotonic() - t0
            if args.duration > 0 and t >= args.duration:
                break

            # 40-second 4-phase comprehensive verification cycle:
            # 0..10s : Cold oil (45C) + RPM 850..3800 (tests amber 3000 RPM cold zone)
            # 10..20s: Cruise Control (100 km/h, pedal=0%, MAF=16.5 g/s, R.AFR=14.7 -> tests non-99.9 inst fuel)
            # 20..30s: WOT Pull (100->165 km/h, 3500->7300 RPM, CAT 830->925C caution/danger)
            # 30..40s: Real DFCO Braking (pedal=0%, R.AFR=24.5, C.AFR=14.7 -> tests 99.9 km/L DFCO)
            cyc = t % 40.0
            if cyc < 10.0:
                phase_idx = 0
                p = cyc / 10.0
                speed_kmh = 15.0 + 45.0 * math.sin(p * math.pi)
                rpm = int(clamp(900.0 + 2900.0 * math.sin(p * math.pi), 850, 3800))
                throttle_pct = clamp(15.0 + 25.0 * math.sin(p * math.pi), 0.0, 100.0)
                brake_bar = 0.0
                oil_temp_c = 55.0 + 23.0 * p  # Sweeps 55C -> 78C to demo progressive 60->75C warm-up yellow band!
                water_temp_c = 52.0 + 10.0 * p
                cat_temp_c = 420.0 + 160.0 * p
                maf_gps = 3.2 + (rpm / 7000.0) * 18.0
                c_afr = 14.7
                r_afr = 14.7
                trc_mode = 0
            elif cyc < 20.0:
                phase_idx = 1
                p = (cyc - 10.0) / 10.0
                speed_kmh = 100.0 + 1.5 * math.sin(p * 2.0 * math.pi)
                rpm = int(2650 + 40 * math.sin(p * 2.0 * math.pi))
                throttle_pct = 0.0  # Cruise control: driver foot OFF pedal!
                brake_bar = 0.0
                oil_temp_c = 92.0 + 2.0 * p
                water_temp_c = 88.0 + 1.0 * p
                cat_temp_c = 660.0 + 40.0 * math.sin(p * math.pi)
                maf_gps = 16.5 + 1.0 * math.sin(p * 2.0 * math.pi)
                c_afr = 14.7
                r_afr = 14.7
                trc_mode = 0
            elif cyc < 30.0:
                phase_idx = 2
                p = (cyc - 20.0) / 10.0
                speed_kmh = 100.0 + 65.0 * p
                rpm = int(clamp(3500.0 + 3800.0 * p, 3500, 7300))
                throttle_pct = 95.0
                brake_bar = 0.0
                oil_temp_c = 106.0 + 8.0 * p
                water_temp_c = 94.0 + 5.0 * p
                cat_temp_c = 815.0 + 110.0 * p  # Crosses 800C caution & 900C danger
                maf_gps = 45.0 + 115.0 * p
                c_afr = 12.6
                r_afr = 12.6
                trc_mode = 2  # TRACK
            else:
                phase_idx = 3
                p = (cyc - 30.0) / 10.0
                speed_kmh = max(20.0, 165.0 - 145.0 * p)
                rpm = int(clamp(4800.0 - 3200.0 * p, 1600, 4800))
                throttle_pct = 0.0
                brake_bar = clamp(50.0 * math.sin(p * math.pi), 0.0, 80.0)
                oil_temp_c = 108.0 - 10.0 * p
                water_temp_c = 96.0 - 6.0 * p
                cat_temp_c = 880.0 - 280.0 * p
                maf_gps = 5.5 - 2.0 * p
                c_afr = 14.7
                r_afr = 24.5  # Real DFCO wideband O2 lean spike
                trc_mode = 0

            if phase_idx != last_phase_idx:
                names = ["COLD_START (45C oil, amber 3k RPM)", "CRUISE_CTRL (pedal=0%, MAF=16.5, AFR=14.7)",
                         "WOT_ATTACK (CAT 815->925C)", "REAL_DFCO (pedal=0%, R.AFR=24.5 -> 99.9)"]
                print(f"[{t:6.1f}s] Phase -> {names[phase_idx]}")
                last_phase_idx = phase_idx

            steer_deg = 85.0 * math.sin(t * 0.7) if phase_idx in (0, 2) else 4.0 * math.sin(t * 0.4)
            lat_g = (0.75 * math.sin(t * 0.7)) if phase_idx == 2 else (0.15 * math.sin(t * 0.7))
            lon_g = 0.55 if phase_idx == 2 else (-0.65 if phase_idx == 3 else 0.05)

            # 0x0D0: Steering (+0.1 deg), Yaw (+0.1 deg/s), Lat G (0.2 m/s^2), Lon G (-0.1 m/s^2)
            steer_raw = int(round(steer_deg / 0.1))
            yaw_raw = int(round((steer_deg * 0.25) / 0.1))
            lat_raw = int(clamp(round(lat_g * 9.80665 / 0.2), -127, 127))
            lon_raw = int(clamp(round(lon_g * 9.80665 / -0.1), -127, 127))
            d0d0 = struct.pack("<hhBBbb", steer_raw, yaw_raw, tick & 0x0F, 0, lat_raw, lon_raw)
            send_can(ser, 0x0D0, d0d0)

            # 0x0D1: Speed (0.05625 km/h), Brake (1.28 bar), Mode flags
            spd_raw = int(clamp(round(speed_kmh / 0.05625), 0, 65535))
            brk_raw = int(clamp(round(brake_bar / 1.28), 0, 255))
            d0d1 = struct.pack("<HBBBBBB", spd_raw, brk_raw, 0, 0, trc_mode & 0x07, tick & 0x0F, 0)
            send_can(ser, 0x0D1, d0d1)

            # 0x0D3: VSC/TRC mode (B0: 0x08=TRACK, 0x20=TRC_OFF) + Handbrake (B2: 0x20=PKB ON)
            b0_0d3 = 0x08 if trc_mode == 2 else (0x20 if trc_mode == 1 else 0x00)
            b2_0d3 = 0x20 if (phase_idx == 0 and cyc < 4.0) else 0x00
            send_can(ser, 0x0D3, bytes([b0_0d3, 0x00, b2_0d3, 0x00, 0x00, 0x00, 0x00]))

            # 0x0D4: 4-Wheel speeds (0.05747 km/h) with slight rear slip on WOT
            w_front = int(clamp(round(speed_kmh / 0.05747), 0, 65535))
            w_rear = int(clamp(round((speed_kmh * (1.035 if throttle_pct > 50 else 1.0)) / 0.05747), 0, 65535))
            d0d4 = struct.pack("<HHHH", w_front, w_front, w_rear, w_rear)
            send_can(ser, 0x0D4, d0d4)

            # 0x140: Throttle (raw/2.55) & RPM (14-bit LE)
            thr_raw = int(clamp(round(throttle_pct * 2.55), 0, 255))
            d140 = struct.pack("<BBHBBBB", thr_raw, thr_raw, rpm & 0x3FFF, 0, 0, 0x01, 0)
            send_can(ser, 0x140, d140)

            if tick % 5 == 0:
                # 0x360: Oil Temp & Water Temp (raw - 40 C)
                oil_t = int(clamp(round(oil_temp_c + 40.0), 0, 255))
                wat_t = int(clamp(round(water_temp_c + 40.0), 0, 255))
                send_can(ser, 0x360, bytes([0x01, max(0, wat_t - 5), oil_t, wat_t, 0, 0, 0, 0]))

                # Combination Meter 0x7C8: Mode 21 PID 29 Fuel Level (A = 0..100%)
                send_can(ser, 0x7C8, bytes([0x03, 0x61, 0x29, 68, 0x55, 0x55, 0x55, 0x55]))

                # OBD-II 0x7E8: IAT (0x0F), Ambient (0x46), CAT (0x3C), Fuel (0x2F), Volt (0x42), MAF (0x10), C.AFR (0x44), R.AFR (0x24)
                send_can(ser, 0x7E8, bytes([0x03, 0x41, 0x0F, 32 + 40, 0x55, 0x55, 0x55, 0x55]))
                send_can(ser, 0x7E8, bytes([0x03, 0x41, 0x46, 20 + 40, 0x55, 0x55, 0x55, 0x55]))
                cat_raw = int(clamp(round((cat_temp_c + 40.0) * 10.0), 0, 65535))
                send_can(ser, 0x7E8, bytes([0x04, 0x41, 0x3C, (cat_raw >> 8) & 0xFF, cat_raw & 0xFF, 0x55, 0x55, 0x55]))
                fuel_raw = int(round(68.0 * 255.0 / 100.0))
                send_can(ser, 0x7E8, bytes([0x03, 0x41, 0x2F, fuel_raw, 0x55, 0x55, 0x55, 0x55]))
                mv = 14200
                send_can(ser, 0x7E8, bytes([0x04, 0x41, 0x42, (mv >> 8) & 0xFF, mv & 0xFF, 0x55, 0x55, 0x55]))
                maf_x100 = int(clamp(round(maf_gps * 100.0), 100, 30000))
                send_can(ser, 0x7E8, bytes([0x04, 0x41, 0x10, (maf_x100 >> 8) & 0xFF, maf_x100 & 0xFF, 0x55, 0x55, 0x55]))
                clam_raw = int(clamp(round((c_afr / 14.7) * 65536.0 / 2.0), 0, 65535))
                rlam_raw = int(clamp(round((r_afr / 14.7) * 65536.0 / 2.0), 0, 65535))
                send_can(ser, 0x7E8, bytes([0x04, 0x41, 0x44, (clam_raw >> 8) & 0xFF, clam_raw & 0xFF, 0x55, 0x55, 0x55]))
                send_can(ser, 0x7E8, bytes([0x04, 0x41, 0x24, (rlam_raw >> 8) & 0xFF, rlam_raw & 0xFF, 0x55, 0x55, 0x55]))

            # Drain ESP32 serial logs & record MCU_TEMP / errors
            waiting = ser.in_waiting
            if waiting > 0:
                rx_buf.extend(ser.read(waiting))
                while b"\n" in rx_buf:
                    idx = rx_buf.index(b"\n")
                    raw_line = bytes(rx_buf[:idx]).decode("utf-8", errors="replace").strip()
                    del rx_buf[:idx + 1]
                    if not raw_line:
                        continue
                    if log_fp:
                        log_fp.write(f"[{t:7.1f}s] {raw_line}\n")
                        log_fp.flush()
                    if "MCU" in raw_line and ("temp" in raw_line.lower() or "C" in raw_line):
                        print(f"[{t:6.1f}s] {raw_line}")
                        import re
                        m = re.search(r"([0-9]+(?:\.[0-9]+)?)\s*C", raw_line)
                        if m:
                            mcu_temps.append((t, float(m.group(1))))
                    elif any(k in raw_line for k in ("E (", "Guru Meditation", "abort()", "assert failed", "rst:0x", "Backtrace")):
                        print(f"[{t:6.1f}s] [ALERT] {raw_line}")
                        err_lines.append(f"[{t:6.1f}s] {raw_line}")

            tick += 1
            time.sleep(0.05)  # 20 Hz stream
    except KeyboardInterrupt:
        print("\nStopped by user.")
    finally:
        ser.close()
        if log_fp:
            log_fp.close()
        if mcu_temps:
            vals = [v for _, v in mcu_temps]
            print(f"\n=== Thermal Summary ({len(vals)} samples) ===")
            print(f"Start: {vals[0]:.1f}C | Min: {min(vals):.1f}C | Max: {max(vals):.1f}C | End: {vals[-1]:.1f}C")
        print(f"Error/Alert lines: {len(err_lines)}")


if __name__ == "__main__":
    main()
