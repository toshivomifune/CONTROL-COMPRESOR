#include <Arduino.h>

#define BTN_UP     25
#define BTN_DOWN   26
#define BTN_LEFT   27
#define BTN_RIGHT  32
#define BTN_ENTER  33

void setup() {
  Serial.begin(115200);
  pinMode(BTN_UP, INPUT_PULLUP);
  pinMode(BTN_DOWN, INPUT_PULLUP);
  pinMode(BTN_LEFT, INPUT_PULLUP);
  pinMode(BTN_RIGHT, INPUT_PULLUP);
  pinMode(BTN_ENTER, INPUT_PULLUP);
  Serial.println("Diagnostico joystick iniciado");
}

void loop() {
  if (digitalRead(BTN_UP) == LOW) Serial.println("UP - GPIO25");
  if (digitalRead(BTN_DOWN) == LOW) Serial.println("DOWN - GPIO26");
  if (digitalRead(BTN_LEFT) == LOW) Serial.println("LEFT - GPIO27");
  if (digitalRead(BTN_RIGHT) == LOW) Serial.println("RIGHT - GPIO32");
  if (digitalRead(BTN_ENTER) == LOW) Serial.println("ENTER - GPIO33");
  delay(150);
}
