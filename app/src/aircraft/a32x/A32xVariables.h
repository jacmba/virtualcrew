#pragma once

#include <string_view>

namespace vc::a32x {

/**
 * Variables of the Fenix A320 family V3. Stock "A:" variables are used where the Fenix drives them (position, speeds,
 * altitudes, gear, weights, fuel, engines); the cockpit switches are Fenix L-vars ("L:S_..." switches, "L:E_..." encoders,
 * "L:I_..." indicator lamps, "L:N_..." numeric values). Plain SimConnect writes work on them (verified live).
 *
 * Momentary push buttons are PRESS COUNTERS: a press writes the current value + 1 (CockpitAction::stepVariable), so the
 * counter must be subscribed to. Position switches are written with their target value.
 *
 * Names marked "unverified" come from the research notes and have not been confirmed against the simulator.
 */
namespace var {

// --- stock ---------------------------------------------------------------------------------------------------------
inline constexpr std::string_view OnGround = "A:SIM ON GROUND";
inline constexpr std::string_view IndicatedAirspeed = "A:AIRSPEED INDICATED";
inline constexpr std::string_view GroundSpeed = "A:GROUND VELOCITY";
inline constexpr std::string_view VerticalSpeed = "A:VERTICAL SPEED";
inline constexpr std::string_view RadioAltitude = "A:PLANE ALT ABOVE GROUND MINUS CG";
inline constexpr std::string_view IndicatedAltitude = "A:INDICATED ALTITUDE";
inline constexpr std::string_view PressureAltitude = "A:PRESSURE ALTITUDE";
inline constexpr std::string_view GearPosition = "A:GEAR POSITION:0";
inline constexpr std::string_view Pitch = "A:PLANE PITCH DEGREES";
inline constexpr std::string_view Bank = "A:PLANE BANK DEGREES";
inline constexpr std::string_view TotalWeight = "A:TOTAL WEIGHT";
inline constexpr std::string_view Engine1N1 = "A:TURB ENG N1:1";
inline constexpr std::string_view Engine2N1 = "A:TURB ENG N1:2";
inline constexpr std::string_view Engine1N2 = "A:TURB ENG N2:1";
inline constexpr std::string_view Engine2N2 = "A:TURB ENG N2:2";
inline constexpr std::string_view Engine1Combustion = "A:GENERAL ENG COMBUSTION:1";
inline constexpr std::string_view Engine2Combustion = "A:GENERAL ENG COMBUSTION:2";
inline constexpr std::string_view Qnh = "A:KOHLSMAN SETTING MB:1";
inline constexpr std::string_view FuelQuantity = "A:FUEL TOTAL QUANTITY WEIGHT";
/** Ground spoilers, percent. Unverified: the Fenix may not drive the stock spoiler simvar */
inline constexpr std::string_view SpoilersLeft = "A:SPOILERS LEFT POSITION";
/** Thrust reversers, percent deployed. Unverified: the Fenix may not drive the stock reverser simvar */
inline constexpr std::string_view Reverser1 = "A:TURB ENG REVERSE NOZZLE PERCENT:1";
inline constexpr std::string_view Reverser2 = "A:TURB ENG REVERSE NOZZLE PERCENT:2";
/** Control surfaces, -1..+1 (percent over 100). Unverified signs: elevator + is down, aileron + is right, rudder + is right */
inline constexpr std::string_view ElevatorPosition = "A:ELEVATOR POSITION";
inline constexpr std::string_view AileronPosition = "A:AILERON POSITION";
inline constexpr std::string_view RudderPosition = "A:RUDDER POSITION";

// --- identity / gate -----------------------------------------------------------------------------------------------
/** 1 A318, 2 A319, 3 A320, 4 A321: 1..4 once the Fenix has finished loading ("Fenix ready"), 0 before */
inline constexpr std::string_view AircraftType = "L:N_CONFIG_AIRCRAFT_TYPE";

// --- external lights ------------------------------------------------------------------------------------------------
/** 0 OFF, 1 AUTO, 2 ON */
inline constexpr std::string_view Strobe = "L:S_OH_EXT_LT_STROBE";
inline constexpr std::string_view Beacon = "L:S_OH_EXT_LT_BEACON";          // 0 OFF, 1 ON
inline constexpr std::string_view WingLights = "L:S_OH_EXT_LT_WING";         // 0 OFF, 1 ON
inline constexpr std::string_view RunwayTurnoff = "L:S_OH_EXT_LT_RWY_TURNOFF";  // 0 OFF, 1 ON
inline constexpr std::string_view LandingLeft = "L:S_OH_EXT_LT_LANDING_L";   // 0 RETRACT, 1 OFF, 2 ON
inline constexpr std::string_view LandingRight = "L:S_OH_EXT_LT_LANDING_R";
inline constexpr std::string_view NoseLight = "L:S_OH_EXT_LT_NOSE";          // 0 OFF, 1 TAXI, 2 T.O.
inline constexpr std::string_view NavLogo = "L:S_OH_EXT_LT_NAV_LOGO";        // 0, 1, 2
inline constexpr std::string_view Signs = "L:S_OH_SIGNS";                    // 0 OFF, 1 ON
inline constexpr std::string_view DomeLight = "L:S_OH_INT_LT_DOME";          // 0, 1, 2

// --- systems --------------------------------------------------------------------------------------------------------
inline constexpr std::string_view Irs1 = "L:S_OH_NAV_IR1_MODE";              // 0 OFF, 1 NAV
inline constexpr std::string_view Irs2 = "L:S_OH_NAV_IR2_MODE";
inline constexpr std::string_view Irs3 = "L:S_OH_NAV_IR3_MODE";
inline constexpr std::string_view EngineMode = "L:S_ENG_MODE";               // 0 CRANK, 1 NORM, 2 IGN/START
inline constexpr std::string_view EngineMaster1 = "L:S_ENG_MASTER_1";        // 0 OFF, 1 ON
inline constexpr std::string_view EngineMaster2 = "L:S_ENG_MASTER_2";
inline constexpr std::string_view Battery1 = "L:S_OH_ELEC_BAT1";             // unverified
inline constexpr std::string_view Battery2 = "L:S_OH_ELEC_BAT2";             // 0 OFF, 1 AUTO (seen 0 -> 1)
inline constexpr std::string_view ApuMaster = "L:S_OH_ELEC_APU_MASTER";      // 0 OFF, 1 ON (latching pushbutton, seen 0 -> 1)
inline constexpr std::string_view ApuBleed = "L:S_OH_PNEUMATIC_APU_BLEED";   // 0 OFF, 1 ON (latching pushbutton, seen 0 -> 1)
/** Transponder panel, unverified order: S_XPDR_MODE is the TCAS selector 0 STBY, 1 TA, 2 TA/RA (label order) */
inline constexpr std::string_view TcasMode = "L:S_XPDR_MODE";
/** Weather radar predictive windshear: 0 OFF, 1 AUTO (label order, unverified) */
inline constexpr std::string_view PredictiveWindshear = "L:S_WR_PRED_WS";
/** Gear lever: 0 UP, 1 DOWN. UNVERIFIED (the research says the 0/1 order is not confirmed, the lever was not probed) */
inline constexpr std::string_view GearLever = "L:S_MIP_GEAR";
inline constexpr std::string_view FuelPumps[] = {"L:S_OH_FUEL_LEFT_1", "L:S_OH_FUEL_LEFT_2", "L:S_OH_FUEL_RIGHT_1",
                                                "L:S_OH_FUEL_RIGHT_2", "L:S_OH_FUEL_CENTER_1",
                                                "L:S_OH_FUEL_CENTER_2"};     // unverified
inline constexpr std::string_view Pack1 = "L:S_OH_PNEUMATIC_PACK_1";        // unverified
inline constexpr std::string_view Pack2 = "L:S_OH_PNEUMATIC_PACK_2";        // unverified
inline constexpr std::string_view ApuStart = "L:S_OH_ELEC_APU_START";        // press counter
inline constexpr std::string_view ParkingBrake = "L:S_MIP_PARKING_BRAKE";    // 1 set
inline constexpr std::string_view Flaps = "L:S_FC_FLAPS";                    // 0..4 (UP, 1, 2, 3, FULL), writing moves the lever
inline constexpr std::string_view Speedbrake = "L:A_FC_SPEEDBRAKE";          // 0 ARMED, 1 RET, >1 deployed
inline constexpr std::string_view ThrottleLeft = "L:A_FC_THROTTLE_LEFT_INPUT";   // 2 IDLE, 3 CL, 4 FLX/MCT, 5 TOGA
inline constexpr std::string_view ThrottleRight = "L:A_FC_THROTTLE_RIGHT_INPUT";
inline constexpr std::string_view Autobrake[] = {"L:S_MIP_AUTOBRAKE_LO", "L:S_MIP_AUTOBRAKE_MED",
                                                 "L:S_MIP_AUTOBRAKE_MAX"};   // press counters
/** Autobrake pushbutton lamps (L = ON light), unverified names */
inline constexpr std::string_view AutobrakeLamp[] = {"L:I_MIP_AUTOBRAKE_LO_L", "L:I_MIP_AUTOBRAKE_MED_L",
                                                     "L:I_MIP_AUTOBRAKE_MAX_L"};
inline constexpr std::string_view EcamTo = "L:S_ECAM_TO";                    // press counter (T.O. CONFIG test)
inline constexpr std::string_view MasterWarningCapt = "L:I_MIP_MASTER_WARNING_CAPT";
inline constexpr std::string_view MasterCautionCapt = "L:I_MIP_MASTER_CAUTION_CAPT";
inline constexpr std::string_view MasterWarningFo = "L:I_MIP_MASTER_WARNING_FO";
inline constexpr std::string_view MasterCautionFo = "L:I_MIP_MASTER_CAUTION_FO";

// --- FCU / performance ----------------------------------------------------------------------------------------------
inline constexpr std::string_view FcuAltitude = "L:N_FCU_ALTITUDE";
inline constexpr std::string_view PerfV1 = "L:N_MISC_PERF_TO_V1";
inline constexpr std::string_view PerfVr = "L:N_MISC_PERF_TO_VR";
inline constexpr std::string_view PerfV2 = "L:N_MISC_PERF_TO_V2";
inline constexpr std::string_view Ap1 = "L:S_FCU_AP1";                         // press counter
inline constexpr std::string_view FlightDirector1 = "L:S_FCU_EFIS1_FD";        // press counter
inline constexpr std::string_view FlightDirector2 = "L:S_FCU_EFIS2_FD";

// --- modules options ------------------------------------------------------------------------------------------------
inline constexpr std::string_view SsrPolicy = "VC:OPTION:ssrPolicy";

}  // namespace var

// --- briefing -------------------------------------------------------------------------------------------------------
/**
 * Fields of the briefings read by the SOP (numeric, "VC:BRIEFING:<kind>:<key>", see domain::briefingVariable). The
 * takeoff and approach briefings must publish them under these keys.
 */
namespace briefed {
/** Takeoff briefing: V1, VR, V2 in knots (default: the values of the MCDU, N_MISC_PERF_TO_V1/VR/V2) */
inline constexpr const char* V1 = "v1";
inline constexpr const char* Vr = "vr";
inline constexpr const char* V2 = "v2";
/** Takeoff briefing: takeoff configuration as the flaps lever position: 1 (CONF 1+F), 2 or 3 */
inline constexpr const char* TakeoffConf = "conf";
/** Takeoff briefing: packs OFF for the takeoff (1) or ON (0, default) */
inline constexpr const char* PacksOff = "packsOff";
/** Approach briefing: landing configuration as the flaps lever position: 3 (CONF 3) or 4 (CONF FULL, default) */
inline constexpr const char* LandingConf = "conf";
/** Approach briefing: landing autobrake 1 LO, 2 MED, 3 MAX (none: not touched) */
inline constexpr const char* Autobrake = "autobrake";
/** Approach briefing: last flight of the day, 1 (the aircraft is secured) or 0 */
inline constexpr const char* LastFlight = "lastFlight";
}  // namespace briefed

/** Position values of the Fenix switches */
namespace position {
inline constexpr int Off = 0;
inline constexpr int On = 1;
inline constexpr int StrobeAuto = 1;
inline constexpr int StrobeOn = 2;
inline constexpr int LandingRetract = 0;
inline constexpr int LandingOff = 1;
inline constexpr int LandingOn = 2;
inline constexpr int NoseTaxi = 1;
inline constexpr int NoseTakeoff = 2;
inline constexpr int IrsNav = 1;
inline constexpr int EngineModeNormal = 1;
}  // namespace position

/** Flaps lever of the Fenix: S_FC_FLAPS */
namespace flaps {
inline constexpr int Up = 0;
inline constexpr int One = 1;
inline constexpr int Two = 2;
inline constexpr int Three = 3;
inline constexpr int Full = 4;
}  // namespace flaps

}  // namespace vc::a32x
