#include <Arduino.h>

// Change this to the correct pin for your board
const int LED_PIN = 2;  // ESP32 onboard LED is usually GPIO 2

void setup() {
    pinMode(LED_PIN, OUTPUT);
    Serial.begin(115200);
}

void loop() {
    digitalWrite(LED_PIN, HIGH);
    Serial.println("On");
    delay(1000);

    digitalWrite(LED_PIN, LOW);
    Serial.println("Off");
    delay(1000);
}
