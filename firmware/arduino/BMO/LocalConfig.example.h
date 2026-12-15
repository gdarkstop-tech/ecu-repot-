#pragma once
// Fill locally. Never share this file after adding credentials.
static const char BMO_WIFI_SSID[] = "";
static const char BMO_WIFI_PASSWORD[] = "";
static const char BMO_DEVICE_TOKEN[] = ""; // existing revocable robot token, NOT Groq key
static const char BMO_GATEWAY[] = "https://robot-gateway.vercel.app";
static const char BMO_CAMERA_URL[] = ""; // http://192.168.x.x (camera IP)
static const char BMO_CAMERA_PASSWORD[] = ""; // same unique local password as camera sketch
// Gateway transport is configurable because the deployed OpenAPI could not be retrieved.
static const char BMO_AUDIO_CONTENT_TYPE[] = "application/octet-stream";
static const char BMO_AUTH_HEADER[] = "Authorization";
static const char BMO_AUTH_PREFIX[] = "Bearer ";
static const bool BMO_SEND_WAV = false;
// Verify controller report and stick directions with PADSTATUS, wheels lifted, before ARM.
static const bool BMO_MOTOR_TEST_ENABLED = true;
