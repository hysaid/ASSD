#include <Arduino.h>
#include <Wire.h>
#include <SensirionI2CSps30.h>
#include <WiFi.h>
#include <HTTPClient.h>



const char* ssid = "Hassan";
const char* password = "hassan2004"
;
SensirionI2cSps30 sps30;

#define MAX_PM25 100.0


void setup() {
    Serial.begin(115200);
    delay(2000);

    Wire.begin();

    // I2C address for SPS30 is 0x69
    sps30.begin(Wire, 0x69);

    int16_t error;

    // Start measurement in FLOAT format
    error = sps30.startMeasurement(SPS30_OUTPUT_FORMAT_OUTPUT_FORMAT_FLOAT);


    if (error) {
        Serial.println("SPS30 NOT detected!");
        while (1);
    }

    Serial.println("SPS30 detected and measuring...");

    WiFi.begin(ssid, password);

    Serial.print("Connecting to WiFi");

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    Serial.println();
    Serial.println("WiFi Connected!");
    Serial.print("IP Address: ");
    Serial.println(WiFi.localIP());



  }

  void loop() {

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

    if (!error) {

        float pm25 = mc2p5;

        // Convert to percentage
        float severityPercent = (pm25 / MAX_PM25) * 100.0;

        // Clamp between 0–100
        if (severityPercent < 0) severityPercent = 0;
        if (severityPercent > 100) severityPercent = 100;

        Serial.println("------ AIR QUALITY ------");
        Serial.print("PM2.5: ");
        Serial.print(pm25);
        Serial.println(" ug/m3");

        Serial.print("Severity: ");
        Serial.print(severityPercent);
        Serial.println(" %");

        // Severity levels
        if (severityPercent < 10) {
            Serial.println("Level: 0%");
        }
        else if (severityPercent < 25) {
            Serial.println("Level: 10%");
        }
        else if (severityPercent < 50) {
            Serial.println("Level: 25%");
        }
        else if (severityPercent < 75) {
            Serial.println("Level: 50%");
        }
        else if (severityPercent < 100) {
            Serial.println("Level: 75%");
        }
        else {
            Serial.println("Level: 100% (CRITICAL)");
        }

        Serial.println("-------------------------");
        if (WiFi.status() == WL_CONNECTED) {

        HTTPClient http;

        String serverName = "http://172.20.10.5:8086/api/v2/write?org=Engineering&bucket=assd_air_quality&precision=s";

        http.begin(serverName);
       http.addHeader("Content-Type", "text/plain");
        http.addHeader("Authorization", "Token bFxr8Y0lQz7WelrUpjllkO1wOeQgfBGlobU-IK_16YCllpi7tA85oGGLNc4ShpGGUGqASskecpfQxgfwmWYKfg==");

        String postData = "air_quality pm25=" + String(pm25) + ",severity=" + String(severityPercent);

        int httpResponseCode = http.POST(postData);

        Serial.print("HTTP Response code: ");
        Serial.println(httpResponseCode);

        http.end();
      }

    }
    else {
        Serial.println("Read error");
    }
}
    

