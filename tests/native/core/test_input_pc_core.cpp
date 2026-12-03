// Host-side unit tests for the unified PC input core (InputPcCore.h).
//
// These cover the parts that cannot be validated without a device in a cheap way:
// held/pressed/released bookkeeping per source, mouse delta scaling/inversion/clamping,
// overlay/focus cancellation, gamepad dead zone + curve + trigger normalisation and the
// context-dependent keyboard/gamepad action mapping shared with the engine wrapper.
#include "check.h"

#include "InputPcCore.h"

#include <cmath>

using namespace input_pc;

namespace {

constexpr float kEps = 1e-4f;

bool nearly(float a, float b)
{
	return std::fabs(a - b) <= kEps;
}

void testStationaryMouseProducesNoMovement()
{
	// A motionless physical mouse never accumulates a delta and never moves the camera.
	State st;
	float x = 99.0f, y = 99.0f;
	st.drainMouse(x, y);
	CHECK(nearly(x, 0.0f));
	CHECK(nearly(y, 0.0f));

	st.mouseAccX += 0.0f;
	st.mouseAccY += 0.0f;
	st.drainMouse(x, y);
	CHECK(nearly(x, 0.0f));
	CHECK(nearly(y, 0.0f));

	// Scaling zero pixels must stay exactly zero for every sensitivity.
	CHECK(nearly(scaleLookPixels(0.0f, 2.5f, 1.7f, false), 0.0f));
	CHECK(nearly(scaleLookPixels(0.0f, -3.0f, 0.0f, true), 0.0f));
}

void testMouseDeltaDirectionAndScaling()
{
	// Positive X must stay positive (right), negative X negative (left).
	CHECK(scaleLookPixels(10.0f, 1.0f, 1.0f, false) > 0.0f);
	CHECK(scaleLookPixels(-10.0f, 1.0f, 1.0f, false) < 0.0f);

	// Sensitivity and context multipliers compose linearly.
	CHECK(nearly(scaleLookPixels(10.0f, 2.0f, 1.0f, false), 20.0f));
	CHECK(nearly(scaleLookPixels(10.0f, 1.0f, 2.0f, false), 20.0f));
	CHECK(nearly(scaleLookPixels(10.0f, 2.0f, 2.0f, false), 40.0f));

	// A single frame's drained delta is applied exactly once.
	State st;
	st.mouseAccX += 12.0f;
	st.mouseAccY -= 6.0f;
	float x = 0.0f, y = 0.0f;
	st.drainMouse(x, y);
	CHECK(nearly(x, 12.0f));
	CHECK(nearly(y, -6.0f));
	st.drainMouse(x, y);
	CHECK(nearly(x, 0.0f));
	CHECK(nearly(y, 0.0f));
}

void testYInversion()
{
	CHECK(nearly(scaleLookPixels(10.0f, 1.0f, 1.0f, true), -10.0f));
	CHECK(nearly(scaleLookPixels(-10.0f, 1.0f, 1.0f, true), 10.0f));
	// X inversion is independent from Y.
	CHECK(nearly(scaleLookPixels(4.0f, 1.0f, 1.0f, false), 4.0f));
}

void testSensitivityLimits()
{
	// Zero sensitivity freezes the camera instead of dividing by zero.
	CHECK(nearly(scaleLookPixels(50.0f, 0.0f, 1.0f, false), 0.0f));
	// Negative sensitivity is clamped to zero (never inverts by accident).
	CHECK(nearly(scaleLookPixels(50.0f, -2.0f, 1.0f, false), 0.0f));
	// Absurdly high sensitivity is clamped to the documented 8x / 4x ceilings.
	CHECK(nearly(scaleLookPixels(1.0f, 100.0f, 100.0f, false), 32.0f));
	// Per-frame look units are clamped by clampLookUnits.
	CHECK(nearly(clampLookUnits(5000.0f, 420.0f), 420.0f));
	CHECK(nearly(clampLookUnits(-5000.0f, 420.0f), -420.0f));
	CHECK(nearly(clampLookUnits(100.0f, 420.0f), 100.0f));
	CHECK(nearly(clampLookUnits(100.0f, 0.0f), 0.0f));
}

void testOverlayAndFocusCancelLook()
{
	// Opening an overlay (chat/CEF/dialog/menu) drops pending relative movement, so the
	// camera cannot jump when gameplay regains focus.
	State st;
	st.mouseAccX = 120.0f;
	st.mouseAccY = -80.0f;
	st.clear();
	float x = 0.0f, y = 0.0f;
	st.drainMouse(x, y);
	CHECK(nearly(x, 0.0f));
	CHECK(nearly(y, 0.0f));

	// Losing window focus / pausing releases every held action from every source.
	State held;
	held.setAction(Source::Keyboard, static_cast<int>(Action::Sprint), true);
	held.setAction(Source::Mouse, static_cast<int>(Action::Fire), true);
	held.setAction(Source::Gamepad, static_cast<int>(Action::Action), true);
	held.setKey(VKey::W, true);
	CHECK(held.anyHeld(static_cast<int>(Action::Fire)));
	CHECK(held.keyDown(VKey::W));

	held.clear();
	CHECK(!held.anyHeld(static_cast<int>(Action::Fire)));
	CHECK(!held.keyDown(VKey::W));
	CHECK_EQ(held.mergedHeld(), 0u);
	CHECK_EQ(held.padLX, 0.0f);
	CHECK_EQ(held.wheelSteps, 0);
}

void testHeldPressedReleasedPerSource()
{
	State st;
	st.setAction(Source::Keyboard, static_cast<int>(Action::Sprint), true);
	CHECK(st.anyHeld(static_cast<int>(Action::Sprint)));
	CHECK(st.anyPressed(static_cast<int>(Action::Sprint)));
	CHECK_EQ(st.mergedHeld(), actionBit(static_cast<int>(Action::Sprint)));

	// A repeated down (key repeat) must not re-trigger the edge.
	st.endFrameEdges();
	CHECK(!st.anyPressed(static_cast<int>(Action::Sprint)));
	st.setAction(Source::Keyboard, static_cast<int>(Action::Sprint), true);
	CHECK(!st.anyPressed(static_cast<int>(Action::Sprint)));
	CHECK(st.anyHeld(static_cast<int>(Action::Sprint)));

	// Releasing one source keeps the other source's hold (mixed keyboard + gamepad).
	st.setAction(Source::Gamepad, static_cast<int>(Action::Sprint), true);
	st.setAction(Source::Keyboard, static_cast<int>(Action::Sprint), false);
	CHECK(st.anyHeld(static_cast<int>(Action::Sprint)));
	CHECK_EQ(st.released[static_cast<int>(Source::Keyboard)],
			actionBit(static_cast<int>(Action::Sprint)));

	// Releasing the last source really releases the action.
	st.setAction(Source::Gamepad, static_cast<int>(Action::Sprint), false);
	CHECK(!st.anyHeld(static_cast<int>(Action::Sprint)));

	// Gamepad disconnect clears only gamepad state.
	st.setAction(Source::Gamepad, static_cast<int>(Action::Fire), true);
	st.setKey(VKey::W, true);
	st.clearSource(Source::Gamepad);
	CHECK(!st.anyHeld(static_cast<int>(Action::Fire)));
	CHECK(st.keyDown(VKey::W));
}

void testKeyboardContextMapping()
{
	State onFoot;
	onFoot.setKey(VKey::Space, true);
	onFoot.setKey(VKey::Shift, true);
	uint32_t mask = resolveKeyboardActions(onFoot, false);
	CHECK((mask & actionBit(static_cast<int>(Action::Sprint))) != 0u);
	CHECK((mask & actionBit(static_cast<int>(Action::Jump))) != 0u);
	CHECK((mask & actionBit(static_cast<int>(Action::Handbrake))) == 0u);

	// The same keys are handbrake inside a vehicle (PC GTA:SA parity).
	State inCar;
	inCar.setKey(VKey::Space, true);
	inCar.setKey(VKey::Shift, true);
	mask = resolveKeyboardActions(inCar, true);
	CHECK((mask & actionBit(static_cast<int>(Action::Handbrake))) != 0u);
	CHECK((mask & actionBit(static_cast<int>(Action::Sprint))) == 0u);
	CHECK((mask & actionBit(static_cast<int>(Action::Jump))) == 0u);

	// Alt walks on foot and fires in a vehicle; H honks in a vehicle and is ctrl-back on foot.
	State alt;
	alt.setKey(VKey::Alt, true);
	CHECK((resolveKeyboardActions(alt, false) & actionBit(static_cast<int>(Action::Walk))) != 0u);
	CHECK((resolveKeyboardActions(alt, true) & actionBit(static_cast<int>(Action::Fire))) != 0u);

	State h;
	h.setKey(VKey::H, true);
	CHECK((resolveKeyboardActions(h, false) & actionBit(static_cast<int>(Action::CtrlBack))) != 0u);
	CHECK((resolveKeyboardActions(h, true) & actionBit(static_cast<int>(Action::Crouch))) != 0u);

	// Diagonal movement keeps both axes (W+A / W+D / S+A / S+D).
	State diag;
	diag.setKey(VKey::W, true);
	diag.setKey(VKey::A, true);
	const bool up = diag.keyDown(VKey::W) || diag.keyDown(VKey::Up);
	const bool down = diag.keyDown(VKey::S) || diag.keyDown(VKey::Down);
	const bool left = diag.keyDown(VKey::A) || diag.keyDown(VKey::Left);
	const bool right = diag.keyDown(VKey::D) || diag.keyDown(VKey::Right);
	CHECK_EQ(mergeDigitalAxis(left, right), -128);
	CHECK_EQ(mergeDigitalAxis(up, down), -128);
	CHECK_EQ(mergeDigitalAxis(false, false), 0);
	CHECK_EQ(mergeDigitalAxis(true, true), 0);
	CHECK_EQ(mergeDigitalAxis(false, true), 128);
}

void testAndroidKeycodeMapping()
{
	VKey key{};
	CHECK(mapAndroidKeyToVirtual(51, key));  CHECK(key == VKey::W);
	CHECK(mapAndroidKeyToVirtual(47, key));  CHECK(key == VKey::S);
	CHECK(mapAndroidKeyToVirtual(29, key));  CHECK(key == VKey::A);
	CHECK(mapAndroidKeyToVirtual(32, key));  CHECK(key == VKey::D);
	CHECK(mapAndroidKeyToVirtual(62, key));  CHECK(key == VKey::Space);
	CHECK(mapAndroidKeyToVirtual(59, key));  CHECK(key == VKey::Shift);
	CHECK(mapAndroidKeyToVirtual(60, key));  CHECK(key == VKey::Shift);
	CHECK(mapAndroidKeyToVirtual(113, key)); CHECK(key == VKey::Ctrl);
	CHECK(mapAndroidKeyToVirtual(57, key));  CHECK(key == VKey::Alt);
	CHECK(mapAndroidKeyToVirtual(61, key));  CHECK(key == VKey::Tab);
	CHECK(mapAndroidKeyToVirtual(111, key)); CHECK(key == VKey::Esc);
	CHECK(mapAndroidKeyToVirtual(139, key)); CHECK(key == VKey::F9);
	CHECK(mapAndroidKeyToVirtual(142, key)); CHECK(key == VKey::F12);
	CHECK(mapAndroidKeyToVirtual(9, key));   CHECK(key == VKey::Two);
	// Android keycodes that only mean something for UI/text are not gameplay actions.
	CHECK(!mapAndroidKeyToVirtual(4, key));   // BACK
	CHECK(!mapAndroidKeyToVirtual(26, key));  // POWER
	CHECK(!mapAndroidKeyToVirtual(999, key));
}

void testGamepadMappingAndMath()
{
	Action action{};
	CHECK(mapGamepadButton(96, false, action));  CHECK(action == Action::Jump);    // A / Cross
	CHECK(mapGamepadButton(97, false, action));  CHECK(action == Action::Crouch);  // B / Circle
	CHECK(mapGamepadButton(99, false, action));  CHECK(action == Action::SecondaryAttack); // X / Square
	CHECK(mapGamepadButton(100, false, action)); CHECK(action == Action::Action);  // Y / Triangle
	CHECK(mapGamepadButton(102, false, action)); CHECK(action == Action::LookLeft);
	CHECK(mapGamepadButton(103, false, action)); CHECK(action == Action::LookRight);
	CHECK(mapGamepadButton(105, false, action)); CHECK(action == Action::Fire);
	CHECK(!mapGamepadButton(51, false, action)); // keyboard W is not a gamepad button

	// Radial dead zone: inside is exactly zero, outside is rescaled to keep full travel.
	CHECK_EQ(applyDeadzone(0.10f, 0.20f), 0.0f);
	CHECK_EQ(applyDeadzone(-0.10f, 0.20f), 0.0f);
	CHECK(nearly(applyDeadzone(1.0f, 0.20f), 1.0f));
	CHECK(nearly(applyDeadzone(0.60f, 0.20f), 0.5f));
	CHECK(applyDeadzone(0.90f, 0.20f) > 0.0f);
	// Out-of-range / NaN input stays finite.
	CHECK_EQ(applyDeadzone(std::nanf(""), 0.2f), 0.0f);
	CHECK(nearly(applyDeadzone(3.0f, 0.2f), 1.0f));

	// Curve keeps the sign and compresses small values.
	CHECK(applyStickCurve(0.5f, 2.0f) < 0.5f);
	CHECK(nearly(applyStickCurve(1.0f, 2.0f), 1.0f));
	CHECK(nearly(applyStickCurve(-1.0f, 2.0f), -1.0f));
	CHECK(applyStickCurve(-0.5f, 2.0f) < 0.0f);

	// Analogue to CPad scale, clamped at the pad range.
	CHECK_EQ(stickToPadScale(1.0f), static_cast<int16_t>(128));
	CHECK_EQ(stickToPadScale(-1.0f), static_cast<int16_t>(-128));
	CHECK_EQ(stickToPadScale(0.0f), static_cast<int16_t>(0));
	CHECK_EQ(stickToPadScale(5.0f), static_cast<int16_t>(128));

	// Triggers accept both 0..1 and -1..1 driver encodings.
	CHECK(nearly(triggerToUnit(0.0f), 0.0f));
	CHECK(nearly(triggerToUnit(1.0f), 1.0f));
	CHECK(nearly(triggerToUnit(-1.0f), 0.0f));
	CHECK(nearly(triggerToUnit(-0.5f), 0.25f));

	// Camera feed is frame-rate independent: equal time gives equal travel.
	const float at60 = padCameraDelta(1.0f, 1.0f / 60.0f, 1.0f, 0.15f);
	const float at120 = 2.0f * padCameraDelta(1.0f, 1.0f / 120.0f, 1.0f, 0.15f);
	CHECK(nearly(at60, at120));
	// Inside the dead zone the camera never drifts.
	CHECK_EQ(padCameraDelta(0.10f, 1.0f / 60.0f, 1.0f, 0.20f), 0.0f);
}

void testWheelAndEdges()
{
	State st;
	st.wheelSteps += 2;
	CHECK_EQ(st.drainWheel(), 2);
	CHECK_EQ(st.drainWheel(), 0);

	st.wheelSteps -= 1;
	CHECK_EQ(st.drainWheel(), -1);

	// endFrameEdges clears only edges, never holds.
	st.setAction(Source::Mouse, static_cast<int>(Action::Fire), true);
	st.endFrameEdges();
	CHECK(st.anyHeld(static_cast<int>(Action::Fire)));
	CHECK(!st.anyPressed(static_cast<int>(Action::Fire)));
}

} // namespace

int main()
{
	RUN(testStationaryMouseProducesNoMovement);
	RUN(testMouseDeltaDirectionAndScaling);
	RUN(testYInversion);
	RUN(testSensitivityLimits);
	RUN(testOverlayAndFocusCancelLook);
	RUN(testHeldPressedReleasedPerSource);
	RUN(testKeyboardContextMapping);
	RUN(testAndroidKeycodeMapping);
	RUN(testGamepadMappingAndMath);
	RUN(testWheelAndEdges);
	return check::finish();
}
