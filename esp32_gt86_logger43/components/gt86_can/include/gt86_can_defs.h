/**
 * @file gt86_can_defs.h
 * @brief Toyota 86 (ZN6/ZC6/ZN8) High-Speed CAN Bus Protocol Definitions & Packet Layouts
 *
 * Covers standard 500kbps CAN ID mapping, bitmask definitions, packed raw frame structures,
 * telemetry state data types, 3-stage warning system thresholds, and scaling helper functions.
 * Designed for ESP32-S3 and ESP32-P4 under ESP-IDF 5.x (C99/C11).
 */

#ifndef GT86_CAN_DEFS_H
#define GT86_CAN_DEFS_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <math.h>

/* ============================================================================
 * 1. Toyota 86 500kbps High-Speed CAN Identifiers (11-bit Standard IDs)
 * ============================================================================ */
#define GT86_CAN_BAUDRATE               500000          /*!< GT86 High-Speed CAN baudrate: 500 kbps */

#define GT86_CAN_ID_STEERING_YAW        0x0D0           /*!< 208: Steering angle, Yaw rate, Lat/Long G */
#ifndef GT86_CAN_ID_SPEED_BRAKE
#define GT86_CAN_ID_SPEED_BRAKE         0x0D1           /*!< 209: Vehicle speed, Brake pressure */
#endif
#define GT86_CAN_ID_VSC_STATUS          0x0D3           /*!< 211: EBCM/ABS/VSC/TRC indicator & mode status (DLC 7) */
#define GT86_CAN_ID_WHEEL_SPEEDS        0x0D4           /*!< 212: Individual 4-wheel speeds (FL, FR, RL, RR) */
#ifndef GT86_CAN_ID_ENGINE_RPM
#define GT86_CAN_ID_ENGINE_RPM          0x140           /*!< 320: Throttle/Accel pedal %, Engine RPM */
#endif
#define GT86_CAN_ID_ODOMETER_FUEL       0x2D0           /*!< 720: Trip A/B, Odometer, Fuel consumption */
#define GT86_CAN_ID_TEMPS               0x360           /*!< 864: Water Temp (ECT), Oil Temp (EOT), Intake Air Temp */
#define GT86_CAN_ID_FUEL_BATTERY        0x361           /*!< 865: Fuel Level %, Battery Voltage, Fuel Economy */
#define GT86_CAN_ID_OIL_PRESS_CUSTOM    0x362           /*!< 866: Extended Oil Pressure frame (bar * 100) */
#define GT86_CAN_ID_ILLUMINATION        0x630           /*!< 1584: Body Integrated Unit / Lighting & Headlights */
#define GT86_CAN_ID_OBD_REQ             0x7E0           /*!< 2016: OBD-II ECU Physical Request */
#define GT86_CAN_ID_OBD_RESP            0x7E8           /*!< 2024: OBD-II ECU Physical Response */
#define GT86_CAN_ID_METER_REQ           0x7C0           /*!< 1984: Combination Meter (Cluster) Diagnostic Request */
#define GT86_CAN_ID_METER_RESP          0x7C8           /*!< 1992: Combination Meter (Cluster) Diagnostic Response */
#define GT86_METER_MODE_21              0x21            /*!< Toyota Enhanced Mode 21 */
#define GT86_METER_PID_FUEL_LEVEL       0x29            /*!< Combination Meter Fuel Level (A = 0..100%, L = A*50/100) */

/* GR86 / BRZ (ZN8/ZD8, 2022+) 500kbps High-Speed CAN Identifiers */
typedef enum {
    GT86_VEHICLE_GT86_ZN6 = 0,                          /*!< 1st Gen Toyota 86 / BRZ (ZN6/ZC6) */
    GT86_VEHICLE_GR86_ZN8 = 1                           /*!< 2nd Gen Toyota GR86 / BRZ (ZN8/ZD8) */
} gt86_vehicle_profile_t;

#define GR86_CAN_ID_ENGINE_RPM          0x040           /*!< 64:   GR86 Engine RPM (14-bit LE bytes 2..3) & Accel pedal (byte 4) */
#define GR86_CAN_ID_STEERING_YAW        0x138           /*!< 312:  GR86 Steering angle (int16 LE bytes 2..3 * -0.1 deg), Yaw/G */
#define GR86_CAN_ID_SPEED_BRAKE         0x139           /*!< 313:  GR86 Speed (13-bit LE bytes 2..3 * 0.05625 km/h), Brake (byte 5) */
#define GR86_CAN_ID_WHEEL_SPEEDS        0x13A           /*!< 314:  GR86 4-Wheel speeds (FL/FR/RL/RR, 13-bit LE packed * 0.05625 km/h) */
#define GR86_CAN_ID_TEMPS               0x345           /*!< 837:  GR86 Engine Oil/Water/Intake temps (byte - 40 C) */

#define GT86_OBD_MODE_CURRENT           0x01            /*!< OBD-II Mode 01: Current Powertrain Diagnostic Data */
#define GT86_OBD_PID_CALC_LOAD          0x04            /*!< PID 0x04: Calculated Engine Load (A * 100 / 255 %) */
#define GT86_OBD_PID_STFT_B1            0x06            /*!< PID 0x06: Short Term Fuel Trim Bank 1 ((A-128)*100/128 %) */
#define GT86_OBD_PID_LTFT_B1            0x07            /*!< PID 0x07: Long Term Fuel Trim Bank 1 ((A-128)*100/128 %) */
#define GT86_OBD_PID_IGN_ADVANCE        0x0E            /*!< PID 0x0E: Ignition Timing Advance (A/2 - 64 deg) */
#define GT86_OBD_PID_INTAKE_TEMP        0x0F            /*!< PID 0x0F: Intake Air Temperature (A - 40 C) */
#define GT86_OBD_PID_MAF_RATE           0x10            /*!< PID 0x10: MAF Air Flow Rate ((A*256+B)/100 g/s) */
#define GT86_OBD_PID_O2_S1_LAMBDA       0x24            /*!< PID 0x24: O2 Sensor 1 Equivalence Ratio (Lambda) */
#define GT86_OBD_PID_FUEL_LEVEL         0x2F            /*!< PID 0x2F: Fuel Tank Level Input (A * 100 / 255 %) */
#define GT86_OBD_PID_O2_S1_WR_LAMBDA    0x34            /*!< PID 0x34: Wide-Range O2 Sensor 1 Equivalence Ratio */
#define GT86_OBD_PID_CAT_TEMP           0x3C            /*!< PID 0x3C: Catalyst Temp Bank 1 Sensor 1 ((A*256+B)/10 - 40 C) */
#define GT86_OBD_PID_CTRL_VOLT          0x42            /*!< PID 0x42: Control Module Voltage ((A*256+B)/1000 V) */
#define GT86_OBD_PID_CMD_EQUIV_RATIO    0x44            /*!< PID 0x44: Fuel-Air Commanded Equivalence Ratio */
#define GT86_OBD_PID_AMBIENT_TEMP       0x46            /*!< PID 0x46: Ambient Air Temperature (A - 40 C) */

/* Subaru SSM / UDS over CAN (0x7E0 -> 0x7E8) RAM Addresses (ZA1JA01G / OFTv4 ZA1JA02E, ECUID 8644387107) */
#define GT86_UDS_CMD_READ_MEM           0x23            /*!< UDS ReadMemoryByAddress (ISO 14229-1, mode23uds=1) */
#define GT86_UDS_RESP_READ_MEM          0x63            /*!< UDS ReadMemoryByAddress Positive Response */
#define GT86_UDS_ALFID_LEN1_ADDR4       0x14            /*!< ALFID: 1-byte length, 4-byte address */
#define GT86_SSM_CMD_READ_ADDR          0xA8            /*!< SSM ReadMemoryByAddress (24-bit addresses, fallback) */
#define GT86_SSM_RESP_READ_ADDR         0xE8            /*!< SSM ReadMemoryByAddress Positive Response */
#define GT86_SSM_ADDR_FLKC_24B          0xF8B048U       /*!< 0xFFF8B048: Fine Learning Knock Correction (float32 BE, deg) */
#define GT86_SSM_ADDR_FBKC_24B          0xF8AFACU       /*!< 0xFFF8AFAC: Feedback Knock Correction (float32 BE, deg) */
#define GT86_SSM_ADDR_IAM_24B           0xF8119CU       /*!< 0xFFF8119C: Ignition Advance Multiplier (float32 BE, 0..1) */
/* Verified UDS 0x23 24-bit RAM addresses (ZA1JA02E / ZA1JA01G ROM verified) */
#ifndef GT86_UDS_ADDR_MAF_VOLT_24B
#define GT86_UDS_ADDR_MAF_VOLT_24B      0xF87CA8U       /*!< 0xFFF87CA8: Filtered MAF ADC (uint16 BE, V = raw * 5.0 / 65536.0) */
#endif
#ifndef GT86_UDS_ADDR_KNOCK_CORR_24B
#define GT86_UDS_ADDR_KNOCK_CORR_24B    0xF8AFA8U       /*!< 0xFFF8AFA8: Total Knock Correction Advance (float32 BE, deg) */
#endif
#define GT86_SSM_STD_MAF_VOLT           0x00001DU       /*!< Standard SSM2: MAF Sensor Voltage (1B: x / 50.0 V) */
#define GT86_SSM_STD_KNOCK_CORR         0x000022U       /*!< Standard SSM2: Knock Correction (1B: (x - 128) / 2.0 deg) */
#define GT86_SSM_STD_VVT_INT_R          0x000038U       /*!< Standard SSM2: Intake VVT Advance Right (1B: x - 50 deg) */
#define GT86_SSM_STD_VVT_INT_L          0x000039U       /*!< Standard SSM2: Intake VVT Advance Left (1B: x - 50 deg) */
#define GT86_SSM_STD_VVT_EXH_R          0x000118U       /*!< Standard SSM2: Exhaust VVT Retard Right (1B: x - 50 deg) */
#define GT86_SSM_STD_VVT_EXH_L          0x000119U       /*!< Standard SSM2: Exhaust VVT Retard Left (1B: x - 50 deg) */

/* ============================================================================
 * 2. Standard Frame Broadcast Periods (Milliseconds / FreeRTOS Ticks)
 * ============================================================================ */
#define GT86_CAN_PERIOD_0D0_MS          10              /*!< Steering & Yaw: 100 Hz (10 ms) */
#define GT86_CAN_PERIOD_0D1_MS          10              /*!< Speed & Brake: 100 Hz (10 ms) */
#define GT86_CAN_PERIOD_0D4_MS          10              /*!< Wheel Speeds: 100 Hz (10 ms) */
#define GT86_CAN_PERIOD_140_MS          20              /*!< Engine RPM & Throttle: 50 Hz (20 ms) */
#define GT86_CAN_PERIOD_2D0_MS          100             /*!< Odometer / Trip: 10 Hz (100 ms) */
#define GT86_CAN_PERIOD_360_MS          100             /*!< Engine Temperatures: 10 Hz (100 ms) */
#define GT86_CAN_PERIOD_361_MS          100             /*!< Fuel Level & Voltage: 10 Hz (100 ms) */
#define GT86_CAN_PERIOD_362_MS          100             /*!< Custom Oil Pressure: 10 Hz (100 ms) */
#define GT86_CAN_PERIOD_630_MS          100             /*!< Lighting / Illumination: 10 Hz (100 ms) */

/* ============================================================================
 * 3. Chassis Control Bitmasks & Traction Modes (0x0D3 EBCM Status)
 * ============================================================================ */
#define GT86_FLAG_ABS_ACTIVE            (1U << 0)       /*!< ABS Active Intervention */
#define GT86_FLAG_TRC_ACTIVE            (1U << 1)       /*!< Traction Control Intervention */
#define GT86_FLAG_VDC_ACTIVE            (1U << 2)       /*!< Vehicle Dynamics Control (VSC) Active */

#define GT86_0D3_B0_VSC_SPORT           (1U << 3)       /*!< 0x0D3 Byte 0 bit 3 (0x08): VSC SPORT / TRACK indicator */
#define GT86_0D3_B0_TRC_OFF             (1U << 5)       /*!< 0x0D3 Byte 0 bit 5 (0x20): TRC OFF / TCS indicator */
#define GT86_0D3_B1_VSC_OFF             (1U << 4)       /*!< 0x0D3 Byte 1 bit 4 (0x10): VSC / SCS OFF indicator */

typedef enum {
    GT86_TRC_MODE_NORMAL      = 0,                      /*!< TRC ON, VSC ON (Default Factory Street) */
    GT86_TRC_MODE_TRC_OFF     = 1,                      /*!< TRC OFF (Single button press) */
    GT86_TRC_MODE_VSC_SPORT   = 2,                      /*!< VSC SPORT / TRACK Mode (High slip threshold) */
    GT86_TRC_MODE_FULL_OFF    = 3,                      /*!< TRC & VSC FULL OFF (3-second long press) */
    GT86_TRC_MODE_PEDAL_DANCE = 4                       /*!< Pedal Dance Diagnostic Mode (EBD/VSC/TRC fully bypassed) */
} gt86_traction_mode_t;

/* ============================================================================
 * 4. 3-Stage Warning System (Defi ADVANCE FD Theme)
 *    NORMAL  : Pure White (#FFFFFF)
 *    CAUTION : Amber Yellow (#FFB800)
 *    DANGER  : Defi Alert Red (#FF2244)
 * ============================================================================ */
#ifndef GT86_WARN_LEVEL_DEFINED
#define GT86_WARN_LEVEL_DEFINED
typedef enum {
    GT86_WARN_NORMAL  = 0,
    GT86_WARN_CAUTION = 1,
    GT86_WARN_DANGER  = 2
} gt86_warn_level_t;
#endif

typedef struct {
    /* Coolant Temperature (deg C): Normal < 98, Caution 98~104, Danger >= 105 */
    float water_caution_c;
    float water_danger_c;

    /* Oil Temperature (deg C): Normal < 115, Caution 115~121, Danger >= 122 */
    float oil_temp_caution_c;
    float oil_temp_danger_c;

    /* Oil Pressure (bar): Danger <= 1.2, Caution <= 1.8, Normal > 1.8 */
    float oil_press_caution_bar;
    float oil_press_danger_bar;

    /* Fuel Level (%): Danger <= 10%, Caution <= 20%, Normal > 20% */
    float fuel_caution_pct;
    float fuel_danger_pct;
} gt86_warn_thresholds_t;

#define GT86_WARN_THRESHOLDS_DEFAULT() { \
    .water_caution_c        = 98.0f,     \
    .water_danger_c         = 105.0f,    \
    .oil_temp_caution_c     = 115.0f,    \
    .oil_temp_danger_c      = 122.0f,    \
    .oil_press_caution_bar  = 1.80f,     \
    .oil_press_danger_bar   = 1.20f,     \
    .fuel_caution_pct       = 20.0f,     \
    .fuel_danger_pct        = 10.0f      \
}

/* ============================================================================
 * 5. Packed CAN Frame Payload Structures (Little-Endian)
 * ============================================================================ */
#pragma pack(push, 1)

/**
 * @brief CAN ID 0x0D0 (208) - Steering Angle & Yaw Rate Frame (8 bytes)
 * Formula: Angle (deg) = (int16_t)steering_angle_raw * -0.1f
 */
typedef struct {
    int16_t steering_angle_raw;  /*!< Bytes 0..1: Steering angle (Little-Endian, +0.1 deg/LSB) */
    int16_t yaw_rate_raw;        /*!< Bytes 2..3: Yaw rate (deg/s * 10 or raw) */
    uint8_t counter;             /*!< Byte 4: Alive counter / status */
    uint8_t reserved;            /*!< Byte 5: Reserved / status */
    int8_t  lateral_g_raw;       /*!< Byte 6: Lateral acceleration (0.2 m/s^2 per LSB) */
    int8_t  longitudinal_g_raw;  /*!< Byte 7: Longitudinal acceleration (-0.1 m/s^2 per LSB) */
} gt86_can_0d0_raw_t;

/**
 * @brief CAN ID 0x0D1 (209) - Speed & Brake & Chassis Control (8 bytes)
 * Formula: Speed (km/h) = speed_raw * 0.015694f
 *          Brake (bar)  = brake_press_raw * 1.28f
 */
typedef struct {
    uint16_t speed_raw;          /*!< Bytes 0..1: Vehicle speed (Little-Endian, 0.015694 km/h / LSB) */
    uint8_t  brake_press_raw;    /*!< Byte 2: Brake master cylinder pressure (1.28 bar / LSB) */
    uint8_t  status_reserved;    /*!< Byte 3: Status / flags */
    uint8_t  active_flags;       /*!< Byte 4: bit0: ABS active, bit1: TRC active, bit2: VDC active */
    uint8_t  mode_flags;         /*!< Byte 5: bits 0..2: Traction Mode (0:Normal, 1:TRC Off, 2:Track...) */
    uint8_t  counter;            /*!< Byte 6: Rolling counter */
    uint8_t  checksum;           /*!< Byte 7: Checksum */
} gt86_can_0d1_raw_t;

/**
 * @brief CAN ID 0x0D4 (212) - 4-Wheel Individual Speeds (8 bytes)
 * Formula: Speed (km/h) = wheel_raw * 0.05747f
 */
typedef struct {
    uint16_t fl_raw;             /*!< Bytes 0..1: Front-Left wheel speed (Little-Endian) */
    uint16_t fr_raw;             /*!< Bytes 2..3: Front-Right wheel speed (Little-Endian) */
    uint16_t rl_raw;             /*!< Bytes 4..5: Rear-Left wheel speed (Little-Endian) */
    uint16_t rr_raw;             /*!< Bytes 6..7: Rear-Right wheel speed (Little-Endian) */
} gt86_can_0d4_raw_t;

/**
 * @brief CAN ID 0x140 (320) - Accelerator Pedal & Engine RPM (8 bytes)
 * Formula: Throttle (%) = throttle_raw / 2.55f
 *          RPM          = rpm_raw & 0x3FFF (14-bit unsigned, 1 RPM / LSB)
 */
typedef struct {
    uint8_t  throttle_raw;       /*!< Byte 0: Accel pedal position (0..255 -> 0..100%) */
    uint8_t  throttle_plate;     /*!< Byte 1: Throttle valve plate actual position */
    uint16_t rpm_raw;            /*!< Bytes 2..3: Engine RPM (14-bit unsigned LE: raw & 0x3FFF) */
    uint8_t  torque_req;         /*!< Byte 4: Driver torque request */
    uint8_t  engine_torque;      /*!< Byte 5: Actual engine torque */
    uint8_t  engine_flags;       /*!< Byte 6: Clutch/Brake switch and engine status */
    uint8_t  checksum;           /*!< Byte 7: Checksum */
} gt86_can_140_raw_t;

/**
 * @brief CAN ID 0x2D0 (720) - Odometer & Trip Meters (8 bytes)
 */
typedef struct {
    uint8_t  trip_a_b0;          /*!< Byte 0: Trip A distance (24-bit, 0.1 km / LSB) */
    uint8_t  trip_a_b1;          /*!< Byte 1 */
    uint8_t  trip_a_b2;          /*!< Byte 2 */
    uint8_t  fuel_flow_raw;      /*!< Byte 3: Fuel flow rate */
    uint16_t trip_b_raw;         /*!< Bytes 4..5: Trip B distance (0.1 km / LSB) */
    uint16_t odo_raw;            /*!< Bytes 6..7: Total odometer (km) */
} gt86_can_2d0_raw_t;

/**
 * @brief CAN ID 0x360 (864) - Engine Temperatures (8 bytes)
 * Formula: Oil Temp (deg C)   = oil_temp_raw - 40.0f
 *          Water Temp (deg C) = water_temp_raw - 40.0f
 *          Intake Temp (deg C)= intake_air_raw - 40.0f
 */
typedef struct {
    uint8_t  engine_status;      /*!< Byte 0: Engine state flags */
    uint8_t  sub_temp_raw;       /*!< Byte 1: Auxiliary temperature */
    uint8_t  oil_temp_raw;       /*!< Byte 2: Engine oil temperature (EOT, deg C = raw - 40) */
    uint8_t  water_temp_raw;     /*!< Byte 3: Engine coolant water temp (ECT, deg C = raw - 40) */
    uint8_t  intake_air_raw;     /*!< Byte 4: Intake air temperature (IAT, deg C = raw - 40) */
    uint8_t  ambient_raw;        /*!< Byte 5: Ambient outside temperature (deg C = raw - 40) */
    uint8_t  reserved1;          /*!< Byte 6: Reserved */
    uint8_t  reserved2;          /*!< Byte 7: Reserved */
} gt86_can_360_raw_t;

/**
 * @brief CAN ID 0x361 (865) - Fuel Level, Voltage & Economy (8 bytes)
 */
typedef struct {
    uint8_t  fuel_level_pct;     /*!< Byte 0: Fuel tank level (0..100 %) */
    uint16_t battery_mv;         /*!< Bytes 1..2: Battery voltage in millivolts (e.g. 14200 = 14.2V) */
    uint16_t inst_fuel_x10;      /*!< Bytes 3..4: Instant fuel economy (km/L * 10, e.g. 138 = 13.8 km/L) */
    uint16_t avg_fuel_x10;       /*!< Bytes 5..6: Average fuel economy (km/L * 10, e.g. 114 = 11.4 km/L) */
    uint8_t  status_flags;       /*!< Byte 7: Low fuel indicator / gauge status */
} gt86_can_361_raw_t;

/**
 * @brief CAN ID 0x362 (866) - Custom Extended Oil Pressure Sensor Frame (8 bytes)
 */
typedef struct {
    uint16_t oil_press_cbar;     /*!< Bytes 0..1: Oil pressure in centibar (bar * 100, e.g. 520 = 5.20 bar) */
    uint16_t sensor_voltage_mv;  /*!< Bytes 2..3: Raw ADC sensor voltage in millivolts */
    uint8_t  sensor_fault;       /*!< Byte 4: Sensor open/short circuit fault flag */
    uint8_t  reserved[3];        /*!< Bytes 5..7: Reserved */
} gt86_can_362_raw_t;

#pragma pack(pop)

/* ============================================================================
 * 6. High-Level Telemetry Data Structures
 * ============================================================================ */
typedef struct {
    float fl_kmh;                /*!< Front-Left wheel speed (km/h) */
    float fr_kmh;                /*!< Front-Right wheel speed (km/h) */
    float rl_kmh;                /*!< Rear-Left wheel speed (km/h) */
    float rr_kmh;                /*!< Rear-Right wheel speed (km/h) */
    float slip_ratio_pct;        /*!< Rear drive wheel slip ratio vs front wheels (%) */
} gt86_wheel_speeds_t;

typedef struct {
    /* Engine Core Temperatures & Pressure */
    float water_temp_c;          /*!< Coolant temperature (deg C) [50..130] */
    float water_temp_peak_c;     /*!< Water temperature peak hold (deg C) */
    float oil_temp_c;            /*!< Engine oil temperature (deg C) [50..150] */
    float oil_temp_peak_c;       /*!< Oil temperature peak hold (deg C) */
    float oil_press_bar;         /*!< Engine oil pressure (bar) [0..10.0] */
    float oil_press_min_bar;     /*!< Oil pressure minimum hold (bar) */

    /* Engine & Vehicle Dynamic Metrics */
    uint16_t rpm;                /*!< Engine speed (RPM) [0..9000] */
    float speed_kmh;             /*!< Vehicle speed (km/h) [0..300] */
    float throttle_pct;          /*!< Throttle / Accelerator pedal position (%) [0..100] */
    float steering_deg;          /*!< Steering wheel angle (deg) [-720..+720] */
    float yaw_rate_dps;          /*!< Vehicle yaw rate (deg/s) */
    float lat_g;                 /*!< Lateral acceleration (G) */
    float lon_g;                 /*!< Longitudinal acceleration (G) */
    float brake_press_bar;       /*!< Brake master cylinder pressure (bar) [0..120] */
    float intake_temp_c;         /*!< Intake air temperature (deg C) */
    float ambient_temp_c;        /*!< Ambient outside air temperature (deg C) */
    float cat_temp_c;            /*!< Catalyst temperature (deg C, OBD PID 0x3C) */

    /* Chassis & Traction Controls */
    uint8_t gear;                /*!< Estimated gear: 0=N, 1..6=1st..6th, 7=R */
    gt86_wheel_speeds_t wheels;  /*!< 4 individual wheel speeds and slip ratio */
    gt86_traction_mode_t trc_mode; /*!< Active traction control mode */
    uint8_t cruise_state;        /*!< Cruise control: 0=OFF, 1=READY, 2=ON (SET) */
    bool handbrake_on;           /*!< Parking brake / handbrake engaged (unmapped on ZN6; 0x0D3 B2&0x20 is foot brake) */
    bool abs_active;             /*!< ABS intervention flag */
    bool trc_active;             /*!< Traction control intervention flag */
    bool vdc_active;             /*!< Vehicle stability control intervention flag */

    /* Fuel & Electrical Management */
    float fuel_level_pct;        /*!< Fuel tank quantity (%) [0..100] */
    uint8_t fuel_segments;       /*!< 10-segment fuel bar count [0..10] */
    float inst_fuel_kml;         /*!< Instantaneous fuel economy (km/L) */
    float avg_fuel_kml;          /*!< Average fuel economy (km/L) */
    float battery_volt;          /*!< Electrical system battery voltage (V) */
    float trip_a_km;             /*!< Trip A distance (km) */
    float trip_b_km;             /*!< Trip B distance (km) */
    uint8_t active_trip;         /*!< Active trip display (0: Trip A, 1: Trip B) */

    /* 3-Stage Warning States */
    gt86_warn_level_t warn_water;     /*!< Coolant temperature warning state */
    gt86_warn_level_t warn_oil_temp;  /*!< Oil temperature warning state */
    gt86_warn_level_t warn_oil_press; /*!< Oil pressure warning state */
    gt86_warn_level_t warn_fuel;      /*!< Fuel level warning state */

    /* OBD-II & Knock Telemetry */
    float maf_gps;               /*!< Mass Air Flow rate (g/s) via OBD-II PID 0x10 */
    float maf_voltage;           /*!< MAF Sensor Voltage (V) via UDS 0x23 / SSM 0x00001D */
    bool  maf_volt_valid;        /*!< True once MAF Voltage response is received */
    float engine_load;           /*!< Calculated Engine Load (g/rev) = MAF * 60 / RPM */
    float engine_load_pct;       /*!< Calculated Engine Load (%) via OBD-II PID 0x04 (0..100%) */
    bool  engine_load_valid;     /*!< True once OBD-II PID 0x04 Engine Load response is received */
    float knock_corr_deg;        /*!< Total Knock Correction (deg) via UDS 0x23 / SSM 0x000022 */
    bool  knock_corr_valid;      /*!< True once Knock Correction response is received */
    float ign_adv_deg;           /*!< Ignition Timing Advance (deg) via OBD-II PID 0x0E */
    float stft_pct;              /*!< Short Term Fuel Trim (%) via OBD-II PID 0x06 */
    float ltft_pct;              /*!< Long Term Fuel Trim (%) via OBD-II PID 0x07 */
    float iam;                   /*!< Ignition Advance Multiplier (0..1) via SSM 0xFFF8119C */
    bool  iam_valid;             /*!< True once IAM SSM response is received */
    float vvt_int_r_deg;         /*!< Intake VVT Advance Right (deg) via SSM 0x000038 */
    float vvt_int_l_deg;         /*!< Intake VVT Advance Left (deg) via SSM 0x000039 */
    float vvt_exh_r_deg;         /*!< Exhaust VVT Retard Right (deg) via SSM 0x000118 */
    float vvt_exh_l_deg;         /*!< Exhaust VVT Retard Left (deg) via SSM 0x000119 */
    float c_afr;                 /*!< Commanded AFR (14.7 * lambda), 0.0f when unavailable */
    float r_afr;                 /*!< Actual / Measured AFR (14.7 * lambda), 0.0f when unavailable */
    float flkc_deg;              /*!< Fine Learning Knock Correction (deg), SSM 0xFFF8B048 */
    bool  flkc_valid;            /*!< True once FLKC SSM response is received */
    float fbkc_deg;              /*!< Feedback Knock Correction (deg), SSM 0xFFF8AFAC */
    bool  fbkc_valid;            /*!< True once FBKC SSM response is received */

    bool illumination_on;        /*!< Vehicle Headlight / Illumination state (CAN 0x630) */
    uint32_t last_update_ms;     /*!< Millisecond timestamp of most recent frame */
} gt86_telemetry_t;

/* ============================================================================
 * 7. Fast Inline Scaling & Calculation Helpers
 * ============================================================================ */

static inline float gt86_can_scale_speed_kmh(uint16_t raw) {
    /* ZN6 0x0D1 bytes 0..1: 0.05625 km/h/LSB (9/160 km/h, equivalent to 0.015625 m/s * 3.6) */
    return (float)raw * 0.05625f;
}

static inline uint16_t gt86_can_raw_from_speed_kmh(float kmh) {
    if (kmh <= 0.0f) return 0;
    float raw = kmh / 0.05625f;
    return (raw > 65535.0f) ? 65535U : (uint16_t)(raw + 0.5f);
}

static inline float gr86_can_scale_speed_kmh(uint16_t raw13) {
    return (float)(raw13 & 0x1FFFU) * 0.05625f;
}

static inline uint16_t gr86_can_raw_from_speed_kmh(float kmh) {
    if (kmh <= 0.0f) return 0;
    float raw = kmh / 0.05625f;
    return (raw > 8191.0f) ? 8191U : (uint16_t)(raw + 0.5f);
}

static inline float gt86_can_scale_brake_bar(uint8_t raw) {
    /* 1-LSB resting sensor jitter deadzone (real ZN6 0x0D1 byte 2 flickers 0<->1 at rest) */
    if (raw <= 1U) return 0.0f;
    return (float)raw * 1.28f;
}

static inline uint8_t gt86_can_raw_from_brake_bar(float bar) {
    if (bar <= 0.0f) return 0;
    float raw = bar / 1.28f;
    return (raw > 255.0f) ? 255U : (uint8_t)(raw + 0.5f);
}

static inline float gt86_can_scale_wheel_kmh(uint16_t raw) {
    return (float)raw * 0.05747f;
}

static inline uint16_t gt86_can_raw_from_wheel_kmh(float kmh) {
    if (kmh <= 0.0f) return 0;
    float raw = kmh / 0.05747f;
    return (raw > 65535.0f) ? 65535U : (uint16_t)(raw + 0.5f);
}

static inline float gt86_can_scale_throttle_pct(uint8_t raw) {
    return (float)raw / 2.55f;
}

static inline uint8_t gt86_can_raw_from_throttle_pct(float pct) {
    if (pct <= 0.0f) return 0;
    if (pct >= 100.0f) return 255;
    return (uint8_t)(pct * 2.55f + 0.5f);
}

static inline uint16_t gt86_can_scale_rpm(uint16_t raw) {
    return raw & 0x3FFFU;
}

static inline uint16_t gt86_can_raw_from_rpm(uint16_t rpm) {
    return rpm & 0x3FFFU;
}

static inline float gt86_can_scale_temp_c(uint8_t raw) {
    return (float)raw - 40.0f;
}

static inline uint8_t gt86_can_raw_from_temp_c(float deg_c) {
    float raw = deg_c + 40.0f;
    if (raw <= 0.0f) return 0;
    if (raw >= 255.0f) return 255;
    return (uint8_t)(raw + 0.5f);
}

static inline float gt86_can_scale_steer_deg(int16_t raw) {
    return (float)raw * 0.1f;
}

static inline float gt86_can_scale_yaw_dps(int16_t raw) {
    return (float)raw * 0.1f;
}

static inline int16_t gt86_can_raw_from_steer_deg(float deg) {
    float raw = deg / 0.1f;
    if (raw > 32767.0f) return 32767;
    if (raw < -32768.0f) return -32768;
    return (int16_t)(raw >= 0.0f ? (raw + 0.5f) : (raw - 0.5f));
}

static inline uint8_t gt86_can_calc_fuel_segments(float fuel_pct) {
    if (fuel_pct <= 0.0f) return 0;
    if (fuel_pct >= 100.0f) return 10;
    return (uint8_t)ceilf(fuel_pct / 10.0f);
}

static inline float gt86_can_calc_wheel_slip(float fl, float fr, float rl, float rr) {
    float v_front = (fl + fr) * 0.5f;
    float v_rear  = (rl + rr) * 0.5f;
    if (v_front > 3.0f) {
        return ((v_rear - v_front) / v_front) * 100.0f;
    }
    return 0.0f;
}

#ifdef __cplusplus
}
#endif

#endif /* GT86_CAN_DEFS_H */
