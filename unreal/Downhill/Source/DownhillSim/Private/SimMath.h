#pragma once
#include <algorithm>
#include <cmath>

namespace DownhillSim {
inline double smoothstep(double a, double b, double x) {
    const double t = std::clamp((x - a) / (b - a), 0.0, 1.0);
    return t * t * (3 - 2 * t);
}
inline int sign(double x) { return (x > 0) - (x < 0); }
inline constexpr double CrrTrail = 0.012, CrrOff = 0.03;
inline constexpr double MuTrail = 0.65, MuOff = 0.5;
inline constexpr double Shoulder = 4, ShoulderBlend = 4, OutOfBounds = 24;
inline constexpr double BikeRadius = 0.35, CoffeeTime = 8, EnergyTime = 30;
}
