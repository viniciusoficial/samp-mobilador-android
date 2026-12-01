#pragma once

// Engine-facing façade for the unified PC input stack.
//
// Threading contract:
//   * Android UI thread (JNI):  onKeyboardKey / onGamepad* / onMouse* / clearAll
//   * GameMain thread:         initialize / consumeFrame / menu / config persistence
//   * Render thread:           renderMenu only reads a snapshot owned by GameMain
//
// Java never translates input into game actions: it captures Android events and
// forwards them, and this module resolves them once per logic frame so the same
// CPad / LocalPlayerKeys / TouchHudCore::FrameOutput path used by touch is driven.

#include "InputPcCore.h"

#include <cstdint>
#include <string>

class ImGuiRenderer;

namespace InputPc {

// Persisted user configuration (SAMP/input_pc.json). Values are clamped on load so an
// old/partial/hand-edited file can never push the engine into an invalid state.
struct Config {
	int version = 1;

	bool keyboardMouseEnabled = true;
	bool gamepadEnabled = true;

	bool mouseRelativeCapture = true;
	bool mouseInvertX = false;
	bool mouseInvertY = false;
	float mouseSensX = 1.0f;      // 0.05 .. 4.00
	float mouseSensY = 1.0f;      // 0.05 .. 4.00
	float mouseSensOnFoot = 1.0f; // 0.05 .. 3.00
	float mouseSensVehicle = 1.0f;
	float mouseSensAim = 1.0f;

	float padDeadzone = 0.18f;          // 0.00 .. 0.60
	float padCamSens = 1.0f;            // 0.05 .. 3.00
	float padMoveCurve = 1.35f;         // 1.00 .. 3.00
	float padTriggerThreshold = 0.35f;  // 0.05 .. 0.95
	bool padInvertX = false;
	bool padInvertY = false;

	int menuKey = 139; // KEYCODE_F9 (Android) toggles the desktop input menu
	bool showDiagnostics = false;
	bool logInput = false;

	// PC/hardware mode: while a physical mouse, keyboard or gamepad is being used the
	// touch HUD is not drawn, so the virtual buttons can never capture hardware input.
	bool hideTouchHudInPcMode = true;
};

enum class Context : uint8_t {
	OnFoot = 0,
	Swimming,
	Vehicle,
	Aircraft,
	Passenger,
	Overlay,
};

inline bool contextInVehicle(Context c)
{
	return c == Context::Vehicle || c == Context::Aircraft || c == Context::Passenger;
}

const char* contextName(Context c);

struct MenuInput {
	float cursorX = 0.0f;
	float cursorY = 0.0f;
	bool cursorValid = false;
	bool mouseMoved = false;
	bool clickPressed = false;
	bool clickHeld = false;
	bool navUp = false;
	bool navDown = false;
	bool navLeft = false;
	bool navRight = false;
	bool accept = false;
	bool back = false;
};

struct FrameSample {
	uint32_t heldMask = 0u;    // keyboard + mouse + gamepad actions held this frame
	uint32_t pressedMask = 0u; // edge actions for this frame only

	bool hasMove = false;
	int16_t moveLR = 0;
	int16_t moveUD = 0;
	bool hasPadStick = false;
	int16_t padLR = 0;
	int16_t padUD = 0;
	int16_t dpadUD = 0; // arrow keys / gamepad hat only (vehicle pitch & lean)

	// Relative camera delta in screen pixels, already scaled by sensitivity and
	// inversion. TouchHud feeds it through the exact touch camera path.
	float lookDX = 0.0f;
	float lookDY = 0.0f;

	int wheelNotches = 0;
	bool weaponPrevJustPressed = false;
	bool weaponNextJustPressed = false;
	bool jumpJustPressed = false;
	bool crouchJustPressed = false;
	bool crouchHeld = false;
	bool aimHeld = false;
	bool fireHeld = false;

	bool padConnected = false;
	const char* padName = "";

	bool menuOpen = false;
	bool menuToggleJustPressed = false;
	MenuInput menu{};
};

// Lifecycle / persistence
void initialize();
Config& config();
bool saveConfig();
bool loadConfig();
void resetConfigToDefaults();

// Java -> native event forwarding (safe from the Android UI thread)
void onKeyboardKey(int androidKeyCode, bool isDown);

// Hardware detection hooks (called from the event forwarders).
bool mouseDetected();
bool keyboardDetected();
void onGamepadKey(int androidKeyCode, bool isDown);
void onGamepadAxis(int androidAxis, float value);
void onGamepadConnection(int deviceId, bool connected, const char* name);
void onMouseMove(float dx, float dy, float absX, float absY);
void onMouseButton(int androidButton, bool isDown);
void onMouseScroll(float vertical, float horizontal);
void setOverlayFocus(bool overlayOwnsInput);
void clearAll(const char* reason);

// GameMain: consume the accumulated state exactly once per logic frame.
FrameSample consumeFrame(float dtSeconds, Context ctx, bool overlayOwnsInput);

// Pointer capture policy for the platform layer (cursor hidden only while gameplay
// owns the mouse; released for menus/overlays so the system cursor comes back).
bool wantsMouseCapture();

// Hardware (PC) input mode: true once a physical mouse/keyboard was seen or a gamepad
// is connected while keyboard/mouse support is enabled.
bool isPcModeActive();
// True when the touch HUD must stay hidden (PC mode + the user's option).
bool isTouchHudSuppressed();
bool isMenuOpen();
void toggleMenu();
void closeMenu();
// Latest per-frame menu navigation snapshot (render thread reads a copy).
MenuInput menuInputSnapshot();

// Diagnostics snapshot for the menu "input test" page.
struct Diagnostics {
	bool keyboardMouseEnabled = true;
	bool gamepadEnabled = true;
	unsigned long long keyboardEvents = 0;
	unsigned long long mouseEvents = 0;
	unsigned long long gamepadEvents = 0;
	float lastMouseX = 0.0f;
	float lastMouseY = 0.0f;
	float stickLX = 0.0f;
	float stickLY = 0.0f;
	float stickRX = 0.0f;
	float stickRY = 0.0f;
	float triggerL = 0.0f;
	float triggerR = 0.0f;
	bool padConnected = false;
	char padName[64] = {};
	int padDeviceId = -1;
	uint64_t heldMask = 0u;
	char lastKeyLabel[32] = {};
};
Diagnostics diagnostics();

// Menu rendering (UI/DesktopInputMenu.cpp, GameMain / ImGui pass)
void renderMenu(ImGuiRenderer* renderer, float screenW, float screenH);

} // namespace InputPc
