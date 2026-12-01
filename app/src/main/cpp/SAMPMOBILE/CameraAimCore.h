#pragma once

// Engine-independent core for the "camera fully free + aim from the camera" contract.
//
// Three concepts are kept strictly separate and must never be mixed again:
//
//   1) CAMERA DIRECTION  (yaw/pitch)  -> owned by mouse / right stick / touch look only.
//   2) PED BODY HEADING              -> driven by the walk axes and the native on-foot task.
//   3) AIM / SHOT DIRECTION          -> while aiming, it is the active camera's Front vector.
//
// The camera pipeline below has no parameter for ped heading, movement, sprinting,
// strafing or aiming state, which is exactly the guarantee the PC input path needs:
// walking, running or strafing cannot rotate the camera. The only things that can
// change camera yaw/pitch are a look delta (mouse/stick/touch) and an explicit native
// recenter (camera mode change, vehicle entry, SetCameraBehindPlayer, ...).
//
// Everything here is pure C++ (no GTA/Android dependency) so it is unit-tested on the
// host in tests/native/core/test_camera_aim_core.cpp.

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace cam_aim {

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kTwoPi = 6.28318530717958647692f;
inline constexpr float kEpsilon = 1.0e-4f;

// GTA's third-person / aim camera never looks further than ~83 degrees up or down.
inline constexpr float kMaxPitch = 1.45f;

// ---------------------------------------------------------------------------
// Angle helpers (GTA ped-rotation space)
// ---------------------------------------------------------------------------

inline float wrapPi(float a)
{
	if (!std::isfinite(a)) return 0.0f;
	a = std::fmod(a + kPi, kTwoPi);
	if (a < 0.0f) a += kTwoPi;
	return a - kPi;
}

inline float clampPitch(float p)
{
	if (!std::isfinite(p)) return 0.0f;
	return std::clamp(p, -kMaxPitch, kMaxPitch);
}

inline float clampRange(float v, float lo, float hi)
{
	if (!std::isfinite(v)) return lo;
	return v < lo ? lo : (v > hi ? hi : v);
}

// Shortest signed difference `to - from` in radians, in [-pi, pi].
inline float shortestAngleDelta(float from, float to)
{
	return wrapPi(to - from);
}

// Rotates `current` toward `target` by at most `maxStep` radians (shortest path).
inline float approachAngle(float current, float target, float maxStep)
{
	const float step = std::fabs(maxStep);
	if (!(step > 0.0f)) return current;
	const float delta = shortestAngleDelta(current, target);
	if (std::fabs(delta) <= step) return wrapPi(target);
	return wrapPi(current + (delta < 0.0f ? -step : step));
}

struct Vec3 {
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
};

inline float length(const Vec3& v)
{
	return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

inline Vec3 normalize(const Vec3& v)
{
	const float len = length(v);
	if (!(len > kEpsilon)) return Vec3{};
	return Vec3{v.x / len, v.y / len, v.z / len};
}

// GTA ped rotation for a camera/front vector. This is the exact convention used by
// CCam::Process_AimWeapon (atan2(-Front.x, Front.y)), reused here so the aim heading
// and the engine's own aim camera always agree.
inline float headingFromFront(float fx, float fy)
{
	if (std::fabs(fx) < kEpsilon && std::fabs(fy) < kEpsilon) return 0.0f;
	return std::atan2(-fx, fy);
}

// Inverse of headingFromFront for a unit front vector with pitch (+up).
inline Vec3 frontFromHeadingPitch(float heading, float pitch)
{
	const float h = wrapPi(heading);
	const float p = clampPitch(pitch);
	const float cosP = std::cos(p);
	return Vec3{-std::sin(h) * cosP, std::cos(h) * cosP, std::sin(p)};
}

// ---------------------------------------------------------------------------
// Camera pipeline (yaw/pitch owned exclusively by look input + native recenters)
// ---------------------------------------------------------------------------

struct LookFrame {
	float heading = 0.0f;
	float pitch = 0.0f;
	bool lookApplied = false;      // a mouse/stick/touch delta moved the camera this frame
	bool recenterApplied = false;  // an explicit native recenter moved the camera this frame
};

// Applies one frame of look input. Movement / ped heading / aiming are deliberately
// absent from this signature: no gameplay state can rotate the camera here.
// `radPerUnit` converts look units (the same units TouchHud feeds to WIDGET_LOOK)
// into radians; it is clamped so a bad config can never spin the camera.
inline LookFrame stepCamera(LookFrame s, float lookDX, float lookDY, float radPerUnit)
{
	s.lookApplied = false;
	s.recenterApplied = false;

	const float k = clampRange(radPerUnit, 0.0f, 0.5f);
	if (!(k > 0.0f)) return s;
	if (!std::isfinite(lookDX) || !std::isfinite(lookDY)) return s;
	if (std::fabs(lookDX) < kEpsilon && std::fabs(lookDY) < kEpsilon) return s;

	// Mouse right / stick right turns the view right (heading decreases in GTA space);
	// mouse down / stick down looks down (pitch decreases).
	s.heading = wrapPi(s.heading - lookDX * k);
	s.pitch = clampPitch(s.pitch - lookDY * k);
	s.lookApplied = true;
	return s;
}

// Explicit native recenter (mode change, vehicle entry, SetCameraBehindPlayer, ...).
// This is the only other writer of camera yaw/pitch.
inline LookFrame applyNativeRecenter(LookFrame s, float heading, float pitch)
{
	s.heading = wrapPi(heading);
	s.pitch = clampPitch(pitch);
	s.lookApplied = false;
	s.recenterApplied = true;
	return s;
}

// Focus loss / pause / overlay: drops any pending look state without snapping the
// camera, so resuming never replays a stale delta or leaves a key latched.
inline LookFrame resetLook(LookFrame s)
{
	s.lookApplied = false;
	s.recenterApplied = false;
	return s;
}

// ---------------------------------------------------------------------------
// Camera mode classification (values mirror GameSA/include/Cam.h eCamMode)
// ---------------------------------------------------------------------------

inline constexpr int kModeFollowPed = 0x04;
inline constexpr int kModeSniper = 0x07;
inline constexpr int kModeRocketLauncher = 0x08;
inline constexpr int kModeM16_1stPerson = 0x22;
inline constexpr int kModeCamera = 0x2E;
inline constexpr int kModeRocketLauncherHS = 0x33;
inline constexpr int kModeAimWeapon = 0x35;
inline constexpr int kModeAimWeaponFromCar = 0x37;
inline constexpr int kModeFollowPedWithBind = 0x14;
inline constexpr int kModeAimWeaponAttached = 0x41;

// The follow-ped camera is the only mode whose beta may be slewed by the engine
// toward the ped heading; that slew must stay disabled.
inline bool pedCameraOwnsYaw(int mode)
{
	return mode == kModeFollowPed || mode == kModeFollowPedWithBind;
}

inline bool isAimCamera(int mode)
{
	switch (mode) {
		case kModeSniper:
		case kModeRocketLauncher:
		case kModeRocketLauncherHS:
		case kModeM16_1stPerson:
		case kModeCamera:
		case kModeAimWeapon:
		case kModeAimWeaponFromCar:
		case kModeAimWeaponAttached:
			return true;
		default:
			return false;
	}
}

// First-person scoped modes: the native code already aligns the view to the camera,
// and slaving the body here would fight the scoped camera, so they are excluded from
// the continuous aim sync (their aim entry is handled where the mode is created).
inline bool isScopedCamera(int mode)
{
	switch (mode) {
		case kModeSniper:
		case kModeRocketLauncher:
		case kModeRocketLauncherHS:
		case kModeM16_1stPerson:
		case kModeCamera:
			return true;
		default:
			return false;
	}
}

// ---------------------------------------------------------------------------
// Aim solution (free aim, camera-driven)
// ---------------------------------------------------------------------------

struct AimSolution {
	bool valid = false;
	float heading = 0.0f;   // ped rotation the aim must use (radians)
	Vec3 direction{};       // unit direction of the shot (camera front)
};

// Free aim uses the active camera's Front vector. When the camera looks (almost)
// straight up/down the flat projection has no usable yaw, so the caller keeps the
// previous heading instead of snapping to an arbitrary one.
inline AimSolution aimFromCamera(const Vec3& camFront)
{
	AimSolution out{};
	const float flatSq = camFront.x * camFront.x + camFront.y * camFront.y;
	if (!(flatSq > kEpsilon * kEpsilon)) {
		return out;
	}
	out.valid = true;
	out.heading = headingFromFront(camFront.x, camFront.y);
	out.direction = normalize(camFront);
	return out;
}

// Absolute yaw error between the ped's aim and the camera direction (radians).
inline float aimYawError(float pedAimHeading, float camHeading)
{
	return std::fabs(shortestAngleDelta(pedAimHeading, camHeading));
}

// ---------------------------------------------------------------------------
// Decoupling predicate used by the engine every frame
// ---------------------------------------------------------------------------

// True only for the local player, on foot, with no lock-on target, while free-aiming
// (or with the aim button latched) and while the camera is a ped/aim camera.
// Remote players must never inherit the local camera orientation.
inline bool shouldSyncAimToCamera(bool isLocalSlot, bool inVehicle, bool hasLockOnTarget,
		bool freeAiming, bool aimLatched, int camMode, bool scopedCamera)
{
	if (!isLocalSlot || inVehicle || hasLockOnTarget) return false;
	if (!(freeAiming || aimLatched)) return false;
	if (scopedCamera) return false;
	return pedCameraOwnsYaw(camMode) || isAimCamera(camMode);
}

} // namespace cam_aim
