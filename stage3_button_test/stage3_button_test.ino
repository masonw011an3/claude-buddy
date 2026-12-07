// ============================================================
//  Claude Buddy - BUTTON TESTER
// ============================================================
// Shows the button's state live on the LCD and counts presses.
// If it says PRESSED while you're not touching it, the button
// is turned the wrong way: rotate it 90 degrees.

#include <LiquidCrystal.h>
LiquidCrystal lcd(12, 11, 5, 4, 3, 2);   // RS, E, D4, D5, D6, D7

const int BUTTON = 7;
bool wasPressed = false;
int presses = 0;

void setup() {
  pinMode(BUTTON, INPUT_PULLUP);   // pin sits HIGH; pressing connects it to GND = LOW
  lcd.begin(16, 2);
}

void loop() {
  bool pressed = digitalRead(BUTTON) == LOW;

  if (pressed && !wasPressed) presses++;   // count only the moment it goes down
  wasPressed = pressed;

  lcd.setCursor(0, 0);
  lcd.print(pressed ? "PRESSED!        " : "not pressed     ");  // spaces wipe old letters
  lcd.setCursor(0, 1);
  lcd.print("Presses: ");
  lcd.print(presses);

  delay(20);   // tiny wait so one press isn't counted twice (button "bounce")
}
