#pragma once

// AirSim's bundled Eigen 3.3.7 still references std::result_of. This must be
// visible before libc++ headers are parsed, so the module uses a local PCH just
// like the AirSim module itself.
#ifndef _LIBCPP_ENABLE_CXX20_REMOVED_TYPE_TRAITS
#define _LIBCPP_ENABLE_CXX20_REMOVED_TYPE_TRAITS 1
#endif

// AirSim's public Unreal headers also rely on broad Engine declarations.
#include "Engine.h"
