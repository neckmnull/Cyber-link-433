#pragma once

// `dev` is for an open bench: the sensor of the case only reports. `release` erases the keys, so it belongs into an
// assembled case only.
#ifdef STEALTHMESH_PROFILE_RELEASE
#define STEALTHMESH_TAMPER_LAB_MODE 0
#define STEALTHMESH_PROFILE_NAME "release"
#else
#define STEALTHMESH_TAMPER_LAB_MODE 1
#define STEALTHMESH_PROFILE_NAME "dev"
#endif
