#include <Arduino.h>
#include <Wire.h>
#include <SensirionI2CSps30.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <ArduinoOTA.h>

const char* ssid = "Hassan";
const char* password = "hassan2004";

SensirionI2cSps30 sps30;

#define MAX_PM25                100.0
#define MAX_TEMP                 85.0

#define SUPERVISORY_PM25         35.0
#define SUPERVISORY_TEMP         45.0
#define SUPERVISORY_CONSECUTIVE   2

#define FIRE_PM25_THRESHOLD      50.0
#define FIRE_TEMP_THRESHOLD      60.0
#define FIRE_CONSECUTIVE          3
#define SMOKE_RATIO_THRESHOLD     0.6

#define ALARM_NORMAL        0
#define ALARM_SUPERVISORY   1
#define ALARM_FIRE          2

int consecutiveHighPM = 0;
int consecutiveSupervisory = 0;

#define ONE_WIRE_PIN 5
OneWire oneWire(ONE_WIRE_PIN);
DallasTemperature tempSensor(&oneWire);

String severityLevel(float pct) {
  if (pct < 10)  return "0%";
  if (pct < 25)  return "10%";
  if (pct < 50)  return "25%";
  if (pct < 75)  return "50%";
  if (pct < 100) return "75%";
  return "100% (CRITICAL)";
}

void setup() {
  Serial.begin(115200);
  delay(2000);
  Wire.begin();
  sps30.begin(Wire, 0x69);

  int16_t error;
  error = sps30.startMeasurement(SPS30_OUTPUT_FORMAT_OUTPUT_FORMAT_FLOAT);
  if (error) {
    Serial.println("SPS30 NOT detected!");
    while (1);
  }
  Serial.println("SPS30 detected and measuring...");

  pinMode(ONE_WIRE_PIN, INPUT);
  int pinState = digitalRead(ONE_WIRE_PIN);
  Serial.print("GPIO"); Serial.print(ONE_WIRE_PIN); Serial.print(" idle state: ");
  Serial.println(pinState == HIGH ? "HIGH (pull-up OK)" : "LOW (pull-up missing or short to GND)");

  delay(100);
  tempSensor.begin();
  delay(100);

  Serial.println("Scanning OneWire bus...");
  DeviceAddress addr;
  oneWire.reset_search();
  if (oneWire.search(addr)) {
    Serial.print("Device found, address: ");
    for (int i = 0; i < 8; i++) {
      if (addr[i] < 16) Serial.print("0");
      Serial.print(addr[i], HEX);
      if (i < 7) Serial.print(":");
    }
    Serial.println();
    if (addr[0] == 0x28) Serial.println("Confirmed DS18B20 family.");
    else Serial.println("WARNING: Different sensor family detected.");
  } else {
    Serial.print("ERROR: No OneWire devices found on GPIO"); Serial.print(ONE_WIRE_PIN); Serial.println(". Check wiring.");
  }
  oneWire.reset_search();

  int tempCount = tempSensor.getDeviceCount();
  Serial.print("DS18B20 sensors found: ");
  Serial.println(tempCount);
  if (tempCount == 0) {
    Serial.print("WARNING: No DS18B20 detected on GPIO"); Serial.print(ONE_WIRE_PIN); Serial.println(". Continuing without temperature.");
  } else {
    tempSensor.requestTemperatures();
    delay(750);
    float bootTemp = tempSensor.getTempCByIndex(0);
    if (bootTemp == DEVICE_DISCONNECTED_C) {
      Serial.println("WARNING: DS18B20 found but read failed!");
    } else {
      Serial.print("DS18B20 boot reading: ");
      Serial.print(bootTemp);
      Serial.println(" C  [OK]");
    }
  }

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  WiFi.begin(ssid, password);
  Serial.print("Connecting to WiFi");
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
    attempts++;
    if (attempts > 20) {
      Serial.println();
      Serial.print("WiFi Status: ");
      Serial.println(WiFi.status());
      attempts = 0;
    }
  }
  Serial.println();
  Serial.println("WiFi Connected!");
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  ArduinoOTA.setHostname("assd-esp32");
  ArduinoOTA.setPassword("assd1234");
  ArduinoOTA.begin();
  Serial.println("OTA ready — upload via WiFi at assd-esp32.local");
}

void loop() {
  ArduinoOTA.handle();

  float mc1p0, mc2p5, mc4p0, mc10p0;
  float nc0p5, nc1p0, nc2p5, nc4p0, nc10p0;
  float typicalParticleSize;
  int16_t error;
  delay(2000);

  error = sps30.readMeasurementValuesFloat(
    mc1p0, mc2p5, mc4p0, mc10p0,
    nc0p5, nc1p0, nc2p5, nc4p0, nc10p0,
    typicalParticleSize
  );

  if (error) {
    Serial.println("SPS30 read error");
    return;
  }

  float pm25 = mc2p5;
  float pmSeverity = constrain((pm25 / MAX_PM25) * 100.0, 0.0, 100.0);

  tempSensor.requestTemperatures();
  float tempC = tempSensor.getTempCByIndex(0);
  float tempSeverity = 0.0;
  bool tempValid = (tempC != DEVICE_DISCONNECTED_C);
  if (tempValid) {
    tempSeverity = constrain((tempC / MAX_TEMP) * 100.0, 0.0, 100.0);
  }

  float smokeRatio = (mc2p5 > 5.0) ? (mc1p0 / mc2p5) : 0.0;
  bool isSmokeSignature = (smokeRatio >= SMOKE_RATIO_THRESHOLD);

  bool supervisoryCondition = (pm25 >= SUPERVISORY_PM25) ||
                              (tempValid && tempC >= SUPERVISORY_TEMP);
  if (supervisoryCondition) {
    if (consecutiveSupervisory < SUPERVISORY_CONSECUTIVE) consecutiveSupervisory++;
  } else {
    consecutiveSupervisory = 0;
  }
  bool supervisoryAlarm = (consecutiveSupervisory >= SUPERVISORY_CONSECUTIVE);

  if (pmSeverity >= FIRE_PM25_THRESHOLD && isSmokeSignature) {
    if (consecutiveHighPM < FIRE_CONSECUTIVE) consecutiveHighPM++;
  } else {
    consecutiveHighPM = 0;
  }
  bool fireAlarm = (consecutiveHighPM >= FIRE_CONSECUTIVE) &&
                   (!tempValid || tempC >= FIRE_TEMP_THRESHOLD);

  int alarmState = ALARM_NORMAL;
  if (fireAlarm)             alarmState = ALARM_FIRE;
  else if (supervisoryAlarm) alarmState = ALARM_SUPERVISORY;

  Serial.println("======== SENSOR READINGS ========");
  Serial.println("--- Particulate (PM2.5) ---");
  Serial.print("PM2.5: ");      Serial.print(pm25);        Serial.println(" ug/m3");
  Serial.print("Severity: ");   Serial.print(pmSeverity);  Serial.println(" %");
  Serial.print("Level: ");      Serial.println(severityLevel(pmSeverity));
  Serial.println("--- Temperature ---");
  if (tempValid) {
    Serial.print("Temp: ");       Serial.print(tempC);        Serial.println(" C");
    Serial.print("Severity: ");   Serial.print(tempSeverity); Serial.println(" %");
    Serial.print("Level: ");      Serial.println(severityLevel(tempSeverity));
  } else {
    Serial.println("Temp: SENSOR ERROR");
  }
  Serial.println("--- Alarm State ---");
  Serial.print("Smoke ratio: ");           Serial.println(smokeRatio);
  Serial.print("Smoke signature: ");       Serial.println(isSmokeSignature ? "YES" : "NO");
  Serial.print("Sustained PM readings: "); Serial.print(consecutiveHighPM); Serial.print("/"); Serial.println(FIRE_CONSECUTIVE);
  Serial.print("Supervisory readings: ");  Serial.print(consecutiveSupervisory); Serial.print("/"); Serial.println(SUPERVISORY_CONSECUTIVE);
  if      (alarmState == ALARM_FIRE)        Serial.println("!! FIRE ALARM TRIGGERED !!");
  else if (alarmState == ALARM_SUPERVISORY) Serial.println(">> SUPERVISORY ALERT");
  else                                       Serial.println("-- Normal --");
  Serial.println("=================================");

  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    String serverName = "http://172.20.10.5:8086/api/v2/write?org=Engineering&bucket=assd_air_quality&precision=s";
    http.begin(serverName);
    http.addHeader("Content-Type", "text/plain");
    http.addHeader("Authorization", "Token bFxr8Y0lQz7WelrUpjllkO1wOeQgfBGlobU-IK_16YCllpi7tA85oGGLNc4ShpGGUGqASskecpfQxgfwmWYKfg==");

    String postData = "air_quality pm25=" + String(pm25) +
                      ",pm25_severity=" + String(pmSeverity) +
                      ",smoke_ratio=" + String(smokeRatio) +
                      ",sustained_count=" + String(consecutiveHighPM) +
                      ",supervisory_count=" + String(consecutiveSupervisory) +
                      ",alarm_state=" + String(alarmState);
    if (tempValid) {
      postData += ",temperature=" + String(tempC) +
                  ",temp_severity=" + String(tempSeverity);
    }

    int httpResponseCode = http.POST(postData);
    Serial.print("HTTP Response code: ");
    Serial.println(httpResponseCode);
    http.end();
  }
}
