#pragma once
// BMO local settings. Copy this file to "LocalConfig.h" in the same folder and fill it in, or
// keep the LocalConfig.h you already have (older ones with extra lines still work).
// Never share the filled file or paste its values anywhere: it holds your Wi-Fi password and
// the robot's device token. LocalConfig.h is ignored by git.
static const char BMO_WIFI_SSID[] = "";
static const char BMO_WIFI_PASSWORD[] = "";
static const char BMO_DEVICE_TOKEN[] = "";  // the robot's own revocable gateway token (NOT a Groq/AI key)
static const char BMO_GATEWAY[] = "https://robot-gateway.vercel.app";
static const char BMO_CAMERA_URL[] = "";       // http://192.168.x.x (shown by the camera's Serial Monitor)
static const char BMO_CAMERA_PASSWORD[] = "";  // the same 12+ character password as in BMO_Camera.ino
// false = the wheels can never be driven (everything else works).
static const bool BMO_MOTOR_TEST_ENABLED = true;
