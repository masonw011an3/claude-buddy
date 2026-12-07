# Claude Buddy

A desk status light for [Claude Code](https://claude.com/claude-code), I use claude code every day as an abstractor for land title. It shows me at a glance whether Claude is busy or waiting on me, so I don't have to keep checking my screen while looking at documents or spreadsheets.

- **Green LED**: Claude is working
- **Red LED**: Claude is waiting for me
- **16x2 LCD**: a little pixel version of the Claude mascot that types while Claude works, cheers when a task finishes, knocks on the glass when it needs me, and naps when things are quiet
- **Button**: tap to poke him (he reacts in different ways), hold to see stats, just for fun.

<img width="4032" height="3024" alt="IMG_9186" src="https://github.com/user-attachments/assets/357164d5-31ff-46b2-b1f5-7bb90ae01117" />
<img width="4032" height="3024" alt="IMG_9187" src="https://github.com/user-attachments/assets/12b99465-a90b-4131-b3c0-8cf607437fe4" />


## Parts

| Part | Notes |
|---|---|
| Arduino Uno R3 | |
| 16x2 character LCD (16-pin, HD44780-style) | wired in 4-bit mode |
| Green LED + red LED | each with a 1k resistor |
| Push button | uses the Uno's internal pull-up, so no resistor needed |
| Breadboard + jumper wires | |

## Wiring

| From | To Uno pin |
|---|---|
| LCD RS | 12 |
| LCD E | 11 |
| LCD D4, D5, D6, D7 | 5, 4, 3, 2 |
| LCD V0 (contrast) | GND (see Problems I Solved) |
| LCD RW | GND |
| Green LED (through 1k resistor) | 9 |
| Red LED (through 1k resistor) | 10 |
| LED grounds | their **own** GND pin, separate from the LCD |
| Button | 7 and GND |

## How it works

```
Claude Code  --hook-->  hook.py  --UDP-->  bridge.py  --USB serial-->  Arduino
```

1. **Claude Code hooks** run `hook.py` every time something happens: I send a prompt, Claude uses a tool, Claude finishes, or Claude needs my permission.
2. **`hook.py`** sends a tiny message to `bridge.py` over the local network and quits right away, so Claude never has to wait on the Arduino.
3. **`bridge.py`** runs in the background all day and keeps the USB port open. I needed this middleman because opening the Uno's USB port **restarts the board**, so only one program can hold it open. It also translates tool names into words the LCD can show ("Reading", "Writing", "Searching") and checks every 2 seconds whether Claude Code is still open.
4. **The Arduino sketch** (`claude_buddy/claude_buddy.ino`) reads those messages and runs the LEDs and the animations.

### Drawing the character

A 16x2 LCD can only show letters, but it lets you define **8 custom characters** of 5x8 pixels each. I arranged all 8 in a 4x2 block to make a 20x16-pixel canvas. Each row of the canvas is stored as one 32-bit number where every bit is one pixel, so drawing the guy is mostly bit math (`canvas[y] |= (1UL << (19 - x))`). Every frame, the sketch redraws the canvas, turns it back into 8 custom characters, and only sends the parts of the screen that changed.

The animations use `millis()` timing instead of `delay()`, so the Arduino can still read the button and serial messages while he's moving.

## Problems I solved

**1. The LCD went dim whenever an LED turned on.**
The LEDs and the LCD shared one ground wire, and the LED current was pulling the ground voltage up. Moving the LEDs to their own GND pin on the Uno fixed most of it. It still dimmed a little, so I looked at the contrast pin (V0). Its setting had no headroom left, so even a small voltage change was visible. Wiring V0 straight to GND for maximum contrast fixed it completely.

**2. Switching the LEDs scrambled the LCD into garbage characters.**
This one was harder. The LCD runs in 4-bit mode, meaning every character is sent as two halves. Electrical noise from the LEDs switching was making the LCD miss a half, so everything after that came out wrong. I wrote `knock_test.py` to test one thing at a time, and only the test that switched the LEDs caused glitches, which proved the LEDs were the cause.

I tried fading the LEDs with PWM (`analogWrite`) to make the switching smoother, and that made it **worse**: PWM switches the LED on and off hundreds of times a second, so it was making noise constantly. The fix:
- Use plain on/off (`digitalWrite`) for the LEDs, with slower blinks
- Add 1k resistors to limit the LED current
- Re-initialize the LCD whenever the mode changes and every 30 seconds as a safety net

The one exception is the goodbye animation, where both LEDs fade out. During that fade the sketch pauses all LCD writes and resets the screen afterward.

## How I built it (step by step)

The stage folders show how the project grew:

| Folder | What I learned |
|---|---|
| `stage1_hello` | Wiring the LCD and printing text |
| `stage2_leds` | Controlling LEDs with digital pins |
| `stage3_button_test` | Reading a button with `INPUT_PULLUP` |
| `claude_buddy` | Custom characters, animation timing, and the serial connection to the PC |

## Running it yourself

1. Upload `claude_buddy/claude_buddy.ino` with the Arduino IDE. It needs the built-in **LiquidCrystal** library.
2. Install Python and pyserial: `pip install pyserial`
3. Start the bridge: `python bridge.py --verbose` (leave off `--verbose` to run it without a window)
4. Add hooks to your Claude Code `settings.json` that run `hook.py` with these arguments:

| Claude Code hook | Argument |
|---|---|
| SessionStart | `start` |
| UserPromptSubmit | `prompt` |
| PreToolUse | `pre` |
| PostToolUse | `post` |
| Notification | `notify` |
| Stop | `stop` |
| SubagentStop | `substop` |
| SessionEnd | `end` |

For example: `python C:/path/to/claude-buddy/hook.py prompt`

`demo.py` cycles through every mode so you can test the screen without Claude Code running. To upload a new sketch while the bridge is running, use `python bridge.py --pause 60` to free up the USB port for a minute.

## Credits

I built this with help from Claude, which explained the code to me one stage at a time. The debugging (the dim screen, the scrambled characters, and tracking down both) was done on my breadboard, and it taught me the most.

## What's next

I want to go into chip design, so next I'm planning on branching out and exploring new, more challenging projects. I'm only 17 and a senior in highschool and I'm hoping to get way better at what I do.
