#pragma once

// Engine-independent core for the unified PC input stack (keyboard, mouse, gamepad).
//
// Everything in this header is pure C++ (no GTA/Android/JNI dependency) so it can be
// compiled and unit-tested on the host (tests/native/core/test_input_pc_core.cpp) and
// reused by the engine-facing wrapper in InputPc.cpp.
//
// Design contract:
//   * Java only captures/arbitrates Android events and forwards them here.
//   * This state is the single source of truth for held/pressed/released per source.
//   * The engine only reads it once per logic frame (never from the render thread).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace input_pc {

// ---------------------------------------------------------------------------
// Sources & actions
// ---------------------------------------------------------------------------

inline constexpr int kSourceCount = 3;
inline constexpr int kActionCount = 18;

enum class Source : uint8_t {
	Keyboard = 0,
	Mouse = 1,
	Gamepad = 2,
};

inline constexpr int sourceIndex(Source s)
{
	return static_cast<int>(s);
}

// Mirrors Game/Pad.h ePadKeys (and TouchHud SampKey) 1:1 so the engine can consume
// the same bit positions without any translation table.
enum class Action : uint8_t {
	Action          = 0,
	Crouch          = 1,
	Fire            = 2,
	Sprint          = 3,
	SecondaryAttack = 4,
	Jump            = 5,
	LookRight       = 6,
	Handbrake       = 7,
	LookLeft        = 8,
	Submission      = 9,
	Walk            = 10,
	AnalogUp        = 11,
	AnalogDown      = 12,
	AnalogLeft      = 13,
	AnalogRight     = 14,
	Yes             = 15,
	No              = 16,
	CtrlBack        = 17,
};

inline constexpr uint32_t actionBit(int action)
{
	if (action < 0 || action >= kActionCount) return 0u;
	return 1u << static_cast<uint32_t>(action);
}

inline constexpr uint32_t kActionMaskAll = (1u << kActionCount) - 1u;

// Virtual keyboard keys: the map from Android keycodes happens once, at capture time,
// so the per-frame resolver never has to know platform keycodes.
enum class VKey : uint8_t {
	W = 0, S, A, D,
	Up, Down, Left, Right,
	Shift, Ctrl, Alt, Space, Enter, Esc, Tab,
	C, H, Q, E, F, G, Y, N, Two,
	F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,
	Backspace, Insert, Delete, Home, End, PageUp, PageDown,
	Count,
};

inline constexpr int kVKeyCount = static_cast<int>(VKey::Count);

inline constexpr uint64_t vkeyBit(VKey k)
{
	const int idx = static_cast<int>(k);
	return (idx >= 0 && idx < 64) ? (1ull << idx) : 0ull;
}

// ---------------------------------------------------------------------------
// Android keycode mapping
// ---------------------------------------------------------------------------

// Maps a physical/semantic Android keycode to the virtual key used by the resolver.
// Returns false for keycodes that only carry UI meaning (handled in Java/native UI).
inline bool mapAndroidKeyToVirtual(int keyCode, VKey& out)
{
	switch (keyCode) {
		case 51:  out = VKey::W; return true;   // KEYCODE_W
		case 47:  out = VKey::S; return true;   // KEYCODE_S
		case 29:  out = VKey::A; return true;   // KEYCODE_A
		case 32:  out = VKey::D; return true;   // KEYCODE_D
		case 19:  out = VKey::Up; return true;
		case 20:  out = VKey::Down; return true;
		case 21:  out = VKey::Left; return true;
		case 22:  out = VKey::Right; return true;
		case 59: case 60: out = VKey::Shift; return true;
		case 113: case 114: out = VKey::Ctrl; return true;
		case 57: case 58: out = VKey::Alt; return true;
		case 62:  out = VKey::Space; return true;
		case 66:  out = VKey::Enter; return true;
		case 111: out = VKey::Esc; return true;
		case 61:  out = VKey::Tab; return true;
		case 31:  out = VKey::C; return true;
		case 36:  out = VKey::H; return true;
		case 45:  out = VKey::Q; return true;
		case 33:  out = VKey::E; return true;
		case 34:  out = VKey::F; return true;
		case 35:  out = VKey::G; return true;
		case 53:  out = VKey::Y; return true;
		case 42:  out = VKey::N; return true;
		case 9:   out = VKey::Two; return true; // KEYCODE_2
		case 131: out = VKey::F1; return true;
		case 132: out = VKey::F2; return true;
		case 133: out = VKey::F3; return true;
		case 134: out = VKey::F4; return true;
		case 135: out = VKey::F5; return true;
		case 136: out = VKey::F6; return true;
		case 137: out = VKey::F7; return true;
		case 138: out = VKey::F8; return true;
		case 139: out = VKey::F9; return true;
		case 140: out = VKey::F10; return true;
		case 141: out = VKey::F11; return true;
		case 142: out = VKey::F12; return true;
		case 67:  out = VKey::Backspace; return true;
		case 124: out = VKey::Insert; return true;
		case 112: out = VKey::Delete; return true;
		case 122: out = VKey::Home; return true;
		case 123: out = VKey::End; return true;
		case 92:  out = VKey::PageUp; return true;
		case 93:  out = VKey::PageDown; return true;
		default: return false;
	}
}

// Gamepad digital buttons (Android keycodes) mapped to SA-MP/GTA actions.
// Context aware: in a vehicle the same physical button reuses the vehicle meaning
// already implemented by Pad.cpp (jump -> brake, crouch -> horn, etc.).
inline bool mapGamepadButton(int keyCode, bool inVehicle, Action& out)
{
	switch (keyCode) {
		case 96:  // KEYCODE_BUTTON_A (Cross)
			out = inVehicle ? Action::Jump : Action::Jump;
			return true;
		case 97:  // KEYCODE_BUTTON_B (Circle)
			out = Action::Crouch;
			return true;
		case 99:  // KEYCODE_BUTTON_X (Square)
			out = Action::SecondaryAttack;
			return true;
		case 100: // KEYCODE_BUTTON_Y (Triangle)
			out = Action::Action;
			return true;
		case 102: // KEYCODE_BUTTON_L1
			out = Action::LookLeft;
			return true;
		case 103: // KEYCODE_BUTTON_R1
			out = Action::LookRight;
			return true;
		case 104: // KEYCODE_BUTTON_L2
			out = Action::Handbrake;
			return true;
		case 105: // KEYCODE_BUTTON_R2
			out = Action::Fire;
			return true;
		case 106: // KEYCODE_BUTTON_THUMBL
			out = Action::Walk;
			return true;
		case 107: // KEYCODE_BUTTON_THUMBR
			out = Action::Submission;
			return true;
		case 108: // KEYCODE_BUTTON_START
			out = Action::Action;
			return true;
		case 109: // KEYCODE_BUTTON_SELECT
			out = Action::SecondaryAttack;
			return true;
		default:
			return false;
	}
}

// ---------------------------------------------------------------------------
// Mouse / gamepad math
// ---------------------------------------------------------------------------

struct LookTuning {
	float sensX = 1.0f;
	float sensY = 1.0f;
	float contextSens = 1.0f;
	bool invertX = false;
	bool invertY = false;
	float maxUnitsPerFrame = 420.0f;
};

inline float clampRange(float v, float lo, float hi)
{
	if (!std::isfinite(v)) return lo;
	return v < lo ? lo : (v > hi ? hi : v);
}

// Converts a relative mouse displacement (device pixels) into look units.
// A stationary mouse (delta 0) always yields exactly 0.
inline float scaleLookPixels(float pixels, float sens, float contextSens, bool invert)
{
	const float s = clampRange(sens, 0.0f, 8.0f) * clampRange(contextSens, 0.0f, 4.0f);
	const float v = pixels * s;
	return invert ? -v : v;
}

inline float clampLookUnits(float units, float maxAbs)
{
	if (!(maxAbs > 0.0f)) return 0.0f;
	return clampRange(units, -maxAbs, maxAbs);
}

// Radial dead zone with rescaling so the full analogue range stays usable
// (0 inside the zone, 0..1 above it) instead of clipping the outer travel.
inline float applyDeadzone(float v, float dz)
{
	if (!std::isfinite(v)) return 0.0f;
	v = clampRange(v, -1.0f, 1.0f);
	const float d = clampRange(dz, 0.0f, 0.95f);
	const float a = std::fabs(v);
	if (a <= d || d >= 0.95f) return 0.0f;
	const float n = (a - d) / (1.0f - d);
	return v < 0.0f ? -n : n;
}

inline float applyStickCurve(float v, float exponent)
{
	const float e = clampRange(exponent, 0.25f, 4.0f);
	const float a = std::fabs(v);
	if (a <= 0.0f) return 0.0f;
	const float n = std::pow(a, e);
	return v < 0.0f ? -n : n;
}

inline int16_t stickToPadScale(float v)
{
	const float s = clampRange(v, -1.0f, 1.0f) * 128.0f;
	const long rounded = std::lround(s);
	return static_cast<int16_t>(std::max(-128L, std::min(128L, rounded)));
}

// Analogue triggers are reported either as 0..1 or as -1..1 depending on the driver,
// so both encodings collapse to a 0..1 unit value.
inline float triggerToUnit(float raw)
{
	if (!std::isfinite(raw)) return 0.0f;
	if (raw < 0.0f) return clampRange((raw + 1.0f) * 0.5f, 0.0f, 1.0f);
	return clampRange(raw, 0.0f, 1.0f);
}

// Right-stick camera feed: frame-rate independent because it is integrated with dt.
inline float padCameraDelta(float axis, float dtSeconds, float sens, float deadzone,
		float maxRatePixelsPerSecond = 1500.0f)
{
	const float a = applyDeadzone(axis, deadzone);
	if (a == 0.0f) return 0.0f;
	const float dt = clampRange(dtSeconds, 0.0f, 0.1f);
	return a * clampRange(sens, 0.0f, 4.0f) * maxRatePixelsPerSecond * dt;
}

// Digital directional resolution: A+W / A+S / D+W / D+S combinations must stay valid.
inline int16_t mergeDigitalAxis(bool neg, bool pos)
{
	if (neg == pos) return 0;
	return neg ? -128 : 128;
}

// ---------------------------------------------------------------------------
// Unified state
// ---------------------------------------------------------------------------

struct State {
	uint32_t held[kSourceCount] = {};
	uint32_t pressed[kSourceCount] = {};
	uint32_t released[kSourceCount] = {};

	// Keyboard virtual keys (held + edge).
	uint64_t vkeys = 0;
	uint32_t vkeysPressed = 0;

	// Analog gamepad axes (unit range).
	float padLX = 0.0f;
	float padLY = 0.0f;
	float padRX = 0.0f;
	float padRY = 0.0f;
	float padLT = 0.0f;
	float padRT = 0.0f;
	float padHatX = 0.0f;
	float padHatY = 0.0f;
	bool padConnected = false;
	int padDeviceId = -1;
	char padName[64] = {};

	// Relative mouse movement accumulated since the last frame drain.
	float mouseAccX = 0.0f;
	float mouseAccY = 0.0f;
	float cursorX = 0.0f;
	float cursorY = 0.0f;
	bool cursorValid = false;
	int wheelSteps = 0;

	void clear()
	{
		std::memset(held, 0, sizeof(held));
		std::memset(pressed, 0, sizeof(pressed));
		std::memset(released, 0, sizeof(released));
		vkeys = 0;
		vkeysPressed = 0;
		padLX = padLY = padRX = padRY = 0.0f;
		padLT = padRT = 0.0f;
		padHatX = padHatY = 0.0f;
		mouseAccX = mouseAccY = 0.0f;
		wheelSteps = 0;
	}

	void clearSource(Source s)
	{
		const int i = sourceIndex(s);
		if (i < 0 || i >= kSourceCount) return;
		held[i] = 0;
		pressed[i] = 0;
		released[i] = 0;
		if (s == Source::Keyboard) {
			vkeys = 0;
			vkeysPressed = 0;
		}
		if (s == Source::Mouse) {
			mouseAccX = mouseAccY = 0.0f;
			wheelSteps = 0;
		}
		if (s == Source::Gamepad) {
			padLX = padLY = padRX = padRY = 0.0f;
			padLT = padRT = 0.0f;
			padHatX = padHatY = 0.0f;
		}
	}

	void setAction(Source s, int action, bool down)
	{
		const int i = sourceIndex(s);
		const uint32_t bit = actionBit(action);
		if (i < 0 || i >= kSourceCount || bit == 0u) return;
		if (down) {
			if ((held[i] & bit) == 0u) {
				pressed[i] |= bit;
			}
			held[i] |= bit;
			released[i] &= ~bit;
		}
		else {
			if ((held[i] & bit) != 0u) {
				released[i] |= bit;
			}
			held[i] &= ~bit;
			pressed[i] &= ~bit;
		}
	}

	void setKey(VKey key, bool down)
	{
		const uint64_t bit = vkeyBit(key);
		if (bit == 0ull) return;
		if (down) {
			if ((vkeys & bit) == 0ull) {
				vkeysPressed |= static_cast<uint32_t>(bit & 0xFFFFFFFFull);
			}
			vkeys |= bit;
		}
		else {
			vkeys &= ~bit;
		}
	}

	[[nodiscard]] bool keyDown(VKey key) const
	{
		return (vkeys & vkeyBit(key)) != 0ull;
	}

	[[nodiscard]] bool anyHeld(int action) const
	{
		const uint32_t bit = actionBit(action);
		if (bit == 0u) return false;
		return (held[0] & bit) != 0u || (held[1] & bit) != 0u || (held[2] & bit) != 0u;
	}

	[[nodiscard]] bool anyPressed(int action) const
	{
		const uint32_t bit = actionBit(action);
		if (bit == 0u) return false;
		return (pressed[0] & bit) != 0u || (pressed[1] & bit) != 0u || (pressed[2] & bit) != 0u;
	}

	[[nodiscard]] uint32_t mergedHeld() const
	{
		return held[0] | held[1] | held[2];
	}

	[[nodiscard]] uint32_t mergedPressed() const
	{
		return pressed[0] | pressed[1] | pressed[2];
	}

	// Drains relative mouse movement exactly once per frame.
	void drainMouse(float& outX, float& outY)
	{
		outX = mouseAccX;
		outY = mouseAccY;
		mouseAccX = 0.0f;
		mouseAccY = 0.0f;
	}

	int drainWheel()
	{
		const int steps = wheelSteps;
		wheelSteps = 0;
		return steps;
	}

	void endFrameEdges()
	{
		std::memset(pressed, 0, sizeof(pressed));
		std::memset(released, 0, sizeof(released));
		vkeysPressed = 0;
	}
};

// Resolves the context-dependent keyboard layout into SA-MP actions. Kept here (and
// not in the Android layer) so on-foot / vehicle parity is unit-testable.
inline uint32_t resolveKeyboardActions(const State& st, bool inVehicle)
{
	uint32_t mask = 0u;
	auto add = [&mask](Action a) { mask |= actionBit(static_cast<int>(a)); };

	if (st.keyDown(VKey::Space)) add(inVehicle ? Action::Handbrake : Action::Sprint);
	if (st.keyDown(VKey::Shift)) add(inVehicle ? Action::Handbrake : Action::Jump);
	if (st.keyDown(VKey::Ctrl)) add(Action::Fire);
	if (st.keyDown(VKey::Alt)) add(inVehicle ? Action::Fire : Action::Walk);
	if (st.keyDown(VKey::C)) add(Action::Crouch);
	if (st.keyDown(VKey::H)) add(inVehicle ? Action::Crouch : Action::CtrlBack);
	if (st.keyDown(VKey::Q)) add(Action::LookLeft);
	if (st.keyDown(VKey::E)) add(Action::LookRight);
	if (st.keyDown(VKey::F) || st.keyDown(VKey::Enter)) add(Action::SecondaryAttack);
	if (st.keyDown(VKey::Y)) add(Action::Yes);
	if (st.keyDown(VKey::N)) add(Action::No);
	if (st.keyDown(VKey::Two)) add(Action::Submission);
	if (st.keyDown(VKey::Tab)) add(Action::Action);
	return mask;
}

} // namespace input_pc
