/*
    Native unit tests for Button.

    These run off-device via PlatformIO's `native` platform. millis() and
    digitalRead() are mocked (see test/mock/Arduino.h) so we can drive time and
    the pin level deterministically and exercise the debounce logic.

    Wiring model: the button is between the pin and GND with INPUT_PULLUP, so
    the raw pin reads HIGH (RELEASED) when up and LOW (PRESSED) when down.
*/

#include <unity.h>

#include "Arduino.h"
#include "Button.h"

// The mock state declared in test/mock/Arduino.h.
unsigned long _mock_millis = 0;
int _mock_pin_state = HIGH;

unsigned long millis()
{
	return _mock_millis;
}

void pinMode(uint8_t, uint8_t)
{
}

int digitalRead(uint8_t)
{
	return _mock_pin_state;
}

void setUp(void)
{
	_mock_millis = 0;
	_mock_pin_state = HIGH; // released
}

void tearDown(void)
{
}

// A freshly constructed button reads as released.
void test_starts_released(void)
{
	Button button(2);
	TEST_ASSERT_EQUAL(Button::RELEASED, button.read());
}

// Changes within the first _delay ms after construction are debounced away
// (power-on transients are ignored); the button becomes responsive afterwards.
void test_ignores_power_on_window(void)
{
	Button button(2, 100);

	_mock_millis = 50;     // inside the initial debounce window
	_mock_pin_state = LOW; // already held at boot
	TEST_ASSERT_FALSE(button.pressed());

	_mock_millis = 100; // window elapsed
	TEST_ASSERT_TRUE(button.pressed());
}

// pressed() fires exactly once per press.
void test_pressed_fires_once(void)
{
	Button button(2);

	_mock_millis = 1000;   // past the power-on debounce window
	_mock_pin_state = LOW; // button pushed down
	TEST_ASSERT_TRUE(button.pressed());
	TEST_ASSERT_FALSE(button.pressed()); // no new edge
}

// released() fires exactly once when the button comes back up.
void test_released_fires_once(void)
{
	Button button(2);

	_mock_millis = 1000;
	_mock_pin_state = LOW;
	button.pressed(); // register the press (ignore window: 1000..1100)

	_mock_millis = 1150; // past the debounce window
	_mock_pin_state = HIGH;
	TEST_ASSERT_TRUE(button.released());
	TEST_ASSERT_FALSE(button.released());
}

// Bounces inside the debounce window are ignored.
void test_debounce_ignores_bounce(void)
{
	Button button(2);

	_mock_millis = 1000; // press at t=1000, ignore changes until t=1100
	_mock_pin_state = LOW;
	TEST_ASSERT_TRUE(button.pressed());

	_mock_millis = 1050;    // still inside the window
	_mock_pin_state = HIGH; // a contact bounce back up
	TEST_ASSERT_FALSE(button.released());
	TEST_ASSERT_EQUAL(Button::PRESSED, button.read()); // state unchanged
}

// toggled() reports any debounced change of state, once per change.
void test_toggled_on_each_change(void)
{
	Button button(2);

	_mock_millis = 1000;   // past the power-on debounce window
	_mock_pin_state = LOW; // pressed
	TEST_ASSERT_TRUE(button.toggled());
	TEST_ASSERT_FALSE(button.toggled());

	_mock_millis = 1200;    // past debounce window
	_mock_pin_state = HIGH; // released
	TEST_ASSERT_TRUE(button.toggled());
}

// A custom debounce time is honoured.
void test_custom_debounce_time(void)
{
	Button button(2, 500);

	_mock_millis = 1000;
	_mock_pin_state = LOW;
	TEST_ASSERT_TRUE(button.pressed()); // ignore changes until t=1500

	_mock_millis = 1400; // a real release, but still inside the 500ms window
	_mock_pin_state = HIGH;
	TEST_ASSERT_FALSE(button.released());

	_mock_millis = 1500; // window elapsed
	TEST_ASSERT_TRUE(button.released());
}

// Debouncing stays correct across the 32-bit millis() rollover (~49 days).
void test_debounce_survives_millis_wraparound(void)
{
	Button button(2, 100);

	// Prime with a normal press just below the top of the range.
	_mock_millis = 0xFFFFFF00;
	_mock_pin_state = LOW;
	TEST_ASSERT_TRUE(button.pressed());

	// Release just before the rollover. The elapsed time since the press is
	// computed with modular subtraction, so it is correct across the wrap.
	_mock_millis = 0xFFFFFFF0;
	_mock_pin_state = HIGH;
	TEST_ASSERT_TRUE(button.released());

	// A bounce just after millis() wraps to zero is still inside the debounce
	// window (only ~16 ms elapsed since the release) and must be ignored.
	_mock_millis = 0x00000000;
	_mock_pin_state = LOW;
	TEST_ASSERT_FALSE(button.pressed());

	// Once the window has elapsed across the wrap, a genuine press registers.
	_mock_millis = 0x00000080;
	TEST_ASSERT_TRUE(button.pressed());
}

// Reproduces the reported soft-lock: with the old code a change registered near
// the top of the range left a debounce deadline of ~millis_max; after millis()
// wrapped to a small value, (deadline > millis()) stayed true for ~49 days and
// locked out every read. Measuring elapsed time since the change instead means
// the window expires normally across the wrap.
void test_no_softlock_after_overflow(void)
{
	Button button(2, 100);

	// Prime with a normal press, as in normal operation.
	_mock_millis = 0x7FFFFFFF;
	_mock_pin_state = LOW;
	TEST_ASSERT_TRUE(button.pressed());

	// Release at (max - delay): the old deadline (millis + delay) would be max,
	// the exact reported trigger.
	_mock_millis = 0xFFFFFFFF - 100;
	_mock_pin_state = HIGH;
	TEST_ASSERT_TRUE(button.released());

	// millis() rolls over to a small value. A genuine press must still register;
	// the old code would ignore it forever (until millis climbed back to max).
	_mock_millis = 5;
	_mock_pin_state = LOW;
	TEST_ASSERT_TRUE(button.pressed());
}

// Guards the RAM budget: the hold duration is stored as a uint16_t and the two
// flags share a byte, so Button stays at 12 bytes on 32-bit/64-bit hosts (10 on
// AVR, which has no alignment padding). Growing it should be a deliberate choice.
static_assert(sizeof(Button) == 12, "Button grew; check the RAM cost on AVR");

// Press at t, release at t+ms, past any debounce windows.
static void press_for(Button &button, unsigned long at, unsigned long ms)
{
	_mock_millis = at;
	_mock_pin_state = LOW;
	TEST_ASSERT_TRUE(button.pressed());

	_mock_millis = at + ms;
	_mock_pin_state = HIGH;
	TEST_ASSERT_TRUE(button.released());
}

// Before any release there is no completed press to report.
void test_last_held_time_zero_before_first_release(void)
{
	Button button(2);
	TEST_ASSERT_EQUAL_UINT32(0, button.last_held_time());

	_mock_millis = 1000;
	_mock_pin_state = LOW;
	TEST_ASSERT_TRUE(button.pressed());
	_mock_millis = 1800; // held, not yet released
	TEST_ASSERT_EQUAL_UINT32(0, button.last_held_time());
}

// The duration is recorded at the release edge, measured from the accepted
// press to the accepted release, without the sketch ever calling held_time().
void test_last_held_time_records_press_duration(void)
{
	Button button(2);
	press_for(button, 1000, 500);
	TEST_ASSERT_EQUAL_UINT32(500, button.last_held_time());
}

// Reading the duration does not depend on or consume the release edge: it is
// still available after toggled() took the edge, and long after the release.
void test_last_held_time_survives_other_edge_consumers(void)
{
	Button button(2);

	_mock_millis = 1000;
	_mock_pin_state = LOW;
	TEST_ASSERT_TRUE(button.toggled());

	_mock_millis = 1750;
	_mock_pin_state = HIGH;
	TEST_ASSERT_TRUE(button.toggled()); // release edge consumed here

	_mock_millis = 9000; // much later
	TEST_ASSERT_EQUAL_UINT32(750, button.last_held_time());
	TEST_ASSERT_EQUAL_UINT32(750, button.last_held_time()); // not one-shot
}

// Each release overwrites the previous value, so a short press after a long one
// never reports the long one's time.
void test_last_held_time_updates_on_each_release(void)
{
	Button button(2);
	press_for(button, 1000, 5000);
	TEST_ASSERT_EQUAL_UINT32(5000, button.last_held_time());

	press_for(button, 7000, 200);
	TEST_ASSERT_EQUAL_UINT32(200, button.last_held_time());
}

// While the button is held again, the previous press's value is kept until the
// new press is released.
void test_last_held_time_kept_while_pressed_again(void)
{
	Button button(2);
	press_for(button, 1000, 400);

	_mock_millis = 2000;
	_mock_pin_state = LOW;
	TEST_ASSERT_TRUE(button.pressed());
	_mock_millis = 3000;
	TEST_ASSERT_EQUAL_UINT32(400, button.last_held_time());

	_mock_pin_state = HIGH;
	TEST_ASSERT_TRUE(button.released());
	TEST_ASSERT_EQUAL_UINT32(1000, button.last_held_time());
}

// A contact bounce inside the debounce window is not a release, so it does not
// record a (bogus, tiny) duration.
void test_last_held_time_ignores_bounce(void)
{
	Button button(2, 100);

	_mock_millis = 1000;
	_mock_pin_state = LOW;
	TEST_ASSERT_TRUE(button.pressed());

	_mock_millis = 1030; // bounce back up inside the window
	_mock_pin_state = HIGH;
	TEST_ASSERT_FALSE(button.released());
	TEST_ASSERT_EQUAL_UINT32(0, button.last_held_time());
}

// Holds longer than the uint16_t range saturate rather than wrapping around to
// a small (short-press-looking) value.
void test_last_held_time_saturates_at_uint16_max(void)
{
	Button button(2);
	press_for(button, 1000, 65535);
	TEST_ASSERT_EQUAL_UINT32(65535, button.last_held_time());

	press_for(button, 100000, 70000); // would wrap to 4464 if truncated
	TEST_ASSERT_EQUAL_UINT32(65535, button.last_held_time());
}

// The duration is correct when the press spans the 32-bit millis() rollover.
void test_last_held_time_across_millis_wraparound(void)
{
	Button button(2);
	press_for(button, 0xFFFFFF00, 0x200); // released at 0x100, after the wrap
	TEST_ASSERT_EQUAL_UINT32(0x200, button.last_held_time());
}

int main(int, char **)
{
	UNITY_BEGIN();
	RUN_TEST(test_starts_released);
	RUN_TEST(test_ignores_power_on_window);
	RUN_TEST(test_pressed_fires_once);
	RUN_TEST(test_released_fires_once);
	RUN_TEST(test_debounce_ignores_bounce);
	RUN_TEST(test_toggled_on_each_change);
	RUN_TEST(test_custom_debounce_time);
	RUN_TEST(test_debounce_survives_millis_wraparound);
	RUN_TEST(test_no_softlock_after_overflow);
	RUN_TEST(test_last_held_time_zero_before_first_release);
	RUN_TEST(test_last_held_time_records_press_duration);
	RUN_TEST(test_last_held_time_survives_other_edge_consumers);
	RUN_TEST(test_last_held_time_updates_on_each_release);
	RUN_TEST(test_last_held_time_kept_while_pressed_again);
	RUN_TEST(test_last_held_time_ignores_bounce);
	RUN_TEST(test_last_held_time_saturates_at_uint16_max);
	RUN_TEST(test_last_held_time_across_millis_wraparound);
	return UNITY_END();
}
