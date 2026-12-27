#include <EEPROM.h>

#define INTERNAL_LED_PIN 13
#define LED_PIN 9
#define RESISTOR_PIN 10

#define BUTTON_DURATION_PIN 7
#define BUTTON_BRIGHTNESS_PIN 8

// true: button between pin and GND, internal pull-up.
// false: button between pin and 5V, external pull-down resistor.
const bool BUTTON_PULLUP = false;

const unsigned long DEBOUNCE_TIME = 30;              // milliseconds, minimum time between release and next press
const unsigned long RELEASE_TIME = 100;              // milliseconds of stable LOW before a release counts
const unsigned long LONG_PRESS_TIME = 1000;          // milliseconds, one duration step per held second
const unsigned long DURATION_STEP = 1800000UL;       // 30 minutes
const unsigned long DEFAULT_DURATION = DURATION_STEP;
const unsigned long WARNING_TIME = 60000UL;          // dim to off during the last minute
const unsigned long FADE_TIME = 1000;                // fade in and fade out
const unsigned long BLINK_TIME = 150;
const unsigned long DOUBLE_PRESS_TIME = 300;         // wait after a short press release for a second press
const unsigned long COUNT_BLINK_INTERVAL = 400;      // one blink per DURATION_STEP of remaining time
const unsigned long BRIGHTNESS_HOLD_TIME = 500;      // hold time before the brightness changes
const unsigned long BRIGHTNESS_REPEAT_TIME = 100;    // one brightness step per interval while held
const int RESISTOR_IDDLE = 5000; // milliseconds
const int RESISTOR_RUNNING  = 2000; // milliseconds

// Perceptual (gamma 2.2) brightness levels, so each step looks equal.
const byte BRIGHTNESS_LEVELS[] = {
  1, 2, 3, 4, 5, 9, 13, 19, 25, 32, 41, 50,
  61, 73, 86, 100, 115, 131, 149, 167, 188, 209, 231, 255
};
const byte BRIGHTNESS_COUNT = sizeof(BRIGHTNESS_LEVELS);
const byte MAX_BRIGHTNESS_INDEX = BRIGHTNESS_COUNT - 1;
const byte DEFAULT_BRIGHTNESS_INDEX = 7;
const int EEPROM_BRIGHTNESS_ADDR = 0;

struct Button {
  uint8_t pin;
  bool rawState;
  bool state;                 // debounced, true = pressed
  unsigned long changedAt;
  unsigned long pressedAt;
  bool pressedEvent;          // true for one loop pass after a press
  bool releasedEvent;         // true for one loop pass after a release
  unsigned long releasedAt;
  unsigned int edges;         // diagnostic: raw signal changes since the last debounced event
  bool clickPending;          // a short press waits for a possible second press
  bool secondPress;
  unsigned long clickReleasedAt;
};

enum Click { NO_CLICK, SINGLE_CLICK, DOUBLE_CLICK };

Button durationButton = {BUTTON_DURATION_PIN};
Button brightnessButton = {BUTTON_BRIGHTNESS_PIN};

bool ledsOn = false;
unsigned long onStart = 0;
unsigned long onDuration = 0;
unsigned long holdSteps = 0;
unsigned long countBlinks = 0;
unsigned long lastCountBlink = 0;

byte brightnessIndex = DEFAULT_BRIGHTNESS_INDEX;
byte savedBrightnessIndex = DEFAULT_BRIGHTNESS_INDEX;
unsigned long lastBrightnessStep = 0;
bool brightnessHeld = false;

unsigned long fadeProgress = 0;  // 0 .. FADE_TIME
unsigned long dimProgress = WARNING_TIME;  // 0 .. WARNING_TIME, kept while off so a fade out starts at the dimmed level
bool blinking = false;
unsigned long blinkStart = 0;


void setup() {
  pinMode(LED_PIN, OUTPUT);
  pinMode(RESISTOR_PIN, OUTPUT);
  pinMode(BUTTON_DURATION_PIN, BUTTON_PULLUP ? INPUT_PULLUP : INPUT);
  pinMode(BUTTON_BRIGHTNESS_PIN, BUTTON_PULLUP ? INPUT_PULLUP : INPUT);
  pinMode(INTERNAL_LED_PIN, OUTPUT);
  digitalWrite(INTERNAL_LED_PIN, LOW);
  Serial.begin(9600);        // initialize serial communication

  byte stored = EEPROM.read(EEPROM_BRIGHTNESS_ADDR);
  if (stored <= MAX_BRIGHTNESS_INDEX) {
    brightnessIndex = stored;
    savedBrightnessIndex = stored;
  }

  switchOn(millis(), DEFAULT_DURATION);
}

void loop() {
  unsigned long now = millis();
  updateButton(durationButton, now);
  updateButton(brightnessButton, now);
  logButton("duration", durationButton, now);

  handleDurationButton(now);
  updateCountBlinks(now);
  handleBrightnessButton(now);
  updateTimer(now);
  updateOutput(now);
  handleResistor();
}

void updateButton(Button &b, unsigned long now) {
  b.pressedEvent = false;
  b.releasedEvent = false;
  bool raw = digitalRead(b.pin) == (BUTTON_PULLUP ? LOW : HIGH);
  if (raw != b.rawState) {
    b.rawState = raw;
    b.changedAt = now;
    b.edges++;
  }
  // Press on the first edge, so a chattering contact still counts.
  // Release only after RELEASE_TIME of stable LOW, so dropouts during a press do not end it.
  if (raw && !b.state && now - b.releasedAt >= DEBOUNCE_TIME) {
    b.state = true;
    b.pressedEvent = true;
    b.pressedAt = now;
  } else if (!raw && b.state && now - b.changedAt >= RELEASE_TIME) {
    b.state = false;
    b.releasedEvent = true;
    b.releasedAt = now;
  }
}

// Diagnostic: one line per debounced press and release. Remove after the button test.
void logButton(const char *name, Button &b, unsigned long now) {
  if (!b.pressedEvent && !b.releasedEvent) return;
  Serial.print(name);
  if (b.pressedEvent) {
    Serial.print(" press | ms since release ");
    Serial.print(now - b.releasedAt);
  } else {
    Serial.print(" release | ms held ");
    Serial.print(now - b.pressedAt);
  }
  Serial.print(" edges ");
  Serial.print(b.edges);
  Serial.print("\n");
  b.edges = 0;
}

// Both buttons: a short press waits DOUBLE_PRESS_TIME for a second press.
// held tells that the current press is a hold, which is no click.
Click updateClicks(Button &b, bool held, unsigned long now) {
  if (b.clickPending && !b.state && now - b.clickReleasedAt > DOUBLE_PRESS_TIME) {
    b.clickPending = false;
    return SINGLE_CLICK;
  }
  if (b.pressedEvent) {
    b.secondPress = b.clickPending;
    b.clickPending = false;
  }
  if (b.releasedEvent) {
    bool second = b.secondPress;
    b.secondPress = false;
    if (held) return NO_CLICK;
    if (second) return DOUBLE_CLICK;
    b.clickPending = true;
    b.clickReleasedAt = now;
  }
  return NO_CLICK;
}

// Single press: toggle on/off. Double press: show the remaining time.
void handleClick(Click click, unsigned long now) {
  if (click == SINGLE_CLICK) {
    if (ledsOn) {
      switchOff(now);
    } else {
      switchOn(now, DEFAULT_DURATION);
    }
  } else if (click == DOUBLE_CLICK) {
    showRemainingTime(now);
  }
}

// Hold: add DURATION_STEP for each held second.
void handleDurationButton(unsigned long now) {
  Button &b = durationButton;
  if (b.pressedEvent) {
    holdSteps = 0;
  }
  if (b.state) {
    unsigned long steps = (now - b.pressedAt) / LONG_PRESS_TIME;
    while (holdSteps < steps) {
      holdSteps++;
      addDurationStep(now);
    }
  }
  handleClick(updateClicks(b, holdSteps > 0, now), now);
}

// One blink per started DURATION_STEP, for example 2 blinks for 45 minutes.
void showRemainingTime(unsigned long now) {
  if (!ledsOn) {
    logEvent("double press while off", now);
    return;
  }
  countBlinks = (remainingTime(now) + DURATION_STEP - 1) / DURATION_STEP;
  lastCountBlink = now;
  logEvent("show remaining time", now);
}

void updateCountBlinks(unsigned long now) {
  if (!ledsOn) {
    countBlinks = 0;
    return;
  }
  if (countBlinks > 0 && now - lastCountBlink >= COUNT_BLINK_INTERVAL) {
    lastCountBlink = now;
    countBlinks--;
    startBlink(now);
  }
}

// Hold: one step after BRIGHTNESS_HOLD_TIME, then repeat until maximum.
// A hold that starts at maximum starts again from minimum.
// A hold while the LEDs are off does nothing.
void handleBrightnessButton(unsigned long now) {
  Button &b = brightnessButton;
  if (b.pressedEvent) {
    brightnessHeld = false;
  }
  if (b.state && now - b.pressedAt >= BRIGHTNESS_HOLD_TIME) {
    if (!brightnessHeld) {
      brightnessHeld = true;
      lastBrightnessStep = now;
      if (ledsOn) {
        if (brightnessIndex == MAX_BRIGHTNESS_INDEX) {
          brightnessIndex = 0;
          logEvent("brightness to minimum", now);
        } else {
          increaseBrightness(now);
        }
      }
    } else if (ledsOn
               && now - lastBrightnessStep >= BRIGHTNESS_REPEAT_TIME
               && brightnessIndex < MAX_BRIGHTNESS_INDEX) {
      lastBrightnessStep = now;
      increaseBrightness(now);
    }
  }
  handleClick(updateClicks(b, brightnessHeld, now), now);
  if (b.releasedEvent) {
    saveBrightness();
  }
}

void increaseBrightness(unsigned long now) {
  brightnessIndex++;
  if (brightnessIndex == MAX_BRIGHTNESS_INDEX) {
    startBlink(now);
    logEvent("brightness at maximum", now);
  }
}

// EEPROM.update writes only a changed value, which limits EEPROM wear.
void saveBrightness() {
  if (brightnessIndex != savedBrightnessIndex) {
    EEPROM.update(EEPROM_BRIGHTNESS_ADDR, brightnessIndex);
    savedBrightnessIndex = brightnessIndex;
  }
}

void addDurationStep(unsigned long now) {
  if (!ledsOn) {
    switchOn(now, 0);
  }
  onDuration += DURATION_STEP;
  startBlink(now);
  logEvent("duration step added", now);
}

void switchOn(unsigned long now, unsigned long duration) {
  ledsOn = true;
  onStart = now;
  onDuration = duration;
  logEvent("on", now);
}

void switchOff(unsigned long now) {
  ledsOn = false;
  logEvent("off", now);
}

// The subtraction stays correct over the millis() rollover.
unsigned long remainingTime(unsigned long now) {
  unsigned long elapsed = now - onStart;
  return elapsed >= onDuration ? 0 : onDuration - elapsed;
}

void updateTimer(unsigned long now) {
  if (!ledsOn) return;
  unsigned long remaining = remainingTime(now);
  if (remaining == 0) {
    switchOff(now);
  }
}

void startBlink(unsigned long now) {
  blinking = true;
  blinkStart = now;
}

void updateOutput(unsigned long now) {
  static unsigned long lastUpdate = now;
  unsigned long dt = now - lastUpdate;
  lastUpdate = now;

  if (ledsOn) {
    fadeProgress = min(fadeProgress + dt, FADE_TIME);
    dimProgress = min(remainingTime(now), WARNING_TIME);
  } else {
    fadeProgress = fadeProgress > dt ? fadeProgress - dt : 0;
  }

  unsigned long level = (unsigned long)BRIGHTNESS_LEVELS[brightnessIndex] * fadeProgress / FADE_TIME;
  // Squared dim factor (gamma 2), so the dim looks even to the eye.
  unsigned long dim = dimProgress * 1000 / WARNING_TIME;  // 0 .. 1000
  level = level * dim * dim / 1000000UL;
  if (blinking) {
    if (now - blinkStart < BLINK_TIME) {
      level = 0;
    } else {
      blinking = false;
    }
  }
  analogWrite(LED_PIN, level);
}

void handleResistor(){
  static int currentState = LOW;     // the current reading from the input pin
  static unsigned long runtime  = 0;
  static unsigned long lastMillis  = 0;
  unsigned long ms = millis();

  runtime += ms - lastMillis;
  lastMillis = ms;

  if ( currentState == LOW ) {
    if (runtime >= RESISTOR_IDDLE ){
      currentState = HIGH;
      runtime = 0;
      Serial.print("resistor to HIGH\n");
    }
  } else {
    if (runtime >= RESISTOR_RUNNING ){
      currentState = LOW;
      runtime = 0;
      Serial.print("resistor to LOW\n");
    }
  }
  digitalWrite(RESISTOR_PIN,currentState );
}

void logEvent(const char *event, unsigned long now){
  Serial.print(event);
  Serial.print(" | from start ");
  Serial.print(millisToTimeString(now));
  Serial.print(" till end ");
  Serial.print(millisToTimeString(ledsOn ? remainingTime(now) : 0));
  Serial.print(" brightness ");
  Serial.print(BRIGHTNESS_LEVELS[brightnessIndex]);
  Serial.print("\n");
}

String millisToTimeString(unsigned long m){
  char ret[16];
  unsigned long seconds=(m/1000)%60;
  unsigned long minutes=(m/60000)%60;
  unsigned long hours=m/3600000;
  sprintf(ret, "%02lu:%02lu:%02lu", hours, minutes, seconds);
  return(ret);
}
