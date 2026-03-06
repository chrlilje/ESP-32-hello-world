#include <Arduino.h>

// put function declarations here:
int myFunction(int, int);

const int LED_PIN = 2;
void setup() {
  pinMode(LED_PIN, OUTPUT);
  // put your setup code here, to run once:
  Serial.begin(115200);
  // Print hello world
  Serial.println("Hello, World!");
}

void loop() {
  // put your main code here, to run repeatedly:
    digitalWrite(LED_PIN, HIGH);
    delay(500);
    digitalWrite(LED_PIN, LOW);
    delay(500);
      Serial.println("tick");
}

// put function definitions here:
int myFunction(int x, int y) {
  return x + y;
}