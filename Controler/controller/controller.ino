#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <FirebaseESP32.h>
#include <addons/TokenHelper.h>
#include <addons/RTDBHelper.h>
#include <time.h>

#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>

// ==== Thông tin WiFi ====
#define WIFI_SSID     "KHOA9922"
#define WIFI_PASSWORD "12345678"

// ==== Thông tin Firebase ====
#define API_KEY       "AIzaSyCjFNnO_L7R-Pmx-hL4sKhcQJosW0n0Q84"
#define DATABASE_URL  "https://datn-b3484-default-rtdb.firebaseio.com/"
#define USER_EMAIL    "buikhoa16102003@gmail.com"
#define USER_PASSWORD "Kma1610@"
///////////LED//////
#define WIFI_LED 26
#define LED_NODE1 25
#define LED_NODE2 33
int missCountNode1 = 0;
int missCountNode2 = 0;
// ======== Firebase object ========
FirebaseData   fbdo;
FirebaseAuth   auth;
FirebaseConfig config;
// ======== Module Sim ========
HardwareSerial sim(2);
const int RXp = 16;
const int TXp = 17;
bool simSending = false;
unsigned long simStartTime = 0;
String pendingPhone = "";
String pendingMsg = "";
// ======== LoRa cấu hình ========
#define LORA_NSS   5
#define LORA_RST   15
#define LORA_DIO0  22
#define LORA_FREQ  433E6

#define POLL_INTERVAL_MS 500   
const int NODE_COUNT = 2;
int currentNode = 1;
unsigned long lastPollTime = 0;

// ===== TFT chân theo mạch của bạn =====
#define TFT_CS    13
#define TFT_DC    12
#define TFT_RST   -1      // RST nối 3V3
#define TFT_SCK   27
#define TFT_MOSI  14

// ===== Kích thước màn (ST7735 1.8" thường 128x160, rotation=0) =====
#define SCREEN_W 128
#define SCREEN_H 160

SPIClass hspi(HSPI);
Adafruit_ST7735 tft = Adafruit_ST7735(&hspi, TFT_CS, TFT_DC, TFT_RST);
const uint16_t kma[3600]PROGMEM={
};
// ===== Tiện ích in chữ ngắn gọn =====
void printText(const char *text, uint16_t color, int x, int y, uint8_t textSize) {
  tft.setCursor(x, y);
  tft.setTextColor(color);
  tft.setTextSize(textSize);
  tft.print(text);
}

// ---- helper: in chuỗi căn giữa trong 1 khung (cột) ----
void printCentered(int x, int y, int w, const char* text, uint8_t textSize, uint16_t color) {
  int16_t x1, y1;
  uint16_t tw, th;
  tft.setTextSize(textSize);
  tft.getTextBounds(text, 0, 0, &x1, &y1, &tw, &th);
  int cx = x + (w - (int)tw) / 2;
  if (cx < x) cx = x;
  tft.setCursor(cx, y);
  tft.setTextColor(color);
  tft.print(text);
}

// ===== Biến dữ liệu mỗi node =====
int spo2_node1 = 0;
int bpm_node1  = 0;
int spo2_node2 = 0;
int bpm_node2  = 0;

// ===== Layout cố định =====
const uint8_t HEADER_H = 18;   // chiều cao thanh tiêu đề
const uint8_t LOGO_X   = 4;
const uint8_t LOGO_Y   = 22;
const uint8_t LOGO_W   = 50;   // ảnh kma 50x50
const uint8_t LOGO_H   = 50;

const uint8_t INFO_X   = 0;   // cột chữ bên phải logo
const uint8_t INFO_Y   = 24;   // dòng đầu
const uint8_t INFO_DY  = 12;   // bước dòng

const uint8_t PANEL_Y1 = 76;   // y panel Node 1
const uint8_t PANEL_Y2 = 116;  // y panel Node 2
const uint8_t PANEL_H  = 40;   // chiều cao panel
const uint8_t PANEL_R  = 6;    // bo góc

// ===== Vẽ panel Node: 2 cột bằng nhau (SpO2 | BPM) =====
void drawNodePanel(uint16_t y, const char* nodeLabel, uint8_t spo2, uint8_t bpm) {
  // Panel nền + khung
  tft.fillRoundRect(0, y, SCREEN_W, PANEL_H, PANEL_R, ST77XX_BLACK);
  tft.drawRoundRect(0, y, SCREEN_W, PANEL_H, PANEL_R, ST77XX_GREEN);

  // Tiêu đề panel (góc trái)
  tft.setTextSize(1);
  tft.setTextColor(ST77XX_YELLOW);
  tft.setCursor(6, y + 4);
  tft.print(nodeLabel);

  // Chia 2 cột bằng nhau
  const int midX   = SCREEN_W / 2;
  const int colPad = 2;
  const int colW   = midX - 2 * colPad; // chiều rộng mỗi cột
  const int leftX  = colPad;
  const int rightX = midX + colPad;

  // Vạch dọc ngăn 2 cột
  tft.drawFastVLine(midX, y + 2, PANEL_H - 4, ST77XX_WHITE);

  // Nhãn
  printCentered(leftX,  y + 14, colW, "SpO2", 1, ST77XX_WHITE);
  printCentered(rightX, y + 14, colW, "BPM",  1, ST77XX_WHITE);

  // Giá trị
  char bufL[12]; snprintf(bufL, sizeof(bufL), "%u %%", spo2);
  char bufR[12]; snprintf(bufR, sizeof(bufR), "%u", bpm);
  printCentered(leftX,  y + 26, colW, bufL, 1, ST77XX_CYAN);
  printCentered(rightX, y + 26, colW, bufR, 1, ST77XX_MAGENTA);
}

// ===== Chỉ cập nhật số trong panel =====
void updateNodeNumbers(uint16_t y, uint8_t spo2, uint8_t bpm) {
  const int midX   = SCREEN_W / 2;
  const int colPad = 2;
  const int colW   = midX - 2 * colPad;
  const int leftX  = colPad;
  const int rightX = midX + colPad;

  const int valY = y + 26;
  const int valH = 10;

  // SpO2
  tft.fillRect(leftX, valY, colW, valH, ST77XX_BLACK);
  char bufL[12]; snprintf(bufL, sizeof(bufL), "%u %%", spo2);
  printCentered(leftX, valY, colW, bufL, 1, ST77XX_CYAN);

  // BPM
  tft.fillRect(rightX, valY, colW, valH, ST77XX_BLACK);
  char bufR[12]; snprintf(bufR, sizeof(bufR), "%u", bpm);
  printCentered(rightX, valY, colW, bufR, 1, ST77XX_MAGENTA);
}

// ===== Thanh ngang giữa 2 node =====
void drawMiddleSeparator() {
  int gapTop = PANEL_Y1 + PANEL_H;
  int gapBot = PANEL_Y2;
  int sepY   = gapTop + (gapBot - gapTop) / 2;

  tft.fillRect(8, sepY - 1, SCREEN_W - 16, 2, ST77XX_ORANGE);
}

// ===== Vẽ header và khối logo + thông tin =====
void drawHeaderAndInfo() {
  // Header bar
  tft.fillRect(0, 0, SCREEN_W, HEADER_H, ST77XX_BLUE);
  tft.drawFastHLine(0, HEADER_H - 1, SCREEN_W, ST77XX_WHITE);

  // Tiêu đề giữa
  tft.setTextWrap(false);
  tft.setTextColor(ST77XX_WHITE);
  tft.setTextSize(1);
  tft.setCursor(40, 4);
  tft.print("MASTER");


  // 3 dòng thông tin bên phải logo
  tft.setTextColor(ST77XX_CYAN);
  tft.setTextSize(1);
  tft.setCursor(10, INFO_Y + 0*INFO_DY);
  tft.print("THIET BI GIAM SAT");
  tft.setCursor(10, INFO_Y + 1*INFO_DY);
  tft.print("THONG SO SUC KHOE");
  tft.setCursor(INFO_X, INFO_Y + 2*INFO_DY);
  tft.setTextColor(ST77XX_WHITE);
  tft.print("BUI TAN KHOA-DT050117");
}

// ===== Hàm tạo ID theo thời gian (dùng cho Firebase node push) =====
String generateTimeID() {
  time_t now = time(nullptr);
  struct tm *tm_info = localtime(&now);
  char buffer[25];
  strftime(buffer, 25, "%Y-%m-%d_%H-%M-%S", tm_info);
  return String(buffer);
}

// ===== SETUP =====
void setup() {
  Serial.begin(115200);
  sim.begin(115200, SERIAL_8N1, RXp, TXp);
  Serial.println("SIM Ready");
  delay(100);
  pinMode(WIFI_LED, OUTPUT);
  pinMode(LED_NODE1, OUTPUT);
  pinMode(LED_NODE2, OUTPUT);
  digitalWrite(WIFI_LED, LOW);   
  digitalWrite(LED_NODE1, LOW);
  digitalWrite(LED_NODE2, LOW);
  // --- Kết nối WiFi ---
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Đang kết nối WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    Serial.print(".");
    delay(300);
  }
  Serial.println();
  Serial.print("✅ Đã kết nối WiFi, IP: ");
  Serial.println(WiFi.localIP());

  // --- Cấu hình Firebase ---
  config.api_key = API_KEY;
  config.database_url = DATABASE_URL;

  auth.user.email    = USER_EMAIL;
  auth.user.password = USER_PASSWORD;

  config.token_status_callback = tokenStatusCallback; // từ TokenHelper.h

  Firebase.begin(&config, &auth);
  Firebase.reconnectNetwork(true);

  // --- Cấu hình thời gian NTP để tạo ID theo thời gian ---
  configTime(7 * 3600, 0, "pool.ntp.org"); // GMT+7 (Việt Nam)

  // --- Khởi tạo LoRa ---
  LoRa.setPins(LORA_NSS, LORA_RST, LORA_DIO0);
  if (!LoRa.begin(LORA_FREQ)) {
    Serial.println("LoRa init failed!");
    while (1);
  }
  Serial.println("===== LoRa Master + TFT + Firebase =====");
  Serial.println("Sẵn sàng truy vấn các node Slave...");

  // --- Khởi tạo HSPI cho TFT ---
  hspi.begin(TFT_SCK, -1 /*MISO*/, TFT_MOSI, TFT_CS);
  delay(20);

  // Khởi tạo màn ST7735
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(0);
  tft.fillScreen(ST77XX_BLACK);
  tft.setTextWrap(false);

  // Vẽ giao diện tĩnh
  drawHeaderAndInfo();
  drawNodePanel(PANEL_Y1, "Patient 1", spo2_node1, bpm_node1);
  drawNodePanel(PANEL_Y2, "Patient 2", spo2_node2, bpm_node2);
  drawMiddleSeparator();
}

// ===== LOOP =====
void loop() {
  checkWifi();
  unsigned long now = millis();
  // --- Đến thời điểm hỏi node tiếp theo ---
  if (now - lastPollTime >= POLL_INTERVAL_MS) {
    String req = "REQ_" + String(currentNode);

    Serial.print("📡 Gửi yêu cầu tới Node ");
    Serial.println(currentNode);
    LoRa.beginPacket();
    LoRa.print(req);
    LoRa.endPacket();

    // --- Chờ phản hồi thực từ LoRa ---
    unsigned long waitStart = millis();
    bool gotResponse = false;

    while (millis() - waitStart < 2000) {  // timeout 2 giây
      int packetSize = LoRa.parsePacket();
      if (packetSize) {
        String incoming = "";
        while (LoRa.available()) {
          incoming += (char)LoRa.read();
        }

        incoming.trim();
        Serial.print("📨 Nhận phản hồi: ");
        Serial.println(incoming);

        // Dữ liệu dạng: "1:HR=75,SpO2=98"
        int colonIndex = incoming.indexOf(':');

        if (colonIndex > 0) {
          String nodeIDStr = incoming.substring(0, colonIndex);
          String data      = incoming.substring(colonIndex + 1);

          Serial.print("✅ Node ");
          Serial.print(nodeIDStr);
          Serial.print(" → ");
          Serial.println(data);

          // ----- TÁCH HR và SpO2 -----
          int hrIndex   = data.indexOf("HR=");
          int spo2Index = data.indexOf("SpO2=");

          int hrValue   = -1;
          int spo2Value = -1;

          // Lấy HR
          if (hrIndex >= 0) {
            int hrEnd = data.indexOf(',', hrIndex);
            if (hrEnd < 0) hrEnd = data.length();
            String hrStr = data.substring(hrIndex + 3, hrEnd);  // sau "HR="
            hrValue = hrStr.toInt();
          }

          // Lấy SpO2
          if (spo2Index >= 0) {
            int spo2End = data.indexOf(',', spo2Index);
            if (spo2End < 0) spo2End = data.length();
            String spo2Str = data.substring(spo2Index + 5, spo2End); // sau "SpO2="
            spo2Value = spo2Str.toInt();
          }

          if (hrValue >= 0 && spo2Value >= 0) {
            int nodeID = nodeIDStr.toInt();

            // ===== CẬP NHẬT LÊN MÀN HÌNH =====
            switch (nodeID) {
              case 1:
                spo2_node1 = spo2Value;
                bpm_node1  = hrValue;
                updateNodeNumbers(PANEL_Y1, spo2_node1, bpm_node1);
                break;
              case 2:
                spo2_node2 = spo2Value;
                bpm_node2  = hrValue;
                updateNodeNumbers(PANEL_Y2, spo2_node2, bpm_node2);
                break;

              default:
              
                Serial.print("⚠️ NodeID chưa xử lý: ");
                Serial.println(nodeID);
                break;
            }

            // ===== GỬI DỮ LIỆU LÊN FIREBASE =====
            if (Firebase.ready()) {
              String path     = "/LoRaData/Node_" + nodeIDStr;
              String recordID = generateTimeID();   // ID dạng thời gian

              FirebaseJson json;
              json.set("HeartRate", hrValue);
              json.set("SpO2", spo2Value);
              json.set("timestamp", Firebase.getCurrentTime());

              String fullPath = path + "/" + recordID;

              if (Firebase.setJSON(fbdo, fullPath, json)) {
                Serial.printf("🔥 Đã lưu bản ghi [%s] lên Firebase!\n", recordID.c_str());
              } else {
                Serial.printf("⚠️ Lỗi Firebase: %s\n", fbdo.errorReason().c_str());
              }
            } else {
              Serial.println("⚠️ Firebase chưa sẵn sàng, bỏ qua lần gửi này.");
            }

          } else {
            Serial.println("⚠️ Không tách được HR/SpO2 từ data!");
          }

        } else {
          Serial.println("⚠️ Dữ liệu lỗi (không có dấu ':'): " + incoming);
        }
        gotResponse = true;
                // ==== CẬP NHẬT LED THEO NODE ====
        if (currentNode == 1) {
          missCountNode1 = 0;            // reset lỗi
          digitalWrite(LED_NODE1, HIGH); // bật LED node 1
        }

        if (currentNode == 2) {
          missCountNode2 = 0;            
          digitalWrite(LED_NODE2, HIGH); // bật LED node 2
        }
        break;
      }
    }

    if (!gotResponse) {
      Serial.print("❌ Node ");
      Serial.print(currentNode);
      Serial.println(" không phản hồi!");
      if (currentNode == 1) {
        missCountNode1++;
        if (missCountNode1 >= 2) digitalWrite(LED_NODE1, LOW);
      }
      if (currentNode == 2) {
        missCountNode2++;
        if (missCountNode2 >= 2) digitalWrite(LED_NODE2, LOW);
      }
    }
    // --- Chuẩn bị hỏi node tiếp theo ---
    currentNode++;
    if (currentNode > NODE_COUNT) currentNode = 1;
    lastPollTime = now;
  }
  checkFirebaseTrigger();
  handleSIM(); 
  }
void checkWifi() {
  if (WiFi.status() == WL_CONNECTED) {
    digitalWrite(WIFI_LED, HIGH);     
  } else {
    digitalWrite(WIFI_LED, LOW);      
  }
}
void startSendSMS(String phone, String msg) {
  pendingPhone = phone;
  pendingMsg = msg;
  simSending = true;
  simStartTime = millis();

  sim.println("AT+CMGF=1");  // bật chế độ nhắn tin TEXT
  delay(200);

  String cmd = "AT+CMGS=\"" + phone + "\"";
  sim.println(cmd);
  delay(300);

  sim.print(msg);
  delay(200);

  sim.write(26);  // Ctrl+Z để gửi tin
  Serial.println("📤 SIM: Bắt đầu gửi SMS...");
}

void handleSIM() {
  if (!simSending) return;

  if (millis() - simStartTime >= 6000) {  // đợi module gửi xong
    simSending = false;
    Serial.println("📨 SIM: SMS đã gửi xong!");

    // đọc dữ liệu phản hồi nếu có
    while (sim.available()) {
      Serial.write(sim.read());
    }
  }
}
void checkFirebaseTrigger() {
  if (!Firebase.ready()) return;

  bool ok = Firebase.getInt(fbdo, "/LoRaData/Test/BPM");
  if (!ok) {
    Serial.println("⚠️ Firebase error: " + fbdo.errorReason());
    return;  // không xử lý khi lỗi
  }

  int BPM = fbdo.intData();  // giá trị nhịp tim ảo

  if (BPM > 150 && !simSending) {
    String msg = "Node" "Patient1 cảnh báo : Nhịp tim cao " + String(BPM);
    startSendSMS("+84796028203", msg);
    Firebase.setInt(fbdo, "/LoRaData/Test/BPM", 0);
  }
}
