#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <DHT.h>

// --- KONFIGURASI WI-FI & MQTT ---
const char* ssid     = "ayaa sr";       
const char* password = "1sampai9";   

// Broker MQTT Publik Gratis (Stabil untuk Wokwi & Node-RED)
const char* mqtt_broker = "broker.emqx.io";
const int mqtt_port     = 1883;
64
// Topik MQTT untuk AEROGUARD
const char* topic_telemetry = "aeroguard/aya26/sensor/data";
const char* topic_status    = "aeroguard/aya26/system/status";
const char* topic_test = "aeroguard/aya26/test/simulasi";
bool modeSimulasi = false;
float suhuSimulasi = 0.0;


// --- PIN ESP32 ---
#define DHTPIN          4    // Sensor DHT22
#define DHTTYPE         DHT11
#define LED_HIJAU       32   // Status Aman
#define LED_KUNING      26   // Status Waspada
#define LED_MERAH       25   // Status Bahaya (Api)
#define BUZZER_PIN      18   // Piezo Buzzer

#define OLED_SDA        21
#define OLED_SCL        22
#define SCREEN_WIDTH    128
#define SCREEN_HEIGHT   64

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);
DHT dht(DHTPIN, DHTTYPE);

WiFiClient espClient;
PubSubClient mqttClient(espClient);

// --- AMBANG BATAS ---
const float TEMP_WARNING = 35.0;
const float TEMP_FIRE    = 45.0;
const float HUM_CRITICAL = 30.0;

unsigned long lastMsgTime = 0;
const unsigned long intervalKirim = 3000; // Baca sensor & kirim MQTT setiap 3 detik

void setup_wifi() {
  delay(10);
  Serial.print("\nMenghubungkan ke ");
  Serial.println(ssid);

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi Terhubung!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());
}

void reconnect_mqtt() {
  while (!mqttClient.connected()) {
    Serial.print("Menghubungkan ke MQTT Broker...");
    String clientId = "ESP32_Aeroguard_";
    clientId += String(random(0xffff), HEX);
    
    if (mqttClient.connect(clientId.c_str())) {
      Serial.println("TERHUBUNG!");
      mqttClient.publish(topic_status, "{\"system\":\"ONLINE\", \"msg\":\"AEROGUARD Ready\"}");
      mqttClient.subscribe(topic_test);
    } else {
      Serial.print("Gagal, rc=");
      Serial.print(mqttClient.state());
      Serial.println(". Mencoba lagi dalam 5 detik...");
      delay(5000);
    }
  }
}
void callback(char* topic, byte* payload, unsigned int length) {
  String pesan = "";
  for (int i = 0; i < length; i++) {
    pesan += (char)payload[i];
  }

  if (pesan == "off" || pesan == "OFF") {
    modeSimulasi = false; // Kembali baca sensor asli
  } else {
    suhuSimulasi = pesan.toFloat(); // Ubah teks jadi angka suhu
    modeSimulasi = true;            // Aktifkan suhu bohongan
  }
}
void setup() {
  Serial.begin(115200);
  pinMode(LED_HIJAU, OUTPUT);
  pinMode(LED_KUNING, OUTPUT);
  pinMode(LED_MERAH, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  digitalWrite(LED_HIJAU, LOW);
digitalWrite(LED_KUNING, LOW);
digitalWrite(LED_MERAH, LOW);
  noTone(BUZZER_PIN);

  dht.begin();
  Wire.begin(OLED_SDA, OLED_SCL);
  if(!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println(F("OLED Gagal!"));
    for(;;);
  }

  // Tampilan loading di OLED
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(15, 15);
  display.println("AEROGUARD IoT");
  display.setCursor(15, 30);
  display.println("Connecting WiFi...");
  display.display();

  setup_wifi();
  mqttClient.setServer(mqtt_broker, mqtt_port);
  mqttClient.setCallback(callback);
  
  display.clearDisplay();
  display.setCursor(15, 15);
  display.println("AEROGUARD IoT");
  display.setCursor(15, 30);
  display.println("MQTT Connected!");
  display.display();
  delay(1500);
}

void loop() {
  if (!mqttClient.connected()) {
    reconnect_mqtt();
  }
  mqttClient.loop();

  unsigned long now = millis();
  if (now - lastMsgTime >= intervalKirim) {
    lastMsgTime = now;

    // Baca data suhu dan kelembaban dari DHT11 setiap 3 detik
    ffloat suhu = modeSimulasi ? suhuSimulasi : dht.readTemperature();
    float kelembaban = dht.readHumidity();

    if (isnan(suhu) || isnan(kelembaban)) {
      Serial.println("Sensor DHT11 error!");
      return;
    }

    int statusKode = 0;       // 0=Aman, 1=Waspada, 2=Bahaya
    String statusTeks = "AMAN";
    float riskIndex = 0.0;    // Prediksi Indeks Risiko Api (0 - 100%)

    // --- LOGIKA KONDISI & PREDIKSI ---
    if (suhu >= TEMP_FIRE) {
      statusKode = 2;
      statusTeks = "BAHAYA (API)";
      riskIndex = 100.0;
      
      digitalWrite(LED_MERAH, HIGH);
      digitalWrite(LED_KUNING, LOW);
      digitalWrite(LED_HIJAU, LOW);

      // Alarm piezo buzzer nyaring
      tone(BUZZER_PIN, 2000); delay(150);
      tone(BUZZER_PIN, 1500); delay(150);

      // Update OLED
      display.clearDisplay();
      display.setTextSize(1); display.setCursor(0, 0); display.println("AEROGUARD - !!! FIRE !!!");
      display.setTextSize(2); display.setCursor(0, 18); display.println("FIRE ALERT!");
      display.setTextSize(1); display.setCursor(0, 42);
      display.print("Suhu: "); display.print(suhu, 1); display.println(" C");
      display.setCursor(0, 52); display.println("EVAKUASI SEKARANG!");
      display.display();
    } 
    else if (suhu >= TEMP_WARNING || kelembaban <= HUM_CRITICAL) {
      statusKode = 1;
      statusTeks = "WASPADA";
      
      // Hitung estimasi kenaikan risiko (prediksi awal)
      float tempFactor = max(0.0f, (suhu - TEMP_WARNING) / (TEMP_FIRE - TEMP_WARNING) * 50.0f);
      float humFactor = max(0.0f, (60.0f - kelembaban) / 30.0f * 50.0f);
      riskIndex = constrain(tempFactor + humFactor, 15.0, 85.0);

      digitalWrite(LED_MERAH, LOW);
      digitalWrite(LED_KUNING, HIGH);
      digitalWrite(LED_HIJAU, LOW);

      tone(BUZZER_PIN, 1000); delay(200);
      noTone(BUZZER_PIN);

      display.clearDisplay();
      display.setTextSize(1); display.setCursor(0, 0); display.println("AEROGUARD - WARNING");
      display.setCursor(0, 18); display.print("Suhu  : "); display.print(suhu, 1); display.println(" C");
      display.setCursor(0, 28); display.print("Lembab: "); display.print(kelembaban, 1); display.println(" %");
      display.setCursor(0, 42); display.print("Risiko: "); display.print(riskIndex, 0); display.println(" %");
      display.setCursor(0, 52); display.println("STATUS: WASPADA / PANAS");
      display.display();
    } 
    else {
      statusKode = 0;
      statusTeks = "AMAN";
      riskIndex = constrain((suhu / TEMP_WARNING) * 10.0, 0.0, 15.0);

      digitalWrite(LED_MERAH, LOW);
      digitalWrite(LED_KUNING, LOW);
      digitalWrite(LED_HIJAU, HIGH);
      noTone(BUZZER_PIN);

      display.clearDisplay();
      display.setTextSize(1); display.setCursor(0, 0); display.println("AEROGUARD - MONITORING");
      display.drawFastHLine(0, 10, 128, SSD1306_WHITE);
      display.setCursor(0, 16); display.print("Suhu       : "); display.print(suhu, 1); display.println(" C");
      display.setCursor(0, 28); display.print("Kelembaban : "); display.print(kelembaban, 1); display.println(" %");
      display.setCursor(0, 40); display.print("Risiko Api : "); display.print(riskIndex, 0); display.println(" %");
      display.setCursor(0, 52); display.println("STATUS     : AMAN");
      display.display();
    }

    // --- KIRIM DATA KE MQTT ---
    String payload = "{";
    payload += "\"suhu\":" + String(suhu, 2) + ",";
    payload += "\"kelembaban\":" + String(kelembaban, 2) + ",";
    payload += "\"status_kode\":" + String(statusKode) + ",";
    payload += "\"status\":\"" + statusTeks + "\",";
    payload += "\"indeks_risiko\":" + String(riskIndex, 1);
    payload += "}";

    mqttClient.publish(topic_telemetry, payload.c_str());
    Serial.print("Data Terkirim ke MQTT: ");
    Serial.println(payload);
  }
}