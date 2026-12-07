// ============================================================
//  Claude Buddy - STAGE 1: get words on the LCD
// ============================================================
//
// Every Arduino program ("sketch") has two required parts:
//   setup()  runs ONCE when the board powers on or resets
//   loop()   runs over and over, forever, as fast as it can
//
// This sketch prints a greeting, then counts seconds on line 2
// so we can tell the screen is alive and updating.

// A "library" is code someone else already wrote. LiquidCrystal
// knows how to talk to the chip (HD44780) that runs these LCDs.
#include <LiquidCrystal.h>

// Tell the library which Arduino pins connect to which LCD pins.
// The order is: RS, E, D4, D5, D6, D7
//   RS = "register select": is this byte a command or a letter?
//   E  = "enable": a pulse on this pin says "read the data now"
//   D4-D7 = data. We only use 4 of the 8 data wires ("4-bit mode"):
//           each byte is sent as two halves. Saves 4 pins.
LiquidCrystal lcd(12, 11, 5, 4, 3, 2);

void setup() {
  lcd.begin(16, 2);          // columns, rows. Change to (20, 4) if yours is bigger
  lcd.print("Hello Idiot!");    // starts at the top-left corner
}

void loop() {
  lcd.setCursor(0, 1);       // column 0, row 1 (rows count from 0, so this is line 2)
  lcd.print("Up for ");
  lcd.print(millis() / 1000); // millis() = milliseconds since the board started
  lcd.print("s");
  delay(250);                // wait a quarter second, then do it again
}
