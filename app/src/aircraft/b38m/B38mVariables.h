#pragma once

#include <string_view>

namespace vc::b38m {

/**
 * Variables of the Asobo 737 MAX 8 read by the crew (names as subscribed, see B38mModule::variables). Only standard
 * simulation variables for now: the input events (B:) of the aircraft will refine them once dumped from the simulator.
 */
namespace var {

inline constexpr std::string_view OnGround = "A:SIM ON GROUND";
inline constexpr std::string_view IndicatedAirspeed = "A:AIRSPEED INDICATED";
inline constexpr std::string_view GroundSpeed = "A:GROUND VELOCITY";
inline constexpr std::string_view VerticalSpeed = "A:VERTICAL SPEED";
inline constexpr std::string_view RadioAltitude = "A:PLANE ALT ABOVE GROUND MINUS CG";
inline constexpr std::string_view IndicatedAltitude = "A:INDICATED ALTITUDE";
inline constexpr std::string_view SelectedAltitude = "A:AUTOPILOT ALTITUDE LOCK VAR";
inline constexpr std::string_view Heading = "A:PLANE HEADING DEGREES MAGNETIC";

inline constexpr std::string_view GearHandleDown = "A:GEAR HANDLE POSITION";
/** 0 UP, 1, 2, 5, 10, 15, 25, 30, 40 → 0 to 8 */
inline constexpr std::string_view FlapsHandleIndex = "A:FLAPS HANDLE INDEX";
inline constexpr std::string_view SpeedbrakeArmed = "A:SPOILERS ARMED";
/** 0 to 100 */
inline constexpr std::string_view SpeedbrakeHandle = "A:SPOILERS HANDLE POSITION";
inline constexpr std::string_view ParkingBrake = "A:BRAKE PARKING POSITION";

inline constexpr std::string_view Throttle1 = "A:GENERAL ENG THROTTLE LEVER POSITION:1";
inline constexpr std::string_view Throttle2 = "A:GENERAL ENG THROTTLE LEVER POSITION:2";
inline constexpr std::string_view Engine1Combustion = "A:GENERAL ENG COMBUSTION:1";
inline constexpr std::string_view Engine2Combustion = "A:GENERAL ENG COMBUSTION:2";
inline constexpr std::string_view Engine1Starter = "A:GENERAL ENG STARTER:1";
inline constexpr std::string_view Engine2Starter = "A:GENERAL ENG STARTER:2";
inline constexpr std::string_view Engine1N2 = "A:TURB ENG N2:1";
inline constexpr std::string_view Engine2N2 = "A:TURB ENG N2:2";
inline constexpr std::string_view Engine1Reverser = "A:TURB ENG REVERSE NOZZLE PERCENT:1";
inline constexpr std::string_view Engine2Reverser = "A:TURB ENG REVERSE NOZZLE PERCENT:2";
inline constexpr std::string_view ApuRpm = "A:APU PCT RPM";

inline constexpr std::string_view BeaconLight = "A:LIGHT BEACON";
inline constexpr std::string_view StrobeLight = "A:LIGHT STROBE";
inline constexpr std::string_view LandingLight = "A:LIGHT LANDING";
inline constexpr std::string_view TaxiLight = "A:LIGHT TAXI";
inline constexpr std::string_view ProbeHeat = "A:PITOT HEAT";
inline constexpr std::string_view SeatBelts = "A:CABIN SEATBELTS ALERT SWITCH";
/** 0 off, 1 standby, 2 test, 3 on, 4 alt */
inline constexpr std::string_view Transponder = "A:TRANSPONDER STATE:1";
inline constexpr std::string_view FuelQuantity = "A:FUEL TOTAL QUANTITY WEIGHT";
inline constexpr std::string_view EngineAntiIce = "A:ENG ANTI ICE:1";
/** Altimeter setting of the captain, in hectopascals */
inline constexpr std::string_view Qnh = "A:KOHLSMAN SETTING MB:1";

/** Flight controls of the pilot flying, -1 to 1 */
inline constexpr std::string_view YokeY = "A:YOKE Y POSITION";
inline constexpr std::string_view YokeX = "A:YOKE X POSITION";
inline constexpr std::string_view RudderPedal = "A:RUDDER PEDAL POSITION";

inline constexpr std::string_view LocalizerReceived = "A:NAV HAS LOCALIZER:1";
inline constexpr std::string_view GlideslopeReceived = "A:NAV HAS GLIDE SLOPE:1";
/** -127 to 127 (full scale) */
inline constexpr std::string_view LocalizerDeviation = "A:NAV CDI:1";
inline constexpr std::string_view GlideslopeDeviation = "A:NAV GSI:1";

/** V speeds of the FMC (Asobo airliners) */
inline constexpr std::string_view V1 = "L:AIRLINER_V1_SPEED";
inline constexpr std::string_view VR = "L:AIRLINER_VR_SPEED";
inline constexpr std::string_view V2 = "L:AIRLINER_V2_SPEED";

/** Option of the module: index of the SSR policy, 0 VATSIM, 1 IVAO */
inline constexpr std::string_view SsrPolicy = "VC:OPTION:ssrPolicy";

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

/** Index of a flaps setting in degrees (1, 5, 15, 30...), -1 if not a 737 setting */
int indexOf(double degrees);
/** Degrees of a flaps index */
int degreesOf(int index);

}  // namespace flaps

/** Briefing fields read by the SOP (numeric values), see B38mBriefing */
namespace briefed {

inline constexpr const char* TakeoffFlaps = "flaps";
inline constexpr const char* LandingFlaps = "flaps";
inline constexpr const char* Autobrake = "autobrake";

}  // namespace briefed

}  // namespace vc::b38m
