// ============================================================
//  Claude Buddy - STAGE 2: the status LEDs
// ============================================================
// Pretends Claude is "working" (green on) for 2 seconds, then
// "waiting on you" (red breathes in and out once), forever.

#include <LiquidCrystal.h>
LiquidCrystal lcd(12, 11, 5, 4, 3, 2);   // RS, E, D4, D5, D6, D7

// Give the pins names. const = never changes.
// Both are "~" pins, which can dim with analogWrite (PWM).
const int GREEN_LED = 9;
const int RED_LED = 10;

void setup() {
  pinMode(GREEN_LED, OUTPUT);   // pins start as inputs; make these send power
  pinMode(RED_LED, OUTPUT);
  lcd.begin(16, 2);
}

void loop() {
  // ---- "Claude is working" ----
  digitalWrite(GREEN_LED, HIGH);   // HIGH = 5V = on
  digitalWrite(RED_LED, LOW);      // LOW  = 0V = off
  lcd.clear();
  lcd.print("Working...");
  delay(2000);

  // ---- "Claude is waiting on you" ----
  digitalWrite(GREEN_LED, LOW);
  lcd.clear();
  lcd.print("Waiting on you");

  // Fade red up: brightness 0..255, a little brighter every 4 ms
  for (int b = 0; b <= 255; b++) {
    analogWrite(RED_LED, b);
    delay(4);
  }
  // Fade red back down
  for (int b = 255; b >= 0; b--) {
    analogWrite(RED_LED, b);
    delay(4);
  }
}
