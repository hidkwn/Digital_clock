#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <ESP8266HTTPClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecureBearSSL.h>
#include <LittleFS.h>
#include <ArduinoJson.h>
#include <time.h>
#include <DHT.h>
#include <SPI.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ILI9341.h>
#include <U8g2_for_Adafruit_GFX.h>

// ================= 사용자 설정 =================
const char* ssid = "";
const char* password = "";
String apiKey = "";   // OpenWeatherMap API 키
String newsApiKey = ""; // NewsAPI.org API 키
String city = "Seoul";

long timezone = 32400; // KST (UTC +9)
byte daysavetime = 0;
// ===============================================

// --- 핀 설정 ---
#define TFT_CS     15  // D8
#define TFT_RST     4  // D2
#define TFT_DC      5  // D1
#define DHTPIN      2  // D4
#define DHTTYPE     DHT11
#define BUZZER_PIN 12  // D6

Adafruit_ILI9341 tft = Adafruit_ILI9341(TFT_CS, TFT_DC, TFT_RST);
U8G2_FOR_ADAFRUIT_GFX u8g2;
DHT dht(DHTPIN, DHTTYPE);
ESP8266WebServer server(80);

// --- 알람 설정 ---
#define MAX_ALARMS 5
const char* ALARMS_FILE = "/alarms.json";
struct Alarm {
  int hour;
  int minute;
};

#define ILI9341_SILVER 0xC618

Alarm alarms[MAX_ALARMS];
int alarmCount = 0;
bool alarmStopped = false;
int lastAlarmMinute = -1;

// --- 할일 목록 설정 ---
#define MAX_TODOS 12
const char* TODOS_FILE = "/todos.json";
struct TodoItem {
  String text;
  bool done;
};

TodoItem todos[MAX_TODOS];
int todoCount = 0;

// --- 뉴스 데이터 설정 ---
#define MAX_NEWS 4
String newsTitles[MAX_NEWS];
int newsCount = 0;
bool newsLoaded = false;
unsigned long lastNewsUpdate = 0;
const unsigned long newsInterval = 1800000; // 30분마다 갱신

bool fsReady = false;

// --- TFT 화면 모드 상태 (0: 시계, 1: 할일, 2: 뉴스) ---
enum TftMode {
  MODE_CLOCK = 0,
  MODE_TODO  = 1,
  MODE_NEWS  = 2
};

TftMode tftMode = MODE_CLOCK;
bool tftScreenDirty = true;
String lastSubHeaderTime = "";

// --- 상태 및 타이머 ---
unsigned long lastDhtUpdate = 0;
unsigned long lastUiUpdate = 0;
unsigned long lastWeatherUpdate = 0;
const unsigned long weatherInterval = 600000; // 10분

float temp = NAN;
float hum = NAN;
float outTemp = NAN;
String weatherMain = "---";
bool weatherLoaded = false;

String lastDateStr = "";
String lastTimeStr = "";
int lastWday = -1;
String lastAlarmBadge = "";
int lastAlarmBg = -1;
int lastTempHundred = -9999;
int lastHumTen = -9999;

const char* WEEKDAYS_KO[7] = {
  "일요일", "월요일", "화요일", "수요일", "목요일", "금요일", "토요일"
};

// HTML 특수문자 이스케이프 헬퍼
String escapeHtml(const String& s) {
  String out;
  out.reserve(s.length());
  for (unsigned int i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '&') out += F("&amp;");
    else if (c == '<') out += F("&lt;");
    else if (c == '>') out += F("&gt;");
    else if (c == '"') out += F("&quot;");
    else if (c == '\'') out += F("&#39;");
    else out += c;
  }
  return out;
}

// UTF-8 문자열을 시작 인덱스부터 지정된 글자 수만큼 추출 (한글 바이트 짤림 방지)
String sliceUtf8(const String& str, int startChar, int maxChars, bool addEllipsis = false) {
  int charCount = 0;
  unsigned int i = 0;
  unsigned int byteStart = str.length();
  unsigned int byteEnd = str.length();
  bool reachedMax = false;

  while (i < str.length()) {
    if (charCount == startChar) {
      byteStart = i;
    }
    if (charCount == startChar + maxChars) {
      byteEnd = i;
      reachedMax = true;
      break;
    }

    unsigned char c = str[i];
    int charLen = 1;
    if ((c & 0x80) == 0x00) charLen = 1;
    else if ((c & 0xE0) == 0xC0) charLen = 2;
    else if ((c & 0xF0) == 0xE0) charLen = 3;
    else if ((c & 0xF8) == 0xF0) charLen = 4;

    i += charLen;
    charCount++;
  }

  if (byteStart >= str.length()) return "";
  String sub = str.substring(byteStart, byteEnd);
  if (reachedMax && addEllipsis) sub += "..";
  return sub;
}

// ================= LittleFS 저장 / 불러오기 =================
void saveAlarms() {
  if (!fsReady) return;
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < alarmCount; i++) {
    JsonObject obj = arr.add<JsonObject>();
    obj["hour"] = alarms[i].hour;
    obj["minute"] = alarms[i].minute;
  }
  File file = LittleFS.open(ALARMS_FILE, "w");
  if (!file) return;
  serializeJson(doc, file);
  file.close();
}

void loadAlarms() {
  alarmCount = 0;
  if (!fsReady || !LittleFS.exists(ALARMS_FILE)) {
    alarms[0] = {7, 0};
    alarmCount = 1;
    saveAlarms();
    return;
  }
  File file = LittleFS.open(ALARMS_FILE, "r");
  if (!file) {
    alarms[0] = {7, 0};
    alarmCount = 1;
    return;
  }
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, file);
  file.close();
  if (err || !doc.is<JsonArray>()) {
    alarms[0] = {7, 0};
    alarmCount = 1;
    return;
  }
  for (JsonObject obj : doc.as<JsonArray>()) {
    if (alarmCount >= MAX_ALARMS) break;
    int h = obj["hour"] | 0;
    int m = obj["minute"] | 0;
    if (h >= 0 && h < 24 && m >= 0 && m < 60) {
      alarms[alarmCount] = {h, m};
      alarmCount++;
    }
  }
}

void saveTodos() {
  if (!fsReady) return;
  JsonDocument doc;
  JsonArray arr = doc.to<JsonArray>();
  for (int i = 0; i < todoCount; i++) {
    JsonObject obj = arr.add<JsonObject>();
    obj["text"] = todos[i].text;
    obj["done"] = todos[i].done;
  }
  File file = LittleFS.open(TODOS_FILE, "w");
  if (!file) return;
  serializeJson(doc, file);
  file.close();
}

void loadTodos() {
  todoCount = 0;
  if (!fsReady || !LittleFS.exists(TODOS_FILE)) return;
  File file = LittleFS.open(TODOS_FILE, "r");
  if (!file) return;
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, file);
  file.close();
  if (err || !doc.is<JsonArray>()) return;
  for (JsonObject obj : doc.as<JsonArray>()) {
    if (todoCount >= MAX_TODOS) break;
    const char* rawText = obj["text"];
    if (rawText != nullptr && String(rawText).length() > 0) {
      todos[todoCount].text = String(rawText);
      todos[todoCount].done = obj["done"] | false;
      todoCount++;
    }
  }
}

// ================= 날씨 아이콘 및 패널 =================
void drawWeatherIcon(int cx, int cy, String condition) {
  tft.fillCircle(cx, cy, 34, ILI9341_NAVY);

  if (condition == "Clear") {
    tft.fillCircle(cx, cy, 15, ILI9341_YELLOW);
    for (int deg = 0; deg < 360; deg += 45) {
      float rad = deg * 3.14159 / 180.0;
      int x1 = cx + cos(rad) * 19;
      int y1 = cy + sin(rad) * 19;
      int x2 = cx + cos(rad) * 26;
      int y2 = cy + sin(rad) * 26;
      tft.drawLine(x1, y1, x2, y2, ILI9341_YELLOW);
    }
  } else if (condition == "Clouds") {
    tft.fillCircle(cx - 10, cy + 5, 10, ILI9341_LIGHTGREY);
    tft.fillCircle(cx + 2,  cy - 2, 13, ILI9341_WHITE);
    tft.fillCircle(cx + 12, cy + 5, 10, ILI9341_LIGHTGREY);
    tft.fillRect(cx - 10, cy + 5, 22, 10, ILI9341_WHITE);
  } else if (condition == "Rain" || condition == "Drizzle" || condition == "Thunderstorm") {
    tft.fillCircle(cx - 10, cy - 2, 10, ILI9341_LIGHTGREY);
    tft.fillCircle(cx + 2,  cy - 8, 12, ILI9341_WHITE);
    tft.fillCircle(cx + 12, cy - 2, 10, ILI9341_LIGHTGREY);
    tft.fillRect(cx - 10, cy - 2, 22, 10, ILI9341_WHITE);
    for (int i = -10; i <= 10; i += 10) {
      tft.drawLine(cx + i, cy + 10, cx + i - 4, cy + 19, ILI9341_CYAN);
    }
  } else if (condition == "Snow") {
    tft.fillCircle(cx - 10, cy - 2, 10, ILI9341_LIGHTGREY);
    tft.fillCircle(cx + 2,  cy - 8, 12, ILI9341_WHITE);
    tft.fillCircle(cx + 12, cy - 2, 10, ILI9341_LIGHTGREY);
    tft.fillRect(cx - 10, cy - 2, 22, 10, ILI9341_WHITE);
    tft.fillCircle(cx - 9, cy + 15, 3, ILI9341_CYAN);
    tft.fillCircle(cx,    cy + 18, 3, ILI9341_CYAN);
    tft.fillCircle(cx + 9, cy + 15, 3, ILI9341_CYAN);
  } else {
    tft.fillCircle(cx - 8, cy + 4, 10, ILI9341_LIGHTGREY);
    tft.fillCircle(cx + 6, cy + 4, 10, ILI9341_LIGHTGREY);
    tft.fillRect(cx - 8, cy + 4, 14, 10, ILI9341_LIGHTGREY);
  }
}

void drawWeatherPanel() {
  if (tftMode != MODE_CLOCK) return;

  tft.fillRoundRect(12, 114, 296, 78, 8, ILI9341_NAVY);
  tft.drawRoundRect(12, 114, 296, 78, 8, ILI9341_BLUE);

  if (!weatherLoaded) {
    tft.setTextColor(ILI9341_SILVER, ILI9341_NAVY);
    tft.setTextSize(2);
    tft.setCursor(24, 145);
    tft.print(F("Loading Weather..."));
    return;
  }

  drawWeatherIcon(54, 153, weatherMain);

  tft.setTextColor(ILI9341_WHITE, ILI9341_NAVY);
  tft.setTextSize(2);
  tft.setCursor(102, 124);
  tft.print(city);

  char tempBuf[16];
  snprintf(tempBuf, sizeof(tempBuf), "%.1f C", outTemp);
  tft.setTextColor(ILI9341_YELLOW, ILI9341_NAVY);
  tft.setTextSize(3);
  tft.setCursor(102, 145);
  tft.print(tempBuf);

  tft.setTextColor(ILI9341_CYAN, ILI9341_NAVY);
  tft.setTextSize(2);
  tft.setCursor(102, 172);
  tft.print(weatherMain);
}

// ================= TFT 할일 목록 화면 =================
void drawTodoScreen() {
  tft.fillScreen(ILI9341_BLACK);

  tft.fillRoundRect(8, 8, 304, 32, 6, ILI9341_DARKGREEN);
  tft.setTextColor(ILI9341_WHITE, ILI9341_DARKGREEN);
  tft.setTextSize(2);
  tft.setCursor(16, 16);

  int doneCount = 0;
  for (int i = 0; i < todoCount; i++) {
    if (todos[i].done) doneCount++;
  }

  char headerBuf[24];
  snprintf(headerBuf, sizeof(headerBuf), "TO-DO (%d/%d)", doneCount, todoCount);
  tft.print(headerBuf);

  u8g2.setFont(u8g2_font_unifont_t_korean1);
  u8g2.setFontMode(1);

  if (todoCount == 0) {
    u8g2.setForegroundColor(ILI9341_SILVER);
    u8g2.drawUTF8(72, 130, "등록된 할일이 없습니다.");
  } else {
    int maxShow = (todoCount > 8) ? 8 : todoCount;
    for (int i = 0; i < maxShow; i++) {
      int y = 62 + i * 23;

      if (todos[i].done) {
        u8g2.setForegroundColor(ILI9341_DARKGREY);
        u8g2.drawUTF8(12, y, "[v]");
      } else {
        u8g2.setForegroundColor(ILI9341_YELLOW);
        u8g2.drawUTF8(12, y, "[ ]");
        u8g2.setForegroundColor(ILI9341_WHITE);
      }

      String label = sliceUtf8(todos[i].text, 0, 16, true);
      u8g2.drawUTF8(44, y, label.c_str());
    }
  }

  lastSubHeaderTime = "";
  tftScreenDirty = false;
}

// ================= TFT 뉴스 헤드라인 화면 =================
void drawNewsScreen() {
  tft.fillScreen(ILI9341_BLACK);

  tft.fillRoundRect(8, 8, 304, 32, 6, ILI9341_NAVY);
  tft.setTextColor(ILI9341_WHITE, ILI9341_NAVY);
  tft.setTextSize(2);
  tft.setCursor(16, 16);
  tft.print(F("TOP NEWS"));

  u8g2.setFont(u8g2_font_unifont_t_korean1);
  u8g2.setFontMode(1);

  if (newsApiKey.length() < 10) {
    u8g2.setForegroundColor(ILI9341_YELLOW);
    u8g2.drawUTF8(42, 120, "코드에 NewsAPI 키를");
    u8g2.drawUTF8(58, 145, "입력해 주세요.");
  } else if (!newsLoaded || newsCount == 0) {
    u8g2.setForegroundColor(ILI9341_SILVER);
    u8g2.drawUTF8(52, 130, "불러온 뉴스가 없습니다.");
  } else {
    for (int i = 0; i < newsCount; i++) {
      int baseY = 62 + i * 46;

      u8g2.setForegroundColor(ILI9341_CYAN);
      char numBuf[6];
      snprintf(numBuf, sizeof(numBuf), "%d.", i + 1);
      u8g2.drawUTF8(12, baseY, numBuf);

      u8g2.setForegroundColor(ILI9341_WHITE);
      String line1 = sliceUtf8(newsTitles[i], 0, 17, false);
      String line2 = sliceUtf8(newsTitles[i], 17, 16, true);

      u8g2.drawUTF8(32, baseY, line1.c_str());
      if (line2.length() > 0) {
        u8g2.setForegroundColor(ILI9341_LIGHTGREY);
        u8g2.drawUTF8(32, baseY + 19, line2.c_str());
      }

      if (i < newsCount - 1) {
        tft.drawFastHLine(12, baseY + 25, 296, ILI9341_DARKGREY);
      }
    }
  }

  lastSubHeaderTime = "";
  tftScreenDirty = false;
}

void setTftMode(TftMode nextMode) {
  tftMode = nextMode;
  if (tftMode == MODE_CLOCK) {
    lastDateStr = "";
    lastTimeStr = "";
    lastWday = -1;
    lastAlarmBadge = "";
    lastAlarmBg = -1;
    lastTempHundred = -9999;
    lastHumTen = -9999;
    tft.fillScreen(ILI9341_BLACK);
    drawWeatherPanel();
  } else {
    tftScreenDirty = true;
  }
}

// ================= 날씨 API =================
void updateWeather() {
  if (WiFi.status() != WL_CONNECTED) return;

  WiFiClient client;
  HTTPClient http;
  String url = "http://api.openweathermap.org/data/2.5/weather?q=" + city + "&appid=" + apiKey + "&units=metric";

  http.begin(client, url);
  int httpCode = http.GET();

  if (httpCode == 200) {
    String payload = http.getString();
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, payload);

    if (!error) {
      weatherMain = doc["weather"][0]["main"].as<String>();
      outTemp = doc["main"]["temp"];
      weatherLoaded = true;
      if (tftMode == MODE_CLOCK) {
        drawWeatherPanel();
      }
    }
  }
  http.end();
}

// ================= 뉴스 API =================
void updateNews() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (newsApiKey.length() < 10) return;

  BearSSL::WiFiClientSecure client;
  client.setInsecure();
  client.setBufferSizes(2048, 512);

  HTTPClient http;
  http.useHTTP10(true);

  String url = "https://newsapi.org/v2/everything?q=%ED%95%9C%EA%B5%AD&language=ko&sortBy=publishedAt&pageSize="
               + String(MAX_NEWS) + "&apiKey=" + newsApiKey;

  if (http.begin(client, url)) {
    http.addHeader("User-Agent", "ESP8266SmartClock/1.0");
    int httpCode = http.GET();
    Serial.print(F("News HTTP: "));
    Serial.println(httpCode);

    if (httpCode == 200) {
      JsonDocument filter;
      filter["articles"][0]["title"] = true;

      JsonDocument doc;
      DeserializationError error = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));

      if (!error) {
        JsonArray articles = doc["articles"].as<JsonArray>();
        newsCount = 0;
        for (JsonObject art : articles) {
          if (newsCount >= MAX_NEWS) break;
          const char* rawTitle = art["title"];
          if (rawTitle != nullptr && String(rawTitle).length() > 0) {
            String t = String(rawTitle);
            int dashIdx = t.lastIndexOf(" - ");
            if (dashIdx > 6) {
              t = t.substring(0, dashIdx);
            }
            newsTitles[newsCount++] = t;
          }
        }
        newsLoaded = true;
        if (tftMode == MODE_NEWS) {
          tftScreenDirty = true;
        }
      }
    }
    http.end();
  }
}

// ================= 웹 서버 핸들러 =================
void handleRoot() {
  String page = server.hasArg("page") ? server.arg("page")
              : (tftMode == MODE_TODO ? "todo" : (tftMode == MODE_NEWS ? "news" : "alarm"));

  String html;
  html.reserve(2800);
  html += F("<!DOCTYPE html><html lang='ko'><head><meta charset='UTF-8'>");
  html += F("<meta name='viewport' content='width=device-width, initial-scale=1.0'>");
  html += F("<style>");
  html += F("body{text-align:center;font-family:sans-serif;margin:20px 15px;background:#f4f4f9;}");
  html += F(".box{background:#fff;padding:20px;border-radius:12px;max-width:360px;margin:auto;box-shadow:0 4px 12px rgba(0,0,0,0.1);}");
  html += F("h1{color:#333;font-size:21px;margin:0 0 12px;}");
  html += F("h2{color:#555;font-size:16px;margin-top:18px;border-bottom:1px solid #eee;padding-bottom:8px;text-align:left;}");
  html += F(".lcd-label{font-size:12px;color:#666;text-align:left;margin-bottom:5px;font-weight:bold;}");
  html += F(".lcd-nav{display:flex;gap:6px;margin-bottom:14px;}");
  html += F(".lcd-btn{flex:1;padding:10px 4px;border-radius:8px;text-decoration:none;font-weight:bold;font-size:14px;background:#ede9fe;color:#5b21b6;}");
  html += F(".lcd-btn.active{background:#6f42c1;color:#fff;}");
  html += F(".nav{display:flex;gap:6px;margin-bottom:14px;}");
  html += F(".nav-btn{flex:1;padding:10px 4px;border-radius:8px;text-decoration:none;font-weight:bold;font-size:14px;background:#e9ecef;color:#495057;}");
  html += F(".nav-btn.active{background:#198754;color:#fff;}");
  html += F("input[type='time']{font-size:20px;padding:8px;margin:8px 0;border:1px solid #ccc;border-radius:6px;width:100%;box-sizing:border-box;}");
  html += F("input[type='text']{flex:1;font-size:15px;padding:9px 10px;border:1px solid #ccc;border-radius:6px;}");
  html += F(".btn{font-size:15px;padding:10px;border:none;border-radius:6px;cursor:pointer;color:white;width:100%;margin-top:8px;display:block;box-sizing:border-box;text-decoration:none;}");
  html += F(".btn-add{background:#007BFF;} .btn-stop{background:#DC3545;font-weight:bold;font-size:16px;padding:11px;margin-bottom:10px;}");
  html += F(".btn-news{background:#0d6efd;font-weight:bold;}");
  html += F(".btn-todo-add{background:#198754;width:auto;margin-top:0;padding:9px 14px;}");
  html += F(".list{list-style:none;padding:0;margin:10px 0;}");
  html += F(".item{display:flex;justify-content:space-between;align-items:center;background:#f8f9fa;padding:10px 12px;margin-bottom:8px;border-radius:8px;font-size:15px;text-align:left;}");
  html += F(".alarm-item{font-size:18px;font-weight:bold;}");
  html += F(".todo-left{display:flex;align-items:center;gap:8px;word-break:break-word;flex:1;margin-right:8px;}");
  html += F(".todo-done{text-decoration:line-through;color:#888;}");
  html += F(".todo-form{display:flex;gap:8px;margin-top:10px;}");
  html += F(".btn-del{background:#6c757d;color:white;border-radius:4px;padding:5px 10px;font-size:13px;text-decoration:none;border:none;cursor:pointer;}");
  html += F("</style></head><body><div class='box'>");

  html += F("<h1>스마트 탁상시계</h1>");

  html += F("<div class='lcd-label'>시계 액정 화면 선택</div>");
  html += F("<div class='lcd-nav'>");
  html += F("<a href='/tft?mode=clock' class='lcd-btn ");
  if (tftMode == MODE_CLOCK) html += F("active");
  html += F("'>시계 화면</a>");

  html += F("<a href='/tft?mode=todo' class='lcd-btn ");
  if (tftMode == MODE_TODO) html += F("active");
  html += F("'>할일 목록</a>");

  html += F("<a href='/tft?mode=news' class='lcd-btn ");
  if (tftMode == MODE_NEWS) html += F("active");
  html += F("'>뉴스 보기</a>");
  html += F("</div>");

  html += F("<div class='nav'>");
  html += F("<a href='/?page=alarm' class='nav-btn ");
  if (page == "alarm") html += F("active");
  html += F("'>알람</a>");

  html += F("<a href='/?page=todo' class='nav-btn ");
  if (page == "todo") html += F("active");
  html += "'>할일 (" + String(todoCount) + ")</a>";

  html += F("<a href='/?page=news' class='nav-btn ");
  if (page == "news") html += F("active");
  html += F("'>뉴스</a>");
  html += F("</div>");

  if (page == "todo") {
    html += "<h2 style='margin-top:4px;'>할일 목록 (" + String(todoCount) + " / " + String(MAX_TODOS) + ")</h2>";
    html += F("<form action='/todo/add' method='GET' class='todo-form'>");
    html += F("<input type='text' name='text' maxlength='60' placeholder='새 할일 입력...' required autofocus>");
    html += F("<button type='submit' class='btn btn-todo-add'>추가</button></form>");

    html += F("<ul class='list'>");
    if (todoCount == 0) {
      html += F("<li style='color:#888;font-size:14px;padding:16px 0;text-align:center;'>등록된 할일이 없습니다.</li>");
    } else {
      for (int i = 0; i < todoCount; i++) {
        html += F("<li class='item'><label class='todo-left'>");
        html += F("<input type='checkbox' ");
        if (todos[i].done) html += F("checked ");
        html += "onchange=\"location.href='/todo/toggle?idx=" + String(i) + "'\">";
        html += F("<span class='");
        if (todos[i].done) html += F("todo-done");
        html += "'>" + escapeHtml(todos[i].text) + "</span></label>";
        html += "<a href='/todo/delete?idx=" + String(i) + "' class='btn-del'>삭제</a></li>";
      }
    }
    html += F("</ul>");
  } else if (page == "news") {
    html += F("<h2 style='margin-top:4px;'>실시간 주요 뉴스</h2>");
    html += F("<a href='/news/refresh' class='btn btn-news'>뉴스 지금 새로고침</a>");
    html += F("<ul class='list'>");
    if (newsCount == 0) {
      html += F("<li style='color:#888;font-size:14px;padding:16px 0;text-align:center;'>표시할 뉴스가 없습니다.</li>");
    } else {
      for (int i = 0; i < newsCount; i++) {
        html += "<li class='item'><b>" + String(i + 1) + ".</b>&nbsp;" + escapeHtml(newsTitles[i]) + "</li>";
      }
    }
    html += F("</ul>");
  } else {
    html += F("<form action='/stop'><button type='submit' class='btn btn-stop'>알람 끄기 (소리 멈춤)</button></form>");
    html += F("<h2>새 알람 추가</h2><form action='/add'><input type='time' name='time' required><br>");
    html += F("<button type='submit' class='btn btn-add'>+ 알람 목록에 추가</button></form>");

    html += "<h2>저장된 알람 목록 (" + String(alarmCount) + " / " + String(MAX_ALARMS) + ")</h2><ul class='list'>";
    if (alarmCount == 0) {
      html += F("<li style='color:#888; font-size:14px; padding:12px 0; text-align:center;'>저장된 알람이 없습니다.</li>");
    } else {
      for (int i = 0; i < alarmCount; i++) {
        char buf[6];
        sprintf(buf, "%02d:%02d", alarms[i].hour, alarms[i].minute);
        html += F("<li class='item alarm-item'><span>");
        html += String(buf);
        html += "</span><a href='/delete?idx=" + String(i) + "' class='btn-del'>삭제</a></li>";
      }
    }
    html += F("</ul>");
  }

  html += F("</div></body></html>");
  server.send(200, "text/html", html);
}

void handleTftMode() {
  String m = server.arg("mode");
  String targetPage = "alarm";

  if (m == "todo") {
    setTftMode(MODE_TODO);
    targetPage = "todo";
  } else if (m == "news") {
    if (!newsLoaded) updateNews();
    setTftMode(MODE_NEWS);
    targetPage = "news";
  } else {
    setTftMode(MODE_CLOCK);
    targetPage = "alarm";
  }

  server.sendHeader("Location", "/?page=" + targetPage, true);
  server.send(302, "text/plain", "");
}

void handleNewsRefresh() {
  updateNews();
  setTftMode(MODE_NEWS);
  server.sendHeader("Location", "/?page=news", true);
  server.send(302, "text/plain", "");
}

void handleAddAlarm() {
  if (server.hasArg("time") && alarmCount < MAX_ALARMS) {
    String t = server.arg("time");
    alarms[alarmCount].hour = t.substring(0, 2).toInt();
    alarms[alarmCount].minute = t.substring(3, 5).toInt();
    alarmCount++;
    saveAlarms();
    lastAlarmBadge = "";
  }
  server.sendHeader("Location", "/?page=alarm", true);
  server.send(302, "text/plain", "");
}

void handleDeleteAlarm() {
  if (server.hasArg("idx")) {
    int idx = server.arg("idx").toInt();
    if (idx >= 0 && idx < alarmCount) {
      for (int i = idx; i < alarmCount - 1; i++) {
        alarms[i] = alarms[i + 1];
      }
      alarmCount--;
      saveAlarms();
      lastAlarmBadge = "";
    }
  }
  server.sendHeader("Location", "/?page=alarm", true);
  server.send(302, "text/plain", "");
}

void handleStopAlarm() {
  alarmStopped = true;
  noTone(BUZZER_PIN);
  lastAlarmBadge = "";
  server.sendHeader("Location", "/?page=alarm", true);
  server.send(302, "text/plain", "");
}

void handleAddTodo() {
  if (server.hasArg("text") && todoCount < MAX_TODOS) {
    String text = server.arg("text");
    text.trim();
    if (text.length() > 0) {
      todos[todoCount].text = text;
      todos[todoCount].done = false;
      todoCount++;
      saveTodos();
      if (tftMode == MODE_TODO) tftScreenDirty = true;
    }
  }
  server.sendHeader("Location", "/?page=todo", true);
  server.send(302, "text/plain", "");
}

void handleToggleTodo() {
  if (server.hasArg("idx")) {
    int idx = server.arg("idx").toInt();
    if (idx >= 0 && idx < todoCount) {
      todos[idx].done = !todos[idx].done;
      saveTodos();
      if (tftMode == MODE_TODO) tftScreenDirty = true;
    }
  }
  server.sendHeader("Location", "/?page=todo", true);
  server.send(302, "text/plain", "");
}

void handleDeleteTodo() {
  if (server.hasArg("idx")) {
    int idx = server.arg("idx").toInt();
    if (idx >= 0 && idx < todoCount) {
      for (int i = idx; i < todoCount - 1; i++) {
        todos[i] = todos[i + 1];
      }
      todoCount--;
      saveTodos();
      if (tftMode == MODE_TODO) tftScreenDirty = true;
    }
  }
  server.sendHeader("Location", "/?page=todo", true);
  server.send(302, "text/plain", "");
}

// ================= 초기 설정 =================
void setup() {
  Serial.begin(115200);
  Serial.println(F("\nBooting Smart Clock..."));

  fsReady = LittleFS.begin();
  if (!fsReady) {
    if (LittleFS.format()) {
      fsReady = LittleFS.begin();
    }
  }

  loadAlarms();
  loadTodos();

  dht.begin();
  pinMode(BUZZER_PIN, OUTPUT);
  noTone(BUZZER_PIN);

  tft.begin();
  tft.setRotation(1);
  tft.fillScreen(ILI9341_BLACK);

  u8g2.begin(tft);
  u8g2.setFontMode(1);
  u8g2.setFontDirection(0);
  u8g2.setFont(u8g2_font_unifont_t_korean1);

  tft.setTextColor(ILI9341_WHITE, ILI9341_BLACK);
  tft.setTextSize(2);
  tft.setCursor(20, 105);
  tft.print(F("Connecting WiFi..."));

  WiFi.begin(ssid, password);
  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - wifiStart < 15000) {
    delay(500);
    Serial.print('.');
  }
  Serial.println();

  tft.fillScreen(ILI9341_BLACK);
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print(F("IP: "));
    Serial.println(WiFi.localIP());

    tft.setTextColor(ILI9341_CYAN, ILI9341_BLACK);
    tft.setTextSize(2);
    tft.setCursor(20, 75);
    tft.print(F("Connected! IP Address:"));

    tft.setTextColor(ILI9341_WHITE, ILI9341_BLACK);
    tft.setTextSize(3);
    tft.setCursor(20, 108);
    tft.print(WiFi.localIP().toString());
    delay(3000);

    tft.fillScreen(ILI9341_BLACK);
    tft.setTextColor(ILI9341_YELLOW, ILI9341_BLACK);
    tft.setTextSize(2);
    tft.setCursor(20, 105);
    tft.print(F("Syncing NTP Time..."));

    configTime(timezone, daysavetime, "pool.ntp.org", "time.nist.gov");
    unsigned long ntpStart = millis();
    while (time(nullptr) < 100000 && millis() - ntpStart < 15000) {
      delay(500);
    }

    updateWeather();
    updateNews();
  } else {
    Serial.println(F("WiFi Failed"));
    tft.setTextColor(ILI9341_RED, ILI9341_BLACK);
    tft.setTextSize(2);
    tft.setCursor(20, 105);
    tft.print(F("WiFi Failed!"));
    delay(2000);
  }

  server.on("/", handleRoot);
  server.on("/tft", handleTftMode);
  server.on("/news/refresh", handleNewsRefresh);
  server.on("/add", handleAddAlarm);
  server.on("/delete", handleDeleteAlarm);
  server.on("/stop", handleStopAlarm);
  server.on("/todo/add", handleAddTodo);
  server.on("/todo/toggle", handleToggleTodo);
  server.on("/todo/delete", handleDeleteTodo);
  server.begin();

  tft.fillScreen(ILI9341_BLACK);
  drawWeatherPanel();
}

// ================= 메인 루프 =================
void loop() {
  server.handleClient();
  unsigned long currentMillis = millis();

  if (currentMillis - lastDhtUpdate >= 2000 || lastDhtUpdate == 0) {
    lastDhtUpdate = currentMillis;
    hum = dht.readHumidity();
    temp = dht.readTemperature();
  }

  if (currentMillis - lastWeatherUpdate >= weatherInterval) {
    lastWeatherUpdate = currentMillis;
    updateWeather();
  }

  if (currentMillis - lastNewsUpdate >= newsInterval) {
    lastNewsUpdate = currentMillis;
    updateNews();
  }

  if (currentMillis - lastUiUpdate >= 250) {
    lastUiUpdate = currentMillis;

    time_t now = time(nullptr);
    struct tm* timeinfo = localtime(&now);

    if (timeinfo->tm_min != lastAlarmMinute) {
      lastAlarmMinute = timeinfo->tm_min;
      alarmStopped = false;
    }

    bool isAlarmTime = false;
    for (int i = 0; i < alarmCount; i++) {
      if (timeinfo->tm_hour == alarms[i].hour && timeinfo->tm_min == alarms[i].minute) {
        isAlarmTime = true;
        break;
      }
    }

    bool ringing = (isAlarmTime && timeinfo->tm_sec < 15 && !alarmStopped);
    if (ringing) {
      if (timeinfo->tm_sec % 2 == 0) {
        tone(BUZZER_PIN, 1000);
      } else {
        noTone(BUZZER_PIN);
      }
    } else {
      noTone(BUZZER_PIN);
    }

    // 할일 목록 또는 뉴스 모드 렌더링
    if (tftMode == MODE_TODO || tftMode == MODE_NEWS) {
      if (tftScreenDirty) {
        if (tftMode == MODE_TODO) drawTodoScreen();
        else drawNewsScreen();
      }

      char miniTimeBuf[8];
      snprintf(miniTimeBuf, sizeof(miniTimeBuf), "%02d:%02d", timeinfo->tm_hour, timeinfo->tm_min);
      String miniTimeStr(miniTimeBuf);
      if (miniTimeStr != lastSubHeaderTime) {
        lastSubHeaderTime = miniTimeStr;
        uint16_t headerBg = (tftMode == MODE_TODO) ? ILI9341_DARKGREEN : ILI9341_NAVY;
        tft.setTextColor(ILI9341_YELLOW, headerBg);
        tft.setTextSize(2);
        tft.setCursor(242, 16);
        tft.print(miniTimeStr);
      }
      return;
    }

    // 시계 화면 렌더링: 날짜
    char dateBuf[16];
    snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d",
             timeinfo->tm_year + 1900, timeinfo->tm_mon + 1, timeinfo->tm_mday);
    String dateStr(dateBuf);
    if (dateStr != lastDateStr) {
      lastDateStr = dateStr;
      tft.setTextColor(ILI9341_SILVER, ILI9341_BLACK);
      tft.setTextSize(2);
      tft.setCursor(14, 12);
      tft.print(dateStr);
    }

    // 시계 화면 렌더링: 시각
    char timeBuf[12];
    snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d:%02d",
             timeinfo->tm_hour, timeinfo->tm_min, timeinfo->tm_sec);
    String timeStr(timeBuf);
    if (timeStr != lastTimeStr) {
      lastTimeStr = timeStr;
      tft.setTextColor(ILI9341_WHITE, ILI9341_BLACK);
      tft.setTextSize(4);
      tft.setCursor(14, 38);
      tft.print(timeStr);
    }

    // 시계 화면 렌더링: 시각 아래 오늘 요일 표시
    if (timeinfo->tm_wday != lastWday && timeinfo->tm_wday >= 0 && timeinfo->tm_wday < 7) {
      lastWday = timeinfo->tm_wday;
      tft.fillRect(14, 76, 120, 26, ILI9341_BLACK);
      u8g2.setFont(u8g2_font_unifont_t_korean1);
      u8g2.setFontMode(1);
      // 일요일은 빨간색, 토요일은 하늘색, 평일은 은색으로 표시
      uint16_t wdayColor = ILI9341_SILVER;
      if (lastWday == 0) wdayColor = ILI9341_RED;
      else if (lastWday == 6) wdayColor = ILI9341_CYAN;
      u8g2.setForegroundColor(wdayColor);
      u8g2.drawUTF8(16, 96, WEEKDAYS_KO[lastWday]);
    }

    // 알람 배지
    String badgeText = "";
    int badgeColor = ILI9341_DARKGREEN;

    if (ringing) {
      badgeText = "ALARM";
      badgeColor = (timeinfo->tm_sec % 2 == 0) ? ILI9341_RED : ILI9341_DARKGREY;
    } else {
      badgeColor = ILI9341_DARKGREEN;
      if (alarmCount > 0) {
        char nextBuf[8];
        snprintf(nextBuf, sizeof(nextBuf), "%02d:%02d", alarms[0].hour, alarms[0].minute);
        badgeText = String(nextBuf);
      } else {
        badgeText = "OFF";
      }
    }

    if (badgeText != lastAlarmBadge || badgeColor != lastAlarmBg) {
      lastAlarmBadge = badgeText;
      lastAlarmBg = badgeColor;
      tft.fillRoundRect(228, 10, 80, 28, 6, badgeColor);
      tft.setTextColor(ILI9341_WHITE, badgeColor);
      tft.setTextSize(2);
      tft.setCursor(238, 17);
      tft.print(badgeText);
    }

    // 실내 온습도 바
    int tempHundred = isnan(temp) ? -9999 : (int)(temp * 100);
    int humTen = isnan(hum) ? -9999 : (int)(hum * 10);

    if (tempHundred != lastTempHundred || humTen != lastHumTen) {
      lastTempHundred = tempHundred;
      lastHumTen = humTen;
      tft.fillRoundRect(12, 200, 296, 32, 8, ILI9341_DARKGREY);
      tft.setTextSize(2);
      tft.setCursor(22, 208);

      if (isnan(hum) || isnan(temp)) {
        tft.setTextColor(ILI9341_RED, ILI9341_DARKGREY);
        tft.print(F("Indoor DHT11 Error"));
      } else {
        char indoorBuf[32];
        snprintf(indoorBuf, sizeof(indoorBuf), "IN %.1fC  |  %.0f%%", temp, hum);
        tft.setTextColor(ILI9341_WHITE, ILI9341_DARKGREY);
        tft.print(indoorBuf);
      }
    }
  }
}