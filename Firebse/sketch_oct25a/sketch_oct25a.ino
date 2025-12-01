// #include <SPI.h>
// #include <LoRa.h>
// #include <WiFi.h>
// #include <FirebaseESP32.h>
// #include <addons/TokenHelper.h>
// #include <addons/RTDBHelper.h>

// // ==== Thông tin WiFi ====
// #define WIFI_SSID "P605"
// #define WIFI_PASSWORD "12345679"

// // ==== Thông tin Firebase ====
// #define API_KEY "AIzaSyCjFNnO_L7R-Pmx-hL4sKhcQJosW0n0Q84"
// #define DATABASE_URL "https://datn-b3484-default-rtdb.firebaseio.com/"
// #define USER_EMAIL "buikhoa16102003@gmail.com"      
// #define USER_PASSWORD "Kma1610@"

// // ======== Firebase object ========
// FirebaseData fbdo;
// FirebaseAuth auth;
// FirebaseConfig config;

// // ======== LoRa cấu hình ========
// #define LORA_NSS   5    // CS LoRa
// #define LORA_RST   21
// #define LORA_DIO0  22
// #define LORA_FREQ  433E6

// #define POLL_INTERVAL_MS 3000   // 3 giây giữa mỗi lần hỏi
// const int NODE_COUNT = 2;
// int currentNode = 1;
// unsigned long lastPollTime = 0;

// // ======== Hàm setup ========
// void setup() {
//   Serial.begin(115200);
//   while (!Serial);

//   // --- Kết nối WiFi ---
//   WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
//   Serial.print("Đang kết nối WiFi");
//   while (WiFi.status() != WL_CONNECTED) {
//     Serial.print(".");
//     delay(300);
//   }
//   Serial.println();
//   Serial.print("✅ Đã kết nối WiFi, IP: ");
//   Serial.println(WiFi.localIP());

//   // --- Cấu hình Firebase ---
//   config.api_key = API_KEY;
//   config.database_url = DATABASE_URL;
//   auth.user.email = USER_EMAIL;
//   auth.user.password = USER_PASSWORD;
//   config.token_status_callback = tokenStatusCallback;

//   Firebase.begin(&config, &auth);
//   Firebase.reconnectNetwork(true);

//   // --- Khởi tạo LoRa ---
//   LoRa.setPins(LORA_NSS, LORA_RST, LORA_DIO0);
//   if (!LoRa.begin(LORA_FREQ)) {
//     Serial.println("❌ LoRa init failed!");
//     while (1);
//   }

//   Serial.println("\n===== LoRa Master (Polling Mode) =====");
//   Serial.println("Sẵn sàng truy vấn các node Slave...");
// }

// // ======== Hàm loop ========
// void loop() {
//   unsigned long now = millis();

//   // --- Đến thời điểm hỏi node tiếp theo ---
//   if (now - lastPollTime >= POLL_INTERVAL_MS) {
//     String req = "REQ_" + String(currentNode);

//     Serial.println();
//     Serial.print("📡 Gửi yêu cầu tới Node ");
//     Serial.println(currentNode);

//     LoRa.beginPacket();
//     LoRa.print(req);
//     LoRa.endPacket();

//     // --- Chờ phản hồi ---
//     unsigned long waitStart = millis();
//     bool gotResponse = false;

//     while (millis() - waitStart < 2000) {  // timeout 2 giây
//       int packetSize = LoRa.parsePacket();
//       if (packetSize) {
//         String incoming = "";
//         while (LoRa.available()) {
//           incoming += (char)LoRa.read();
//         }

//         incoming.trim();
//         Serial.print("📨 Nhận phản hồi: ");
//         Serial.println(incoming);

//         // Dữ liệu dạng: "1:HR=75,SpO2=98"
//         int colonIndex = incoming.indexOf(':');
//         int commaIndex = incoming.indexOf(',');

//         if (colonIndex > 0 && commaIndex > colonIndex) {
//           String nodeID = incoming.substring(0, colonIndex);
//           String hrPart = incoming.substring(colonIndex + 1, commaIndex);
//           String spo2Part = incoming.substring(commaIndex + 1);

//           // Tách giá trị
//           int hrValue = hrPart.substring(hrPart.indexOf('=') + 1).toInt();
//           int spo2Value = spo2Part.substring(spo2Part.indexOf('=') + 1).toInt();

//           Serial.printf("✅ Node %s → HR=%d, SpO2=%d\n", nodeID.c_str(), hrValue, spo2Value);

//           // --- GỬI DỮ LIỆU LÊN FIREBASE ---
//           if (Firebase.ready()) {
//             String path = "/LoRaData/Node_" + nodeID;

//             bool ok1 = Firebase.setInt(fbdo, path + "/HeartRate", hrValue);
//             bool ok2 = Firebase.setInt(fbdo, path + "/SpO2", spo2Value);
//             bool ok3 = Firebase.setTimestamp(fbdo, path + "/timestamp");

//             if (ok1 && ok2 && ok3)
//               Serial.println("🔥 Đã gửi dữ liệu lên Firebase!");
//             else
//               Serial.printf("⚠️ Lỗi Firebase: %s\n", fbdo.errorReason().c_str());
//           }
//         } else {
//           Serial.println("⚠️ Dữ liệu lỗi: " + incoming);
//         }

//         gotResponse = true;
//         break;
//       }
//     }

//     if (!gotResponse) {
//       Serial.printf("❌ Node %d không phản hồi!\n", currentNode);
//     }

//     // --- Chuẩn bị hỏi node tiếp theo ---
//     currentNode++;
//     if (currentNode > NODE_COUNT) currentNode = 1;
//     lastPollTime = now;
//   }
// }

#include <SPI.h>
#include <LoRa.h>
#include <WiFi.h>
#include <FirebaseESP32.h>
#include <addons/TokenHelper.h>
#include <addons/RTDBHelper.h>
#include <time.h>

// ==== Thông tin WiFi ====
#define WIFI_SSID "P605"
#define WIFI_PASSWORD "12345679"

// ==== Thông tin Firebase ====
#define API_KEY "AIzaSyCjFNnO_L7R-Pmx-hL4sKhcQJosW0n0Q84"
#define DATABASE_URL "https://datn-b3484-default-rtdb.firebaseio.com/"
#define USER_EMAIL "buikhoa16102003@gmail.com"      
#define USER_PASSWORD "Kma1610@"

// ======== Firebase object ========
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

// ======== LoRa cấu hình ========
#define LORA_NSS   5
#define LORA_RST   21
#define LORA_DIO0  22
#define LORA_FREQ  433E6

#define POLL_INTERVAL_MS 3000
const int NODE_COUNT = 2;
int currentNode = 1;
unsigned long lastPollTime = 0;

// ======== Hàm mô phỏng dữ liệu phản hồi ========
String simulateNodeResponse(int nodeID) {
  int hr = random(60, 110);    // Nhịp tim 60–110 bpm
  int spo2 = random(94, 100);  // SpO2 94–100%
  String data = String(nodeID) + ":HR=" + String(hr) + ",SpO2=" + String(spo2);
  return data;
}

// ======== Setup ========
void setup() {
  Serial.begin(115200);
  while (!Serial);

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
  auth.user.email = USER_EMAIL;
  auth.user.password = USER_PASSWORD;
  config.token_status_callback = tokenStatusCallback;
  Firebase.begin(&config, &auth);
  Firebase.reconnectNetwork(true);

  // --- Khởi tạo LoRa ---
  LoRa.setPins(LORA_NSS, LORA_RST, LORA_DIO0);
  if (!LoRa.begin(LORA_FREQ)) {
    Serial.println("❌ LoRa init failed!");
    while (1);
  }

  // --- Cấu hình thời gian NTP để tạo ID theo thời gian ---
  configTime(7 * 3600, 0, "pool.ntp.org"); // GMT+7 (Việt Nam)
  Serial.println("\n===== LoRa Master (Giả lập dữ liệu - ID thời gian) =====");
}

// ======== Hàm tạo ID theo thời gian ========
String generateTimeID() {
  time_t now = time(nullptr);
  struct tm *tm_info = localtime(&now);
  char buffer[25];
  strftime(buffer, 25, "%Y-%m-%d_%H-%M-%S", tm_info);
  return String(buffer);
}

// ======== Loop ========
void loop() {
  unsigned long now = millis();

  if (now - lastPollTime >= POLL_INTERVAL_MS) {
    String req = "REQ_" + String(currentNode);

    Serial.println();
    Serial.print("📡 Gửi yêu cầu tới Node ");
    Serial.println(currentNode);

    LoRa.beginPacket();
    LoRa.print(req);
    LoRa.endPacket();

    delay(500); // mô phỏng độ trễ phản hồi

    // === GIẢ LẬP DỮ LIỆU PHẢN HỒI ===
    String incoming = simulateNodeResponse(currentNode);
    Serial.print("📨 Nhận phản hồi (giả lập): ");
    Serial.println(incoming);

    int colonIndex = incoming.indexOf(':');
    int commaIndex = incoming.indexOf(',');

    if (colonIndex > 0 && commaIndex > colonIndex) {
      String nodeID = incoming.substring(0, colonIndex);
      String hrPart = incoming.substring(colonIndex + 1, commaIndex);
      String spo2Part = incoming.substring(commaIndex + 1);

      int hrValue = hrPart.substring(hrPart.indexOf('=') + 1).toInt();
      int spo2Value = spo2Part.substring(spo2Part.indexOf('=') + 1).toInt();

      Serial.printf("✅ Node %s → HR=%d, SpO2=%d\n", nodeID.c_str(), hrValue, spo2Value);

      // --- GỬI DỮ LIỆU LÊN FIREBASE ---
      if (Firebase.ready()) {
        String path = "/LoRaData/Node_" + nodeID;
        String recordID = generateTimeID(); // ID dạng thời gian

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
      }
    } else {
      Serial.println("⚠️ Dữ liệu lỗi: " + incoming);
    }

    currentNode++;
    if (currentNode > NODE_COUNT) currentNode = 1;
    lastPollTime = now;
  }
}





