#pragma once

// Optional, unsafe legacy mode only. Default builds need no secrets.h.
// Copy beside this file to secrets.h; replace BOTH values and enable legacy.
// Never commit secrets.h or reuse a production credential here.
#define STEALTHMESH_ENABLE_LEGACY 0
#define CYBER_LINK_433_MASTER_PASS "replace-with-a-unique-development-secret"
#define STEALTHMESH_WIFI_PASS "replace-with-a-unique-wifi-password"

// Swap these on the second node. IDs are labels, not authenticated identities.
#define STEALTHMESH_DEVICE_ID "Device_A"
#define STEALTHMESH_PEER_ID "Device_B"