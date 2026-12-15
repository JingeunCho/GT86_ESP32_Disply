# Toyota 86 Defi ADVANCE FD Logger Firmware (4.3" 800x480)

ESP-IDF 5.x 기반 **Toyota 86 (ZN6 / ZC6 Gen1 및 ZN8 / ZD8 Gen2) 전용 고성능 CAN 로거 및 디지털 대시보드 펌웨어**입니다.  
Arduino IDE의 한계를 넘어, **ESP32-S3** 및 차세대 **ESP32-P4** 고성능 칩셋에서 직접 네이티브로 빌드 및 실행할 수 있도록 컴포넌트 기반 순수 C (C99/C11)로 설계되었습니다.

---

## 1. 하드웨어 사양 및 호환성

| 항목 | ESP32-S3 (기본 타깃) | ESP32-P4 (확장 타깃) |
| :--- | :--- | :--- |
| **코어 / 아키텍처** | 240MHz 듀얼코어 Xtensa LX7 | 400MHz 듀얼코어 RISC-V |
| **메모리** | **16MB Flash, 8MB Octal PSRAM (N16R8/N8R8 필수)** | 16MB Flash, 32MB PSRAM |
| **디스플레이** | 4.3인치 800x480 RGB 16-bit Parallel LCD (ST7262 등) | 4.3인치 800x480 MIPI-DSI / RGB LCD |
| **CAN 인터페이스** | 내장 TWAI 컨트롤러 (500kbps) + 3.3V CAN 트랜시버 (TJA1051 / SN65HVD230) | 내장 TWAI 컨트롤러 (500kbps) + 3.3V CAN 트랜시버 |
| **프레임워크** | **ESP-IDF v5.1+ (권장)** | **ESP-IDF v5.3+ (필수)** |

---

## 2. 프로젝트 아키텍처 (컴포넌트 구조)

```
esp32_gt86_logger43/
├── CMakeLists.txt                # 루트 ESP-IDF 프로젝트 설정
├── sdkconfig.defaults            # ESP32-S3 Octal PSRAM, 240MHz, 16MB Flash 최적화 기본값
├── README.md                     # 프로젝트 문서 및 빌드 가이드
├── main/
│   ├── CMakeLists.txt            # 메인 앱 빌드 스크립트
│   ├── Kconfig.projbuild         # 타깃 보드 선택 (Waveshare / Sunton) 및 CAN 핀 설정
│   ├── main.c                   # 시스템 진입점 및 코어 분배 (Core 0: CAN, Core 1: LVGL)
│   ├── gt86_telemetry_hub.h      # 중앙 스레드 세이프 텔레메트리 상태 버스
│   └── gt86_telemetry_hub.c
├── components/
│   ├── gt86_engine/              # [엔진 & 유압 도메인 컴포넌트]
│   │   ├── include/gt86_engine.h # 수온/유온 (0x360), 유압(ADC/CAN 듀얼), 3단계 경고
│   │   └── gt86_engine.c
│   ├── gt86_trip_fuel/           # [트립 & 연비 도메인 컴포넌트]
│   │   ├── include/gt86_trip_fuel.h # 차속(0x0D1), RPM(0x140), 듀얼 트립(A/B NVS 영구보존), FA20 물리연비
│   │   └── gt86_trip_fuel.c
│   ├── gt86_can/                 # [CAN 버스 & 시뮬레이터 컴포넌트]
│   │   ├── include/gt86_can_defs.h # GT86 500kbps 패킷 레이아웃 및 비트마스크 정의
│   │   ├── include/gt86_can.h      # TWAI 드라이버 제어 및 통계 진단 API
│   │   ├── gt86_can.c              # 하드웨어 TWAI 초기화, FreeRTOS RX 큐, Bus-off 자동복구
│   │   └── gt86_can_sim.c          # 4가지 실차 주행 시나리오 실시간 생성 태스크
│   └── gt86_display/             # [디스플레이 & LVGL 컴포넌트]
│       ├── idf_component.yml       # LVGL 자동 다운로드 디펜던시
│       ├── include/gt86_display.h  # RGB 패널 하드웨어 드라이버 포팅
│       ├── gt86_display.c
│       ├── include/gt86_defi_ui_43.h # 4.3" 800x480 Defi ADVANCE FD UI
│       └── gt86_defi_ui_43.c
└── tools/
    └── gt86_can_pc_sim.py        # PC 터미널 전용 CAN 트래픽 시뮬레이터 및 검증기
```

---

## 3. 핵심 기능 상세

### 1) 엔진 및 연료 4대 게이지 (좌측 60% 영역 / 470x472px)
* **수평 바 그래프와 수치(값)의 동일 라인 배치**: 118px 높이의 4개 구획으로 화면을 효율적으로 활용
* **냉각수온 (WATER TEMP, CAN 0x360)**: `data[3] - 40.0℃` / 3단계 경고 (정상 <98, 주의 98~104, 위험 >=105℃)
* **엔진유온 (OIL TEMP, CAN 0x360)**: `data[2] - 40.0℃` / 3단계 경고 (정상 <115, 주의 115~121, 위험 >=122℃)
* **엔진유압 (OIL PRESS, 듀얼 모드)**:
  * 외장 0.5V~4.5V 선형 센서(0~10.0 bar) ADC 입력 및 EMA 저역통과 필터 (`alpha = 0.25`)
  * 애프터마켓 CAN 유압 프레임 (`0x2D0` / `0x361` uint16 LE * 0.01 bar)
  * **안전 저유압 경고 (Conditioned Warning)**: 시동 OFF/크랭킹 시 오경보 방지, 엔진 구동 시에만 저유압 경고 발생
* **연료 잔량 (FUEL LEVEL, CAN 0x361)**: 0~100% 잔량 / 3단계 경고 (정상 >20%, 주의 <=20%, 위험 <=10%)

### 2) 트립 컴퓨터 & 터치 제어 (우측 40% 영역 / 318x472px)
* **독립 듀얼 트립 (TRIP A & TRIP B)**:
  * 차속(0x0D1) 기반 $d = v \times \Delta t$ 마이크로초 고정밀 시간 적분
  * ESP32 NVS 플래시에 영구 저장되어 전원 차단 후에도 적산 거리 유지 (Wear-Leveling 보호 적용)
* **실시간 연비 엔진 (FA20/FA24 물리 모델)**:
  * 흡기 다기관 압력비, Dual AVCS 회전수별 체적효율, 이론 공연비(14.7) 연산
  * **퓨얼컷 감지 (DFCO)**: 감속 주행 시 0.0 L/h 차단 및 순간 연비 99.9 km/L 최대치 고정
  * **평균 연비 (AVG FUEL)**: 트립 구간 동안의 총 주행거리 / 총 연료 소모량
* **터치 조작 버튼 (Section 4)**:
  * **`[RESET TRIP & AVG]`**: 한 번의 터치로 현재 트립 주행거리(0.0 km)와 평균연비(0.0 km/L) 동시 초기화
  * **`[ USER BUTTON ]`**: 사용자 커스텀 예비 버튼 (누를 시 활성 상태 토글)

### 3) 실시간 CAN 시뮬레이터 (책상 벤치 테스트용)
하드웨어 연결 없이도 4가지 실차 주행 시나리오를 자동 순환하며 500kbps CAN 패킷을 내부 큐로 생성·주입합니다:
1. **NORMAL_CRUISE (시내 주행)**: 수온 92℃, 유온 105℃, 유압 5.2 bar, 60 km/h, 2200 RPM, 연비 13.8 km/L, 전압 14.2V, 연료 74%
2. **TRACK_WARMUP (서킷 웜업)**: 수온 99℃(주의 Yellow), 유온 116℃(주의 Yellow), 유압 3.8 bar, 110 km/h, 4500 RPM, VSC SPORT
3. **CIRCUIT_ATTACK (타임 어택)**: 수온 108℃(위험 Red), 유온 124℃(위험 Red), 유압 1.1 bar(저유압 위험 Red), 165 km/h, 6800 RPM, 휠스핀 12%
4. **FUEL_LOW_ALERT (저연료 경고)**: 연료 8%(위험 Red), 전압 11.8V(주의 Yellow), 저속 크루즈

---

## 4. 권장 하드웨어 보드 및 구매 가이드

1. **Waveshare ESP32-S3-Touch-LCD-4.3 (강력 권장)**:
   - **모듈**: ESP32-S3-WROOM-1-N16R8 (16MB Flash, 8MB Octal PSRAM)
   - **온보드 CAN 트랜시버**: TJA1051 내장 (추가 CAN 모듈이나 복잡한 점퍼선 불필요, 터미널 단자 직결)
   - **전원**: 7V~36V 광대역 DC 입력 (차량 12V ACC 전원 직결 가능)
   - **터치**: 정전식 터치 (GT911)
2. **Sunton ESP32-8048S043**:
   - 4.3인치 800x480 디스플레이 모듈
   - CAN 트랜시버 미내장 -> 외장 SN65HVD230 (3.3V CAN 모듈) 별도 배선 필요
   - 5V USB-C 전원 -> 차량용 12V to 5V 강압 모듈(Buck converter) 필요

---

## 5. 빌드 및 플래시 방법

### 1) 타깃 선택
```bash
# ESP32-S3 사용 시
idf.py set-target esp32s3
```

### 2) 설정 (보드 프로필 및 GPIO 핀)
```bash
idf.py menuconfig
# "Toyota 86 Logger Configuration" -> "Hardware Target Board"에서 보드 선택
```

### 3) 빌드 및 플래시
```bash
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

### 4) PC 단독 시뮬레이터 실행 (ESP32 보드 없이 즉시 검증)
```bash
python3 tools/gt86_can_pc_sim.py
```
