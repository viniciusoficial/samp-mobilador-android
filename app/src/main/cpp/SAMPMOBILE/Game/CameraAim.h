#pragma once

// Engine-facing camera / aim decoupling for the PC input path (mouse, keyboard,
// gamepad) and the touch look path that shares it.
//
// Contract (see CameraAimCore.h and CAMERA_AIM_PC_REPORT_PTBR.md):
//   * camera yaw/pitch are integrated by the engine from the look delta this module
//     feeds once per frame (mouse / right stick / touch); no camera field is written;
//   * while free-aiming, the aim/shot direction is the active camera's Front vector;
//   * remote players are never touched.
//
// All functions are called on the GameMain thread only.

namespace camera_aim {

// Slaves the local player's aiming rotation to the active camera Front while aiming.
// Called once per logic frame and again after CGame::Process so the direction used by
// the shot is always the direction the camera is looking at.
void syncLocalAimToCamera();

// Optional per-frame diagnostics (camera yaw/pitch, front vector, ped heading, aim
// heading, look input and whether the engine moved the camera on its own).
// Also enabled by the desktop input menu "log input" switch; off by default.
void setDiagnosticsEnabled(bool enabled);

} // namespace camera_aim
