/*
    Button - a small library for Arduino to handle button debouncing

    MIT licensed.
*/

#include "Button.h"
#include <Arduino.h>
#include <stdint.h>

Button::Button(uint8_t pin, uint16_t debounce_ms)
    : _ignore_start(0), _delay(debounce_ms), _last_held_time(0), _pin(pin), _state(HIGH),
      _has_changed(false)
{
}

void Button::begin()
{
	pinMode(_pin, INPUT_PULLUP);
}

//
// public methods
//

bool Button::read()
{
	// ignore pin changes for _delay ms after the last accepted change. Elapsed
	// time is measured with unsigned (modular) subtraction, so debouncing stays
	// correct across the ~49-day millis() rollover and can never soft-lock: the
	// ignore window is only ever _delay milliseconds wide.
	if ((uint32_t)(millis() - _ignore_start) < _delay)
	{
		// ignore any changes during this period
	}

	// pin has changed
	else if (digitalRead(_pin) != _state)
	{
		uint32_t now = millis();

		// on release, record how long the press lasted. _ignore_start still holds
		// the time the press was accepted, so take this before overwriting it.
		// Saturates at 0xFFFF rather than wrapping, so a very long hold never
		// reads as a short one.
		if (_state == PRESSED)
		{
			uint32_t held = (uint32_t)(now - _ignore_start);
			_last_held_time = held > 0xFFFF ? 0xFFFF : (uint16_t)held;
		}

		_ignore_start = now;
		_state = !_state;
		_has_changed = true;
	}

	return _state;
}

// has the button been toggled from on -> off, or vice versa
bool Button::toggled()
{
	read();
	return has_changed();
}

// mostly internal, tells you if a button has changed after calling the read() function
bool Button::has_changed()
{
	if (_has_changed)
	{
		_has_changed = false;
		return true;
	}
	return false;
}

// has the button gone from off -> on
bool Button::pressed()
{
	return (read() == PRESSED && has_changed());
}

// has the button gone from on -> off
bool Button::released()
{
	return (read() == RELEASED && has_changed());
}

// how long (ms) the button has been continuously in its current pressed state,
// or 0 if it is not currently pressed. _ignore_start holds the time of the last
// accepted transition, so while pressed it doubles as the press timestamp.
// Elapsed time uses unsigned (modular) subtraction, so it is correct across the
// ~49-day millis() rollover.
uint32_t Button::held_time()
{
	if (read() != PRESSED)
	{
		return 0;
	}
	return (uint32_t)(millis() - _ignore_start);
}

// is the button currently pressed and has it been held for at least duration_ms.
// Level triggered: stays true for every call while the button remains held past
// the threshold, so callers that want a one-shot should latch the edge.
bool Button::pressed_for(uint32_t duration_ms)
{
	return (read() == PRESSED && held_time() >= duration_ms);
}

// how long (ms) the button was held for during its most recent completed press,
// or 0 if it has never been released. Recorded by read() at the moment the
// release is accepted, so it is exact regardless of how often the sketch polls,
// and it does not consume the release edge: check released() (or toggled())
// first, then read this whenever convenient. It keeps the previous press's value
// while the button is held again, until that press is released. Saturates at
// 65535 ms (~65 s); use held_time() while the button is down for longer holds.
uint32_t Button::last_held_time()
{
	read();
	return _last_held_time;
}
