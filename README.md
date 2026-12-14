# ⏰ ESP8266 스마트 탁상시계 (Smart Desk Clock)

유튜브 링크: https://www.youtube.com/watch?v=WJfXIhzkufs

ESP8266과 2.8인치 ILI9341 TFT LCD를 활용한 IoT 스마트 탁상시계 프로젝트입니다.  
실시간 시계·요일·날씨·실내 온습도 표시뿐만 아니라, 동일 네트워크 내 웹 브라우저에서 **알람 관리, 할일 목록(To-Do), 실시간 뉴스 헤드라인**을 비동기(JSON API)로 제어하고 시계 액정 화면을 3가지 모드로 전환할 수 있습니다.

원격접속하려면 같은 와이파이를 연결 한 후 화면에 표시된 IP로 접속해야만 화면이 보입니다! 예:전원인가 -> IP 표시(ex:192.168.0.1) -> 화면에 표시된 IP로 접속

---

## ✨ 주요 기능

- **실시간 시계 및 요일 표시**: NTP 서버 동기화를 통한 정확한 현재 날짜, 시각(`HH:MM:SS`) 및 한글 요일(평일/토/일 색상 구분) 표시
- **실외 날씨 정보**: OpenWeatherMap API 연동을 통한 현재 기온, 날씨 상태 및 그래픽 아이콘 출력 (10분 주기 자동 갱신)
- **실내 온습도 측정**: DHT11 센서를 통한 실내 온도 및 습도 실시간 모니터링
- **웹 기반 원격 제어 (`ESP8266WebServer)**:
  - **TFT 액정 화면 3단 전환**: 시계 화면 / 할일 목록 / 주요 뉴스 화면 전환
  - **다중 알람 설정**: 최대 5개 알람 등록·삭제 및 웹에서 알람 부저 정지
  - **할일 목록(To-Do) 관리**: 최대 12개 할일 추가, 완료 체크, 삭제 (한글 UTF-8 출력 지원)
  - **실시간 뉴스 헤드라인**: NewsAPI.org 연동을 통한 최신 한국어 기사 헤드라인 표시 및 수동 새로고침
  - **사용 안내 도움말 모달**: 웹페이지 상단 `? 도움말` 버튼을 통한 주요 기능 안내 팝업 제공
- **데이터 영구 저장 (`LittleFS`)**: 등록된 알람과 할일 목록을 플래시 메모리(`alarms.json`, `todos.json`)에 저장하여 재부팅 후에도 유지

---

## 🛠 하드웨어 구성 및 핀 배선

| 부품 | 모듈 핀 | ESP8266 (NodeMCU) 핀 | GPIO 번호 | 비고 |
| :--- | :---: | :---: | :---: | :--- |
| **ILI9341 TFT LCD** | `CS` | `D8` | `GPIO 15` | SPI Chip Select |
| | `RST` | `D2` | `GPIO 4` | Reset |
| | `DC` | `D1` | `GPIO 5` | Data / Command |
| | `MOSI` (SDI) | `D7` | `GPIO 13` | Hardware SPI MOSI |
| | `SCK` | `D5` | `GPIO 14` | Hardware SPI SCK |
| | `VCC` / `LED` | `3V3` | - | 3.3V 전원 |
| | `GND` | `GND` | - | 접지 |
| **DHT11 온습도 센서** | `DATA` | `D4` | `GPIO 2` | 실내 온습도 측정 |
| **부저 (Buzzer)** | `+` (I/O) | `D6` | `GPIO 12` | 알람 알림음 출력 |

---
<img width="847" height="737" alt="image" src="https://github.com/user-attachments/assets/25801868-9e73-47a0-9ba3-a52f7e5d6c91" />

<img width="823" height="753" alt="image" src="https://github.com/user-attachments/assets/384bd90c-4873-4bb8-9dec-f8720c3309dc" />

## 📚 사용 라이브러리

Arduino IDE 라이브러리 매니저에서 아래 라이브러리를 설치해야 합니다.

- `Adafruit GFX Library`
- `Adafruit ILI9341`
- `U8g2_for_Adafruit_GFX` (TFT LCD 한글 출력용)
- `ArduinoJson` (v7 이상)
- `DHT sensor library` (by Adafruit)

---

## 🚀 설치 및 실행 방법

1. **저장소 클론 및 프로젝트 열기**
   ```bash
   git clone [https://github.com/hidkwn/Digital_clock.git](https://github.com/hidkwn/Digital_clock.git)
