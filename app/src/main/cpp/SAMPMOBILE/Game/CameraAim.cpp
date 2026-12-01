//
// Camera / aim decoupling for the PC input path (mouse, keyboard, gamepad).
//
// The geometry and the separation rules live in CameraAimCore.h. ROLLBACK NOTE: this
// file no longer writes any camera state. Earlier revisions clamped PEDCAM_SET
// MaxBetaSpeed (and BetaSpeed) every frame, which removed the engine's own rate for
// integrating the look delta and left the mouse unable to rotate the view. The camera
// now runs on the stock engine path again; only the local aim rotation is synced to the
// camera Front vector, and only while aiming.
//
#include "CameraAim.h"

#include "Common.h"
#include "Game.h"
#include "Pad.h"
#include "PadInternal.h"
#include "Util.h"
#include "Engine/Symbols.h"
#include "../CameraAimCore.h"
#include "../InputPc.h"
#include "../UI/TouchHud/TouchHud.h"

#include <SA.h>
#include <spdlog/spdlog.h>

#include <atomic>
#include <chrono>
#include <cmath>

namespace camera_aim {
namespace {

std::atomic<bool> g_diagForced{false};

// Diagnostics bookkeeping (GameMain thread only).
bool s_hasPrevCam = false;
float s_prevCamHeading = 0.0f;
float s_prevCamPitch = 0.0f;
uint64_t s_lastLogMs = 0;

uint64_t nowMs()
{
	return static_cast<uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
			std::chrono::steady_clock::now().time_since_epoch()).count());
}

int activeCamIndex()
{
	const int idx = static_cast<int>(sa::getTheCamera().m_nActiveCam);
	return (idx >= 0 && idx < 3) ? idx : 0;
}

bool diagnosticsEnabled()
{
	return g_diagForced.load(std::memory_order_relaxed) || InputPc::config().logInput;
}

} // namespace

void setDiagnosticsEnabled(bool enabled)
{
	g_diagForced.store(enabled, std::memory_order_relaxed);
}

void syncLocalAimToCamera()
{
	// Remote players run ProcessControl inside a swapped player context; they must
	// never inherit the local camera orientation (SA-MP reads their keys instead).
	if (CurrentPlayerSlot() != 0) {
		return;
	}

	sa::CPed* ped = GamePool_FindPlayerPed();
	if (!ped || !ped->m_pPlayerData) {
		return;
	}
	if (ped->IsInVehicle()) {
		// Vehicle / aircraft cameras keep their native behaviour: no ped aim rotation
		// is derived from them and no free-cam invariant is applied.
		return;
	}

	sa::CCamera& theCam = sa::getTheCamera();
	sa::CCam& cam = theCam.m_aCams[activeCamIndex()];
	const int mode = static_cast<int>(cam.m_nMode);

	const cam_aim::Vec3 front{cam.Front.x, cam.Front.y, cam.Front.z};
	const cam_aim::AimSolution aim = cam_aim::aimFromCamera(front);

	const bool freeAiming = ped->m_pPlayerData->m_bFreeAiming != 0;
	const bool hasLockOn = ped->m_pEntLockOnTarget != nullptr;
	const bool scoped = cam_aim::isScopedCamera(mode);

	const bool apply = aim.valid
			&& cam_aim::shouldSyncAimToCamera(true, false, hasLockOn, freeAiming,
					g_touchCombat.aimLatch, mode, scoped);

	if (apply) {
		// PC "aim with camera": the shot leaves along the camera's real Front vector.
		// Only the aiming rotation is written. The body follows it through the native
		// CTaskSimpleUseGun / PlayerControlZelda lerp, so the ped never gets to hand
		// its heading back to the camera (which would recreate the mobile feel).
		ped->m_fAimingRotation = aim.heading;
	}

	// ---- Optional diagnostics (disabled by default, <=4 lines/s) ----
	if (!diagnosticsEnabled()) {
		s_hasPrevCam = false;
		return;
	}
	const uint64_t t = nowMs();
	if (s_lastLogMs != 0 && (t - s_lastLogMs) < 250) {
		return;
	}
	s_lastLogMs = t;

	const float camHeading = cam_aim::headingFromFront(cam.Front.x, cam.Front.y);
	const float camPitch = std::asin(cam_aim::clampRange(cam.Front.z, -1.0f, 1.0f));
	const bool engineMovedCamera = s_hasPrevCam
			&& cam_aim::aimYawError(s_prevCamHeading, camHeading) > 0.002f;
	float lookX = 0.0f;
	float lookY = 0.0f;
	const bool hasLook = TouchHud::getFrameLookUnits(lookX, lookY);

	spdlog::info("[camera] mode={} camYaw={:.3f} camPitch={:.3f} front=({:.2f},{:.2f},{:.2f}) "
			"pedHeading={:.3f} aim={} aimHeading={:.3f} lookUnits=({:.1f},{:.1f}) lookActive={} "
			"engineMovedCam={}",
			mode, camHeading, camPitch, cam.Front.x, cam.Front.y, cam.Front.z,
			ped->m_fCurrentRotation, apply ? 1 : 0, aim.heading, lookX, lookY, hasLook,
			engineMovedCamera);

	s_hasPrevCam = true;
	s_prevCamHeading = camHeading;
	s_prevCamPitch = camPitch;
}

} // namespace camera_aim
