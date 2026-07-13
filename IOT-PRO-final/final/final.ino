/*
  ================================================
     שם מלא:  מוחמד שבלי
  פרויקט: מערכת לחצן מצוקה חכמה בזמן אמת
  לוח: ESP8266 (NodeMCU)
  תקשורת: WebSocket + JSON
  ================================================
*/

#include <WiFi.h>
#include <WebSocketsClient.h>
#include <ArduinoJson.h>

// ---------- הגדרות רשת ----------
const char* ssid             = "Shibli";      
const char* password         = "012345678";     
const char* websocket_server = "10.0.0.4";  // <-- ضعي هذا الرقم بالضبط بدلاً من القديم
const int   websocket_port   = 3000;
const char* websocket_path   = "/";

// ---------- פינים ----------
// ---------------- פינים (ESP32) ----------------
const int buttonPin = 22;  // לחצן מצוקה מחובר ל-G22 (Interrupt)
const int ledPin    = 5;   // LED אדום מחובר ל-G5
const int buzzerPin = 17;  // Buzzer מחובר ל-G17

// ---------- מכונת מצבים ----------
enum State { NORMAL, ALERT, NEUTRALIZED };
State systemState = NORMAL;

// ---------- משתני Interrupt ----------
volatile bool panicPressed = false;
volatile unsigned long lastInterruptTime = 0;   // ל-Debounce

// ---------- תזמונים ----------
const unsigned long HEARTBEAT_INTERVAL = 600000UL; // 10 דקות
const unsigned long HEARTBEAT_PULSE    = 100;      // משך הבהוב תקינות
const unsigned long NEUTRALIZE_TIME    = 3000;     // שהייה בניטרול לפני חזרה לשגרה

unsigned long lastHeartbeat   = 0;
unsigned long heartbeatStart  = 0;
bool          heartbeatOn     = false;
unsigned long neutralizedTime = 0;

WebSocketsClient webSocket;

// ---------- Interrupt עם Debounce ----------
void IRAM_ATTR handleInterrupt() {
  unsigned long now = millis();
  if (now - lastInterruptTime > 200) {
    panicPressed = true;
    lastInterruptTime = now;
  }
}

// ---------- שליחת סטטוס בפורמט JSON ----------
void sendStatus(const char* status) {
  StaticJsonDocument<128> doc;
  doc["device_id"] = "ESP01";
  doc["status"]    = status;

  String jsonStr;
  serializeJson(doc, jsonStr);
  webSocket.sendTXT(jsonStr);
  Serial.println("Sent: " + jsonStr);
}

const char* stateToString(State s) {
  switch (s) {
    case ALERT:       return "ALERT";
    case NEUTRALIZED: return "NEUTRALIZED";
    default:          return "NORMAL";
  }
}

// ---------- אירועי WebSocket ----------
void webSocketEvent(WStype_t type, uint8_t* payload, size_t length) {
  switch (type) {

    case WStype_CONNECTED:
      Serial.println("WebSocket connected");
      // שולחים את המצב הנוכחי רק אחרי חיבור אמיתי לשרת
      sendStatus(stateToString(systemState));
      break;

    case WStype_DISCONNECTED:
      Serial.println("WebSocket disconnected");
      break;

    case WStype_TEXT: {
      StaticJsonDocument<128> doc;
      DeserializationError err = deserializeJson(doc, payload, length);
      if (err) return;

      const char* command = doc["command"];
      // ביטול מותר רק דרך דף האינטרנט - אין כיבוי דרך הלחצן
      if (command != nullptr && String(command) == "cancel" && systemState == ALERT) {
        systemState = NEUTRALIZED;
        neutralizedTime = millis();
        noTone(buzzerPin);
        digitalWrite(ledPin, LOW);
        sendStatus("NEUTRALIZED");
        Serial.println("Alert neutralized from web page");
      }
      break;
    }

    default:
      break;
  }
}

void setup() {
  pinMode(buttonPin, INPUT_PULLUP);
  pinMode(ledPin, OUTPUT);
  pinMode(buzzerPin, OUTPUT);
  digitalWrite(ledPin, LOW);

  attachInterrupt(digitalPinToInterrupt(buttonPin), handleInterrupt, FALLING);

  Serial.begin(115200);
  Serial.println();
  Serial.print("Connecting to WiFi");

  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("Connected! IP: ");
  Serial.println(WiFi.localIP());

  webSocket.begin(websocket_server, websocket_port, websocket_path);
  webSocket.onEvent(webSocketEvent);
  webSocket.setReconnectInterval(5000);   // חיבור מחדש אוטומטי

  lastHeartbeat = millis();
}

void loop() {
  webSocket.loop();
  unsigned long now = millis();

  // ---------- לחיצת מצוקה (מה-Interrupt) ----------
  if (panicPressed) {
    panicPressed = false;
    if (systemState == NORMAL) {
      systemState = ALERT;
      sendStatus("ALERT");
      Serial.println("PANIC BUTTON PRESSED!");
    }
    // במצב ALERT או NEUTRALIZED - לחיצה נוספת לא עושה כלום
  }

  // ---------- התנהגות לפי מצב ----------
  switch (systemState) {

    case NORMAL:
      // הבהוב אחד קצר כל 10 דקות, ללא delay
      if (!heartbeatOn && now - lastHeartbeat >= HEARTBEAT_INTERVAL) {
        digitalWrite(ledPin, HIGH);
        heartbeatOn = true;
        heartbeatStart = now;
        lastHeartbeat = now;
      }
      if (heartbeatOn && now - heartbeatStart >= HEARTBEAT_PULSE) {
        digitalWrite(ledPin, LOW);
        heartbeatOn = false;
      }
      noTone(buzzerPin);
      break;

    case ALERT: {
      // לד מהבהב מהר (כל 250ms)
      digitalWrite(ledPin, (now % 500 < 250) ? HIGH : LOW);

      // זמזום עולה ויורד: תדר שנע בין 600Hz ל-1400Hz הלוך וחזור
      unsigned long t = now % 2000;
      int freq = (t < 1000)
                   ? map(t, 0, 999, 600, 1400)      // עולה
                   : map(t, 1000, 1999, 1400, 600); // יורד
      tone(buzzerPin, freq);
      break;
    }

    case NEUTRALIZED:
      // שקט מוחלט, ואחרי 3 שניות חוזרים לשגרה
      digitalWrite(ledPin, LOW);
      noTone(buzzerPin);
      if (now - neutralizedTime >= NEUTRALIZE_TIME) {
        systemState = NORMAL;
        lastHeartbeat = now;
        sendStatus("NORMAL");
        Serial.println("Back to NORMAL state");
      }
      break;
  }
}