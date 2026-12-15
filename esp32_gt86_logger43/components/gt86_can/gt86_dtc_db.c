/**
 * @file gt86_dtc_db.c
 * @brief SPIFFS DTC Dictionary (3-Tier Lookup) & DTC Scan History Logger
 */

#include "gt86_dtc_db.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <sys/stat.h>
#include "esp_log.h"
#include "esp_spiffs.h"
#include "esp_timer.h"

static const char *TAG = "gt86_dtc_db";

#define GT86_DTC_HIST_PATH      "/storage/dtc_hist.txt"
#define GT86_DTC_HIST_MAX_BYTES 16384

static bool s_spiffs_mounted = false;

typedef struct {
    const char *code;
    const char *ko;
    const char *en;
} gt86_dtc_entry_t;

/* Built-in sorted SAE J2012 + GT86/FA20 DTC dictionary (strictly ASCII ascending by code) */
static const gt86_dtc_entry_t s_builtin_dtc_db[] = {
    /* Body / SRS Airbag & Seatbelt (Bxxxx) */
    { "B1801", "운전석 에어백(D-Squib) 회로 단선",         "Driving Side Squib Circuit Open" },
    { "B1806", "조수석 에어백(P-Squib) 회로 단선",         "Passenger Side Squib Circuit Open" },
    { "B1811", "운전석 듀얼스테이지 에어백 2단 단선",       "Driver Dual Stage Squib 2nd Open" },
    { "B1821", "운전석 사이드 에어백 회로 단선",           "Driver Side Airbag Squib Open" },
    { "B1826", "조수석 사이드 에어백 회로 단선",           "Passenger Side Airbag Squib Open" },
    { "B1861", "운전석 무릎 에어백 회로 단선",             "Driver Knee Airbag Squib Open" },
    { "B1901", "운전석 시트벨트 프리텐셔너 단선",          "Driver Pretensioner Squib Open" },

    /* Chassis / ABS / VSC / Wheel Speed / EPS (Cxxxx) */
    { "C1201", "엔진 제어 계통 이상(VSC 연동)",            "Engine Control System Malfunction" },
    { "C1223", "ABS 제어 시스템 이상",                     "ABS Control System Malfunction" },
    { "C1241", "ABS/VSC 전원 전압 저하 또는 과전압",       "Low or High Power Supply Voltage" },
    { "C1246", "마스터 실린더 압력 센서 이상",             "Master Cylinder Pressure Sensor" },
    { "C1249", "브레이크 스톱 램프 스위치 단선",           "Stop Light Switch Circuit Open" },
    { "C1290", "조향각 센서 영점 보정 이상",               "Steering Angle Sensor Zero Point" },
    { "C1401", "전방 우측(FR) 휠스피드 센서 이상",         "Front Right Speed Sensor Malfunction" },
    { "C1402", "전방 좌측(FL) 휠스피드 센서 이상",         "Front Left Speed Sensor Malfunction" },
    { "C1403", "후방 우측(RR) 휠스피드 센서 이상",         "Rear Right Speed Sensor Malfunction" },
    { "C1404", "후방 좌측(RL) 휠스피드 센서 이상",         "Rear Left Speed Sensor Malfunction" },
    { "C1405", "전방 우측(FR) 휠스피드 회로 단선/단락",    "Front Right Speed Sensor Open/Short" },
    { "C1406", "전방 좌측(FL) 휠스피드 회로 단선/단락",    "Front Left Speed Sensor Open/Short" },
    { "C1407", "후방 우측(RR) 휠스피드 회로 단선/단락",    "Rear Right Speed Sensor Open/Short" },
    { "C1408", "후방 좌측(RL) 휠스피드 회로 단선/단락",    "Rear Left Speed Sensor Open/Short" },
    { "C1411", "전방 우측(FR) 휠스피드 신호 이상",         "Front Right Speed Sensor Signal" },
    { "C1412", "전방 좌측(FL) 휠스피드 신호 이상",         "Front Left Speed Sensor Signal" },
    { "C1413", "후방 우측(RR) 휠스피드 신호 이상",         "Rear Right Speed Sensor Signal" },
    { "C1414", "후방 좌측(RL) 휠스피드 신호 이상",         "Rear Left Speed Sensor Signal" },
    { "C1417", "요레이트/G센서 신호 이상",                 "Yaw Rate / Deceleration Sensor" },
    { "C1515", "EPS 토크 센서 영점 보정 미완료",           "EPS Torque Sensor Zero Point Unset" },
    { "C1552", "EPS PIG 전원 전압 이상",                   "EPS PIG Power Supply Voltage" },
    { "C1554", "EPS 파워 릴레이 이상",                     "EPS Power Supply Relay Malfunction" },
    { "C1555", "EPS 모터 릴레이 이상",                     "EPS Motor Relay Malfunction" },

    /* Powertrain: Camshaft / Crankshaft / VVT / O2 Heater / Fuel Pressure (P00xx) */
    { "P0010", "뱅크1 흡기 캠샤프트(OCV) 회로 이상",       "Bank 1 Intake Cam Actuator Circuit" },
    { "P0011", "뱅크1 흡기 캠 타이밍 과진각(VVT)",         "Bank 1 Intake Cam Over-Advanced" },
    { "P0012", "뱅크1 흡기 캠 타이밍 과지각(VVT)",         "Bank 1 Intake Cam Over-Retarded" },
    { "P0013", "뱅크1 배기 캠샤프트(OCV) 회로 이상",       "Bank 1 Exhaust Cam Actuator Circuit" },
    { "P0014", "뱅크1 배기 캠 타이밍 과진각(VVT)",         "Bank 1 Exhaust Cam Over-Advanced" },
    { "P0015", "뱅크1 배기 캠 타이밍 과지각(VVT)",         "Bank 1 Exhaust Cam Over-Retarded" },
    { "P0016", "크랭크-뱅크1 흡기 캠 상관관계 이상",       "Crank-Cam Correlation Bank 1 Sen A" },
    { "P0017", "크랭크-뱅크1 배기 캠 상관관계 이상",       "Crank-Cam Correlation Bank 1 Sen B" },
    { "P0018", "크랭크-뱅크2 흡기 캠 상관관계 이상",       "Crank-Cam Correlation Bank 2 Sen A" },
    { "P0019", "크랭크-뱅크2 배기 캠 상관관계 이상",       "Crank-Cam Correlation Bank 2 Sen B" },
    { "P0020", "뱅크2 흡기 캠샤프트(OCV) 회로 이상",       "Bank 2 Intake Cam Actuator Circuit" },
    { "P0021", "뱅크2 흡기 캠 타이밍 과진각(VVT)",         "Bank 2 Intake Cam Over-Advanced" },
    { "P0022", "뱅크2 흡기 캠 타이밍 과지각(VVT)",         "Bank 2 Intake Cam Over-Retarded" },
    { "P0023", "뱅크2 배기 캠샤프트(OCV) 회로 이상",       "Bank 2 Exhaust Cam Actuator Circuit" },
    { "P0024", "뱅크2 배기 캠 타이밍 과진각(VVT)",         "Bank 2 Exhaust Cam Over-Advanced" },
    { "P0025", "뱅크2 배기 캠 타이밍 과지각(VVT)",         "Bank 2 Exhaust Cam Over-Retarded" },
    { "P0030", "A/F 센서(B1S1) 히터 제어 회로 이상",       "HO2S Heater Control Circuit B1S1" },
    { "P0031", "A/F 센서(B1S1) 히터 회로 저전압",          "HO2S Heater Circuit Low B1S1" },
    { "P0032", "A/F 센서(B1S1) 히터 회로 고전압",          "HO2S Heater Circuit High B1S1" },
    { "P0037", "산소센서(B1S2) 히터 회로 저전압",          "HO2S Heater Circuit Low B1S2" },
    { "P0038", "산소센서(B1S2) 히터 회로 고전압",          "HO2S Heater Circuit High B1S2" },
    { "P0068", "MAP/MAF-스로틀 위치 상관관계 이상",        "MAP/MAF Throttle Position Correlation" },
    { "P0087", "고압 연료 레일 압력 너무 낮음(DI)",        "Fuel Rail/System Pressure Too Low" },
    { "P0088", "고압 연료 레일 압력 너무 높음(DI)",        "Fuel Rail/System Pressure Too High" },

    /* Powertrain: Fuel / Air Metering & O2 / Trim (P01xx) */
    { "P0100", "공기유량센서(MAF) 회로 이상",              "MAF Sensor Circuit Malfunction" },
    { "P0101", "공기유량센서(MAF) 범위/성능 이상",         "MAF Circuit Range/Performance" },
    { "P0102", "공기유량센서(MAF) 입력 저전압",            "MAF Circuit Low Input" },
    { "P0103", "공기유량센서(MAF) 입력 고전압",            "MAF Circuit High Input" },
    { "P0106", "흡기압력센서(MAP) 범위/성능 이상",         "MAP/Baro Circuit Range/Performance" },
    { "P0107", "흡기압력센서(MAP) 입력 저전압",            "MAP/Baro Circuit Low Input" },
    { "P0108", "흡기압력센서(MAP) 입력 고전압",            "MAP/Baro Circuit High Input" },
    { "P0110", "흡기온도센서(IAT) 회로 이상",              "Intake Air Temp Sensor 1 Circuit" },
    { "P0112", "흡기온도센서(IAT) 입력 저전압",            "Intake Air Temp Sensor 1 Low" },
    { "P0113", "흡기온도센서(IAT) 입력 고전압",            "Intake Air Temp Sensor 1 High" },
    { "P0115", "냉각수온도센서(ECT) 회로 이상",            "Engine Coolant Temp Circuit" },
    { "P0116", "냉각수온도센서(ECT) 범위/성능 이상",       "Engine Coolant Temp Range/Perf" },
    { "P0117", "냉각수온도센서(ECT) 입력 저전압",          "Engine Coolant Temp Circuit Low" },
    { "P0118", "냉각수온도센서(ECT) 입력 고전압",          "Engine Coolant Temp Circuit High" },
    { "P0120", "스로틀 포지션 센서(TPS A) 회로 이상",      "Throttle Position Sensor A Circuit" },
    { "P0121", "스로틀 포지션 센서(TPS A) 성능 이상",      "Throttle Position Sensor A Range" },
    { "P0122", "스로틀 포지션 센서(TPS A) 저전압",         "Throttle Position Sensor A Low" },
    { "P0123", "스로틀 포지션 센서(TPS A) 고전압",         "Throttle Position Sensor A High" },
    { "P0125", "폐루프 연료제어용 냉각수온 미달",          "Insufficient Coolant Temp for CL" },
    { "P0128", "서모스탯 개방 고착(냉각수온 저하)",        "Coolant Thermostat Below Reg Temp" },
    { "P0130", "A/F 산소센서(B1S1) 회로 이상",             "O2 Sensor Circuit Bank 1 Sensor 1" },
    { "P0131", "A/F 산소센서(B1S1) 저전압",                "O2 Sensor Circuit Low B1S1" },
    { "P0132", "A/F 산소센서(B1S1) 고전압",                "O2 Sensor Circuit High B1S1" },
    { "P0133", "A/F 산소센서(B1S1) 응답 지연",             "O2 Sensor Slow Response B1S1" },
    { "P0134", "A/F 산소센서(B1S1) 신호 없음",             "O2 Sensor No Activity B1S1" },
    { "P0136", "후단 산소센서(B1S2) 회로 이상",            "O2 Sensor Circuit Bank 1 Sensor 2" },
    { "P0137", "후단 산소센서(B1S2) 저전압",               "O2 Sensor Circuit Low B1S2" },
    { "P0138", "후단 산소센서(B1S2) 고전압",               "O2 Sensor Circuit High B1S2" },
    { "P0140", "후단 산소센서(B1S2) 신호 없음",            "O2 Sensor No Activity B1S2" },
    { "P0141", "후단 산소센서(B1S2) 히터 이상",            "O2 Sensor Heater Circuit B1S2" },
    { "P0171", "연료 시스템 희박(뱅크1 Lean)",             "System Too Lean (Bank 1)" },
    { "P0172", "연료 시스템 농후(뱅크1 Rich)",             "System Too Rich (Bank 1)" },
    { "P0174", "연료 시스템 희박(뱅크2 Lean)",             "System Too Lean (Bank 2)" },
    { "P0175", "연료 시스템 농후(뱅크2 Rich)",             "System Too Rich (Bank 2)" },
    { "P0190", "연료 레일 압력 센서 회로 이상",            "Fuel Rail Pressure Sensor Circuit" },
    { "P0191", "연료 레일 압력 센서 범위/성능 이상",       "Fuel Rail Pressure Sensor Range" },
    { "P0192", "연료 레일 압력 센서 저전압",               "Fuel Rail Pressure Sensor Low" },
    { "P0193", "연료 레일 압력 센서 고전압",               "Fuel Rail Pressure Sensor High" },

    /* Powertrain: Injectors & TPS B (P02xx) */
    { "P0201", "1번 실린더 인젝터 회로 이상",              "Cylinder 1 Injector Circuit" },
    { "P0202", "2번 실린더 인젝터 회로 이상",              "Cylinder 2 Injector Circuit" },
    { "P0203", "3번 실린더 인젝터 회로 이상",              "Cylinder 3 Injector Circuit" },
    { "P0204", "4번 실린더 인젝터 회로 이상",              "Cylinder 4 Injector Circuit" },
    { "P0220", "스로틀 포지션 센서(TPS B) 회로 이상",      "Throttle Position Sensor B Circuit" },
    { "P0222", "스로틀 포지션 센서(TPS B) 저전압",         "Throttle Position Sensor B Low" },
    { "P0223", "스로틀 포지션 센서(TPS B) 고전압",         "Throttle Position Sensor B High" },

    /* Powertrain: Ignition / Misfire / Knock / CKP / CMP (P03xx) */
    { "P0300", "랜덤/다기통 실화 감지(Misfire)",           "Random/Multiple Cylinder Misfire" },
    { "P0301", "1번 실린더 실화 감지",                     "Cylinder 1 Misfire Detected" },
    { "P0302", "2번 실린더 실화 감지",                     "Cylinder 2 Misfire Detected" },
    { "P0303", "3번 실린더 실화 감지",                     "Cylinder 3 Misfire Detected" },
    { "P0304", "4번 실린더 실화 감지",                     "Cylinder 4 Misfire Detected" },
    { "P0325", "노크 센서 1(뱅크1) 회로 이상",             "Knock Sensor 1 Circuit (Bank 1)" },
    { "P0327", "노크 센서 1(뱅크1) 저전압",                "Knock Sensor 1 Circuit Low B1" },
    { "P0328", "노크 센서 1(뱅크1) 고전압",                "Knock Sensor 1 Circuit High B1" },
    { "P0330", "노크 센서 2(뱅크2) 회로 이상",             "Knock Sensor 2 Circuit (Bank 2)" },
    { "P0332", "노크 센서 2(뱅크2) 저전압",                "Knock Sensor 2 Circuit Low B2" },
    { "P0335", "크랭크 포지션 센서(CKP) 회로 이상",        "Crankshaft Position Sensor A" },
    { "P0336", "크랭크 포지션 센서(CKP) 신호 이상",        "Crankshaft Position Sensor A Range" },
    { "P0340", "뱅크1 흡기 캠센서(CMP) 회로 이상",         "Camshaft Position Sensor A Bank 1" },
    { "P0341", "뱅크1 흡기 캠센서(CMP) 성능 이상",         "Camshaft Pos Sensor A B1 Range" },
    { "P0345", "뱅크2 흡기 캠센서(CMP) 회로 이상",         "Camshaft Position Sensor A Bank 2" },
    { "P0346", "뱅크2 흡기 캠센서(CMP) 성능 이상",         "Camshaft Pos Sensor A B2 Range" },
    { "P0351", "1번 점화코일(IGT1) 회로 이상",             "Ignition Coil A Primary/Secondary" },
    { "P0352", "2번 점화코일(IGT2) 회로 이상",             "Ignition Coil B Primary/Secondary" },
    { "P0353", "3번 점화코일(IGT3) 회로 이상",             "Ignition Coil C Primary/Secondary" },
    { "P0354", "4번 점화코일(IGT4) 회로 이상",             "Ignition Coil D Primary/Secondary" },
    { "P0365", "뱅크1 배기 캠센서(CMP B) 회로 이상",       "Camshaft Position Sensor B Bank 1" },
    { "P0390", "뱅크2 배기 캠센서(CMP B) 회로 이상",       "Camshaft Position Sensor B Bank 2" },

    /* Powertrain: Catalyst & EVAP (P04xx) */
    { "P0420", "촉매 정화 효율 저하(뱅크1)",               "Catalyst System Efficiency Below" },
    { "P0440", "증발가스(EVAP) 제어 계통 이상",            "Evaporative Emission System" },
    { "P0441", "EVAP 퍼지 유량 이상",                      "EVAP Incorrect Purge Flow" },
    { "P0442", "EVAP 시스템 미세 누설 감지",               "EVAP System Small Leak Detected" },
    { "P0443", "EVAP 퍼지 밸브 회로 이상",                 "EVAP Purge Control Valve Circuit" },
    { "P0446", "EVAP 벤트 제어 회로 이상",                 "EVAP Vent Control Circuit" },
    { "P0451", "EVAP 압력 센서 범위/성능 이상",            "EVAP Pressure Sensor Range/Perf" },
    { "P0452", "EVAP 압력 센서 입력 저전압",               "EVAP Pressure Sensor Low Input" },
    { "P0453", "EVAP 압력 센서 입력 고전압",               "EVAP Pressure Sensor High Input" },
    { "P0455", "EVAP 시스템 대량 누설 감지",               "EVAP System Gross Leak Detected" },
    { "P0456", "EVAP 시스템 극미세 누설 감지",             "EVAP System Very Small Leak" },

    /* Powertrain: VSS / Idle / Voltage (P05xx) */
    { "P0500", "차속 센서(VSS) 신호 이상",                 "Vehicle Speed Sensor A" },
    { "P0504", "브레이크 스위치 A/B 상관관계 이상",        "Brake Switch A/B Correlation" },
    { "P0505", "아이들 공기 제어(IAC) 시스템 이상",        "Idle Air Control System" },
    { "P0506", "아이들 RPM 목표치보다 낮음",               "Idle Control RPM Lower Expected" },
    { "P0507", "아이들 RPM 목표치보다 높음",               "Idle Control RPM Higher Expected" },
    { "P0560", "시스템 배터리 전압 이상",                  "System Voltage Malfunction" },
    { "P0562", "시스템 배터리 전압 저하",                  "System Voltage Low" },
    { "P0563", "시스템 배터리 전압 과다",                  "System Voltage High" },

    /* Powertrain: ECU / TCM (P06xx - P07xx) */
    { "P0600", "ECU 시리얼 통신 링크 이상",                "Serial Communication Link" },
    { "P0604", "ECU 내부 RAM 메모리 오류",                 "Internal Control Module RAM Error" },
    { "P0605", "ECU 내부 ROM 체크섬 오류",                 "Internal Control Module ROM Error" },
    { "P0606", "ECU 메인 프로세서 오류",                   "ECM/PCM Processor Fault" },
    { "P0607", "ECU 제어 모듈 성능 이상",                  "Control Module Performance" },
    { "P0630", "ECU 차대번호(VIN) 미입력/불일치",          "VIN Not Programmed or Mismatch" },
    { "P0700", "변속기 제어 모듈(TCM) 고장 요청",          "Transmission Control System MIL" },
    { "P0705", "변속기 레인지 센서(인히비터) 이상",        "Transmission Range Sensor Circuit" },
    { "P0710", "변속기 오일 온도 센서(TFT) 이상",          "Transmission Fluid Temp Sensor A" },
    { "P0715", "변속기 입력축 속도 센서 이상",             "Input/Turbine Speed Sensor A" },
    { "P0720", "변속기 출력축 속도 센서 이상",             "Output Speed Sensor Circuit" },

    /* GT86 / FA20 Specific & Common P1xxx / P2xxx Codes */
    { "P1170", "D-4S 포트/직분사 연료계통 이상(FA20)",     "Fuel System / Port-DI Switching" },
    { "P117B", "D-4S 직분사(DI) 인젝터 성능 이상",         "Direct Injection Performance Fault" },
    { "P119F", "고압 연료 펌프(HPFP) 제어 이상",           "High Pressure Fuel Pump Control" },
    { "P1235", "고압 연료 펌프 솔레노이드 회로 이상",      "HPFP Control Valve Circuit" },
    { "P1604", "시동성 불량 감지(Startability)",           "Startability Malfunction" },
    { "P2102", "전자 스로틀(ETCS) 모터 회로 저전압",       "Throttle Actuator Motor Circuit Low" },
    { "P2103", "전자 스로틀(ETCS) 모터 회로 고전압",       "Throttle Actuator Motor Circuit High" },
    { "P2109", "스로틀 밸브 최소 개도 학습 이상",          "Throttle Valve Minimum Stop Perf" },
    { "P2119", "전자 스로틀 밸브 리턴 스프링 이상",        "Throttle Actuator Control Range" },
    { "P2122", "가속페달 센서(APP D) 저전압",              "Accel Pedal Position Sensor D Low" },
    { "P2123", "가속페달 센서(APP D) 고전압",              "Accel Pedal Position Sensor D High" },
    { "P2127", "가속페달 센서(APP E) 저전압",              "Accel Pedal Position Sensor E Low" },
    { "P2128", "가속페달 센서(APP E) 고전압",              "Accel Pedal Position Sensor E High" },
    { "P2135", "스로틀 센서 A/B 전압 상관관계 이상",       "TPS Sensor A/B Voltage Correlation" },
    { "P2138", "가속페달 센서 D/E 상관관계 이상",          "APP Sensor D/E Voltage Correlation" },
    { "P2195", "A/F 센서(B1S1) 희박 고착(Lean)",           "O2 Sensor Signal Stuck Lean B1S1" },
    { "P2196", "A/F 센서(B1S1) 농후 고착(Rich)",           "O2 Sensor Signal Stuck Rich B1S1" },
    { "P2270", "후단 산소센서(B1S2) 희박 고착",            "O2 Sensor Signal Stuck Lean B1S2" },
    { "P2271", "후단 산소센서(B1S2) 농후 고착",            "O2 Sensor Signal Stuck Rich B1S2" },

    /* Network / CAN Communication (Uxxxx) */
    { "U0073", "CAN 통신 버스 오프(Bus Off)",              "Control Module Comm Bus A Off" },
    { "U0100", "엔진 ECU(ECM/PCM) 통신 두절",              "Lost Comm With ECM/PCM A" },
    { "U0101", "변속기 제어기(TCM) 통신 두절",             "Lost Comm With TCM" },
    { "U0122", "ABS/VSC 제어 모듈 통신 두절",              "Lost Comm With Vehicle Dynamics" },
    { "U0123", "요레이트 센서 모듈 통신 두절",             "Lost Comm With Yaw Rate Sensor" },
    { "U0124", "횡가속도(G) 센서 모듈 통신 두절",          "Lost Comm With Lateral Accel Sensor" },
    { "U0126", "조향각 센서 모듈(SAS) 통신 두절",          "Lost Comm With Steering Angle Sensor" },
    { "U0129", "브레이크 제어 모듈(ABS) 통신 두절",        "Lost Comm With Brake System Module" },
    { "U0131", "전동 파워스티어링(EPS) 통신 두절",         "Lost Comm With Power Steering EPS" },
    { "U0140", "바디 제어 모듈(BIU/BCM) 통신 두절",        "Lost Comm With Body Control Module" },
    { "U0151", "에어백 제어 모듈(SRS) 통신 두절",          "Lost Comm With Restraints Control" },
    { "U0155", "계기판 클러스터(Meter) 통신 두절",         "Lost Comm With Instrument Panel" },
};

static const size_t s_builtin_dtc_count = sizeof(s_builtin_dtc_db) / sizeof(s_builtin_dtc_db[0]);

esp_err_t gt86_dtc_db_init(void)
{
    if (s_spiffs_mounted) {
        return ESP_OK;
    }

    esp_vfs_spiffs_conf_t conf = {
        .base_path              = "/storage",
        .partition_label        = "storage",
        .max_files              = 4,
        .format_if_mount_failed = true,
    };

    esp_err_t ret = esp_vfs_spiffs_register(&conf);
    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Failed to mount or format SPIFFS partition 'storage'");
        } else if (ret == ESP_ERR_NOT_FOUND) {
            ESP_LOGE(TAG, "SPIFFS partition 'storage' not found");
        } else {
            ESP_LOGE(TAG, "SPIFFS init failed: %s", esp_err_to_name(ret));
        }
        return ret;
    }

    size_t total = 0, used = 0;
    if (esp_spiffs_info("storage", &total, &used) == ESP_OK) {
        ESP_LOGI(TAG, "SPIFFS '/storage' mounted (total=%u KB, used=%u KB)",
                 (unsigned)(total / 1024), (unsigned)(used / 1024));
    }
    s_spiffs_mounted = true;
    return ESP_OK;
}

static void copy_str(char *dst, size_t sz, const char *src)
{
    if (!dst || sz == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    snprintf(dst, sz, "%s", src);
}

/* Search a TSV file (CODE\tKO\tEN) for an exact 5-char uppercase DTC code */
static bool lookup_tsv_file(const char *path, const char *code_upper,
                            char *ko_out, size_t ko_sz,
                            char *en_out, size_t en_sz)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        return false;
    }

    char line[256];
    bool found = false;
    while (fgets(line, sizeof(line), f) != NULL) {
        /* Strip trailing CR/LF */
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
            line[--len] = '\0';
        }
        if (len < 5 || line[0] == '#') continue;

        char *tab1 = strchr(line, '\t');
        if (!tab1 || (tab1 - line) != 5) continue;

        /* Case-insensitive compare for 5-char code */
        bool match = true;
        for (int i = 0; i < 5; i++) {
            if (toupper((unsigned char)line[i]) != (unsigned char)code_upper[i]) {
                match = false;
                break;
            }
        }
        if (!match) continue;

        char *ko_str = tab1 + 1;
        char *tab2 = strchr(ko_str, '\t');
        const char *en_str = "";
        if (tab2) {
            *tab2 = '\0';
            en_str = tab2 + 1;
        }
        copy_str(ko_out, ko_sz, ko_str);
        copy_str(en_out, en_sz, en_str);
        found = true;
        break;
    }

    fclose(f);
    return found;
}

static void fallback_classify(const char *code_upper,
                              char *ko_out, size_t ko_sz,
                              char *en_out, size_t en_sz)
{
    char pfx = code_upper[0];
    char d1  = code_upper[1];
    char d2  = code_upper[2];

    if (pfx == 'P') {
        if (d1 == '0') {
            switch (d2) {
                case '0':
                case '1':
                case '2':
                    copy_str(ko_out, ko_sz, "연료/공기 계량 계통 이상");
                    copy_str(en_out, en_sz, "Fuel & Air Metering System Fault");
                    return;
                case '3':
                    copy_str(ko_out, ko_sz, "점화/실화 계통 이상");
                    copy_str(en_out, en_sz, "Ignition / Misfire System Fault");
                    return;
                case '4':
                    copy_str(ko_out, ko_sz, "배기/촉매/EVAP 계통 이상");
                    copy_str(en_out, en_sz, "Auxiliary Emission / EVAP Fault");
                    return;
                case '5':
                    copy_str(ko_out, ko_sz, "차속/아이들 제어 이상");
                    copy_str(en_out, en_sz, "Vehicle Speed / Idle Control Fault");
                    return;
                case '6':
                    copy_str(ko_out, ko_sz, "ECU 제어 모듈/출력 회로 이상");
                    copy_str(en_out, en_sz, "ECU / Computer Output Circuit Fault");
                    return;
                case '7':
                case '8':
                case '9':
                    copy_str(ko_out, ko_sz, "변속기 계통 이상");
                    copy_str(en_out, en_sz, "Transmission System Fault");
                    return;
                default:
                    break;
            }
        }
        copy_str(ko_out, ko_sz, "파워트레인(제조사 확장) 계통 이상");
        copy_str(en_out, en_sz, "Manufacturer Powertrain Fault");
    } else if (pfx == 'C') {
        copy_str(ko_out, ko_sz, "섀시/ABS/VSC 계통 이상");
        copy_str(en_out, en_sz, "Chassis / ABS / VSC System Fault");
    } else if (pfx == 'B') {
        copy_str(ko_out, ko_sz, "바디/에어백(SRS) 계통 이상");
        copy_str(en_out, en_sz, "Body / SRS Airbag System Fault");
    } else if (pfx == 'U') {
        copy_str(ko_out, ko_sz, "CAN 통신 네트워크 이상");
        copy_str(en_out, en_sz, "CAN Network Communication Fault");
    } else {
        copy_str(ko_out, ko_sz, "알 수 없는 고장코드");
        copy_str(en_out, en_sz, "Unknown Diagnostic Trouble Code");
    }
}

void gt86_dtc_db_lookup(const char *code, char *ko_out, size_t ko_sz,
                        char *en_out, size_t en_sz)
{
    if (!code || strlen(code) < 5) {
        copy_str(ko_out, ko_sz, "유효하지 않은 코드");
        copy_str(en_out, en_sz, "Invalid DTC Code");
        return;
    }

    char code_upper[6];
    for (int i = 0; i < 5; i++) {
        code_upper[i] = (char)toupper((unsigned char)code[i]);
    }
    code_upper[5] = '\0';

    /* Tier 1: External TF/SD card dictionary (future migration) */
    if (lookup_tsv_file("/sdcard/dtc_db.txt", code_upper, ko_out, ko_sz, en_out, en_sz)) {
        return;
    }

    /* Tier 2: Internal SPIFFS dictionary */
    if (s_spiffs_mounted &&
        lookup_tsv_file("/storage/dtc_db.txt", code_upper, ko_out, ko_sz, en_out, en_sz)) {
        return;
    }

    /* Tier 3: Built-in sorted table via binary search */
    size_t lo = 0;
    size_t hi = s_builtin_dtc_count;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int cmp = strcmp(s_builtin_dtc_db[mid].code, code_upper);
        if (cmp == 0) {
            copy_str(ko_out, ko_sz, s_builtin_dtc_db[mid].ko);
            copy_str(en_out, en_sz, s_builtin_dtc_db[mid].en);
            return;
        } else if (cmp < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }

    /* Fallback: Subsystem auto-classification */
    fallback_classify(code_upper, ko_out, ko_sz, en_out, en_sz);
}

void gt86_dtc_history_append(const gt86_dtc_result_t *res)
{
    if (!s_spiffs_mounted || !res || res->count == 0) {
        return;
    }

    const char *mode = "a";
    struct stat st;
    if (stat(GT86_DTC_HIST_PATH, &st) == 0 && st.st_size >= GT86_DTC_HIST_MAX_BYTES) {
        ESP_LOGI(TAG, "DTC history reached %ld bytes; rotating log", (long)st.st_size);
        mode = "w";
    }

    FILE *f = fopen(GT86_DTC_HIST_PATH, mode);
    if (!f) {
        ESP_LOGW(TAG, "Failed to open %s for writing", GT86_DTC_HIST_PATH);
        return;
    }

    uint32_t uptime_s = (uint32_t)(esp_timer_get_time() / 1000000ULL);
    fprintf(f, "up=%lus cnt=%u codes=", (unsigned long)uptime_s, (unsigned)res->count);
    uint8_t n = (res->count <= GT86_DTC_MAX_CODES) ? res->count : GT86_DTC_MAX_CODES;
    for (uint8_t i = 0; i < n; i++) {
        fprintf(f, "%s%s", (i > 0) ? "," : "", res->codes[i]);
    }
    if (res->freeze.valid) {
        fprintf(f, " FF:%s W=%.0fC R=%u S=%.0f T=%.0f%%",
                res->freeze.dtc_code,
                res->freeze.water_temp_c,
                (unsigned)res->freeze.rpm,
                res->freeze.speed_kmh,
                res->freeze.throttle_pct);
    }
    fputc('\n', f);
    fclose(f);
}
