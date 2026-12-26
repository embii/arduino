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
- The brightness button increases the brightness on a single press and while the user holds it.
- The brightness stops at the maximum. The next press starts again from the minimum.
- The duration button switches the LEDs on and off and sets the on duration.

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
- On the duration button, a release before `LONG_PRESS_TIME` (1 s) toggles the LEDs on and off.
- A short press that switches the LEDs on uses `lastDuration`, which is the remaining time at the end of the last hold.
- A hold on the duration button adds `DURATION_STEP` (30 min) for each full second. The LED blinks one time at each step.
- During the last `WARNING_TIME` (1 min), the LED blinks every `WARNING_INTERVAL` (10 s).
- The LEDs fade in and fade out over `FADE_TIME`. The fade scales the brightness level, so a brightness change takes effect at once.
- The brightness button works only while the LEDs are on.
- A press on the brightness button moves one step up in `BRIGHTNESS_LEVELS`, a table on a gamma 2.2 curve.
- A hold repeats the step every `BRIGHTNESS_REPEAT_TIME` after `BRIGHTNESS_REPEAT_DELAY`. At the maximum the LED blinks one time and stays at the maximum.
- A new press at the maximum sets the minimum.
- The sketch stores the brightness index in EEPROM address 0 on release of the brightness button. It reads the index back in `setup()`.
- `handleResistor()` drives `RESISTOR_PIN` (10) independently of the timer. The pin stays LOW for `RESISTOR_IDDLE` (5 s) and HIGH for `RESISTOR_RUNNING` (2 s).
- `logEvent()` writes one line to Serial (9600 baud) only when a state changes.

## Timing constraints

- The sketch has no `delay()`. Each function reads `millis()` and returns at once, so the buttons always respond.
- Every time test uses `now - start`, so the tests survive the `millis()` rollover. Keep this form when you add a timer.
