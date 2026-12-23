#pragma once

#ifdef ESP_PLATFORM
#include "sdkconfig.h"
#endif

#if __has_include("secrets.h")
#include "secrets.h"
#endif

#ifndef STEALTHMESH_ENABLE_LEGACY
#ifdef CONFIG_STEALTHMESH_ENABLE_LEGACY
#define STEALTHMESH_ENABLE_LEGACY 1
#else
#define STEALTHMESH_ENABLE_LEGACY 0
#endif
#endif
#if STEALTHMESH_ENABLE_LEGACY != 0 && STEALTHMESH_ENABLE_LEGACY != 1
#error "STEALTHMESH_ENABLE_LEGACY must be 0 or 1"
#endif
#if defined(STEALTHMESH_PROFILE_RELEASE) && STEALTHMESH_ENABLE_LEGACY
#error "Unsafe legacy radio and HTTP service are forbidden in release profile"
#endif

#if !defined(CYBER_LINK_433_MASTER_PASS) && defined(STEALTHMESH_MASTER_PASS)
#define CYBER_LINK_433_MASTER_PASS STEALTHMESH_MASTER_PASS
#endif
#if STEALTHMESH_ENABLE_LEGACY
#ifndef CYBER_LINK_433_MASTER_PASS
#error "Legacy mode requires a local development master secret"
#endif
#ifndef STEALTHMESH_WIFI_PASS
#error "Legacy mode requires a local development Wi-Fi password"
#endif
#else
// Empty values are never used: app_main returns before radio or Wi-Fi init.
#ifndef CYBER_LINK_433_MASTER_PASS
#define CYBER_LINK_433_MASTER_PASS ""
#endif
#ifndef STEALTHMESH_WIFI_PASS
#define STEALTHMESH_WIFI_PASS ""
#endif
#endif

#ifndef STEALTHMESH_DEVICE_ID
#define STEALTHMESH_DEVICE_ID "Device_A"
#endif
#ifndef STEALTHMESH_PEER_ID
#define STEALTHMESH_PEER_ID "Device_B"
#endif

#ifndef STEALTHMESH_C6_ENABLE_STM32_TRANSPORT
#ifdef CONFIG_STEALTHMESH_C6_ENABLE_STM32_TRANSPORT
#define STEALTHMESH_C6_ENABLE_STM32_TRANSPORT 1
#else
#define STEALTHMESH_C6_ENABLE_STM32_TRANSPORT 0
#endif
#endif
#if STEALTHMESH_C6_ENABLE_STM32_TRANSPORT != 0 && STEALTHMESH_C6_ENABLE_STM32_TRANSPORT != 1
#error "STEALTHMESH_C6_ENABLE_STM32_TRANSPORT must be 0 or 1"
#endif

// Chat node id on ESP32-C6: 1 on the first device, 2 on the second.
#ifndef STEALTHMESH_C6_NODE_ID
#ifdef CONFIG_STEALTHMESH_C6_NODE_ID
#define STEALTHMESH_C6_NODE_ID CONFIG_STEALTHMESH_C6_NODE_ID
#else
#define STEALTHMESH_C6_NODE_ID 1
#endif
#endif
#if STEALTHMESH_C6_NODE_ID != 1 && STEALTHMESH_C6_NODE_ID != 2
#error "STEALTHMESH_C6_NODE_ID must be 1 or 2"
#endif

// Bench lab mode for 0.01mm physical tamper bring-up: reports tamper events without
// wiping NVS on dev builds; strictly forbidden in release builds.
#ifndef STEALTHMESH_TAMPER_LAB_MODE
#ifdef CONFIG_STEALTHMESH_TAMPER_LAB_MODE
#define STEALTHMESH_TAMPER_LAB_MODE 1
#elif defined(STEALTHMESH_PROFILE_RELEASE)
#define STEALTHMESH_TAMPER_LAB_MODE 0
#else
#define STEALTHMESH_TAMPER_LAB_MODE 1
#endif
#endif
#if STEALTHMESH_TAMPER_LAB_MODE != 0 && STEALTHMESH_TAMPER_LAB_MODE != 1
#error "STEALTHMESH_TAMPER_LAB_MODE must be 0 or 1"
#endif
#if defined(STEALTHMESH_PROFILE_RELEASE) && STEALTHMESH_TAMPER_LAB_MODE
#error "Tamper lab bypass mode is forbidden in release profile"
#endif

#if defined(STEALTHMESH_PROFILE_RELEASE)
#define STEALTHMESH_PROFILE_NAME "release"
#elif defined(STEALTHMESH_PROFILE_STAGING)
#define STEALTHMESH_PROFILE_NAME "staging"
#else
#define STEALTHMESH_PROFILE_NAME "dev"
#endif