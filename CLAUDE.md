# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Repository

- The main sketch is `sketch_leds_duration_brightness/sketch_leds_duration_brightness.ino`.
- `button_test/button_test.ino` tests the button circuit. It checks each pull-down resistor and reports the contact dropouts of each press.
- The repository has no build configuration, no library list and no tests.
- The target board is an Arduino Nano Every (ATmega4809, FQBN `arduino:megaavr:nona4809`).

## Build and upload

- The sketch builds with the Arduino IDE or with `arduino-cli` (Homebrew, with the `arduino:megaavr` core).
- The board shows as a `/dev/cu.usbmodem*` port. Run `arduino-cli board list` to find the port.
- `arduino-cli` writes to `~/Library/Arduino15`, which is outside the sandbox write area.

```sh
arduino-cli compile --fqbn arduino:megaavr:nona4809 --warnings all sketch_leds_duration_brightness
arduino-cli upload  --fqbn arduino:megaavr:nona4809 -p <port> sketch_leds_duration_brightness
arduino-cli monitor -p <port> -c baudrate=9600
```

## Design intent

- The user controls the LEDs with two buttons.
- A short press on either button switches the LEDs on and off.
- A hold on the brightness button increases the brightness. The brightness stops at the maximum, and the next hold starts again from the minimum.
- A hold on the duration button sets the on duration.

## Wiring

- The current wiring uses `BUTTON_PULLUP = false`. The user wants to keep this wiring for now.
- With `BUTTON_PULLUP = true` each button connects its pin to GND, and the sketch uses the internal pull-up.
- With `BUTTON_PULLUP = false` each button connects its pin to 5V, and each pin needs an external pull-down resistor.
- The black panel button is the duration button (pin 7). The white panel button is the brightness button (pin 8).
- On 2026-12-26 the black button had contact dropouts of up to 28 ms during a press, and some presses did not close the contact.

## Sketch behaviour

The sketch is a timer for a dimmable LED, with a second output that toggles on a fixed cycle.

- At power-up the LEDs come on for `DEFAULT_DURATION` (30 min).
- `updateButton()` sets `pressedEvent` and `releasedEvent` for one `loop()` pass.
- A press counts on the first HIGH edge, if the last release was at least `DEBOUNCE_TIME` (30 ms) earlier. A release counts after `RELEASE_TIME` (100 ms) of stable LOW, so contact dropouts do not end a press.
- `logButton()` writes a diagnostic line for each press and release of the duration button. Remove it after the button repair.
- Both buttons share `updateClicks()` and `handleClick()`. A short press on either button toggles the LEDs on and off, and a double press shows the remaining time.
- A press on the duration button is short if it ends before `LONG_PRESS_TIME` (1 s). A press on the brightness button is short if it ends before `BRIGHTNESS_HOLD_TIME` (500 ms).
- The debounced state stays pressed for `RELEASE_TIME` after the physical release. So a hold threshold is about 100 ms shorter for the finger.
- The toggle waits `DOUBLE_PRESS_TIME` (300 ms) after the release for a second press. So a single press toggles about 400 ms after the physical release.
- A double press makes the LED blink one time for each started `DURATION_STEP` of remaining time. While the LEDs are off, a double press does nothing.
- A short press that switches the LEDs on always starts `DEFAULT_DURATION` (30 min). The user asked for this on 2026-12-26.
- A hold on the duration button adds `DURATION_STEP` (30 min) for each full second. The LED blinks one time at each step.
- During the last `WARNING_TIME` (1 min), the LED dims to off on a squared curve (gamma 2), so the dim looks even. A switch-off during the dim fades out from the dimmed level.
- The LEDs fade in and fade out over `FADE_TIME`. The fade scales the brightness level, so a brightness change takes effect at once.
- Only a hold on the brightness button changes the brightness, and only while the LEDs are on.
- After `BRIGHTNESS_HOLD_TIME`, the hold moves one step up in `BRIGHTNESS_LEVELS`, a table on a gamma 2.2 curve. It then repeats the step every `BRIGHTNESS_REPEAT_TIME`.
- At the maximum the LED blinks one time and stays at the maximum. A new hold at the maximum starts from the minimum.
- The sketch stores the brightness index in EEPROM address 0 on release of the brightness button. It reads the index back in `setup()`.
- `handleResistor()` drives `RESISTOR_PIN` (10) independently of the timer. The pin stays LOW for `RESISTOR_IDDLE` (5 s) and HIGH for `RESISTOR_RUNNING` (2 s).
- `logEvent()` writes one line to Serial (9600 baud) only when a state changes.

## Timing constraints

- The sketch has no `delay()`. Each function reads `millis()` and returns at once, so the buttons always respond.
- Every time test uses `now - start`, so the tests survive the `millis()` rollover. Keep this form when you add a timer.
