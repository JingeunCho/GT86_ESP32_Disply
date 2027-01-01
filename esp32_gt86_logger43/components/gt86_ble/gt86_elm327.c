/**
 * @file gt86_elm327.c
 * @brief Transport-Agnostic ELM327 v1.5 Emulator Engine for GT86 / GR86 Logger
 *
 * Supported Standard OBD-II Mode 01 PIDs:
 *   0100, 0120, 0140 : Supported PID bitmaps
 *   0105 : Coolant Temp (ECT + 40)
 *   010C : Engine RPM (rpm * 4)
 *   010D : Vehicle Speed (km/h)
 *   010F : Intake Air Temp (IAT + 40)
 *   0110 : MAF Air Flow (g/s * 100)
 *   0111 : Throttle Position (% * 2.55)
 *   0124 / 0134 : Measured Wideband Equivalence Ratio (r_afr / 14.7 * 32768)
 *   012F : Fuel Tank Level (% * 2.55)
 *   0142 : Control Module Voltage (V * 1000)
 *   0144 : Commanded Equivalence Ratio (c_afr / 14.7 * 32768)
 *   0146 : Ambient Air Temp (ambient + 40)
 *   015C : Engine Oil Temp (EOT + 40)
 *
 * Supported Toyota/GT86 Mode 21 Custom PIDs (Header 7E0 default or 7C0):
 *   2129 : Cluster Fuel Level (A = 0..100 %, L = (A*50)/100)
 *   2101 : Engine Oil Temp (A = EOT + 40 -> A-40 C)
 *   21F0 : Steering Angle (AB = (deg*10) + 7200 -> (((A*256)+B)-7200)/10 deg)
 *   21F1 : Brake Pressure (AB = bar * 10 -> ((A*256)+B)/10 bar)
 *   21F2 : 4-Wheel Speeds (A=FL, B=FR, C=RL, D=RR in km/h)
 *   21F3 : TRC/VDC Status (A=trc_mode 0..4, B=flags bit0:ABS bit1:TRC bit2:VDC)
 *   21F4 : Oil Pressure (AB = bar * 100 -> ((A*256)+B)/100 bar, 0 if no sensor)
 *   21F5 : Estimated Gear (A = 0:N, 1..6:1st..6th, 7:R)
 */

#include "gt86_elm327.h"

#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

static portMUX_TYPE s_snap_mux = portMUX_INITIALIZER_UNLOCKED;
static gt86_elm327_snapshot_t s_snap;

__attribute__((weak)) uint8_t gt86_elm327_get_stored_dtcs(char out_codes[][6], uint8_t max_codes)
{
    (void)out_codes;
    (void)max_codes;
    return 0;
}

static bool encode_obd_dtc(const char *code, uint8_t *out_hi, uint8_t *out_lo)
{
    if (!code || !out_hi || !out_lo) return false;
    uint8_t type_bits = 0;
    char c0 = (char)toupper((unsigned char)code[0]);
    if      (c0 == 'P') type_bits = 0U;
    else if (c0 == 'C') type_bits = 1U;
    else if (c0 == 'B') type_bits = 2U;
    else if (c0 == 'U') type_bits = 3U;
    else return false;

    if (code[1] < '0' || code[1] > '3') return false;
    uint8_t d1 = (uint8_t)(code[1] - '0');

    uint8_t nib[3];
    for (int i = 0; i < 3; i++) {
        char ch = (char)toupper((unsigned char)code[2 + i]);
        if (ch >= '0' && ch <= '9')      nib[i] = (uint8_t)(ch - '0');
        else if (ch >= 'A' && ch <= 'F') nib[i] = (uint8_t)(ch - 'A' + 10);
        else return false;
    }

    *out_hi = (uint8_t)((type_bits << 6) | ((d1 & 0x03U) << 4) | (nib[0] & 0x0FU));
    *out_lo = (uint8_t)(((nib[1] & 0x0FU) << 4) | (nib[2] & 0x0FU));
    return true;
}

void gt86_elm327_ctx_init(gt86_elm327_ctx_t *ctx)
{
    if (!ctx) return;
    ctx->echo      = true;
    ctx->linefeed  = false;
    ctx->spaces    = true;
    ctx->headers   = false;
    ctx->header_id = 0x7E0;
    ctx->last_cmd[0] = '\0';
}

void gt86_elm327_update_snapshot(const gt86_elm327_snapshot_t *snap)
{
    if (!snap) return;
    portENTER_CRITICAL(&s_snap_mux);
    s_snap = *snap;
    portEXIT_CRITICAL(&s_snap_mux);
}

static void read_snapshot(gt86_elm327_snapshot_t *out)
{
    portENTER_CRITICAL(&s_snap_mux);
    *out = s_snap;
    portEXIT_CRITICAL(&s_snap_mux);
}

static uint8_t clamp_u8(float v, float lo, float hi)
{
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return (uint8_t)(v + 0.5f);
}

static uint16_t clamp_u16(float v, float lo, float hi)
{
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return (uint16_t)(v + 0.5f);
}

static int hex_val(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static size_t append_str(char *buf, size_t size, size_t pos, const char *s)
{
    if (!s || pos >= size) return pos;
    while (*s && pos + 1 < size) {
        buf[pos++] = *s++;
    }
    buf[pos] = '\0';
    return pos;
}

static size_t append_eol(const gt86_elm327_ctx_t *ctx, char *buf, size_t size, size_t pos)
{
    pos = append_str(buf, size, pos, "\r");
    if (ctx->linefeed) {
        pos = append_str(buf, size, pos, "\n");
    }
    return pos;
}

static size_t format_obd_bytes(const gt86_elm327_ctx_t *ctx,
                               uint16_t resp_id,
                               const uint8_t *bytes,
                               size_t count,
                               char *buf,
                               size_t size,
                               size_t pos)
{
    char tmp[16];
    if (ctx->headers) {
        snprintf(tmp, sizeof(tmp), ctx->spaces ? "%03X %02X " : "%03X%02X",
                 (unsigned)resp_id, (unsigned)count);
        pos = append_str(buf, size, pos, tmp);
    }
    for (size_t i = 0; i < count; i++) {
        snprintf(tmp, sizeof(tmp), (ctx->spaces && i + 1 < count) ? "%02X " : "%02X",
                 (unsigned)bytes[i]);
        pos = append_str(buf, size, pos, tmp);
    }
    return pos;
}

size_t gt86_elm327_process_cmd(gt86_elm327_ctx_t *ctx,
                               const char *cmd_line,
                               char *out_buf,
                               size_t out_size)
{
    if (!ctx || !out_buf || out_size < 16) return 0;

    /* Normalize command: strip spaces & uppercase */
    char clean[32];
    size_t clen = 0;
    if (cmd_line) {
        for (const char *p = cmd_line; *p && clen < sizeof(clean) - 1; p++) {
            unsigned char ch = (unsigned char)*p;
            if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') continue;
            clean[clen++] = (char)toupper(ch);
        }
    }
    clean[clen] = '\0';

    /* Empty CR repeats last command per ELM327 spec */
    if (clen == 0) {
        if (ctx->last_cmd[0] == '\0') {
            size_t pos = append_eol(ctx, out_buf, out_size, 0);
            pos = append_str(out_buf, out_size, pos, ">");
            return pos;
        }
        strncpy(clean, ctx->last_cmd, sizeof(clean) - 1);
        clean[sizeof(clean) - 1] = '\0';
        clen = strlen(clean);
    } else {
        strncpy(ctx->last_cmd, clean, sizeof(ctx->last_cmd) - 1);
        ctx->last_cmd[sizeof(ctx->last_cmd) - 1] = '\0';
    }

    size_t pos = 0;
    out_buf[0] = '\0';

    if (ctx->echo && cmd_line && cmd_line[0] != '\0') {
        pos = append_str(out_buf, out_size, pos, cmd_line);
        pos = append_eol(ctx, out_buf, out_size, pos);
    }

    gt86_elm327_snapshot_t snap;
    read_snapshot(&snap);

    /* ========================================================================
     * 1. AT Commands
     * ======================================================================== */
    if (clen >= 2 && clean[0] == 'A' && clean[1] == 'T') {
        const char *sub = &clean[2];

        if (strcmp(sub, "Z") == 0 || strcmp(sub, "WS") == 0) {
            gt86_elm327_ctx_init(ctx);
            pos = append_eol(ctx, out_buf, out_size, pos);
            pos = append_str(out_buf, out_size, pos, "ELM327 v1.5");
        } else if (strcmp(sub, "I") == 0) {
            pos = append_str(out_buf, out_size, pos, "ELM327 v1.5");
        } else if (strcmp(sub, "@1") == 0) {
            pos = append_str(out_buf, out_size, pos, "GT86-CAN-Logger ELM327");
        } else if (strcmp(sub, "D") == 0) {
            gt86_elm327_ctx_init(ctx);
            pos = append_str(out_buf, out_size, pos, "OK");
        } else if (strcmp(sub, "E0") == 0) {
            ctx->echo = false;
            pos = append_str(out_buf, out_size, pos, "OK");
        } else if (strcmp(sub, "E1") == 0) {
            ctx->echo = true;
            pos = append_str(out_buf, out_size, pos, "OK");
        } else if (strcmp(sub, "L0") == 0) {
            ctx->linefeed = false;
            pos = append_str(out_buf, out_size, pos, "OK");
        } else if (strcmp(sub, "L1") == 0) {
            ctx->linefeed = true;
            pos = append_str(out_buf, out_size, pos, "OK");
        } else if (strcmp(sub, "S0") == 0) {
            ctx->spaces = false;
            pos = append_str(out_buf, out_size, pos, "OK");
        } else if (strcmp(sub, "S1") == 0) {
            ctx->spaces = true;
            pos = append_str(out_buf, out_size, pos, "OK");
        } else if (strcmp(sub, "H0") == 0) {
            ctx->headers = false;
            pos = append_str(out_buf, out_size, pos, "OK");
        } else if (strcmp(sub, "H1") == 0) {
            ctx->headers = true;
            pos = append_str(out_buf, out_size, pos, "OK");
        } else if (strcmp(sub, "DP") == 0) {
            pos = append_str(out_buf, out_size, pos, "AUTO, ISO 15765-4 (CAN 11/500)");
        } else if (strcmp(sub, "DPN") == 0) {
            pos = append_str(out_buf, out_size, pos, "A6");
        } else if (strcmp(sub, "RV") == 0) {
            float v = (snap.battery_volt > 1.0f) ? snap.battery_volt : 12.6f;
            int v10 = (int)(v * 10.0f + 0.5f);
            char vbuf[16];
            snprintf(vbuf, sizeof(vbuf), "%d.%dV", v10 / 10, v10 % 10);
            pos = append_str(out_buf, out_size, pos, vbuf);
        } else if (strncmp(sub, "SH", 2) == 0 && strlen(sub) >= 5) {
            size_t slen = strlen(sub);
            const char *hp = (slen >= 8) ? &sub[slen - 3] : &sub[2];
            int h0 = hex_val(hp[0]);
            int h1 = hex_val(hp[1]);
            int h2 = hex_val(hp[2]);
            if (h0 >= 0 && h1 >= 0 && h2 >= 0) {
                ctx->header_id = (uint16_t)((h0 << 8) | (h1 << 4) | h2);
            }
            pos = append_str(out_buf, out_size, pos, "OK");
        } else {
            /* Accept standard configuration AT commands (ATSP, ATAT, ATST, ATCRA, ATCAF, ATAL, etc.) */
            pos = append_str(out_buf, out_size, pos, "OK");
        }

        pos = append_eol(ctx, out_buf, out_size, pos);
        pos = append_eol(ctx, out_buf, out_size, pos);
        pos = append_str(out_buf, out_size, pos, ">");
        return pos;
    }

    /* ========================================================================
     * 2. Parse Hex OBD-II / Mode 21 Request (strip optional trailing response-count digit)
     * ======================================================================== */
    if (clen >= 2) {
        int m_hi = hex_val(clean[0]);
        int m_lo = hex_val(clean[1]);
        if (m_hi >= 0 && m_lo >= 0) {
            uint8_t mode = (uint8_t)((m_hi << 4) | m_lo);
            uint8_t pid  = 0;
            bool has_pid = false;
            if (clen >= 4) {
                int p_hi = hex_val(clean[2]);
                int p_lo = hex_val(clean[3]);
                if (p_hi >= 0 && p_lo >= 0) {
                    pid = (uint8_t)((p_hi << 4) | p_lo);
                    has_pid = true;
                }
            }

            uint8_t resp[8];
            size_t rlen = 0;
            uint16_t resp_id = (ctx->header_id == 0x7C0) ? 0x7C8 : 0x7E8;

            /* ---- Mode 01: Standard OBD-II Current Data (reject multi-PID clen > 5 so apps fall back cleanly) ---- */
            if (mode == 0x01 && has_pid && clen <= 5) {
                resp[0] = 0x41;
                resp[1] = pid;
                switch (pid) {
                    case 0x00:
                        /* Supported PIDs 01..20: 05, 0C, 0D, 0F, 10, 11, 20 */
                        resp[2] = 0x08; /* 05 */
                        resp[3] = 0x1B; /* 0C, 0D, 0F, 10 */
                        resp[4] = 0x80; /* 11 */
                        resp[5] = 0x01; /* 20 */
                        rlen = 6;
                        break;

                    case 0x20:
                        /* Supported PIDs 21..40: 24, 2F, 34, 40 */
                        resp[2] = 0x10; /* 24 */
                        resp[3] = 0x02; /* 2F */
                        resp[4] = 0x10; /* 34 */
                        resp[5] = 0x01; /* 40 */
                        rlen = 6;
                        break;

                    case 0x40:
                        /* Supported PIDs 41..60: 42, 44, 46, 5C */
                        resp[2] = 0x54; /* 42, 44, 46 */
                        resp[3] = 0x00;
                        resp[4] = 0x00;
                        resp[5] = 0x10; /* 5C (Oil Temp) */
                        rlen = 6;
                        break;

                    case 0x05: /* Coolant Temp */
                        resp[2] = clamp_u8(snap.water_temp_c + 40.0f, 0.0f, 255.0f);
                        rlen = 3;
                        break;

                    case 0x0C: { /* Engine RPM (raw = rpm * 4, clamped to 16-bit) */
                        uint32_t raw32 = (uint32_t)snap.rpm * 4U;
                        uint16_t raw = (raw32 > 65535U) ? 65535U : (uint16_t)raw32;
                        resp[2] = (uint8_t)(raw >> 8);
                        resp[3] = (uint8_t)(raw & 0xFF);
                        rlen = 4;
                        break;
                    }

                    case 0x0D: /* Vehicle Speed (km/h) */
                        resp[2] = clamp_u8(snap.speed_kmh, 0.0f, 255.0f);
                        rlen = 3;
                        break;

                    case 0x0F: /* Intake Air Temp */
                        resp[2] = clamp_u8(snap.intake_temp_c + 40.0f, 0.0f, 255.0f);
                        rlen = 3;
                        break;

                    case 0x10: { /* MAF Air Flow Rate (g/s * 100) */
                        uint16_t raw = clamp_u16(snap.maf_gps * 100.0f, 0.0f, 65535.0f);
                        resp[2] = (uint8_t)(raw >> 8);
                        resp[3] = (uint8_t)(raw & 0xFF);
                        rlen = 4;
                        break;
                    }

                    case 0x11: /* Throttle Position (%) */
                        resp[2] = clamp_u8(snap.throttle_pct * 2.55f, 0.0f, 255.0f);
                        rlen = 3;
                        break;

                    case 0x24:
                    case 0x34: { /* Measured Wideband Lambda / AFR */
                        if (snap.r_afr <= 0.0f) {
                            break; /* Unavailable -> NO DATA */
                        }
                        uint16_t raw = clamp_u16((snap.r_afr / 14.7f) * 32768.0f, 0.0f, 65535.0f);
                        resp[2] = (uint8_t)(raw >> 8);
                        resp[3] = (uint8_t)(raw & 0xFF);
                        resp[4] = 0x80;
                        resp[5] = 0x00;
                        rlen = 6;
                        break;
                    }

                    case 0x2F: /* Fuel Tank Level (%) */
                        resp[2] = clamp_u8(snap.fuel_level_pct * 2.55f, 0.0f, 255.0f);
                        rlen = 3;
                        break;

                    case 0x42: { /* Control Module Voltage (mV) */
                        uint16_t mv = clamp_u16(snap.battery_volt * 1000.0f, 0.0f, 65535.0f);
                        resp[2] = (uint8_t)(mv >> 8);
                        resp[3] = (uint8_t)(mv & 0xFF);
                        rlen = 4;
                        break;
                    }

                    case 0x44: { /* Commanded Equivalence Ratio / AFR */
                        if (snap.c_afr <= 0.0f) {
                            break; /* Unavailable -> NO DATA */
                        }
                        uint16_t raw = clamp_u16((snap.c_afr / 14.7f) * 32768.0f, 0.0f, 65535.0f);
                        resp[2] = (uint8_t)(raw >> 8);
                        resp[3] = (uint8_t)(raw & 0xFF);
                        rlen = 4;
                        break;
                    }

                    case 0x46: /* Ambient Air Temp */
                        resp[2] = clamp_u8(snap.ambient_temp_c + 40.0f, 0.0f, 255.0f);
                        rlen = 3;
                        break;

                    case 0x5C: /* Engine Oil Temp (Standard OBD-II) */
                        resp[2] = clamp_u8(snap.oil_temp_c + 40.0f, 0.0f, 255.0f);
                        rlen = 3;
                        break;

                    default:
                        break;
                }
            }
            /* ---- Mode 21: Toyota / GT86 Custom PIDs ---- */
            else if (mode == 0x21 && has_pid) {
                resp[0] = 0x61;
                resp[1] = pid;
                switch (pid) {
                    case 0x29: /* Combination Meter Fuel Level (A = 0..100%, L = A*50/100) */
                        resp_id = 0x7C8;
                        resp[2] = clamp_u8(snap.fuel_level_pct, 0.0f, 100.0f);
                        rlen = 3;
                        break;

                    case 0x01: /* Engine Oil Temp (A - 40 C) */
                        resp[2] = clamp_u8(snap.oil_temp_c + 40.0f, 0.0f, 255.0f);
                        rlen = 3;
                        break;

                    case 0xF0: { /* Steering Angle: (((A*256)+B) - 7200) / 10 deg */
                        uint16_t raw = clamp_u16(snap.steering_deg * 10.0f + 7200.0f, 0.0f, 14400.0f);
                        resp[2] = (uint8_t)(raw >> 8);
                        resp[3] = (uint8_t)(raw & 0xFF);
                        rlen = 4;
                        break;
                    }

                    case 0xF1: { /* Brake Pressure: ((A*256)+B) / 10 bar */
                        uint16_t raw = clamp_u16(snap.brake_bar * 10.0f, 0.0f, 65535.0f);
                        resp[2] = (uint8_t)(raw >> 8);
                        resp[3] = (uint8_t)(raw & 0xFF);
                        rlen = 4;
                        break;
                    }

                    case 0xF2: /* 4-Wheel Speeds: A=FL, B=FR, C=RL, D=RR (km/h) */
                        resp[2] = clamp_u8(snap.wheel_fl_kmh, 0.0f, 255.0f);
                        resp[3] = clamp_u8(snap.wheel_fr_kmh, 0.0f, 255.0f);
                        resp[4] = clamp_u8(snap.wheel_rl_kmh, 0.0f, 255.0f);
                        resp[5] = clamp_u8(snap.wheel_rr_kmh, 0.0f, 255.0f);
                        rlen = 6;
                        break;

                    case 0xF3: /* TRC/VDC Status: A=trc_mode(0..4), B=active_flags(bit0:ABS,1:TRC,2:VDC) */
                        resp[2] = snap.trc_mode;
                        resp[3] = snap.chassis_flags;
                        rlen = 4;
                        break;

                    case 0xF4: { /* Oil Pressure: ((A*256)+B) / 100 bar (0 when no sensor) */
                        float bar = (snap.oil_press_bar > 0.0f) ? snap.oil_press_bar : 0.0f;
                        uint16_t raw = clamp_u16(bar * 100.0f, 0.0f, 65535.0f);
                        resp[2] = (uint8_t)(raw >> 8);
                        resp[3] = (uint8_t)(raw & 0xFF);
                        rlen = 4;
                        break;
                    }

                    case 0xF5: /* Estimated Gear: 0=N, 1..6=1st..6th, 7=R */
                        resp[2] = snap.gear;
                        rlen = 3;
                        break;

                    default:
                        break;
                }
            }
            /* ---- Mode 03: Stored DTCs (ISO 15765-4 single-frame: max 2 DTCs -> 6 bytes <= 7-byte SF PCI) ---- */
            else if (mode == 0x03) {
                char codes[2][6];
                uint8_t raw_cnt = gt86_elm327_get_stored_dtcs(codes, 2U);
                if (raw_cnt > 2U) raw_cnt = 2U;
                resp[0] = 0x43;
                uint8_t enc_cnt = 0;
                for (uint8_t i = 0; i < raw_cnt; i++) {
                    uint8_t hi = 0, lo = 0;
                    if (encode_obd_dtc(codes[i], &hi, &lo)) {
                        resp[2U + enc_cnt * 2U]      = hi;
                        resp[2U + enc_cnt * 2U + 1U] = lo;
                        enc_cnt++;
                    }
                }
                resp[1] = enc_cnt;
                rlen = 2U + (size_t)enc_cnt * 2U;
            }

            if (rlen > 0) {
                pos = format_obd_bytes(ctx, resp_id, resp, rlen, out_buf, out_size, pos);
                pos = append_eol(ctx, out_buf, out_size, pos);
                pos = append_eol(ctx, out_buf, out_size, pos);
                pos = append_str(out_buf, out_size, pos, ">");
                return pos;
            }
        }
    }

    /* Unsupported command / PID */
    pos = append_str(out_buf, out_size, pos, "NO DATA");
    pos = append_eol(ctx, out_buf, out_size, pos);
    pos = append_eol(ctx, out_buf, out_size, pos);
    pos = append_str(out_buf, out_size, pos, ">");
    return pos;
}
