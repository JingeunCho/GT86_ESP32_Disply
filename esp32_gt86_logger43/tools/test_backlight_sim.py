#!/usr/bin/env python3
"""
Functional Simulation & Unit Test for Backlight NVS & Power Subsystem
Toyota 86 ESP32-S3 4.3" Logger
"""

import sys

class MockNVS:
    def __init__(self):
        self.storage = {}
        self.commit_count = 0
        self.write_count = 0

    def get_u8(self, key, default):
        return self.storage.get(key, default)

    def set_u8(self, key, val):
        self.storage[key] = val
        self.write_count += 1

    def commit(self):
        self.commit_count += 1

class MockGT86Settings:
    """Python reference model of gt86_settings.c"""
    def __init__(self, nvs):
        self.nvs = nvs
        self.day_bl = 85
        self.night_bl = 35
        self.ble_en = 1
        self.wifi_en = 0
        self.is_night = False
        self.fade_events = []
        self.init()

    def init(self):
        # Load or initialize defaults
        need_commit = False
        val = self.nvs.get_u8("day_bl", None)
        if val is None or val < 10 or val > 100:
            val = 85
            self.nvs.set_u8("day_bl", val)
            need_commit = True
        self.day_bl = val

        val = self.nvs.get_u8("night_bl", None)
        if val is None or val < 5 or val > 80:
            val = 35
            self.nvs.set_u8("night_bl", val)
            need_commit = True
        self.night_bl = val

        val = self.nvs.get_u8("ble_en", None)
        if val is None or val > 1:
            val = 1
            self.nvs.set_u8("ble_en", val)
            need_commit = True
        self.ble_en = val

        val = self.nvs.get_u8("wifi_en", None)
        if val is None or val > 1:
            val = 0
            self.nvs.set_u8("wifi_en", val)
            need_commit = True
        self.wifi_en = val

        if need_commit:
            self.nvs.commit()

        self.is_night = False

    def get_day_brightness(self):
        return self.day_bl

    def set_day_brightness(self, val):
        val = max(10, min(100, val))
        if self.day_bl == val:
            # Flash thrashing prevention
            return False  # Did not write to flash

        self.nvs.set_u8("day_bl", val)
        self.nvs.commit()
        self.day_bl = val

        if not self.is_night:
            self.fade_events.append(("RAMP_DAY", val, 300))
        return True

    def get_night_brightness(self):
        return self.night_bl

    def set_night_brightness(self, val):
        val = max(5, min(80, val))
        if self.night_bl == val:
            # Flash thrashing prevention
            return False  # Did not write to flash

        self.nvs.set_u8("night_bl", val)
        self.nvs.commit()
        self.night_bl = val

        if self.is_night:
            self.fade_events.append(("RAMP_NIGHT", val, 300))
        return True

    def set_headlight_state(self, lights_on):
        if self.is_night == lights_on:
            return False  # No change

        self.is_night = lights_on
        target = self.night_bl if lights_on else self.day_bl
        self.fade_events.append(("HEADLIGHT_SWITCH", target, 400))
        return True

    def is_night_mode(self):
        return self.is_night

    def get_current_brightness(self):
        return self.night_bl if self.is_night else self.day_bl

def simulate_backlight_ramp(start_pct, target_pct, duration_ms, step_ms=20):
    total_steps = max(1, (duration_ms + step_ms - 1) // step_ms)
    steps = []
    for step in range(total_steps + 1):
        diff = target_pct - start_pct
        val = start_pct + (diff * step) // total_steps
        val = max(0, min(100, val))
        steps.append((step * step_ms, val))
    return steps

def test_subsystem():
    print("=== Running Functional Simulation Tests ===")
    nvs = MockNVS()
    settings = MockGT86Settings(nvs)

    # Test 1: Boot defaults
    assert settings.get_day_brightness() == 85, "Default day BL should be 85%"
    assert settings.get_night_brightness() == 35, "Default night BL should be 35%"
    assert settings.get_current_brightness() == 85, "Boot brightness should be Day BL (85%)"
    assert not settings.is_night_mode(), "Initial mode should be Day mode"
    assert nvs.commit_count == 1, "Initial NVS defaults committed once"
    print("  [PASS] Test 1: Boot defaults and NVS namespace initialization")

    # Test 2: Value clamping
    settings.set_day_brightness(120)  # Over max 100
    assert settings.get_day_brightness() == 100, "Day BL should clamp to 100%"
    settings.set_day_brightness(2)    # Under min 10
    assert settings.get_day_brightness() == 10, "Day BL should clamp to 10%"

    settings.set_night_brightness(99) # Over max 80
    assert settings.get_night_brightness() == 80, "Night BL should clamp to 80%"
    settings.set_night_brightness(1)  # Under min 5
    assert settings.get_night_brightness() == 5, "Night BL should clamp to 5%"
    print("  [PASS] Test 2: Dynamic value clamping (Day 10..100%, Night 5..80%)")

    # Test 3: Flash write thrashing prevention
    settings.set_day_brightness(85)
    commits_before = nvs.commit_count
    # Setting same value 10 times
    for _ in range(10):
        written = settings.set_day_brightness(85)
        assert not written, "Identical value should not trigger NVS write"
    assert nvs.commit_count == commits_before, "Flash commit count must not increase on unchanged value"
    print("  [PASS] Test 3: Anti-flash-thrashing verification (zero commits on unchanged value)")

    # Test 4: Headlight state transition & Day/Night dimming
    settings.set_night_brightness(35)
    settings.fade_events.clear()

    # Headlights ON (Night Mode)
    changed = settings.set_headlight_state(True)
    assert changed, "Headlights ON should trigger state change"
    assert settings.is_night_mode(), "Should be in Night Mode"
    assert settings.get_current_brightness() == 35, "Current brightness should be Night BL (35%)"
    assert len(settings.fade_events) == 1, "Should record 1 fade event"
    assert settings.fade_events[-1] == ("HEADLIGHT_SWITCH", 35, 400), "Should fade to 35% over 400ms"

    # Redundant Headlights ON (should not re-trigger)
    assert not settings.set_headlight_state(True), "Redundant state must be ignored"
    assert len(settings.fade_events) == 1, "No extra fade event should be queued"

    # Headlights OFF (Day Mode)
    changed = settings.set_headlight_state(False)
    assert changed, "Headlights OFF should trigger state change"
    assert not settings.is_night_mode(), "Should be in Day Mode"
    assert settings.get_current_brightness() == 85, "Current brightness should be Day BL (85%)"
    assert settings.fade_events[-1] == ("HEADLIGHT_SWITCH", 85, 400), "Should fade to 85% over 400ms"
    print("  [PASS] Test 4: Headlight Day/Night transition with smooth 400ms fade")

    # Test 5: CAN 0x630 Illumination Frame Decoding
    test_frames = [
        (bytes([0x00, 0, 0, 0, 0, 0, 0, 0]), False, "Lights OFF (Day)"),
        (bytes([0x01, 0, 0, 0, 0, 0, 0, 0]), True,  "Clearance/Parking ON (Night)"),
        (bytes([0x02, 0, 0, 0, 0, 0, 0, 0]), True,  "Low Beam Headlights ON (Night)"),
        (bytes([0x03, 0, 0, 0, 0, 0, 0, 0]), True,  "Low Beam + Clearance ON (Night)"),
        (bytes([0x07, 0, 0, 0, 0, 0, 0, 0]), True,  "High Beam + Clearance ON (Night)"),
    ]
    for frame_data, expected_lights, desc in test_frames:
        lights_on = (frame_data[0] & 0x03) != 0
        assert lights_on == expected_lights, f"CAN 0x630 decode failed for {desc}"
    print("  [PASS] Test 5: CAN ID 0x630 illumination frame decoding bitmask (0x03)")

    # Test 6: 400ms Backlight PWM Ramp Simulation
    ramp = simulate_backlight_ramp(85, 35, 400, 20)
    assert ramp[0] == (0, 85), "Ramp starts at 85%"
    assert ramp[-1][1] == 35, "Ramp ends at 35%"
    assert ramp[-1][0] == 400, "Ramp finishes at 400ms"
    assert len(ramp) == 21, "20ms steps over 400ms yields 21 points"
    # Ensure monotone descent
    for i in range(len(ramp) - 1):
        assert ramp[i][1] >= ramp[i+1][1], "Ramp brightness must monotonically decrease"
    print("  [PASS] Test 6: 400ms smooth backlight ramp (20ms step resolution, monotone descent)")

    print("\n>>> ALL 6 SUBSYSTEM SIMULATION TESTS PASSED! <<<")

if __name__ == "__main__":
    test_subsystem()
