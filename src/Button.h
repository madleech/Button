/*
    Button - a small library for Arduino to handle button debouncing

    MIT licensed.
*/

#ifndef Button_h
#define Button_h
#include "Arduino.h"

class Button
{
  public:
	Button(uint8_t pin, uint16_t debounce_ms = 100);
	void begin();
	bool read();
	bool toggled();
	bool pressed();
	bool released();
	bool pressed_for(uint32_t duration_ms);
	uint32_t held_time();
	uint32_t last_held_time();
	bool has_changed();

	const static bool PRESSED = LOW;
	const static bool RELEASED = HIGH;

  private:
	// Ordered largest-first so the members pack without internal padding, and
	// the two flags share a single byte via bitfields. That is 10 bytes on 8-bit
	// AVR (unaligned) and 12 bytes on 32-bit targets (10 rounded up to 4-byte
	// alignment), so tracking the hold duration costs AVR one byte and 32-bit
	// targets nothing. Check RAM impact before adding members: this class is
	// instantiated once per button on parts with as little as 2KB of RAM.
	uint32_t _ignore_start;
	uint16_t _delay;
	uint16_t _last_held_time; // ms, saturates at 0xFFFF (~65s) to save RAM
	uint8_t _pin;
	bool _state : 1;
	bool _has_changed : 1;
};

#endif
