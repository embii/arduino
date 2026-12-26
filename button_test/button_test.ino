// Button circuit test for the two buttons of sketch_leds_duration_brightness.
// - Every 10 s it checks each pin for an external pull-down resistor.
// - For each press it reports the length, the contact dropouts and the longest dropout.

const uint8_t PINS[] = {7, 8};
const char *NAMES[] = {"duration (pin 7)", "brightness (pin 8)"};
const unsigned long PRESS_END_TIME = 200000UL;   // microseconds of stable LOW that end a press
const unsigned long LONG_DROPOUT = 5000UL;       // microseconds, longer than normal contact bounce
const unsigned long PULLDOWN_INTERVAL = 10000UL; // milliseconds

struct Press {
  bool active;
  bool level;
  unsigned long firstHigh;
  unsigned long lastHigh;
  unsigned long lowStart;
  unsigned int dropouts;
  unsigned int longDropouts;
  unsigned long longestDropout;
};

Press presses[2];
unsigned long lastPulldownCheck = 0;

void setup() {
  for (uint8_t i = 0; i < 2; i++) {
    pinMode(PINS[i], INPUT);
  }
  Serial.begin(9600);
  Serial.print("button test started\n");
  checkPulldowns();
}

void loop() {
  for (uint8_t i = 0; i < 2; i++) {
    watchPin(i);
  }
  if (millis() - lastPulldownCheck >= PULLDOWN_INTERVAL && !presses[0].active && !presses[1].active) {
    checkPulldowns();
  }
}

// With the internal pull-up on, an external pull-down holds the pin LOW.
// A missing pull-down, or a pressed button, reads HIGH.
void checkPulldowns() {
  lastPulldownCheck = millis();
  for (uint8_t i = 0; i < 2; i++) {
    pinMode(PINS[i], INPUT_PULLUP);
    delay(5);
    int withPullup = digitalRead(PINS[i]);
    pinMode(PINS[i], INPUT);
    delay(5);
    Serial.print(NAMES[i]);
    Serial.print(withPullup == LOW ? " pull-down present\n" : " pull-down MISSING (or button pressed)\n");
  }
}

void watchPin(uint8_t i) {
  Press &p = presses[i];
  bool high = digitalRead(PINS[i]) == HIGH;
  unsigned long t = micros();

  if (high) {
    if (!p.active) {
      p.active = true;
      p.firstHigh = t;
      p.dropouts = 0;
      p.longDropouts = 0;
      p.longestDropout = 0;
    } else if (!p.level) {
      unsigned long d = t - p.lowStart;
      p.dropouts++;
      if (d >= LONG_DROPOUT) p.longDropouts++;
      if (d > p.longestDropout) p.longestDropout = d;
    }
    p.lastHigh = t;
  } else {
    if (p.active && p.level) p.lowStart = t;
    if (p.active && t - p.lastHigh >= PRESS_END_TIME) {
      p.active = false;
      report(i);
    }
  }
  p.level = high;
}

void report(uint8_t i) {
  Press &p = presses[i];
  Serial.print(NAMES[i]);
  Serial.print(" press ms ");
  Serial.print((p.lastHigh - p.firstHigh) / 1000.0, 1);
  Serial.print(" dropouts ");
  Serial.print(p.dropouts);
  Serial.print(" long dropouts ");
  Serial.print(p.longDropouts);
  Serial.print(" longest dropout ms ");
  Serial.print(p.longestDropout / 1000.0, 1);
  Serial.print("\n");
}
