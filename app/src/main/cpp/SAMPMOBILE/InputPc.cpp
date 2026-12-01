#include "InputPc.h"

#include "Client.h"
#include "Settings.h"

#include <rapidjson/document.h>
#include <rapidjson/filereadstream.h>
#include <rapidjson/prettywriter.h>
#include <rapidjson/stringbuffer.h>
#include <spdlog/spdlog.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>

namespace InputPc {

namespace {

std::mutex g_mutex;
input_pc::State g_state{};
Config g_cfg{};

bool g_initialized = false;
bool g_overlayFocus = false;
bool g_menuOpen = false;
// Hardware detection: latched by the first real event of each class, so PC mode does
// not flap when a device goes idle.
bool g_mouseDetected = false;
bool g_keyboardDetected = false;
bool g_menuToggleEdge = false;
bool g_configDirty = false;

// Raw button state is kept separately from the SA-MP action mapping so aim/ADS
// detection and the desktop menu cursor never have to reverse the mapping.
bool g_mouseLeftDown = false;
bool g_mouseRightDown = false;
bool g_padFirePrev = false;

uint32_t g_prevKeyboardMask = 0u;

MenuInput g_menuInput{};

Diagnostics g_diag{};

std::string configPath()
{
	const char* gameDir = Client::gameDir();
	if (!gameDir || !gameDir[0]) return {};
	std::string base(gameDir);
	if (base.back() != '/') base.push_back('/');
	return base + "SAMP/input_pc.json";
}

float clampF(float v, float lo, float hi)
{
	return input_pc::clampRange(v, lo, hi);
}

void sanitizeConfig(Config& c)
{
	c.version = 1;
	c.mouseSensX = clampF(c.mouseSensX, 0.05f, 4.0f);
	c.mouseSensY = clampF(c.mouseSensY, 0.05f, 4.0f);
	c.mouseSensOnFoot = clampF(c.mouseSensOnFoot, 0.05f, 3.0f);
	c.mouseSensVehicle = clampF(c.mouseSensVehicle, 0.05f, 3.0f);
	c.mouseSensAim = clampF(c.mouseSensAim, 0.05f, 3.0f);
	c.padDeadzone = clampF(c.padDeadzone, 0.0f, 0.60f);
	c.padCamSens = clampF(c.padCamSens, 0.05f, 3.0f);
	c.padMoveCurve = clampF(c.padMoveCurve, 1.0f, 3.0f);
	c.padTriggerThreshold = clampF(c.padTriggerThreshold, 0.05f, 0.95f);
	// Menu key must stay a real, mappable keycode (F1..F12 range by default policy).
	if (c.menuKey < 1 || c.menuKey > 288) c.menuKey = 139;
}

// Seeds a fresh configuration from the launcher settings.json values that already
// exist for touch/keyboard so the PC stack starts in the same sensitivity universe.
void seedConfigFromSettings(Config& c)
{
	c.keyboardMouseEnabled = Settings::kmEnabled();
	c.gamepadEnabled = true;
	c.mouseInvertY = Settings::invertLook();
	c.padInvertX = Settings::joypadInvertX();
	c.padInvertY = Settings::joypadInvertY();
	c.mouseSensOnFoot = clampF(static_cast<float>(Settings::camSensFoot()) / 100.0f, 0.05f, 3.0f);
	c.mouseSensVehicle = clampF(static_cast<float>(Settings::camSensVeh()) / 100.0f, 0.05f, 3.0f);
	c.mouseSensAim = clampF(static_cast<float>(Settings::camSensAim()) / 100.0f, 0.05f, 3.0f);
}

bool readBoolMember(const rapidjson::Value& v, const char* key, bool def)
{
	if (!v.IsObject() || !v.HasMember(key)) return def;
	const auto& m = v[key];
	if (m.IsBool()) return m.GetBool();
	if (m.IsInt()) return m.GetInt() != 0;
	return def;
}

float readFloatMember(const rapidjson::Value& v, const char* key, float def)
{
	if (!v.IsObject() || !v.HasMember(key)) return def;
	const auto& m = v[key];
	if (m.IsNumber()) return static_cast<float>(m.GetDouble());
	if (m.IsString()) {
		char* end = nullptr;
		const float parsed = std::strtof(m.GetString(), &end);
		if (end && end != m.GetString()) return parsed;
	}
	return def;
}

int readIntMember(const rapidjson::Value& v, const char* key, int def)
{
	if (!v.IsObject() || !v.HasMember(key)) return def;
	const auto& m = v[key];
	if (m.IsInt()) return m.GetInt();
	if (m.IsNumber()) return static_cast<int>(m.GetDouble());
	return def;
}

void ensureInitialized()
{
	if (g_initialized) return;
	// Do not latch the defaults before the game directory exists: an early call would
	// otherwise skip SAMP/input_pc.json for the whole session.
	const char* gameDir = Client::gameDir();
	if (!gameDir || !gameDir[0]) return;
	g_initialized = true;
	seedConfigFromSettings(g_cfg);
	sanitizeConfig(g_cfg);
	loadConfig();
}

std::string mouseLabel(int androidButton)
{
	switch (androidButton) {
		case 1: return "Botao esquerdo";
		case 2: return "Botao direito";
		case 4: return "Botao do meio";
		default: return "Botao do mouse";
	}
}

} // namespace

const char* contextName(Context c)
{
	switch (c) {
		case Context::OnFoot: return "A pe";
		case Context::Swimming: return "Nadando";
		case Context::Vehicle: return "Veiculo";
		case Context::Aircraft: return "Aeronave";
		case Context::Passenger: return "Passageiro";
		case Context::Overlay: return "Overlay";
		default: return "Desconhecido";
	}
}

void initialize()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();
}

Config& config()
{
	// Callers hold no lock: the reference is stable for the process lifetime and the
	// menu mutates it on the GameMain thread (same thread that consumes the frame).
	ensureInitialized();
	return g_cfg;
}

bool loadConfig()
{
	const std::string path = configPath();
	if (path.empty()) {
		spdlog::warn("InputPc: game directory unavailable, keeping defaults");
		return false;
	}

	FILE* fp = std::fopen(path.c_str(), "rb");
	if (!fp) {
		spdlog::info("InputPc: {} not found, using defaults", path);
		return false;
	}

	char buffer[4096];
	rapidjson::FileReadStream stream(fp, buffer, sizeof(buffer));
	rapidjson::Document doc;
	doc.ParseStream<0, rapidjson::UTF8<>, rapidjson::FileReadStream>(stream);
	std::fclose(fp);

	if (doc.HasParseError() || !doc.IsObject()) {
		spdlog::warn("InputPc: malformed {} (parseError={}), keeping defaults",
				path, static_cast<int>(doc.GetParseError()));
		return false;
	}

	Config c = g_cfg;
	c.version = readIntMember(doc, "version", c.version);
	c.keyboardMouseEnabled = readBoolMember(doc, "keyboard_mouse_enabled", c.keyboardMouseEnabled);
	c.gamepadEnabled = readBoolMember(doc, "gamepad_enabled", c.gamepadEnabled);
	c.mouseRelativeCapture = readBoolMember(doc, "mouse_relative_capture", c.mouseRelativeCapture);
	c.mouseInvertX = readBoolMember(doc, "mouse_invert_x", c.mouseInvertX);
	c.mouseInvertY = readBoolMember(doc, "mouse_invert_y", c.mouseInvertY);
	c.mouseSensX = readFloatMember(doc, "mouse_sens_x", c.mouseSensX);
	c.mouseSensY = readFloatMember(doc, "mouse_sens_y", c.mouseSensY);
	c.mouseSensOnFoot = readFloatMember(doc, "mouse_sens_onfoot", c.mouseSensOnFoot);
	c.mouseSensVehicle = readFloatMember(doc, "mouse_sens_vehicle", c.mouseSensVehicle);
	c.mouseSensAim = readFloatMember(doc, "mouse_sens_aim", c.mouseSensAim);
	c.padDeadzone = readFloatMember(doc, "pad_deadzone", c.padDeadzone);
	c.padCamSens = readFloatMember(doc, "pad_cam_sens", c.padCamSens);
	c.padMoveCurve = readFloatMember(doc, "pad_move_curve", c.padMoveCurve);
	c.padTriggerThreshold = readFloatMember(doc, "pad_trigger_threshold", c.padTriggerThreshold);
	c.padInvertX = readBoolMember(doc, "pad_invert_x", c.padInvertX);
	c.padInvertY = readBoolMember(doc, "pad_invert_y", c.padInvertY);
	c.menuKey = readIntMember(doc, "menu_key", c.menuKey);
	c.showDiagnostics = readBoolMember(doc, "show_diagnostics", c.showDiagnostics);
	c.logInput = readBoolMember(doc, "log_input", c.logInput);
	c.hideTouchHudInPcMode = readBoolMember(doc, "hide_touch_hud_pc", c.hideTouchHudInPcMode);
	sanitizeConfig(c);
	g_cfg = c;
	spdlog::info("InputPc: loaded {} (v{})", path, g_cfg.version);
	return true;
}

bool saveConfig()
{
	const std::string path = configPath();
	if (path.empty()) return false;

	sanitizeConfig(g_cfg);

	rapidjson::StringBuffer sb;
	rapidjson::PrettyWriter<rapidjson::StringBuffer> w(sb);
	w.StartObject();
	w.Key("version"); w.Int(1);
	w.Key("keyboard_mouse_enabled"); w.Bool(g_cfg.keyboardMouseEnabled);
	w.Key("gamepad_enabled"); w.Bool(g_cfg.gamepadEnabled);
	w.Key("mouse_relative_capture"); w.Bool(g_cfg.mouseRelativeCapture);
	w.Key("mouse_invert_x"); w.Bool(g_cfg.mouseInvertX);
	w.Key("mouse_invert_y"); w.Bool(g_cfg.mouseInvertY);
	w.Key("mouse_sens_x"); w.Double(g_cfg.mouseSensX);
	w.Key("mouse_sens_y"); w.Double(g_cfg.mouseSensY);
	w.Key("mouse_sens_onfoot"); w.Double(g_cfg.mouseSensOnFoot);
	w.Key("mouse_sens_vehicle"); w.Double(g_cfg.mouseSensVehicle);
	w.Key("mouse_sens_aim"); w.Double(g_cfg.mouseSensAim);
	w.Key("pad_deadzone"); w.Double(g_cfg.padDeadzone);
	w.Key("pad_cam_sens"); w.Double(g_cfg.padCamSens);
	w.Key("pad_move_curve"); w.Double(g_cfg.padMoveCurve);
	w.Key("pad_trigger_threshold"); w.Double(g_cfg.padTriggerThreshold);
	w.Key("pad_invert_x"); w.Bool(g_cfg.padInvertX);
	w.Key("pad_invert_y"); w.Bool(g_cfg.padInvertY);
	w.Key("menu_key"); w.Int(g_cfg.menuKey);
	w.Key("show_diagnostics"); w.Bool(g_cfg.showDiagnostics);
	w.Key("log_input"); w.Bool(g_cfg.logInput);
	w.Key("hide_touch_hud_pc"); w.Bool(g_cfg.hideTouchHudInPcMode);
	w.EndObject();

	const std::string tmp = path + ".tmp";
	FILE* fp = std::fopen(tmp.c_str(), "wb");
	if (!fp) {
		spdlog::warn("InputPc: cannot write {}", tmp);
		return false;
	}
	const size_t written = std::fwrite(sb.GetString(), 1, sb.GetSize(), fp);
	const bool ok = (written == sb.GetSize()) && (std::fflush(fp) == 0);
	std::fclose(fp);
	if (!ok || std::rename(tmp.c_str(), path.c_str()) != 0) {
		std::remove(tmp.c_str());
		return false;
	}
	g_configDirty = false;
	spdlog::info("InputPc: saved {}", path);
	return true;
}

void resetConfigToDefaults()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	g_cfg = Config{};
	seedConfigFromSettings(g_cfg);
	sanitizeConfig(g_cfg);
	g_configDirty = true;
}

// ---------------------------------------------------------------------------
// Event forwarding (Android UI thread)
// ---------------------------------------------------------------------------

void onKeyboardKey(int androidKeyCode, bool isDown)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();
	g_keyboardDetected = true;

	if (androidKeyCode == g_cfg.menuKey) {
		if (isDown) {
			g_menuOpen = !g_menuOpen;
			g_menuToggleEdge = true;
			// Opening or closing the menu must never leave a game action held.
			g_state.clear();
			g_prevKeyboardMask = 0u;
			if (!g_menuOpen && g_configDirty) {
				saveConfig();
			}
		}
		return;
	}

	++g_diag.keyboardEvents;

	input_pc::VKey vk{};
	if (!input_pc::mapAndroidKeyToVirtual(androidKeyCode, vk)) {
		if (g_cfg.logInput) {
			spdlog::info("InputPc: keyboard keycode {} ({})", androidKeyCode, isDown ? "down" : "up");
		}
		return;
	}
	g_state.setKey(vk, isDown);
	if (isDown && g_cfg.logInput) {
		spdlog::info("InputPc: keyboard vkey {} down", static_cast<int>(vk));
	}
}

void onGamepadKey(int androidKeyCode, bool isDown)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();
	if (!g_cfg.gamepadEnabled) return;

	++g_diag.gamepadEvents;

	// D-pad and stick-click keys share the keyboard virtual map so the resolver can
	// treat them as directions; face/shoulder buttons use the gamepad action map.
	input_pc::VKey vk{};
	if (input_pc::mapAndroidKeyToVirtual(androidKeyCode, vk)) {
		g_state.setKey(vk, isDown);
		return;
	}
	input_pc::Action action{};
	if (input_pc::mapGamepadButton(androidKeyCode, false, action)) {
		if (isDown) {
			std::snprintf(g_diag.lastKeyLabel, sizeof(g_diag.lastKeyLabel), "Pad %d", androidKeyCode);
		}
		g_state.setAction(input_pc::Source::Gamepad, static_cast<int>(action), isDown);
	}
}

void onGamepadAxis(int androidAxis, float value)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();
	if (!g_cfg.gamepadEnabled) return;

	++g_diag.gamepadEvents;

	// Android MotionEvent axes: 0=X, 1=Y, 11=RZ, 14=Z, 15=HAT_X, 16=HAT_Y,
	// 17=LTRIGGER, 18=RTRIGGER, 22=RX, 23=RY.
	switch (androidAxis) {
		case 0: g_state.padLX = value; break;
		case 1: g_state.padLY = value; break;
		case 11: g_state.padRX = value; break;   // AXIS_RZ (right stick X on most pads)
		case 14: g_state.padRY = value; break;   // AXIS_Z  (right stick Y on most pads)
		case 22: g_state.padRX = value; break;   // AXIS_RX
		case 23: g_state.padRY = value; break;   // AXIS_RY
		case 15: g_state.padHatX = value; break;
		case 16: g_state.padHatY = value; break;
		case 17: g_state.padLT = input_pc::triggerToUnit(value); break;
		case 18: g_state.padRT = input_pc::triggerToUnit(value); break;
		default: break;
	}

	g_diag.stickLX = g_state.padLX;
	g_diag.stickLY = g_state.padLY;
	g_diag.stickRX = g_state.padRX;
	g_diag.stickRY = g_state.padRY;
	g_diag.triggerL = g_state.padLT;
	g_diag.triggerR = g_state.padRT;
}

void onGamepadConnection(int deviceId, bool connected, const char* name)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();

	g_state.padConnected = connected;
	g_state.padDeviceId = connected ? deviceId : -1;
	std::memset(g_state.padName, 0, sizeof(g_state.padName));
	if (connected && name) {
		std::snprintf(g_state.padName, sizeof(g_state.padName), "%s", name);
	}

	g_diag.padConnected = g_state.padConnected;
	g_diag.padDeviceId = g_state.padDeviceId;
	std::memset(g_diag.padName, 0, sizeof(g_diag.padName));
	std::memcpy(g_diag.padName, g_state.padName, sizeof(g_diag.padName));

	if (!connected) {
		// A disconnect must never leave a stick or trigger pressed.
		g_state.clearSource(input_pc::Source::Gamepad);
		g_state.padLX = g_state.padLY = g_state.padRX = g_state.padRY = 0.0f;
		g_state.padLT = g_state.padRT = 0.0f;
		g_state.padHatX = g_state.padHatY = 0.0f;
		g_diag.stickLX = g_diag.stickLY = g_diag.stickRX = g_diag.stickRY = 0.0f;
		g_diag.triggerL = g_diag.triggerR = 0.0f;
	}
	spdlog::info("InputPc: gamepad {} id={} name={}", connected ? "connected" : "disconnected",
			deviceId, name ? name : "");
}

void onMouseMove(float dx, float dy, float absX, float absY)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();
	g_mouseDetected = true;
	if (!g_cfg.keyboardMouseEnabled) return;

	++g_diag.mouseEvents;
	g_diag.lastMouseX = dx;
	g_diag.lastMouseY = dy;

	if (absX >= 0.0f && absY >= 0.0f) {
		g_state.cursorX = absX;
		g_state.cursorY = absY;
		g_state.cursorValid = true;
	}
	else if (g_menuOpen) {
		// Captured pointer inside the menu: keep the virtual cursor usable anyway.
		g_state.cursorX += dx;
		g_state.cursorY += dy;
		if (g_state.cursorX < 0.0f) g_state.cursorX = 0.0f;
		if (g_state.cursorY < 0.0f) g_state.cursorY = 0.0f;
		g_state.cursorValid = true;
	}

	if (!g_menuOpen && !g_overlayFocus) {
		g_state.mouseAccX += dx;
		g_state.mouseAccY += dy;
	}
}

void onMouseButton(int androidButton, bool isDown)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();
	g_mouseDetected = true;
	if (!g_cfg.keyboardMouseEnabled) return;

	++g_diag.mouseEvents;
	std::snprintf(g_diag.lastKeyLabel, sizeof(g_diag.lastKeyLabel), "%s %s",
			mouseLabel(androidButton).c_str(), isDown ? "down" : "up");

	switch (androidButton) {
		case 1: // BUTTON_PRIMARY
			g_mouseLeftDown = isDown;
			g_state.setAction(input_pc::Source::Mouse,
					static_cast<int>(input_pc::Action::Fire), isDown);
			break;
		case 2: // BUTTON_SECONDARY
			g_mouseRightDown = isDown;
			g_state.setAction(input_pc::Source::Mouse,
					static_cast<int>(input_pc::Action::Handbrake), isDown);
			break;
		case 4: // BUTTON_TERTIARY
			g_state.setAction(input_pc::Source::Mouse,
					static_cast<int>(input_pc::Action::Action), isDown);
			break;
		default:
			break;
	}
}

void onMouseScroll(float vertical, float horizontal)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();
	if (!g_cfg.keyboardMouseEnabled) return;

	(void)horizontal;
	++g_diag.mouseEvents;
	if (std::fabs(vertical) < 0.5f) return;
	const int notches = static_cast<int>(std::lround(vertical));
	if (notches == 0) return;
	g_state.wheelSteps += notches;
}

void setOverlayFocus(bool overlayOwnsInput)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	g_overlayFocus = overlayOwnsInput;
	if (overlayOwnsInput) {
		// CEF / chat / dialog / native modal took focus: release everything so the
		// GTA player can never keep running or firing while an overlay is open.
		g_state.clear();
		g_prevKeyboardMask = 0u;
	}
}

void clearAll(const char* reason)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	g_state.clear();
	g_mouseLeftDown = false;
	g_mouseRightDown = false;
	g_prevKeyboardMask = 0u;
	if (reason) {
		spdlog::info("InputPc: clearAll ({})", reason);
	}
}

// ---------------------------------------------------------------------------
// Frame consumption (GameMain thread)
// ---------------------------------------------------------------------------

FrameSample consumeFrame(float dtSeconds, Context ctx, bool overlayOwnsInput)
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();

	FrameSample s{};
	s.padConnected = g_state.padConnected;
	s.padName = g_state.padName;
	s.menuOpen = g_menuOpen;
	s.menuToggleJustPressed = std::exchange(g_menuToggleEdge, false);

	const bool inVehicle = contextInVehicle(ctx);
	const bool kmEnabled = g_cfg.keyboardMouseEnabled && Settings::kmEnabled();
	const bool padEnabled = g_cfg.gamepadEnabled;

	// ---- Desktop menu (F9): the game stays frozen and the menu owns the per-frame
	//      edges (absolute cursor, click, keyboard navigation) ----
	if (g_menuOpen) {
		MenuInput m{};
		m.cursorX = g_state.cursorX;
		m.cursorY = g_state.cursorY;
		m.cursorValid = g_state.cursorValid;

		float rawX = 0.0f, rawY = 0.0f;
		g_state.drainMouse(rawX, rawY);
		if (!m.cursorValid || std::fabs(rawX) > 0.0f || std::fabs(rawY) > 0.0f) {
			if (!m.cursorValid) {
				// First menu frame without an absolute hover position: start centred.
				m.cursorX = g_state.cursorX;
				m.cursorY = g_state.cursorY;
			}
			g_state.cursorX += rawX;
			g_state.cursorY += rawY;
			m.cursorX = g_state.cursorX;
			m.cursorY = g_state.cursorY;
			m.mouseMoved = (std::fabs(rawX) > 0.0f || std::fabs(rawY) > 0.0f);
			g_state.cursorX = std::max(0.0f, g_state.cursorX);
			g_state.cursorY = std::max(0.0f, g_state.cursorY);
		}

		m.navUp = (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::Up))) != 0u
				|| (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::W))) != 0u
				|| g_state.anyPressed(static_cast<int>(input_pc::Action::AnalogUp));
		m.navDown = (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::Down))) != 0u
				|| (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::S))) != 0u
				|| g_state.anyPressed(static_cast<int>(input_pc::Action::AnalogDown));
		m.navLeft = (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::Left))) != 0u
				|| (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::A))) != 0u
				|| g_state.anyPressed(static_cast<int>(input_pc::Action::AnalogLeft));
		m.navRight = (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::Right))) != 0u
				|| (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::D))) != 0u
				|| g_state.anyPressed(static_cast<int>(input_pc::Action::AnalogRight));
		m.accept = (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::Enter))) != 0u
				|| (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::F))) != 0u
				|| g_state.anyPressed(static_cast<int>(input_pc::Action::Jump));
		m.back = (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::Esc))) != 0u
				|| (g_state.vkeysPressed & static_cast<uint32_t>(input_pc::vkeyBit(input_pc::VKey::Tab))) != 0u
				|| g_state.anyPressed(static_cast<int>(input_pc::Action::Crouch));

		m.clickPressed = g_state.anyPressed(static_cast<int>(input_pc::Action::Fire));
		m.clickHeld = g_state.anyHeld(static_cast<int>(input_pc::Action::Fire));

		s.menu = m;
		g_menuInput = m;
		g_state.drainWheel();
		g_state.endFrameEdges();
		return s;
	}

	// ---- Overlay owns input: swallow everything, release everything ----
	// Context::Overlay covers loading/splash/spawn screens where the touch HUD reports Hidden.
	if (overlayOwnsInput || g_overlayFocus || ctx == Context::Overlay) {
		g_state.clear();
		g_prevKeyboardMask = 0u;
		g_padFirePrev = false;
		g_state.endFrameEdges();
		return s;
	}

	// ---- Normal gameplay ----
	uint32_t keyboardMask = 0u;
	if (kmEnabled) {
		keyboardMask = input_pc::resolveKeyboardActions(g_state, inVehicle);
	}
	const uint32_t gamepadMask = padEnabled ? g_state.held[input_pc::sourceIndex(input_pc::Source::Gamepad)] : 0u;
	const uint32_t mouseMask = kmEnabled ? g_state.held[input_pc::sourceIndex(input_pc::Source::Mouse)] : 0u;

	s.heldMask = keyboardMask | gamepadMask | mouseMask;
	s.pressedMask = (keyboardMask & ~g_prevKeyboardMask)
			| (padEnabled ? g_state.pressed[input_pc::sourceIndex(input_pc::Source::Gamepad)] : 0u)
			| (kmEnabled ? g_state.pressed[input_pc::sourceIndex(input_pc::Source::Mouse)] : 0u);

	// ---- Analogue / digital movement ----
	const bool kLeft = g_state.keyDown(input_pc::VKey::A) || g_state.keyDown(input_pc::VKey::Left);
	const bool kRight = g_state.keyDown(input_pc::VKey::D) || g_state.keyDown(input_pc::VKey::Right);
	const bool kUp = g_state.keyDown(input_pc::VKey::W) || g_state.keyDown(input_pc::VKey::Up);
	const bool kDown = g_state.keyDown(input_pc::VKey::S) || g_state.keyDown(input_pc::VKey::Down);

	int16_t moveLR = kmEnabled ? input_pc::mergeDigitalAxis(kLeft, kRight) : 0;
	int16_t moveUD = kmEnabled ? input_pc::mergeDigitalAxis(kUp, kDown) : 0;
	s.dpadUD = kmEnabled
			? input_pc::mergeDigitalAxis(g_state.keyDown(input_pc::VKey::Up), g_state.keyDown(input_pc::VKey::Down))
			: 0;

	if (padEnabled) {
		const float dz = g_cfg.padDeadzone;
		float gx = input_pc::applyStickCurve(input_pc::applyDeadzone(g_state.padLX, dz), g_cfg.padMoveCurve);
		float gy = input_pc::applyStickCurve(input_pc::applyDeadzone(g_state.padLY, dz), g_cfg.padMoveCurve);
		if (std::fabs(gx) < 0.01f) gx = 0.0f;
		if (std::fabs(gy) < 0.01f) gy = 0.0f;
		s.padLR = input_pc::stickToPadScale(gx);
		s.padUD = input_pc::stickToPadScale(gy);
		s.hasPadStick = (gx != 0.0f || gy != 0.0f);
		if (s.hasPadStick) {
			// Analogue stick wins over digital keys (full travel preserved).
			moveLR = s.padLR;
			moveUD = s.padUD;
		}
		const float hat = g_state.padHatY;
		if (std::fabs(hat) >= 0.5f) {
			s.dpadUD = static_cast<int16_t>(hat < 0.0f ? -128 : 128);
		}
	}
	s.moveLR = moveLR;
	s.moveUD = moveUD;
	s.hasMove = (moveLR != 0 || moveUD != 0);

	// ---- Camera look (mouse relative delta + right stick, same touch pipeline) ----
	float rawX = 0.0f, rawY = 0.0f;
	if (kmEnabled) {
		g_state.drainMouse(rawX, rawY);
	}
	else {
		g_state.drainMouse(rawX, rawY);
		rawX = rawY = 0.0f;
	}

	const bool aiming = (g_mouseRightDown && kmEnabled)
			|| (padEnabled && g_state.padLT >= g_cfg.padTriggerThreshold);
	const float contextSens = inVehicle ? g_cfg.mouseSensVehicle
			: (aiming ? g_cfg.mouseSensAim : g_cfg.mouseSensOnFoot);

	float lookX = input_pc::scaleLookPixels(rawX, g_cfg.mouseSensX, contextSens, g_cfg.mouseInvertX);
	float lookY = input_pc::scaleLookPixels(rawY, g_cfg.mouseSensY, contextSens, g_cfg.mouseInvertY);

	if (padEnabled) {
		float camX = input_pc::padCameraDelta(g_state.padRX, dtSeconds, g_cfg.padCamSens, g_cfg.padDeadzone);
		float camY = input_pc::padCameraDelta(g_state.padRY, dtSeconds, g_cfg.padCamSens, g_cfg.padDeadzone);
		if (g_cfg.padInvertX) camX = -camX;
		if (g_cfg.padInvertY) camY = -camY;
		camX *= contextSens;
		camY *= contextSens;
		lookX += camX;
		lookY += camY;
	}
	s.lookDX = input_pc::clampLookUnits(lookX, 420.0f);
	s.lookDY = input_pc::clampLookUnits(lookY, 420.0f);

	// ---- Triggers / buttons that bypass the action mask ----
	s.aimHeld = aiming;
	// Analogue trigger -> Fire, but the edge must only fire on the transition:
	// re-asserting it every frame would make the gun shoot every single frame.
	const bool padFireDown = padEnabled && g_state.padRT >= g_cfg.padTriggerThreshold;
	if (padFireDown) {
		s.fireHeld = true;
		s.heldMask |= input_pc::actionBit(static_cast<int>(input_pc::Action::Fire));
		if (!g_padFirePrev) {
			s.pressedMask |= input_pc::actionBit(static_cast<int>(input_pc::Action::Fire));
		}
	}
	g_padFirePrev = padFireDown;

	// ---- Wheel: one weapon edge per frame, never repeated per notch ----
	s.wheelNotches = g_state.drainWheel();
	if (kmEnabled && !inVehicle && s.wheelNotches != 0) {
		if (s.wheelNotches > 0) {
			s.weaponNextJustPressed = true;
		}
		else {
			s.weaponPrevJustPressed = true;
		}
	}
	if (kmEnabled && !inVehicle) {
		if ((s.pressedMask & input_pc::actionBit(static_cast<int>(input_pc::Action::LookRight))) != 0u) {
			s.weaponNextJustPressed = true;
		}
		if ((s.pressedMask & input_pc::actionBit(static_cast<int>(input_pc::Action::LookLeft))) != 0u) {
			s.weaponPrevJustPressed = true;
		}
	}

	s.jumpJustPressed = (s.pressedMask & input_pc::actionBit(static_cast<int>(input_pc::Action::Jump))) != 0u;
	s.crouchJustPressed = (s.pressedMask & input_pc::actionBit(static_cast<int>(input_pc::Action::Crouch))) != 0u;
	s.crouchHeld = (s.heldMask & input_pc::actionBit(static_cast<int>(input_pc::Action::Crouch))) != 0u;

	g_diag.heldMask = s.heldMask;
	g_prevKeyboardMask = keyboardMask;
	g_state.endFrameEdges();

	return s;
}

// ---------------------------------------------------------------------------
// Pointer capture / menu state
// ---------------------------------------------------------------------------

bool wantsMouseCapture()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();
	// Capture only while gameplay owns the mouse: menus, CEF, chat and dialogs must
	// give the system cursor back to the user.
	return g_cfg.keyboardMouseEnabled && g_cfg.mouseRelativeCapture
			&& !g_menuOpen && !g_overlayFocus;
}

bool mouseDetected()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	return g_mouseDetected;
}

bool keyboardDetected()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	return g_keyboardDetected;
}

bool isPcModeActive()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	if (!g_cfg.keyboardMouseEnabled || !Settings::kmEnabled()) return false;
	return g_mouseDetected || g_keyboardDetected || g_state.padConnected;
}

bool isTouchHudSuppressed()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	if (!g_cfg.hideTouchHudInPcMode) return false;
	if (!g_cfg.keyboardMouseEnabled || !Settings::kmEnabled()) return false;
	return g_mouseDetected || g_keyboardDetected || g_state.padConnected;
}

bool isMenuOpen()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	return g_menuOpen;
}

void toggleMenu()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	ensureInitialized();
	g_menuOpen = !g_menuOpen;
	g_menuToggleEdge = true;
	g_state.clear();
	g_prevKeyboardMask = 0u;
}

MenuInput menuInputSnapshot()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	return g_menuInput;
}

void closeMenu()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	if (!g_menuOpen) return;
	g_menuOpen = false;
	g_menuToggleEdge = true;
	g_state.clear();
	g_prevKeyboardMask = 0u;
	if (g_configDirty) {
		saveConfig();
	}
}

Diagnostics diagnostics()
{
	std::lock_guard<std::mutex> lock(g_mutex);
	Diagnostics d = g_diag;
	d.keyboardMouseEnabled = g_cfg.keyboardMouseEnabled;
	d.gamepadEnabled = g_cfg.gamepadEnabled;
	d.padConnected = g_state.padConnected;
	d.padDeviceId = g_state.padDeviceId;
	std::memset(d.padName, 0, sizeof(d.padName));
	std::memcpy(d.padName, g_state.padName, std::min(sizeof(d.padName), sizeof(g_state.padName)));
	d.heldMask = g_state.mergedHeld();
	d.stickLX = g_state.padLX;
	d.stickLY = g_state.padLY;
	d.stickRX = g_state.padRX;
	d.stickRY = g_state.padRY;
	d.triggerL = g_state.padLT;
	d.triggerR = g_state.padRT;
	return d;
}

} // namespace InputPc
