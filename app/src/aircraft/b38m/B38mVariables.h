#pragma once

#include <string_view>

namespace vc::b38m {

/** Variables of the Asobo 737 MAX 8 read by the crew (names as subscribed, see B38mModule::variables) */
namespace var {

inline constexpr std::string_view OnGround = "A:SIM ON GROUND";
inline constexpr std::string_view IndicatedAirspeed = "A:AIRSPEED INDICATED";
inline constexpr std::string_view GroundSpeed = "A:GROUND VELOCITY";
inline constexpr std::string_view VerticalSpeed = "A:VERTICAL SPEED";
inline constexpr std::string_view RadioAltitude = "A:PLANE ALT ABOVE GROUND MINUS CG";
inline constexpr std::string_view IndicatedAltitude = "A:INDICATED ALTITUDE";
inline constexpr std::string_view GearHandleDown = "A:GEAR HANDLE POSITION";
/** 0 UP, 1, 2, 5, 10, 15, 25, 30, 40 → 0 to 8 */
inline constexpr std::string_view FlapsHandleIndex = "A:FLAPS HANDLE INDEX";
inline constexpr std::string_view ParkingBrake = "A:BRAKE PARKING POSITION";
inline constexpr std::string_view Throttle1 = "A:GENERAL ENG THROTTLE LEVER POSITION:1";
inline constexpr std::string_view Throttle2 = "A:GENERAL ENG THROTTLE LEVER POSITION:2";
inline constexpr std::string_view Engine1Combustion = "A:GENERAL ENG COMBUSTION:1";
inline constexpr std::string_view Engine2Combustion = "A:GENERAL ENG COMBUSTION:2";
/** V speeds of the FMC (Asobo airliners) */
inline constexpr std::string_view V1 = "L:AIRLINER_V1_SPEED";
inline constexpr std::string_view VR = "L:AIRLINER_VR_SPEED";
inline constexpr std::string_view V2 = "L:AIRLINER_V2_SPEED";

}  // namespace var

/** Flaps handle positions of the 737 MAX, index of A:FLAPS HANDLE INDEX */
namespace flaps {

inline constexpr int Up = 0;
inline constexpr int One = 1;
inline constexpr int Two = 2;
inline constexpr int Five = 3;
inline constexpr int Ten = 4;
inline constexpr int Fifteen = 5;
inline constexpr int TwentyFive = 6;
inline constexpr int Thirty = 7;
inline constexpr int Forty = 8;

}  // namespace flaps

}  // namespace vc::b38m
