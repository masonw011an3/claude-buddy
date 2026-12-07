// ============================================================
//  CLAUDE BUDDY - a desk status light for Claude Code
//  Green LED = Claude is working.  Red LED = Claude is waiting.
//  The LCD shows a little pixel Claude: he types while working,
//  cheers when done, knocks on the glass when he needs you,
//  and naps when it's quiet. Claude closed = lights off and he
//  floats around in space. Button: tap = poke, hold = stats.
// ============================================================
#include <LiquidCrystal.h>

// ---------- 1. PINS ----------
LiquidCrystal lcd(12, 11, 5, 4, 3, 2);   // RS, E, D4, D5, D6, D7
const int GREEN_LED = 9;
const int RED_LED   = 10;
const int BUTTON    = 7;

// ---------- 2. NAMES FOR MOODS AND POSES ----------
// enum = a list of names. Easier to read than 0, 1, 2...
enum Mode { OFFLINE, WORKING, DONE, IDLE, SLEEPING, KNOCKING, CLOSED };   // CLOSED = Claude Code is shut
enum Eyes { OPEN, SHUT, LOOK_L, LOOK_R, BIG, HAPPY, DOWN, MEAN, NONE };   // NONE = facing away
enum Arms { OUT, UP, HANG, TYPE1, TYPE2, WAVE1, WAVE2, FIST_BACK, FIST_HIT, FLIP };
enum Legs { STAND, STEP1, STEP2, TUCK };
enum PokeKind { PK_HELLO, PK_PUSH, PK_BOING, PK_SPIN, PK_SQUISH, PK_FLIP, PK_DIZZY, PK_WORK, PK_PLAIN };

// ---------- 3. THINGS TO REMEMBER (variables) ----------
Mode mode = OFFLINE;
unsigned long modeStart = 0;   // when the current mode began (ms)
unsigned long workStart = 0;   // when the current task began
unsigned long idleSince = 0;   // when things went quiet
unsigned long lastHeard = 0;   // last message from the PC
unsigned long lastFrame = 0;   // last time we drew the screen
unsigned long pokeTime  = 0;   // last button tap
unsigned long statsTime = 0;   // when the stats screen opened
unsigned long lastTask  = 0;   // how long the last task took
unsigned long actStart  = 0;   // when the current idle action began
unsigned long nextAct   = 0;   // when to start the next idle action
unsigned long frame     = 0;   // counts every screen redraw
bool heardPC      = false;     // ever heard from the PC?
bool knockSeen    = false;     // did you tap to say "I see you"?
bool justDone     = false;     // did a task just finish?
bool poking       = false;     // showing a poke reaction?
bool showingStats = false;     // showing the stats screen?
PokeKind pokeKind = PK_HELLO;  // which poke reaction is playing
unsigned long pokeLen = 2200;  // how long it lasts (ms)
int  pokes   = 0;              // taps in a row (3 = rude, 5 = dizzy)
int  bodyH   = 6;              // body height: 6 normal, less = squished, 7 = stretched
int  idleAct = 0;              // what he's doing while waiting (see sceneIdle)
int  walkX   = 2;              // his position in pixels (2 = home spot)
int  walkDir = 0;              // 1 = going right, 2 = waving, -1 = coming back
int  canvasCol = 0;            // which LCD column the guy's canvas starts at
char label[14]    = "Thinking";      // what Claude is doing (from the PC)
char reason[14]   = "Need you!";     // why he's knocking (from the PC)
char timeText[8]  = "";              // clock (from the PC)
char statsA[17]   = "No stats yet";  // stats lines (from the PC)
char statsB[17]   = "";
char pokeMsg[13]  = "";

// Things he says when poked. 12 characters max each.
const char *workMsgs[] = {"On it!", "Almost there", "Shh, focus", "Busy busy!", "Hang tight!"};
const char *helloMsgs[] = {"Hi Mason!", "Hey there!", "Ready to go!", "Next parcel?", "Coffee time?"};

// ---------- 4. THE CANVAS (the guy's pixels) ----------
// The guy lives in a block of 4x2 character cells = 20x16 pixels.
// Each pixel row is one 32-bit number; each bit is one pixel.
uint32_t canvas[16];
byte screen[2][16];   // what we WANT on the LCD
byte shown[2][16];    // what's ACTUALLY on it (so we only redraw changes)
byte glyphs[8][8];    // our 8 custom characters, as last sent

void dot(int x, int y) {          // turn a pixel on
  if (x >= 0 && x < 20 && y >= 0 && y < 16) canvas[y] |= (1UL << (19 - x));
}
void undot(int x, int y) {        // turn a pixel off
  if (x >= 0 && x < 20 && y >= 0 && y < 16) canvas[y] &= ~(1UL << (19 - x));
}
void text(int col, int row, const char *s) {    // put words on the screen
  for (int i = 0; s[i] && col + i < 16; i++) screen[row][col + i] = s[i];
}
void formatTime(unsigned long ms, char *out) {  // 75000 ms -> "1:15"
  unsigned long s = ms / 1000;
  if (s < 3600) sprintf(out, "%lu:%02lu", s / 60, s % 60);
  else          sprintf(out, "%luh%02lum", s / 3600, (s / 60) % 60);
}

// ---------- 5. DRAWING THE GUY ----------
// Shaped like the Claude Code mascot: wide body, tiny eyes, stub arms,
// four little legs. (x, y) = top-left of his 16-px-wide box; body is
// 12x6 starting 2 px in, arms stick out 2 px each side, legs below.
// bodyH squishes or stretches him: his feet stay put, his head moves.
void drawGuy(int x, int y, Eyes e, Arms a, Legs l) {
  int top = y + 6 - bodyH;                    // top of his head
  for (int r = top; r <= y + 5; r++)          // the body: a wide solid block
    for (int c = 2; c <= 13; c++) dot(x + c, r);

  int t = top;                                // eyes ride along with the top of his head
  switch (e) {                                // eyes = holes cut in the body
    case OPEN:   undot(x+4,t+1);  undot(x+4,t+2);  undot(x+11,t+1); undot(x+11,t+2); break;
    case SHUT:   undot(x+3,t+2);  undot(x+4,t+2);  undot(x+11,t+2); undot(x+12,t+2); break;
    case LOOK_L: undot(x+3,t+1);  undot(x+3,t+2);  undot(x+10,t+1); undot(x+10,t+2); break;
    case LOOK_R: undot(x+5,t+1);  undot(x+5,t+2);  undot(x+12,t+1); undot(x+12,t+2); break;
    case DOWN:   undot(x+4,t+2);  undot(x+4,t+3);  undot(x+11,t+2); undot(x+11,t+3); break;
    case HAPPY:  undot(x+3,t+2);  undot(x+4,t+1);  undot(x+5,t+2);              // ^
                 undot(x+10,t+2); undot(x+11,t+1); undot(x+12,t+2); break;      // ^
    case BIG:    for (int i = 0; i < 2; i++)
                   for (int j = 0; j < 2; j++) { undot(x+3+i, t+1+j); undot(x+11+i, t+1+j); }
                 break;
    case MEAN:   undot(x+3,t+1);  undot(x+4,t+2);                               // angry \ /
                 undot(x+12,t+1); undot(x+11,t+2); break;
    case NONE:   break;                                                          // back of his head
  }

  // left arm (most poses just stick it out)
  if (a == UP)         { dot(x+1,y+2); dot(x,y+1); dot(x,y); dot(x,y-1); }
  else if (a == HANG)  { dot(x+1,y+3); dot(x+1,y+4); }
  else if (a == TYPE1) { dot(x+1,y+3); dot(x+1,y+4); dot(x+1,y+5); dot(x+1,y+6); }  // hand on keys
  else if (a == TYPE2) { dot(x+1,y+3); dot(x,y+2); }                                // hand up
  else                 { dot(x,y+3); dot(x+1,y+3); }

  switch (a) {                                // right arm
    case OUT:   dot(x+14,y+3); dot(x+15,y+3); break;
    case HANG:  dot(x+14,y+3); dot(x+14,y+4); break;
    case UP:    dot(x+14,y+2); dot(x+15,y+1); dot(x+15,y); dot(x+15,y-1); break;
    case TYPE1: dot(x+14,y+3); dot(x+15,y+2); break;                                  // hand up
    case TYPE2: dot(x+14,y+3); dot(x+14,y+4); dot(x+14,y+5); dot(x+14,y+6); break;    // hand on keys
    case WAVE1: dot(x+14,y+2); dot(x+15,y+1); dot(x+15,y); dot(x+15,y-1); break;
    case WAVE2: dot(x+14,y+2); dot(x+15,y+1); dot(x+16,y); dot(x+17,y-1); break;
    case FIST_BACK:                           // fist pulled back (small = far away)
      dot(x+14,y+2); dot(x+15,y+1);
      for (int i = 15; i <= 16; i++) for (int j = -1; j <= 0; j++) dot(x+i, y+j);
      break;
    case FIST_HIT:                            // fist at the glass (big = close up)
      dot(x+14,y+2); dot(x+15,y+1);
      for (int i = 15; i <= 17; i++) for (int j = -2; j <= 0; j++) dot(x+i, y+j);
      break;
    case FLIP:                                // you know what this is
      dot(x+14,y+3); dot(x+15,y+2); dot(x+15,y+1);                          // arm going up
      for (int i = 15; i <= 17; i++) { dot(x+i,y-1); dot(x+i,y); }          // fist
      dot(x+16,y-2); dot(x+16,y-3); dot(x+16,y-4);                          // the finger
      break;
  }

  int legX[4] = {3, 5, 10, 12};               // four stubby legs
  for (int i = 0; i < 4; i++) {
    dot(x + legX[i], y + 6);                  // every leg gets a top pixel
    bool longLeg = (l == STAND)
                || (l == STEP1 && (i == 0 || i == 2))
                || (l == STEP2 && (i == 1 || i == 3));
    if (longLeg) dot(x + legX[i], y + 7);
  }
}

void drawKeyboard(int x, int y) {             // a keyboard bar with keys flickering
  for (int i = 0; i < 16; i++) dot(x + i, y);
  undot(x + random(16), y);
  undot(x + random(16), y);
}

// ---------- 6. SENDING PIXELS TO THE LCD ----------
// Slice the 20x16 canvas into eight 5x8 custom characters (slots 0-7).
void sendCanvas(int col) {
  for (int half = 0; half < 2; half++) {
    for (int c = 0; c < 4; c++) {
      byte g[8];
      for (int r = 0; r < 8; r++) g[r] = (canvas[half * 8 + r] >> (15 - 5 * c)) & 0x1F;
      int slot = half * 4 + c;
      if (memcmp(g, glyphs[slot], 8) != 0) {  // only resend if it changed
        memcpy(glyphs[slot], g, 8);
        lcd.createChar(slot, g);
      }
      screen[half][col + c] = 8 + slot;       // codes 8-15 show custom chars 0-7
    }
  }
}
void showScreen() {                           // write only the cells that changed
  for (int r = 0; r < 2; r++)
    for (int c = 0; c < 16; c++)
      if (screen[r][c] != shown[r][c]) {
        lcd.setCursor(c, r);
        lcd.write(screen[r][c]);
        shown[r][c] = screen[r][c];
      }
}

// ---------- 7. CHANGING MODE ----------
bool needHeal = false;                        // restart the LCD before the next frame?
bool fading = false;                          // LEDs dimming right now? (screen holds still)

// Goodbye light show, played while he waves "See ya!" when Claude closes.
// It's a table: each step = how long (ms) + which lights are on.
// Every step is fully on / fully off EXCEPT the last one, LIT_FADE, where
// both LEDs dim out together. Dimming = PWM, which used to scramble the
// LCD, so while it runs the screen isn't touched, then it's re-synced.
const byte LIT_G = 1, LIT_R = 2, LIT_BOTH = 3, LIT_FADE = 4;
struct LedStep { int ms; byte lit; };
const LedStep byeShow[] = {
  {200, LIT_G}, {200, LIT_R}, {160, LIT_G}, {160, LIT_R},   // ping-pong...
  {120, LIT_G}, {120, LIT_R}, { 90, LIT_G}, { 90, LIT_R},   // ...getting faster...
  { 70, LIT_G}, { 70, LIT_R}, { 60, LIT_G}, { 60, LIT_R},
  {120, LIT_BOTH}, {100, 0}, {120, LIT_BOTH}, {100, 0},      // flash! flash! flash!
  {120, LIT_BOTH}, {150, 0},
  {300, LIT_BOTH},                                           // both on...
  {1100, LIT_FADE}                                           // ...and both fade out together
};
const unsigned long BYE_MS = 3510;            // the wave lasts as long as the show (sum of the steps)

// Safety net: if electrical noise makes the LCD lose track of which
// half-byte is which, it shows garbage until it's restarted. So we
// restart it on mode changes and every 30 s: begin() re-syncs it, and
// forgetting what's "shown" makes us redraw everything.
void healScreen() {
  lcd.begin(16, 2);
  memset(shown, 0xFF, sizeof(shown));
  memset(glyphs, 0xFF, sizeof(glyphs));
}

void setMode(Mode m) {
  needHeal = true;
  if (m == IDLE && mode != SLEEPING) idleSince = millis();
  if (m == WORKING)  justDone = false;
  if (m == KNOCKING) knockSeen = false;
  if (m == CLOSED)   justDone = false;        // reopening starts fresh at "Ready"
  mode = m;
  modeStart = millis();
  idleAct = 0; walkX = 2; walkDir = 0;
  nextAct = millis() + 2000;
}

// ---------- 8. SCENES (one per mode) ----------
// Text goes from column 4 on; columns 0-3 are the guy.
void sceneWorking(unsigned long now) {
  bool glance = frame % 70 > 62;              // every ~7 s he looks up at you
  Eyes e = glance ? OPEN : DOWN;
  if (frame % 41 == 0) e = SHUT;              // blink
  Arms a = glance ? OUT : (frame / 2 % 2 ? TYPE1 : TYPE2);
  drawGuy(2, 5, e, a, TUCK);
  drawKeyboard(2, 12);
  char line[17];
  strcpy(line, label);
  int dots = frame / 4 % 4;
  for (int i = 0; i < dots; i++) strcat(line, ".");
  text(4, 0, line);
  formatTime(now - workStart, line);
  text(4, 1, line);
}

void sceneIdle(unsigned long now) {
  if (idleAct != 6 && now - idleSince > 15UL * 60000) {  // 15 quiet minutes: nap
    setMode(SLEEPING);
    sceneSleeping(now);
    return;
  }
  if (idleAct == 0 && now > nextAct) {        // time to pick something to do
    int r = random(100);                      // roll the dice: bigger slice = more often
    if      (r < 30) idleAct = 1;             // blink
    else if (r < 38) idleAct = 2;             // look left
    else if (r < 46) idleAct = 3;             // look right
    else if (r < 54) idleAct = 4;             // wave
    else if (r < 62) idleAct = 5;             // hop
    else if (r < 67) idleAct = 6;             // take a walk
    else if (r < 77) idleAct = 7;             // juggle
    else if (r < 85) idleAct = 8;             // jumping jacks
    else if (r < 93) idleAct = 9;             // tap his foot
    else             idleAct = 10;            // big stretch
    if (idleAct == 6) walkDir = 1;
    actStart = now;
  }
  unsigned long t = now - actStart;
  Eyes e = OPEN; Arms a = OUT; Legs l = STAND;
  int y = 5;
  int ox = walkX % 5;                         // his pixel offset inside the canvas
  bool finished = false;
  switch (idleAct) {
    case 1: e = SHUT;   finished = t > 150;  break;     // blink
    case 2: e = LOOK_L; finished = t > 1300; break;     // look left
    case 3: e = LOOK_R; finished = t > 1300; break;     // look right
    case 4: e = HAPPY; a = (t / 220 % 2) ? WAVE1 : WAVE2; finished = t > 1800; break;  // wave
    case 5: {                                           // hop
      int hop[6] = {5, 4, 3, 3, 4, 5};
      if (t / 90 < 6) { y = hop[t / 90]; if (y < 5) l = TUCK; }
      else finished = true;
      break;
    }
    case 6:                                             // take a walk
      if (walkDir == 1)      { walkX++; e = LOOK_R; if (walkX >= 60) { walkDir = 2; actStart = now; } }
      else if (walkDir == 2) { a = (t / 220 % 2) ? WAVE1 : WAVE2; if (t > 1500) walkDir = -1; }
      else                   { walkX--; e = LOOK_L; if (walkX <= 2) { walkX = 2; finished = true; } }
      if (walkDir != 2) l = (walkX / 2 % 2) ? STEP1 : STEP2;
      break;
    case 7: {                                           // juggle a ball over his head
      unsigned long u = t % 800;                        // one throw every 0.8 s
      bool back = (t / 800) % 2;                        // every other throw comes back
      int bx = back ? 15 - (int)(u * 14 / 800) : 1 + (int)(u * 14 / 800);
      long d = (long)u - 400;
      int by = 1 + (int)(d * d * 6 / 160000L);          // an arch: high in the middle
      for (int i = 0; i < 2; i++)                       // a 2x2 ball
        for (int j = 0; j < 2; j++) dot(ox + bx + i, by + j);
      e = (bx < 6) ? LOOK_L : (bx > 10) ? LOOK_R : OPEN;   // eyes follow the ball
      finished = t > 3200;
      break;
    }
    case 8: {                                           // jumping jacks
      bool upPose = (t / 250) % 2 == 0;
      a = upPose ? UP : HANG;
      y = upPose ? 4 : 5;
      l = upPose ? TUCK : STAND;
      e = HAPPY;
      finished = t > 3000;
      break;
    }
    case 9:                                             // tap his foot, waiting on you
      e = (t < 900) ? LOOK_R : OPEN;                    // glances away, then right at you
      l = (t / 150 % 2) ? STEP1 : STAND;
      finished = t > 2400;
      break;
    case 10:                                            // big stretch
      if (t < 1400) { bodyH = 7; a = UP; e = SHUT; }
      finished = t > 1600;
      break;
  }
  if (finished) { idleAct = 0; walkDir = 0; nextAct = now + random(800, 2500); }
  if (idleAct == 0 && now % 1600 < 300) y = 4;   // between actions: a gentle breathing bob

  canvasCol = walkX / 5;                      // the canvas moves whole cells...
  drawGuy(ox, y, e, a, l);                    // ...plus leftover pixels inside it
  if (idleAct == 6) return;                   // empty stage while he walks
  text(4, 0, justDone ? "Your turn" : "Ready");   // "Your turn" = a finished task waits on you
  text(4, 1, timeText);
  unsigned long mins = (now - idleSince) / 60000;
  if (mins > 0) { char m[8]; sprintf(m, "%lum", mins); text(16 - strlen(m), 1, m); }
}

void sceneDone(unsigned long now) {
  unsigned long t = now - modeStart;
  if (t > 2600) { setMode(IDLE); justDone = true; sceneIdle(now); return; }
  int jump[8] = {5, 4, 3, 3, 4, 5, 5, 5};
  int y = jump[t / 90 % 8];
  drawGuy(2, y, HAPPY, UP, y < 5 ? TUCK : STAND);
  text(4, 0, "Done!");
  char line[17] = "took ";
  formatTime(lastTask, line + 5);
  text(4, 1, line);
  screen[0][random(10, 16)] = '*';            // sparkles
  screen[0][random(10, 16)] = '+';
}

void sceneSleeping(unsigned long now) {
  int y = (now / 1600 % 2) ? 6 : 5;           // slow breathing
  drawGuy(2, y, SHUT, HANG, TUCK);
  text(4, 0, "Napping");
  text(4, 1, timeText);
  int z = now / 500 % 4;                      // z, zZ, zZZ, then start over
  if (z >= 1) screen[1][12] = 'z';
  if (z >= 2) screen[0][13] = 'Z';
  if (z >= 3) screen[0][14] = 'Z';
}

void sceneKnocking(unsigned long now) {
  if (knockSeen) {
    drawGuy(2, 5, BIG, OUT, STAND);
    text(4, 0, "I'll wait...");
    text(4, 1, reason);
    return;
  }
  unsigned long t = now - modeStart;
  unsigned long cycle = t < 120000 ? 2400 : 6000;   // calmer after 2 minutes
  unsigned long p = t % cycle;
  bool hit = (p >= 200 && p < 350) || (p >= 550 && p < 700);   // knock... knock
  Arms a = OUT;
  if (p < 1000) a = hit ? FIST_HIT : FIST_BACK;
  int jolt = hit ? 1 : 0;                     // on a hit he jumps 1 pixel: the glass rattles
  drawGuy(2 + jolt, 5, BIG, a, STAND);
  text(4, 0, p < 1400 ? "KNOCK KNOCK" : "Hey Mason!");
  text(4, 1, reason);
}

// Claude Code is closed: a quick goodbye wave, then he drifts around the
// screen in zero gravity among twinkling stars until you open it again.
void sceneClosed(unsigned long now) {
  unsigned long t = now - modeStart;
  if (t < BYE_MS) {                           // "See ya!" wave while the lights put on a show
    drawGuy(2, 5, HAPPY, (t / 220 % 2) ? WAVE1 : WAVE2, STAND);
    text(4, 0, "See ya!");
    return;
  }
  t -= BYE_MS;                                // (the loop re-syncs the LCD right after the fade)

  // Stars: a few fixed spots, each twinkling on its own beat.
  // (The guy's 4 columns get drawn over them afterwards.)
  const byte starRow[8] = {0, 1, 0, 1, 0, 1, 0, 1};
  const byte starCol[8] = {1, 3, 6, 8, 10, 12, 14, 15};
  for (int i = 0; i < 8; i++) {
    int b = (now / 500 + i * 5) % 11;         // each star's own twinkle timer (500 ms a step)
    char c = (b < 6) ? '.' : (b == 6) ? '*' : ' ';
    screen[starRow[i]][starCol[i]] = c;
  }

  // Drift: across the whole screen and back every 26 s (0..60 pixels)
  const unsigned long LAP = 26000, HALF = LAP / 2;
  unsigned long u = t % LAP;
  bool right = u < HALF;
  int px = right ? (int)(u * 60 / HALF) : (int)((LAP - u) * 60 / HALF);

  // Bob: a slow smooth up-and-down, one step every 200 ms (3.2 s per bob)
  const int bobY[16] = {5, 6, 6, 7, 7, 7, 6, 6, 5, 4, 4, 3, 3, 3, 4, 4};
  int step = (t / 200) % 16;
  int y = bobY[step];
  int next = bobY[(step + 1) % 16];
  // Paddle like a jellyfish: arms up while sinking, push down to rise
  Arms a = (next > y) ? UP : (next < y) ? HANG : OUT;

  // Eyes: dreamy and shut most of the time, now and then he peeks
  // where he's going; at each end of the screen he does a slow spin.
  unsigned long e9 = t % 9000;
  Eyes e = SHUT;
  if (e9 > 6000) e = right ? LOOK_R : LOOK_L;
  if (e9 > 8200) e = OPEN;
  unsigned long edge = right ? HALF - u : LAP - u;   // ms until he turns around
  if (edge < 1200 || u < 400 || (u >= HALF && u < HALF + 400)) {
    Eyes turn[4] = {OPEN, LOOK_R, NONE, LOOK_L};     // front, side, back, side
    e = turn[(t / 150) % 4];
    a = OUT;
  }

  canvasCol = px / 5;                         // whole cells...
  drawGuy(px % 5, y, e, a, TUCK);             // ...plus leftover pixels
}

void sceneOffline(unsigned long now) {
  drawGuy(2, 5, SHUT, HANG, TUCK);
  text(4, 0, heardPC ? "Lost the PC" : "Waiting 4 PC");
  text(4, 1, heardPC ? "check bridge" : "start bridge");
}

void scenePoke(unsigned long now) {
  unsigned long t = now - pokeTime;
  switch (pokeKind) {
    case PK_FLIP:                             // the rude one
      drawGuy(2, 5, MEAN, FLIP, STAND);
      text(4, 0, pokeMsg);
      if (t > 900) text(4, 1, "Rude.");
      return;

    case PK_WORK:                             // busy: just looks up from the keyboard
      drawGuy(2, 5, (t < 350) ? BIG : OPEN, OUT, TUCK);
      drawKeyboard(2, 12);
      text(4, 0, pokeMsg);
      text(4, 1, label);
      return;

    case PK_PUSH: {                           // shoved sideways, catches himself, walks back
      int px; Eyes e; Arms a = OUT; Legs l = STAND;
      if (t < 300) {                          // sliding away, arms flailing
        px = 2 + (int)(t * 10 / 300); e = BIG; a = UP; l = TUCK;
      } else if (t < 1000) {                  // stops, looks back at you
        px = 12; e = (t < 600) ? BIG : LOOK_L;
      } else {                                // walks home
        px = 12 - (int)((t - 1000) * 10 / 1500);
        if (px < 2) px = 2;
        e = LOOK_L; l = (px / 2 % 2) ? STEP1 : STEP2;
      }
      canvasCol = px / 5;
      drawGuy(px % 5, 5, e, a, l);
      text(7, 0, pokeMsg);
      return;
    }

    case PK_BOING: {                          // squash down, spring up tall, land
      int y = 5; Eyes e = HAPPY; Legs l = TUCK;
      if (t < 200)      { bodyH = 4; e = SHUT; }
      else if (t < 680) { int air[6] = {3, 2, 1, 1, 2, 3};
                          y = air[(t - 200) / 80];
                          bodyH = (t < 360) ? 7 : 6; }
      else if (t < 830) { bodyH = 5; e = SHUT; }
      else              { l = STAND; }
      drawGuy(2, y, e, OUT, l);
      text(4, 0, pokeMsg);
      return;
    }

    case PK_SPIN: {                           // spins around twice
      Eyes e = HAPPY;
      if (t < 800) {
        Eyes turn[4] = {OPEN, LOOK_R, NONE, LOOK_L};    // front, side, back, other side
        e = turn[(t / 100) % 4];
      }
      drawGuy(2, 5, e, OUT, STAND);
      text(4, 0, pokeMsg);
      return;
    }

    case PK_SQUISH: {                         // flattened like a pancake, then POP
      Eyes e = SHUT; Arms a = HANG;
      if (t < 450)       bodyH = 6 - (int)(t / 150);      // 6, 5, 4...
      else if (t < 1100) bodyH = 3;                       // flat
      else if (t < 1250) { bodyH = 7; e = BIG; a = UP; }  // pops back up
      else               { e = BIG; }
      drawGuy(2, 5, e, a, (bodyH < 6) ? TUCK : STAND);
      text(4, 0, pokeMsg);
      if (t > 1250) text(4, 1, "I'm ok");
      return;
    }

    default: {                                // hello / dizzy / plain: a little hop
      int hop[6] = {5, 4, 3, 3, 4, 5};
      int y = (t / 80 < 6) ? hop[t / 80] : 5;
      Eyes e = (t < 350) ? BIG : HAPPY;
      Arms a = OUT;
      if (pokeKind == PK_DIZZY) e = (t / 90 % 2) ? LOOK_L : LOOK_R;
      if (pokeKind == PK_HELLO) a = (t / 220 % 2) ? WAVE1 : WAVE2;
      drawGuy(2, y, e, a, y < 5 ? TUCK : STAND);
      text(4, 0, pokeMsg);
      if (pokeKind == PK_HELLO && t > 300) text(14, 1, "<3");
    }
  }
}

// ---------- 9. DRAW ONE FRAME ----------
void drawFrame(unsigned long now) {
  memset(canvas, 0, sizeof(canvas));
  memset(screen, ' ', sizeof(screen));
  canvasCol = 0;
  bodyH = 6;                                     // normal size unless a scene says otherwise

  if (showingStats && now - statsTime < 4000) {  // stats: words only
    text(0, 0, statsA);
    text(0, 1, statsB);
    showScreen();
    return;
  }
  showingStats = false;

  if (poking && now - pokeTime < pokeLen) scenePoke(now);
  else {
    poking = false;
    switch (mode) {
      case WORKING:  sceneWorking(now); break;
      case DONE:     sceneDone(now); break;
      case IDLE:     sceneIdle(now); break;
      case SLEEPING: sceneSleeping(now); break;
      case KNOCKING: sceneKnocking(now); break;
      case CLOSED:   sceneClosed(now); break;
      default:       sceneOffline(now); break;
    }
  }
  sendCanvas(canvasCol);
  showScreen();
}

// ---------- 10. MESSAGES FROM THE PC ----------
// One command per line. First letter = what, the rest = details:
//   W<label> working    K<reason> knocking   D done    I idle
//   C Claude Code closed (lights off, he floats around)
//   T<time>  clock      A<text> B<text> stats lines    H heartbeat
char inbox[40];
int inboxLen = 0;

void handleMessage(char *msg, unsigned long now) {
  lastHeard = now;
  heardPC = true;
  char *rest = msg + 1;
  switch (msg[0]) {
    case 'W':
      if (mode != WORKING) { if (mode != KNOCKING) workStart = now; setMode(WORKING); }
      strncpy(label, rest, 13);
      break;
    case 'K':
      if (mode != KNOCKING) { if (mode != WORKING) workStart = now; setMode(KNOCKING); }
      strncpy(reason, rest, 13);
      break;
    case 'D':
      if (mode == WORKING || mode == KNOCKING) { lastTask = now - workStart; setMode(DONE); }
      else if (mode == OFFLINE || mode == CLOSED) setMode(IDLE);
      break;
    case 'I':
      if (mode == WORKING || mode == KNOCKING || mode == OFFLINE || mode == CLOSED) setMode(IDLE);
      break;
    case 'C':
      if (mode != CLOSED) setMode(CLOSED);
      break;
    case 'T': strncpy(timeText, rest, 7); break;
    case 'A': strncpy(statsA, rest, 16); break;
    case 'B': strncpy(statsB, rest, 16); break;
  }
}

void checkPC(unsigned long now) {
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\n') { inbox[inboxLen] = 0; handleMessage(inbox, now); inboxLen = 0; }
    else if (ch != '\r' && inboxLen < 39) inbox[inboxLen++] = ch;
  }
  if (heardPC && mode != OFFLINE && now - lastHeard > 8000) setMode(OFFLINE);
}

// ---------- 11. THE BUTTON ----------
bool wasPressed = false;
bool heldDone = false;
unsigned long pressStart = 0;

void startPoke(PokeKind k, const char *msg, unsigned long len, unsigned long now) {
  pokeKind = k;
  strcpy(pokeMsg, msg);
  pokeLen = len;
  poking = true;
  pokeTime = now;
}

void poke(unsigned long now) {
  pokes = (now - pokeTime < 4000) ? pokes + 1 : 1;
  if (mode == SLEEPING)      { setMode(IDLE); startPoke(PK_PLAIN, "Huh?! I'm up", 2000, now); }
  else if (mode == KNOCKING) { knockSeen = true; startPoke(PK_PLAIN, "Got it!", 1500, now); }
  else if (mode == OFFLINE)  startPoke(PK_PLAIN, "No PC yet :(", 2000, now);
  else if (mode == CLOSED)   startPoke(PK_PLAIN, "Off duty!", 2000, now);
  else if (mode == WORKING)  startPoke(PK_WORK, workMsgs[random(5)], 2000, now);
  else if (pokes >= 5)       startPoke(PK_DIZZY, "Okay OKAY!", 2000, now);
  else if (pokes == 3 || random(6) == 0)      // 3rd poke in a row, or 1-in-6 luck
                             startPoke(PK_FLIP, "Poke THIS.", 2200, now);
  else {
    switch (random(5)) {                      // otherwise: pick a random reaction
      case 0:  startPoke(PK_PUSH,   "Whoa!",  2600, now); break;
      case 1:  startPoke(PK_BOING,  "Boing!", 1300, now); break;
      case 2:  startPoke(PK_SPIN,   "Wheee!", 1300, now); break;
      case 3:  startPoke(PK_SQUISH, "Oof!",   1800, now); break;
      default: startPoke(PK_HELLO, helloMsgs[random(5)], 2000, now); break;
    }
  }
  if (mode == IDLE) { idleSince = now; idleAct = 0; walkX = 2; walkDir = 0; }
}

void checkButton(unsigned long now) {
  bool pressed = digitalRead(BUTTON) == LOW;   // LOW = pressed
  if (pressed && !wasPressed) { pressStart = now; heldDone = false; }
  if (pressed && !heldDone && now - pressStart > 700) {      // held: stats
    heldDone = true;
    showingStats = true;
    statsTime = now;
  }
  if (!pressed && wasPressed && !heldDone && now - pressStart > 30) poke(now);  // tapped
  wasPressed = pressed;
}

// ---------- 12. THE LEDS ----------
// Plain ON/OFF, except the ~1 s goodbye fade. Dimming (PWM) flicks the LED
// on and off ~500 times a second, and back when the LEDs shared the LCD's
// ground every flick scrambled the screen. So the fade is short, the LCD
// isn't written during it, and it gets re-synced the moment it ends.
void updateLeds(unsigned long now) {
  bool green = false, red = false;
  byte level = 0;                             // fade brightness, 0-255 (0 = not fading)
  unsigned long t = now - modeStart;
  switch (mode) {
    case WORKING:  green = true; break;
    case DONE:     green = (t / 250 % 2) == 0; break;         // happy blinking
    case IDLE: {
      if (!justDone) { red = true; break; }   // nothing waiting on you: plain solid red
      // A task is waiting on you: 3 blinks, then solid, on repeat.
      // After 5 minutes the solid part gets longer so it's easier on the eyes.
      unsigned long w = now - idleSince;
      unsigned long solid = (w < 300000UL) ? 1500 : 6000;
      unsigned long p = w % (1500 + solid);
      red = (p >= 1500) || (p / 250 % 2 == 0);  // on-off x3 in the first 1.5 s
      break;
    }
    case SLEEPING: red = (now % 4000) < 150; break;           // a tiny blip every 4 s
    case KNOCKING: red = knockSeen || (now / 400 % 2) == 0; break;  // blinking until you tap
    case CLOSED: {                                            // Claude closed: goodbye show, then both off
      unsigned long end = 0;
      for (byte i = 0; i < sizeof(byeShow) / sizeof(byeShow[0]); i++) {
        end += byeShow[i].ms;                 // when this step ends
        if (t < end) {                        // we're inside this step: use its lights
          if (byeShow[i].lit == LIT_FADE) {
            // Brightness = (time left / fade length) squared. Squaring makes
            // it LOOK even: eyes notice dimming more at the dark end.
            unsigned long left = end - t, len = byeShow[i].ms;
            level = 255UL * left * left / (len * len);
            if (level == 0) level = 1;        // still "fading" until the step ends
          } else {
            green = byeShow[i].lit & LIT_G;
            red   = byeShow[i].lit & LIT_R;
          }
          break;
        }
      }
      break;                                  // past the last step: both stay off
    }
    default: break;                                           // offline: both off
  }
  fading = level > 0;
  if (fading) {                               // both dim together
    analogWrite(GREEN_LED, level);
    analogWrite(RED_LED, level);
  } else {                                    // digitalWrite also switches PWM back off
    digitalWrite(GREEN_LED, green ? HIGH : LOW);
    digitalWrite(RED_LED, red ? HIGH : LOW);
  }
}

// ---------- 13. SETUP + LOOP ----------
void setup() {
  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(BUTTON, INPUT_PULLUP);       // pin sits HIGH; pressing connects it to GND
  Serial.begin(9600);                  // USB link to the PC
  lcd.begin(16, 2);
  lcd.clear();
  memset(shown, 0xFF, sizeof(shown));  // force the first frame to draw everything
  memset(glyphs, 0xFF, sizeof(glyphs));
  randomSeed(analogRead(A0));          // an unused pin reads static = random seed
  startPoke(PK_HELLO, "Hi Mason!", 2200, millis());   // say hi at power-on
}

void loop() {
  unsigned long now = millis();
  checkPC(now);
  checkButton(now);
  updateLeds(now);
  if (fading) {                        // LEDs dimming: leave the screen alone,
    needHeal = true;                   // and re-sync it as soon as they're off
  } else if (now - lastFrame >= 100) { // redraw 10 times a second, no delay()
    lastFrame = now;
    frame++;
    if (needHeal || frame % 300 == 0) {  // on mode changes and every 30 s
      healScreen();
      needHeal = false;
    }
    drawFrame(now);
  }
}
