#include <Wire.h>
#include "MAX30100_PulseOximeter.h"
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <SPI.h>
#include <LoRa.h>

// =================== CẤU HÌNH ===================
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
#define I2C_SDA 8
#define I2C_SCL 9

#define NODE_ID 2     // Node 2
#define NSS 7         // CS LoRa
#define RST 2         // RST LoRa
#define DIO0 3        // DIO0 LoRa

#define REPORTING_PERIOD_MS 500  // Cập nhật cảm biến
#define LORA_FREQ 433E6

// ---- CẤU HÌNH ĐO PIN ----
#define BATTERY_PIN A1          // chân ADC trên ESP32-C3
#define BATTERY_MIN_V 2.5       // điện áp coi là hết pin
#define BATTERY_MAX_V 4.0       // điện áp đầy pin

// =================== BIẾN TOÀN CỤC ===================
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);
PulseOximeter pox;
uint32_t tsLastDisplay = 0;
float heartRate = 0;
float spo2 = 0;

// =================== HÀM ĐO PIN ===================
// Đọc điện áp pin từ ADC (qua cầu phân áp 100k - 33k) có lọc trung bình
float readBatteryVoltage() {
  const int NUM_SAMPLES = 16;
  uint32_t sum = 0;

  for (int i = 0; i < NUM_SAMPLES; i++) {
    sum += analogRead(BATTERY_PIN);
    delayMicroseconds(200);  // nghỉ nhẹ để giảm nhiễu
  }

  float raw = sum / (float)NUM_SAMPLES; // trung bình ADC 0..4095
  float vAdc = raw * 3.3 / 4095.0;      // điện áp tại chân ADC (V)

  // Cầu phân áp: Vin -> 100k -> (ADC) -> 33k -> GND
  // Vadc = Vbat * (33 / (100 + 33)) => Vbat = Vadc * (133 / 33)
  float vBat = vAdc * (133.0 / 33.0);
  return vBat;
}

// Quy đổi điện áp pin -> số vạch 0..4, dùng hysteresis để tránh nhấp nháy
//
// Ngưỡng chính (xấp xỉ):
//   < 2.5V     : 0 vạch
//   ~2.5–2.9V  : 1 vạch
//   ~2.9–3.3V  : 2 vạch
//   ~3.3–3.7V  : 3 vạch
//   ~3.7–4.0V  : 4 vạch
//
// Hysteresis: mỗi mức có biên trên/dưới lệch nhau 0.05–0.1V
uint8_t getBatteryLevelBars() {
  float vBat = readBatteryVoltage();
  static uint8_t lastLevel = 0;   // nhớ mức cũ

  // kẹp an toàn
  if (vBat < BATTERY_MIN_V) vBat = BATTERY_MIN_V;
  if (vBat > BATTERY_MAX_V) vBat = BATTERY_MAX_V;

  switch (lastLevel) {
    case 0:
      // từ 0 lên 1 chỉ khi > 2.6V
      if (vBat > 2.6) lastLevel = 1;
      break;

    case 1:
      // về 0 nếu tụt < 2.5V
      if (vBat < 2.5)        lastLevel = 0;
      // lên 2 nếu vượt > 3.0V
      else if (vBat > 3.0)   lastLevel = 2;
      break;

    case 2:
      // về 1 nếu tụt < 2.9V
      if (vBat < 2.9)        lastLevel = 1;
      // lên 3 nếu vượt > 3.4V
      else if (vBat > 3.4)   lastLevel = 3;
      break;

    case 3:
      // về 2 nếu tụt < 3.3V
      if (vBat < 3.3)        lastLevel = 2;
      // lên 4 nếu vượt > 3.8V
      else if (vBat > 3.8)   lastLevel = 4;
      break;

    case 4:
      // về 3 nếu tụt < 3.7V
      if (vBat < 3.7)        lastLevel = 3;
      break;
  }

  return lastLevel;
}

// Vẽ icon pin nhỏ 4 vạch
void drawBatteryIcon(int x, int y, uint8_t level) {
  if (level > 4) level = 4;

  int w = 20;       // chiều rộng thân pin
  int h = 8;        // chiều cao thân pin
  int tipW = 2;     // chiều rộng đầu pin
  int barGap = 1;   // khoảng cách giữa các vạch

  // khung pin
  display.drawRect(x, y, w, h, SSD1306_WHITE);
  // đầu pin
  display.fillRect(x + w, y + 2, tipW, h - 4, SSD1306_WHITE);

  // vùng bên trong để vẽ vạch
  int innerW = w - 4;
  int innerH = h - 4;
  int barW = (innerW - 3 * barGap) / 4;  // 4 vạch

  for (int i = 0; i < level; i++) {
    int bx = x + 2 + i * (barW + barGap);
    int by = y + 2;
    display.fillRect(bx, by, barW, innerH, SSD1306_WHITE);
  }
}

// =================== HÀM CALLBACK ===================
void onBeatDetected() {
  Serial.println("Beat!");
}

// =================== SETUP ===================
void setup() {
  Serial.begin(115200);
  Wire.begin(I2C_SDA, I2C_SCL);

  // Tùy core, nếu có thì bật:
  // analogReadResolution(12);

  // --- Khởi tạo LoRa ---
  LoRa.setPins(NSS, RST, DIO0);
  if (!LoRa.begin(LORA_FREQ)) {
    Serial.println("LoRa init failed!");
    while (1);
  }
  Serial.println("LoRa init OK");

  // --- Khởi tạo OLED ---
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED init failed!");
    while (1);
  }

  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SSD1306_WHITE);
  display.setCursor(0, 0);
  display.println("Initializing MAX30100...");
  display.display();

  // --- Khởi tạo MAX30100 ---
  if (!pox.begin()) {
    Serial.println("MAX30100 FAILED!");
    display.clearDisplay();
    display.setCursor(0, 0);
    display.println("MAX30100 FAILED!");
    display.display();
    while (1);
  }

  pox.setIRLedCurrent(MAX30100_LED_CURR_7_6MA);
  pox.setOnBeatDetectedCallback(onBeatDetected);

  display.clearDisplay();
  display.setCursor(0, 0);
  display.println("MAX30100 READY");
  display.display();
}

// =================== LOOP ===================
void loop() {
  // --- Đo nhịp tim liên tục ---
  pox.update();

  if (millis() - tsLastDisplay > REPORTING_PERIOD_MS) {
    heartRate = pox.getHeartRate();
    spo2 = pox.getSpO2();

    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println("Patient-1");

    display.setTextSize(2);
    display.setCursor(0, 16);
    display.print("HR: ");
    display.print(heartRate, 0);
    display.println(" bpm");

    display.setCursor(0, 40);
    display.print("SpO2: ");
    display.print(spo2, 0);
    display.println(" %");

    // --- VẼ ICON PIN Ở GÓC PHẢI ---
    uint8_t batLevel = getBatteryLevelBars();
    drawBatteryIcon(SCREEN_WIDTH - 22, 0, batLevel);

    display.display();

    tsLastDisplay = millis();
  }

  // --- Lắng nghe lệnh từ Master ---
  int packetSize = LoRa.parsePacket();
  if (packetSize) {
    String req = LoRa.readString();
    req.trim();
    Serial.println("Nhận: " + req);

    // Nếu nhận đúng yêu cầu cho Node này, gửi phản hồi
    if (req == "REQ_2") {
      String data = String(NODE_ID) +
                    ":HR=" + String(heartRate, 0) +
                    ",SpO2=" + String(spo2, 0);

      LoRa.beginPacket();
      LoRa.print(data);
      LoRa.endPacket();

      Serial.println("Đã gửi: " + data);
    }
  }
}
