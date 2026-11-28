/*
    Button - a small library for Arduino to handle button debouncing

    MIT licensed.
*/

#include "Button.h"
#include <Arduino.h>
#include <stdint.h>

Button::Button(uint8_t pin, uint16_t debounce_ms)
    : _ignore_start(0), _delay(debounce_ms), _pin(pin), _state(HIGH), _has_changed(false)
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
		_ignore_start = millis();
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

// how long was the button held before release, alternate to Button::released()
uint32_t Button::released_after() {
	if (released()) {
		uint32_t _held_time_buffer = _held_time;
		_held_time = 0;

		return _held_time_buffer;
	}
	return 0;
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
	_held_time = (uint32_t)(millis() - _ignore_start);
	return _held_time;
}

// is the button currently pressed and has it been held for at least duration_ms.
// Level triggered: stays true for every call while the button remains held past
// the threshold, so callers that want a one-shot should latch the edge.
bool Button::pressed_for(uint32_t duration_ms)
{
	return (read() == PRESSED && held_time() >= duration_ms);
}
