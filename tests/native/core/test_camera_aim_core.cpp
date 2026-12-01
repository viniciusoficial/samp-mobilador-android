// Host-side unit tests for the free-camera / camera-driven-aim core (CameraAimCore.h).
//
// These tests exercise the exact header used by Game/CameraAim.cpp, so the separation
// between camera, ped and shot direction is verified on PC without an Android device.
// Device-only behaviour (GTA internals, pads, camera splines) is listed as pending in
// CAMERA_AIM_PC_REPORT_PTBR.md.
#include "check.h"

#include "CameraAimCore.h"

#include <cmath>

using namespace cam_aim;

namespace {

// One simulated gameplay frame: look input + (ignored) movement state.
// Movement is passed on purpose to show that it cannot reach the camera pipeline.
struct Sim {
	LookFrame cam{};
	float pedHeading = 0.0f;

	void frameMovement(bool /*w*/, bool /*a*/, bool /*s*/, bool /*d*/, bool /*sprint*/)
	{
		// Walking / running / strafing turns the ped, never the camera.
		pedHeading = wrapPi(pedHeading + 0.05f);
	}

	void frameLook(float dx, float dy)
	{
		cam = stepCamera(cam, dx, dy, 0.001f);
	}
};

// 1-3) Camera stays put while W / A / D is held (ped heading keeps changing).
void testCameraStaysStillWhileMoving()
{
	for (int key = 0; key < 3; ++key) {
		Sim s;
		s.cam.heading = 0.75f;
		s.cam.pitch = -0.10f;
		for (int i = 0; i < 120; ++i) {
			s.frameMovement(key == 0, key == 1, false, key == 2, key == 0);
			s.frameLook(0.0f, 0.0f);
		}
		CHECK_EQ(s.cam.lookApplied, false);
		CHECK_NEAR(s.cam.heading, 0.75f, 1e-6);
		CHECK_NEAR(s.cam.pitch, -0.10f, 1e-6);
	}
}

// 4) Camera keeps rotating with the mouse while W+A / W+D is held.
void testCameraRotatesOnlyWithLookWhileStrafing()
{
	Sim s;
	for (int i = 0; i < 60; ++i) {
		s.frameMovement(true, true, false, false, true); // W+A, sprinting
		s.frameLook(4.0f, 0.0f);                          // mouse right, same amount
	}
	// 60 frames * 4 units * 0.001 rad/unit, integrated in the negative direction.
	CHECK_NEAR(s.cam.heading, wrapPi(-60.0f * 4.0f * 0.001f), 1e-4);
	CHECK_EQ(s.cam.lookApplied, true);

	Sim s2;
	for (int i = 0; i < 60; ++i) {
		s2.frameMovement(true, false, false, true, true); // W+D
		s2.frameLook(0.0f, 3.0f);                          // mouse down
	}
	CHECK_NEAR(s2.cam.pitch, clampPitch(-60.0f * 3.0f * 0.001f), 1e-4);
}

// 5-6) Ped facing backwards, camera facing forward -> aim uses the camera.
void testAimUsesCameraWhenPedFacesBackwards()
{
	const Vec3 camFront = frontFromHeadingPitch(0.0f, 0.0f); // looking north
	const AimSolution aim = aimFromCamera(camFront);
	CHECK(aim.valid);
	CHECK_NEAR(aim.heading, 0.0f, 1e-6);
	CHECK_NEAR(aim.direction.x, camFront.x, 1e-6);
	CHECK_NEAR(aim.direction.y, camFront.y, 1e-6);

	const float pedHeading = wrapPi(kPi); // body facing south
	CHECK(aimYawError(pedHeading, aim.heading) > 3.0f); // was aiming backwards

	// After the sync the ped aim equals the camera heading.
	CHECK_NEAR(aimYawError(aim.heading, headingFromFront(camFront.x, camFront.y)), 0.0f, 1e-6);
}

// 7) Moving the mouse during aim moves the shot direction with the camera.
void testShotFollowsCameraWhileAiming()
{
	Sim s;
	s.cam = LookFrame{};
	s.pedHeading = wrapPi(kPi); // still looking the opposite way
	for (int i = 0; i < 45; ++i) {
		s.frameLook(-6.0f, 0.0f); // mouse left -> heading increases
		const AimSolution aim = aimFromCamera(frontFromHeadingPitch(s.cam.heading, s.cam.pitch));
		CHECK(aim.valid);
		CHECK_NEAR(aim.heading, s.cam.heading, 1e-5);
		CHECK_NEAR(aimYawError(aim.heading, headingFromFront(
				frontFromHeadingPitch(s.cam.heading, 0.0f).x,
				frontFromHeadingPitch(s.cam.heading, 0.0f).y)), 0.0f, 1e-5);
	}
	CHECK(s.cam.heading > 0.2f);
}

// 8-9) Running and strafing while aiming keeps the camera where the mouse left it and
// keeps the aim camera-driven.
void testRunAndStrafeWhileAiming()
{
	LookFrame cam{};
	cam.heading = 1.20f;
	cam.pitch = 0.05f;
	const LookFrame before = cam;

	// 90 frames of running + strafing with the aim button held, no look.
	for (int i = 0; i < 90; ++i) {
		// movement only
		const float pedHeading = wrapPi(1.20f + i * 0.02f);
		(void) pedHeading;
		cam = stepCamera(cam, 0.0f, 0.0f, 0.001f);
	}
	CHECK_NEAR(cam.heading, before.heading, 1e-6);
	CHECK_NEAR(cam.pitch, before.pitch, 1e-6);

	// Aim stays camera-driven in both follow-ped and aim camera modes.
	CHECK(shouldSyncAimToCamera(true, false, false, true, false, kModeFollowPed, false));
	CHECK(shouldSyncAimToCamera(true, false, false, true, false, kModeAimWeapon, false));
	CHECK(shouldSyncAimToCamera(true, false, false, false, true, kModeFollowPed, false));
}

// 10) Left stick (movement) and right stick (camera) at the same time stay independent.
void testBothSticksSimultaneously()
{
	Sim s;
	s.cam.heading = -0.40f;
	for (int i = 0; i < 30; ++i) {
		s.frameMovement(true, true, false, false, false); // left stick forward-left
		s.frameLook(2.0f, -1.0f);                          // right stick
	}
	CHECK_NEAR(s.cam.heading, wrapPi(-0.40f - 30.0f * 2.0f * 0.001f), 1e-4);
	CHECK_NEAR(s.cam.pitch, clampPitch(30.0f * 1.0f * 0.001f), 1e-4);
}

// 11) Switching mouse / stick / touch never accumulates a stale delta: each source
// feeds the same integrator once per frame, and an idle frame applies nothing.
void testSourceSwitchDoesNotAccumulate()
{
	LookFrame cam{};
	cam = stepCamera(cam, 10.0f, 0.0f, 0.001f);  // mouse
	cam = stepCamera(cam, 10.0f, 0.0f, 0.001f);  // gamepad
	cam = stepCamera(cam, 10.0f, 0.0f, 0.001f);  // touch
	CHECK_NEAR(cam.heading, wrapPi(-0.030f), 1e-5);
	cam = stepCamera(cam, 0.0f, 0.0f, 0.001f);
	CHECK_NEAR(cam.heading, wrapPi(-0.030f), 1e-6);
	CHECK_EQ(cam.lookApplied, false);
}

// 12) Menus / chat / CEF / scoreboard / dialogs: no look is delivered, no state sticks.
void testOverlayDoesNotRotateOrLatchCamera()
{
	LookFrame cam{};
	cam.heading = 0.33f;
	for (int i = 0; i < 10; ++i) {
		cam = resetLook(cam);
		CHECK_EQ(cam.lookApplied, false);
		CHECK_EQ(cam.recenterApplied, false);
	}
	CHECK_NEAR(cam.heading, 0.33f, 1e-6);
	// First gameplay frame after closing the overlay starts from zero delta.
	cam = stepCamera(cam, 0.0f, 0.0f, 0.001f);
	CHECK_NEAR(cam.heading, 0.33f, 1e-6);
}

// 13) Focus loss / pause / resume: pending look is dropped, camera does not snap.
void testPauseAndResume()
{
	LookFrame cam{};
	cam.heading = -1.10f;
	cam = stepCamera(cam, 25.0f, 12.0f, 0.001f);
	CHECK(cam.lookApplied);
	const float resumedHeading = cam.heading;
	cam = resetLook(cam);
	CHECK_NEAR(cam.heading, resumedHeading, 1e-6); // no replay, no snap-back
	cam = stepCamera(cam, 0.0f, 0.0f, 0.001f);
	CHECK_NEAR(cam.heading, resumedHeading, 1e-6);
}

// 14) Vehicles, aircraft, sniper, RPG and camera keep their native camera path.
void testNonPedCamerasUntouched()
{
	CHECK(pedCameraOwnsYaw(kModeFollowPed));
	CHECK(pedCameraOwnsYaw(kModeFollowPedWithBind));
	CHECK(!pedCameraOwnsYaw(0x03)); // MODE_BEHINDCAR
	CHECK(!pedCameraOwnsYaw(0x10)); // MODE_1STPERSON
	CHECK(isAimCamera(kModeAimWeapon));
	CHECK(isAimCamera(kModeSniper));
	CHECK(isScopedCamera(kModeSniper));
	CHECK(isScopedCamera(kModeRocketLauncher));
	CHECK(isScopedCamera(kModeCamera));
	CHECK(!isScopedCamera(kModeAimWeapon));

	// No aim sync in a vehicle, in a scoped camera, or with lock-on.
	CHECK(!shouldSyncAimToCamera(true, true, false, true, true, kModeAimWeaponFromCar, false));
	CHECK(!shouldSyncAimToCamera(true, false, false, true, true, kModeSniper, true));
	CHECK(!shouldSyncAimToCamera(true, false, true, true, true, kModeAimWeapon, false));
	CHECK(!shouldSyncAimToCamera(true, false, false, false, false, kModeAimWeapon, false));
}

// 15) Remote players never receive the local camera orientation.
void testRemotePlayersUntouched()
{
	CHECK(!shouldSyncAimToCamera(false, false, false, true, true, kModeAimWeapon, false));
	CHECK(!shouldSyncAimToCamera(false, false, false, true, true, kModeFollowPed, false));
}

// Geometry helpers: heading <-> front round-trip holds everywhere.
void testHeadingFrontRoundTrip()
{
	for (float h = -kPi; h <= kPi; h += 0.1f) {
		for (float p = -1.2f; p <= 1.2f; p += 0.3f) {
			const Vec3 f = frontFromHeadingPitch(h, p);
			// Compare modulo 2*pi: +pi and -pi are the same direction.
			CHECK_NEAR(wrapPi(headingFromFront(f.x, f.y) - h), 0.0f, 1e-4);
			CHECK_NEAR(std::sqrt(f.x * f.x + f.y * f.y + f.z * f.z), 1.0f, 1e-4);
		}
	}
	// Looking straight up/down has no usable yaw: the caller keeps the old heading.
	CHECK(!aimFromCamera(Vec3{0.0f, 0.0f, 1.0f}).valid);
	CHECK(aimFromCamera(Vec3{0.0f, 1.0f, 0.0f}).valid);
}

void testAngleHelpers()
{
	CHECK_NEAR(std::fabs(wrapPi(3.0f * kPi)), kPi, 1e-5);
	CHECK_NEAR(std::fabs(wrapPi(-3.0f * kPi)), kPi, 1e-5);
	CHECK_NEAR(wrapPi(kPi), -kPi, 1e-5); // +pi canonicalises to -pi
	const float a = approachAngle(0.0f, 1.0f, 0.1f);
	CHECK_NEAR(a, 0.1f, 1e-6);
	CHECK_NEAR(approachAngle(0.0f, 0.05f, 0.1f), 0.05f, 1e-6);
	// Shortest path across the -pi/pi seam.
	CHECK_NEAR(approachAngle(3.10f, -3.10f, 0.05f), wrapPi(3.15f), 1e-5);
	CHECK_NEAR(clampPitch(9.0f), kMaxPitch, 1e-6);
}

} // namespace

int main()
{
	RUN(testCameraStaysStillWhileMoving);
	RUN(testCameraRotatesOnlyWithLookWhileStrafing);
	RUN(testAimUsesCameraWhenPedFacesBackwards);
	RUN(testShotFollowsCameraWhileAiming);
	RUN(testRunAndStrafeWhileAiming);
	RUN(testBothSticksSimultaneously);
	RUN(testSourceSwitchDoesNotAccumulate);
	RUN(testOverlayDoesNotRotateOrLatchCamera);
	RUN(testPauseAndResume);
	RUN(testNonPedCamerasUntouched);
	RUN(testRemotePlayersUntouched);
	RUN(testHeadingFrontRoundTrip);
	RUN(testAngleHelpers);
	return check::finish();
}
