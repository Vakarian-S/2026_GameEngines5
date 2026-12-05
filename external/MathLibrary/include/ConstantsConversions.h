#ifndef CONTSTANTSCONVERSIONS_H
#define CONTSTANTSCONVERSIONS_H

#include <numbers>

namespace MATH
{
	/** Pi as a float, rounded correctly by the standard library */
	inline constexpr float kPi = std::numbers::pi_v<float>;
	/** Multiply an angle in degrees by this to get radians */
	inline constexpr float kDegreesToRadians = kPi / 180.0f;
	/** Multiply an angle in radians by this to get degrees */
	inline constexpr float kRadiansToDegrees = 180.0f / kPi;
	/** 1.0x10-7 is very small in "float" precision (IEEE 754). */
	inline constexpr float kVerySmall = 1.0e-7f;
	/** Threshold used to treat a float value as being effectively equal to 1.0f */
	inline constexpr float kVeryCloseToOne = 0.9999f;
}
#endif