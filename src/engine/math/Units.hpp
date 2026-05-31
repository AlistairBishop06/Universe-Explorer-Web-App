#pragma once

#include "engine/core/Types.hpp"

namespace oc::units {

inline constexpr double meter = 1.0;
inline constexpr double kilometer = 1000.0 * meter;
inline constexpr double astronomicalUnit = 149'597'870'700.0 * meter;
inline constexpr double lightSecond = 299'792'458.0 * meter;
inline constexpr double lightYear = 9'460'730'472'580'800.0 * meter;
inline constexpr double parsec = 3.261563777 * lightYear;

inline constexpr double solarMassKg = 1.98847e30;
inline constexpr double solarRadiusMeters = 695'700'000.0;
inline constexpr double solarLuminosityWatts = 3.828e26;

inline constexpr double earthMassKg = 5.9722e24;
inline constexpr double earthRadiusMeters = 6'371'000.0;

inline constexpr double gravitationalConstant = 6.67430e-11;
inline constexpr double secondsPerDay = 86'400.0;
inline constexpr double secondsPerYear = 365.25 * secondsPerDay;

} // namespace oc::units

