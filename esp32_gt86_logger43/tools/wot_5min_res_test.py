import os
import re
import sys
import time
import json
import pathlib
import serial

PORT = sys.argv[1] if len(sys.argv) > 1 else ("COM7" if os.name == "nt" else "/dev/ttyACM0")
BAUD = 115200
TOTAL_SEC = float(sys.argv[2]) if len(sys.argv) > 2 else 300.0

RES_RE = re.compile(
    r"RES_MON:\s+dram_free=(\d+)\s+dram_min=(\d+)\s+psram_free=(\d+)\s+mcu=([0-9.]+)C\s+wot_st=(\d+)\s+wifi=(\d+)"
)
SAVE_RE = re.compile(r"Saved WOT CSV:\s+(\S+)\s+\((\d+)\s+samples\)")
ERR_RE = re.compile(r"(Guru Meditation|assert failed|LoadProhibited|StoreProhibited|InstrFetchProhibited|Cache disabled|ESP_ERR_NO_MEM|stack overflow|WDT|rst:0x| E \(\d+\))")


def enc_140(rpm: int, tps_pct: float) -> str:
    # GT86 0x140: byte0=tps*2.55, byte2..3=rpm (14-bit LE)
    tps_b = max(0, min(255, int(round(tps_pct * 2.55))))
    rpm_v = max(0, min(16383, int(rpm)))
    b2 = rpm_v & 0xFF
    b3 = (rpm_v >> 8) & 0x3F
    return f"CAN 140 {tps_b:02X}00{b2:02X}{b3:02X}00000000\n"


def enc_0d1(speed_kmh: float) -> str:
    # GT86 0x0D1: bytes 0..1 LE = speed / 0.05625
    raw = max(0, min(65535, int(round(speed_kmh / 0.05625))))
    b0 = raw & 0xFF
    b1 = (raw >> 8) & 0xFF
    return f"CAN 0D1 {b0:02X}{b1:02X}000000000000\n"


def enc_360(oil_c: float, water_c: float) -> str:
    # GT86 0x360: byte2 = oil+40, byte3 = water+40
    ob = max(0, min(255, int(round(oil_c + 40.0))))
    wb = max(0, min(255, int(round(water_c + 40.0))))
    return f"CAN 360 0000{ob:02X}{wb:02X}00000000\n"


def enc_7e8_maf(maf_gps: float) -> str:
    # OBD-II PID 0x10: (A*256 + B) / 100
    raw = max(0, min(65535, int(round(maf_gps * 100.0))))
    a = (raw >> 8) & 0xFF
    b = raw & 0xFF
    return f"CAN 7E8 044110{a:02X}{b:02X}000000\n"


def enc_7e8_iat(iat_c: float) -> str:
    a = max(0, min(255, int(round(iat_c + 40.0))))
    return f"CAN 7E8 03410F{a:02X}00000000\n"


def enc_7e8_afr(r_afr: float) -> str:
    # PID 0x34: lambda = (A*256+B)/32768, AFR = lambda * 14.7
    lam = r_afr / 14.7
    raw = max(0, min(65535, int(round(lam * 32768.0))))
    a = (raw >> 8) & 0xFF
    b = raw & 0xFF
    return f"CAN 7E8 064134{a:02X}{b:02X}800000\n"


def enc_7e8_cafr(c_afr: float) -> str:
    lam = c_afr / 14.7
    raw = max(0, min(65535, int(round(lam * 32768.0))))
    a = (raw >> 8) & 0xFF
    b = raw & 0xFF
    return f"CAN 7E8 044144{a:02X}{b:02X}000000\n"


def main():
    ser = serial.Serial(PORT, BAUD, timeout=0.02)
    time.sleep(0.3)
    ser.reset_input_buffer()

    t_start = time.monotonic()
    res_samples = []
    saved_files = []
    errors = []
    wifi_events = []
    wot_stats = []
    buf = ""

    def drain_serial(phase_name: str):
        nonlocal buf
        n = ser.in_waiting
        if n <= 0:
            data = ser.read(1)
        else:
            data = ser.read(n)
        if not data:
            return
        buf += data.decode("utf-8", errors="replace")
        while "\n" in buf:
            line, buf = buf.split("\n", 1)
            line = line.strip()
            if not line:
                continue
            elapsed = round(time.monotonic() - t_start, 1)
            m = RES_RE.search(line)
            if m:
                sample = {
                    "t_s": elapsed,
                    "phase": phase_name,
                    "dram_free": int(m.group(1)),
                    "dram_min": int(m.group(2)),
                    "psram_free": int(m.group(3)),
                    "mcu_c": float(m.group(4)),
                    "wot_st": int(m.group(5)),
                    "wifi": int(m.group(6)),
                }
                res_samples.append(sample)
                print(
                    f"[{elapsed:5.1f}s | {phase_name:14s}] "
                    f"DRAM={sample['dram_free']:6d}B (min={sample['dram_min']:6d}B) "
                    f"PSRAM={sample['psram_free']:7d}B MCU={sample['mcu_c']:4.1f}C "
                    f"wot={sample['wot_st']} wifi={sample['wifi']}",
                    flush=True,
                )
            ms = SAVE_RE.search(line)
            if ms:
                saved_files.append({"t_s": elapsed, "path": ms.group(1), "samples": int(ms.group(2))})
                print(f"[{elapsed:5.1f}s] >>> CSV SAVED: {ms.group(1)} ({ms.group(2)} rows)", flush=True)
            if "WOT st=" in line:
                wot_stats.append({"t_s": elapsed, "line": line})
                print(f"[{elapsed:5.1f}s] {line}", flush=True)
            if "Wi-Fi Web UI" in line or "Wi-Fi" in line and ("started" in line or "stopped" in line or "reclaimed" in line):
                wifi_events.append({"t_s": elapsed, "line": line})
                print(f"[{elapsed:5.1f}s] {line}", flush=True)
            if ERR_RE.search(line):
                # Ignore benign normal boot messages if any
                if "rst:0x" in line and elapsed < 5.0:
                    continue
                errors.append({"t_s": elapsed, "phase": phase_name, "line": line})
                print(f"[{elapsed:5.1f}s] !!! ERR: {line}", flush=True)

    def send_cmd(cmd: str):
        ser.write((cmd.strip() + "\n").encode("ascii"))
        ser.flush()

    def inject_cruise(t_rel: float):
        # Gentle 60 km/h cruise at 2400 RPM, TPS 18%
        ser.write(enc_140(2400, 18.0).encode("ascii"))
        ser.write(enc_0d1(60.0).encode("ascii"))
        ser.write(enc_360(88.0, 86.0).encode("ascii"))
        ser.write(enc_7e8_maf(24.5).encode("ascii"))
        ser.write(enc_7e8_iat(32.0).encode("ascii"))
        ser.write(enc_7e8_afr(14.7).encode("ascii"))
        ser.write(enc_7e8_cafr(14.7).encode("ascii"))

    def inject_wot_pull(progress: float):
        # 0.0..1.0 -> 3rd gear pull: 3100->7250 RPM, 68->148 km/h, TPS 95%, MAF 55->168 g/s
        rpm = int(3100 + progress * 4150)
        spd = 68.0 + progress * 80.0
        maf = 55.0 + progress * 113.0
        afr = 12.6 - progress * 0.5
        ser.write(enc_140(rpm, 95.0).encode("ascii"))
        ser.write(enc_0d1(spd).encode("ascii"))
        ser.write(enc_360(92.0 + progress * 4.0, 88.0 + progress * 2.0).encode("ascii"))
        ser.write(enc_7e8_maf(maf).encode("ascii"))
        ser.write(enc_7e8_iat(31.0 - progress * 2.0).encode("ascii"))
        ser.write(enc_7e8_afr(afr).encode("ascii"))
        ser.write(enc_7e8_cafr(afr - 0.1).encode("ascii"))

    def inject_post_tail(progress: float):
        # 0.0..1.0 -> off-throttle coasting after WOT: TPS 0%, RPM 7000->4200, Speed 146->105
        rpm = int(7000 - progress * 2800)
        spd = 146.0 - progress * 41.0
        ser.write(enc_140(rpm, 0.0).encode("ascii"))
        ser.write(enc_0d1(spd).encode("ascii"))
        ser.write(enc_7e8_maf(8.0).encode("ascii"))
        ser.write(enc_7e8_afr(19.5).encode("ascii"))

    flags = set()
    last_inj = 0.0
    print(f"=== Starting 5-Minute ({int(TOTAL_SEC)}s) Resource & WOT Stress Simulation on {PORT} ===", flush=True)

    while True:
        now = time.monotonic()
        elapsed = now - t_start
        if elapsed >= TOTAL_SEC:
            break

        if elapsed < 30.0:
            phase = "1_BOOT_IDLE"
            if elapsed >= 18.0 and "arm1" not in flags:
                flags.add("arm1")
                send_cmd("WOTARM")
        elif elapsed < 75.0:
            phase = "2_WOT_PULL_1"
            if now - last_inj >= 0.05:
                last_inj = now
                if elapsed < 34.0:
                    inject_cruise(elapsed)
                elif elapsed < 44.0:
                    inject_wot_pull((elapsed - 34.0) / 10.0)
                elif elapsed < 48.5:
                    inject_post_tail((elapsed - 44.0) / 4.5)
                else:
                    inject_cruise(elapsed)
            if elapsed >= 55.0 and "stat1" not in flags:
                flags.add("stat1")
                send_cmd("WOTSTAT")
        elif elapsed < 135.0:
            phase = "3_WIFI_ON"
            if "wifi_on" not in flags:
                flags.add("wifi_on")
                send_cmd("WOTWIFI")
            if elapsed >= 88.0 and "list1" not in flags:
                flags.add("list1")
                send_cmd("WOTLIST")
            if elapsed >= 115.0 and "list2" not in flags:
                flags.add("list2")
                send_cmd("WOTLIST")
            if now - last_inj >= 0.08:
                last_inj = now
                inject_cruise(elapsed)
        elif elapsed < 165.0:
            phase = "4_WIFI_OFF"
            if "wifi_off" not in flags:
                flags.add("wifi_off")
                send_cmd("WOTWIFI")
            if now - last_inj >= 0.08:
                last_inj = now
                inject_cruise(elapsed)
        elif elapsed < 210.0:
            phase = "5_WOT_PULL_2"
            if now - last_inj >= 0.05:
                last_inj = now
                if elapsed < 170.0:
                    inject_cruise(elapsed)
                elif elapsed < 180.0:
                    inject_wot_pull((elapsed - 170.0) / 10.0)
                elif elapsed < 184.5:
                    inject_post_tail((elapsed - 180.0) / 4.5)
                else:
                    inject_cruise(elapsed)
            if elapsed >= 192.0 and "stat2" not in flags:
                flags.add("stat2")
                send_cmd("WOTSTAT")
        else:
            phase = "6_STEADY_END"
            if "disarm" not in flags:
                flags.add("disarm")
                send_cmd("WOTDISARM")
            if elapsed >= 250.0 and "list3" not in flags:
                flags.add("list3")
                send_cmd("WOTLIST")
            if now - last_inj >= 0.08:
                last_inj = now
                inject_cruise(elapsed)

        drain_serial(phase)
        time.sleep(0.01)

    send_cmd("WOTSTAT")
    t_end_wait = time.monotonic() + 1.5
    while time.monotonic() < t_end_wait:
        drain_serial("6_STEADY_END")
        time.sleep(0.02)

    ser.close()

    report = {
        "duration_s": round(time.monotonic() - t_start, 1),
        "sample_count": len(res_samples),
        "saved_files": saved_files,
        "wifi_events": wifi_events,
        "wot_stats": wot_stats,
        "error_count": len(errors),
        "errors": errors,
        "samples": res_samples,
    }
    out_path = str(pathlib.Path(__file__).resolve().parent / "wot_5min_res_report.json")
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump(report, f, indent=2, ensure_ascii=False)

    print("\n=== SUMMARY ===", flush=True)
    print(f"Samples: {len(res_samples)}, Saved CSVs: {len(saved_files)}, Errors: {len(errors)}", flush=True)
    if res_samples:
        drams = [s["dram_free"] for s in res_samples]
        dmins = [s["dram_min"] for s in res_samples]
        psrams = [s["psram_free"] for s in res_samples]
        temps = [s["mcu_c"] for s in res_samples]
        print(f"DRAM free: min={min(drams)} B, max={max(drams)} B, final={drams[-1]} B", flush=True)
        print(f"DRAM min watermark: lowest={min(dmins)} B", flush=True)
        print(f"PSRAM free: min={min(psrams)} B, max={max(psrams)} B, final={psrams[-1]} B", flush=True)
        print(f"MCU temp: min={min(temps):.1f} C, max={max(temps):.1f} C, final={temps[-1]:.1f} C", flush=True)


if __name__ == "__main__":
    main()
