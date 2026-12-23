// Forced into security_core.cpp instead of the system generator: one seed always gives the same run.
#pragma once

#include <random>

namespace std {
struct sim_random_device {
    unsigned operator()();
};
} // namespace std
#define random_device sim_random_device
