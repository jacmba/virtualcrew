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
/** Left and right wing tanks, gallons (only compared with each other for "balanced"). Unverified: the Fenix may not drive them */
inline constexpr std::string_view FuelLeftMain = "A:FUEL TANK LEFT MAIN QUANTITY";
inline constexpr std::string_view FuelRightMain = "A:FUEL TANK RIGHT MAIN QUANTITY";
/** Ground spoilers, percent. Unverified: the Fenix may not drive the stock spoiler simvar */
inline constexpr std::string_view SpoilersLeft = "A:SPOILERS LEFT POSITION";
/** Thrust reversers, percent deployed. Unverified: the Fenix may not drive the stock reverser simvar */
inline constexpr std::string_view Reverser1 = "A:TURB ENG REVERSE NOZZLE PERCENT:1";
inline constexpr std::string_view Reverser2 = "A:TURB ENG REVERSE NOZZLE PERCENT:2";
/** Brake pedals, 0..1 (percent over 100). UNVERIFIED: the Fenix may not drive the stock brake position simvars */
inline constexpr std::string_view BrakeLeft = "A:BRAKE LEFT POSITION";
inline constexpr std::string_view BrakeRight = "A:BRAKE RIGHT POSITION";
/** The same per wheel group (EX1), another way to see the pedals if the first one stays at zero. UNVERIFIED */
inline constexpr std::string_view BrakeLeftEx1 = "A:BRAKE LEFT POSITION EX1";
inline constexpr std::string_view BrakeRightEx1 = "A:BRAKE RIGHT POSITION EX1";
/** Control surfaces, -1..+1 (percent over 100). Unverified signs: elevator + is down, aileron + is right, rudder + is right */
inline constexpr std::string_view ElevatorPosition = "A:ELEVATOR POSITION";
inline constexpr std::string_view AileronPosition = "A:AILERON POSITION";
inline constexpr std::string_view RudderPosition = "A:RUDDER POSITION";

/** Dusk or night: 0 dawn, 1 day, 2 dusk, 3 night (the same simulation variable as the 737 module) */
inline constexpr std::string_view TimeOfDay = "E:TIME OF DAY";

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
inline constexpr std::string_view Signs = "L:S_OH_SIGNS";                    // SEAT BELTS: 0 OFF, 1 ON
/** NO SMOKING selector, 3 positions. Unverified order: 0 OFF, 1 AUTO, 2 ON (the research notes the order as to be confirmed) */
inline constexpr std::string_view SignsSmoking = "L:S_OH_SIGNS_SMOKING";
inline constexpr std::string_view DomeLight = "L:S_OH_INT_LT_DOME";          // 0, 1, 2
/** CALLS ALL pushbutton (flight attendant call, the chime in the cabin): press counter, +1 pressed and +1 released (seen) */
inline constexpr std::string_view CallsAll = "L:S_OH_CALLS_ALL";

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
/**
 * Transponder panel. S_XPDR_MODE is the TCAS selector: 0 STBY, 1 TA, 2 TA/RA (label order, already used). Unverified.
 */
inline constexpr std::string_view TcasMode = "L:S_XPDR_MODE";
/** XPDR operation selector, 3 positions: 0 STBY, 1 AUTO, 2 ON (position count confirmed in the probe, labels documented only) */
inline constexpr std::string_view XpdrOperation = "L:S_XPDR_OPERATION";
/** ALT RPTG switch: 1 ON, 0 OFF. GUESS, never probed */
inline constexpr std::string_view XpdrAltReporting = "L:S_XPDR_ALTREPORTING";
/**
 * Weather radar panel (all UNVERIFIED in the simulator: HubHop / msfs-blind-assist names and values only).
 * SYS selector: 0 SYS 1, 1 OFF, 2 SYS 2. PRED W/S: 0 OFF, 1 AUTO. MULTISCAN: 0 MAN, 1 AUTO. GCS: 1 AUTO, 0 OFF per HubHop
 * (msfs-blind-assist says momentary: it is only written to 1 when it reads 0).
 */
inline constexpr std::string_view WeatherRadarSys = "L:S_WR_SYS";
inline constexpr std::string_view PredictiveWindshear = "L:S_WR_PRED_WS";
inline constexpr std::string_view WeatherRadarMultiscan = "L:S_WR_MULTISCAN";
inline constexpr std::string_view WeatherRadarGcs = "L:S_WR_GCS";
/** Gear lever: 0 UP, 1 DOWN. UNVERIFIED (the research says the 0/1 order is not confirmed, the lever was not probed) */
inline constexpr std::string_view GearLever = "L:S_MIP_GEAR";
inline constexpr std::string_view FuelPumps[] = {"L:S_OH_FUEL_LEFT_1", "L:S_OH_FUEL_LEFT_2", "L:S_OH_FUEL_RIGHT_1",
                                                "L:S_OH_FUEL_RIGHT_2", "L:S_OH_FUEL_CENTER_1",
                                                "L:S_OH_FUEL_CENTER_2"};     // unverified
inline constexpr std::string_view Pack1 = "L:S_OH_PNEUMATIC_PACK_1";        // unverified
inline constexpr std::string_view Pack2 = "L:S_OH_PNEUMATIC_PACK_2";        // unverified
inline constexpr std::string_view ApuStart = "L:S_OH_ELEC_APU_START";        // press counter (a click: press + release, +2)
/** APU START pushbutton, AVAIL lamp (upper half): the APU is running and available. Unverified lamp name (pattern of EXT PWR) */
inline constexpr std::string_view ApuAvail = "L:I_OH_ELEC_APU_START_U";
/** Yellow electric hydraulic pump pushbutton, 1 = ON. Unverified */
inline constexpr std::string_view YellowElecPump = "L:S_OH_HYD_YELLOW_ELEC_PUMP";
/** Anti-ice pushbuttons, 1 = ON. Unverified */
inline constexpr std::string_view WingAntiIce = "L:S_OH_PNEUMATIC_WING_ANTI_ICE";
inline constexpr std::string_view Engine1AntiIce = "L:S_OH_PNEUMATIC_ENG1_ANTI_ICE";
inline constexpr std::string_view Engine2AntiIce = "L:S_OH_PNEUMATIC_ENG2_ANTI_ICE";
/**
 * Pedals of the captain and sidestick of the captain as the Fenix reads them (analogue inputs, names from the research notes,
 * UNVERIFIED in the simulator, scale assumed 0..1 for the pedals and -1..+1 for the sidestick). Read next to the stock surfaces.
 */
inline constexpr std::string_view FenixBrakeLeft = "L:N_FC_BRAKE_LEFT_CAPT";
inline constexpr std::string_view FenixBrakeRight = "L:N_FC_BRAKE_RIGHT_CAPT";
inline constexpr std::string_view SidestickPitch = "L:N_FC_SIDESTICK_CAPT_PITCH";
inline constexpr std::string_view SidestickRoll = "L:N_FC_SIDESTICK_CAPT_ROLL";
/** EXT PWR pushbutton: a press counter, momentary (the ground power is connected through the EFB or GSX) */
inline constexpr std::string_view ExtPwr = "L:S_OH_ELEC_EXT_PWR";
/** EXT PWR AVAIL lamp (upper half of the pushbutton): ground power connected. Unverified name and behaviour */
inline constexpr std::string_view ExtPwrAvail = "L:I_OH_ELEC_EXT_PWR_U";
/** EXT PWR ON lamp (lower half of the pushbutton): the aircraft is supplied by the ground power. Unverified name */
inline constexpr std::string_view ExtPwrOn = "L:I_OH_ELEC_EXT_PWR_L";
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
/**
 * Pushbuttons of the MIP (autobrake, GPWS) and the ECAM are CLICKED: one physical click adds +2 to the counter (the press and
 * the release each count, probe of the real Fenix), so a click writes the counter + 1 then + 2 (controls::click). A
 * counter that is odd is a click in progress: only +1 then.
 */
/** GPWS TERRAIN ON ND, first officer side (button and its ON lamp, 1 = ON). Names from HubHop / msfs-blind-assist, UNVERIFIED */
inline constexpr std::string_view TerrainOnNdFo = "L:S_MIP_GPWS_TERRAIN_ON_ND_FO";
inline constexpr std::string_view TerrainOnNdFoLamp = "L:I_MIP_GPWS_TERRAIN_ON_ND_FO_L";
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

// --- EFIS control panels, cleaned up in the after landing flow -----------------------------------------------------------
// The buttons are press counters (one click = + 2), the lamps (L:I_FCU_EFISn_*) tell whether the button is on. The FD and LS
// lamps of EFIS 1 are documented in docs/research/fenix-a32x-interface.md (not probed live); everything else here follows the
// same naming for the other buttons and for the EFIS 2 side, UNVERIFIED. The arrays go first officer (EFIS 2) then captain
// (EFIS 1), the order the flow works in.
inline constexpr std::string_view LampFd1 = "L:I_FCU_EFIS1_FD";
inline constexpr std::string_view LampFd2 = "L:I_FCU_EFIS2_FD";  // UNVERIFIED (pattern)
inline constexpr std::string_view Ls1 = "L:S_FCU_EFIS1_LS";
inline constexpr std::string_view Ls2 = "L:S_FCU_EFIS2_LS";      // UNVERIFIED (pattern)
inline constexpr std::string_view LampLs1 = "L:I_FCU_EFIS1_LS";
inline constexpr std::string_view LampLs2 = "L:I_FCU_EFIS2_LS";  // UNVERIFIED (pattern)

/** A pushbutton of an EFIS control panel and the lamp that shows it on */
struct EfisButton {
    std::string_view button;
    std::string_view lamp;
};
inline constexpr EfisButton FlightDirectors[] = {{FlightDirector2, LampFd2}, {FlightDirector1, LampFd1}};
inline constexpr EfisButton LocalizerScales[] = {{Ls2, LampLs2}, {Ls1, LampLs1}};
/** CSTR, WPT, VOR.D, NDB, ARPT of EFIS 2 then of EFIS 1: S_FCU_EFISn_<CSTR|WPT|VORD|NDB|ARPT> and I_FCU_EFISn_<same>. UNVERIFIED */
inline constexpr EfisButton EfisOptions[] = {
    {"L:S_FCU_EFIS2_CSTR", "L:I_FCU_EFIS2_CSTR"}, {"L:S_FCU_EFIS2_WPT", "L:I_FCU_EFIS2_WPT"},
    {"L:S_FCU_EFIS2_VORD", "L:I_FCU_EFIS2_VORD"}, {"L:S_FCU_EFIS2_NDB", "L:I_FCU_EFIS2_NDB"},
    {"L:S_FCU_EFIS2_ARPT", "L:I_FCU_EFIS2_ARPT"}, {"L:S_FCU_EFIS1_CSTR", "L:I_FCU_EFIS1_CSTR"},
    {"L:S_FCU_EFIS1_WPT", "L:I_FCU_EFIS1_WPT"},   {"L:S_FCU_EFIS1_VORD", "L:I_FCU_EFIS1_VORD"},
    {"L:S_FCU_EFIS1_NDB", "L:I_FCU_EFIS1_NDB"},   {"L:S_FCU_EFIS1_ARPT", "L:I_FCU_EFIS1_ARPT"},
};
/**
 * The ADF/VOR selectors of the two EFIS (the switches of the two needles on the ND): S_FCU_EFISn_NAV1 and _NAV2, 3 positions
 * VOR / OFF / ADF as on the real panel. UNVERIFIED: the values are not probed, OFF is taken as the middle one (position::EfisNavOff)
 */
inline constexpr std::string_view EfisNavSelectors[] = {"L:S_FCU_EFIS2_NAV1", "L:S_FCU_EFIS2_NAV2", "L:S_FCU_EFIS1_NAV1",
                                                        "L:S_FCU_EFIS1_NAV2"};

// --- FCU of the orders by voice (A32xAutoflight.h) ----------------------------------------------------------------------
// Confirmed live (docs/research/fenix-a32x-interface.md, write test): S_FCU_AP1 + 1 engaged AP1, E_FCU_SPEED + 1 raised the
// FCU speed. Everything else in this section is UNVERIFIED: the names come from the research notes (HubHop, msfs-blind-
// assist) and have not been tried in the simulator.
/** Encoders: +1 per detent, -1 the other way. Heading 1 degree, speed 1 kt (0.01 in Mach), altitude 100 ft (1000 ft with the scale at 1000), V/S 100 ft/min */
inline constexpr std::string_view EncoderSpeed = "L:E_FCU_SPEED";
inline constexpr std::string_view EncoderHeading = "L:E_FCU_HEADING";
inline constexpr std::string_view EncoderAltitude = "L:E_FCU_ALTITUDE";
inline constexpr std::string_view EncoderVerticalSpeed = "L:E_FCU_VS";
/** Push / pull of the knobs, counters: pull is + 1 (selected, open), push - 1 (managed), per the research notes. Unverified direction */
inline constexpr std::string_view KnobSpeed = "L:S_FCU_SPEED";
inline constexpr std::string_view KnobHeading = "L:S_FCU_HEADING";
inline constexpr std::string_view KnobAltitude = "L:S_FCU_ALTITUDE";
inline constexpr std::string_view KnobVerticalSpeed = "L:S_FCU_VERTICAL_SPEED";
/** Altitude scale switch: 0 = 100 ft, 1 = 1000 ft per detent */
inline constexpr std::string_view AltitudeScale = "L:S_FCU_ALTITUDE_SCALE";
/** Push buttons, press counters */
inline constexpr std::string_view Ap2 = "L:S_FCU_AP2";
inline constexpr std::string_view Athr = "L:S_FCU_ATHR";
inline constexpr std::string_view Loc = "L:S_FCU_LOC";
inline constexpr std::string_view Appr = "L:S_FCU_APPR";
inline constexpr std::string_view Exped = "L:S_FCU_EXPED";
/** SPD/MACH changeover, press counter */
inline constexpr std::string_view SpeedMach = "L:S_FCU_SPD_MACH";
/** Displayed values: speed (knots, or Mach in hundredths or as a fraction in Mach), heading, vertical speed (feet per minute) */
inline constexpr std::string_view FcuSpeed = "L:N_FCU_SPEED";
inline constexpr std::string_view FcuHeading = "L:N_FCU_HEADING";
inline constexpr std::string_view FcuVerticalSpeed = "L:N_FCU_VS";
/** Lamps, above 0.5 is lit */
inline constexpr std::string_view LampAp1 = "L:I_FCU_AP1";
inline constexpr std::string_view LampAp2 = "L:I_FCU_AP2";
inline constexpr std::string_view LampAthr = "L:I_FCU_ATHR";
/** Managed (dot lit) 1, selected 0 */
inline constexpr std::string_view SpeedManaged = "L:I_FCU_SPEED_MANAGED";
inline constexpr std::string_view HeadingManaged = "L:I_FCU_HEADING_MANAGED";
inline constexpr std::string_view AltitudeManaged = "L:I_FCU_ALTITUDE_MANAGED";
/** The speed window is in Mach */
inline constexpr std::string_view MachMode = "L:I_FCU_MACH_MODE";
/** The vertical speed window shows dashes (V/S not selected) */
inline constexpr std::string_view VerticalSpeedDashed = "L:B_FCU_VERTICALSPEED_DASHED";
/**
 * Barometric reference (EFIS). The STD buttons are relative counters: pull (STD) is the counter + 1, push (QNH) the counter
 * - 1. The QNH lamp reads 1 in QNH, 0 in STD (confirmed for EFIS 1, the EFIS 2 name follows the pattern). In this Fenix build
 * the first officer's baro follows the captain's: the lamp is read before a pull or a push.
 */
inline constexpr std::string_view Efis1BaroStd = "L:S_FCU_EFIS1_BARO_STD";
inline constexpr std::string_view Efis2BaroStd = "L:S_FCU_EFIS2_BARO_STD";
inline constexpr std::string_view Efis1Qnh = "L:I_FCU_EFIS1_QNH";
inline constexpr std::string_view Efis2Qnh = "L:I_FCU_EFIS2_QNH";
/** The QNH setting in hPa (integer), still showing the QNH value while the display is in STD */
inline constexpr std::string_view Efis1BaroHpa = "L:N_FCU_EFIS1_BARO_HPA";
inline constexpr std::string_view Efis2BaroHpa = "L:N_FCU_EFIS2_BARO_HPA";
/** Unit of the EFIS 1 baro: 1 hPa, 0 inHg; the value in inHg is N_FCU_EFIS1_BARO_INCH (e.g. 29.92) */
inline constexpr std::string_view Efis1BaroMode = "L:S_FCU_EFIS1_BARO_MODE";
inline constexpr std::string_view Efis1BaroInch = "L:N_FCU_EFIS1_BARO_INCH";
/** Stock: compass heading and Mach, to start from when a window shows dashes */
inline constexpr std::string_view Heading = "A:PLANE HEADING DEGREES MAGNETIC";
inline constexpr std::string_view Mach = "A:AIRSPEED MACH";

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
/** Takeoff briefing: transition altitude in feet (18000 if not briefed) */
inline constexpr const char* TransitionAltitude = "transitionAltitude";
/** Approach briefing: transition level as the flight level number (70 is FL070); derived from the transition altitude if not briefed */
inline constexpr const char* TransitionLevel = "transitionLevel";
/** Takeoff briefing: takeoff configuration as the flaps lever position: 1 (CONF 1+F), 2 or 3 */
inline constexpr const char* TakeoffConf = "conf";
/** Takeoff briefing: packs OFF for the takeoff (1) or ON (0, default) */
inline constexpr const char* PacksOff = "packsOff";
/** Takeoff briefing: anti-ice after start, antiIce:: (OFF if not briefed) */
inline constexpr const char* AntiIce = "antiIce";
/** Approach briefing: landing configuration as the flaps lever position: 3 (CONF 3) or 4 (CONF FULL, default) */
inline constexpr const char* LandingConf = "conf";
/** Approach briefing: landing autobrake 1 LO, 2 MED, 3 MAX (none: not touched) */
inline constexpr const char* Autobrake = "autobrake";
/** Approach briefing: last flight of the day, 1 (the aircraft is secured) or 0 */
inline constexpr const char* LastFlight = "lastFlight";
}  // namespace briefed

/** Anti-ice after start as briefed (briefed::AntiIce): OFF, ENG (engines 1 and 2), ENG+WING */
namespace antiIce {
inline constexpr int Off = 0;
inline constexpr int Engine = 1;
inline constexpr int EngineAndWing = 2;
}  // namespace antiIce

/** Position values of the Fenix switches */
namespace position {
inline constexpr int Off = 0;
inline constexpr int On = 1;
inline constexpr int StrobeAuto = 1;
/** NO SMOKING selector (unverified order) */
inline constexpr int SmokingOff = 0;
inline constexpr int SmokingAuto = 1;
inline constexpr int StrobeOn = 2;
inline constexpr int LandingRetract = 0;
inline constexpr int LandingOff = 1;
inline constexpr int LandingOn = 2;
inline constexpr int NoseTaxi = 1;
inline constexpr int NoseTakeoff = 2;
inline constexpr int IrsNav = 1;
inline constexpr int EngineModeNormal = 1;
/** XPDR operation selector */
inline constexpr int XpdrStandby = 0;
inline constexpr int XpdrAuto = 1;
inline constexpr int XpdrOn = 2;
/** Weather radar SYS selector */
inline constexpr int RadarSys1 = 0;
inline constexpr int RadarOff = 1;
inline constexpr int RadarSys2 = 2;
/** ADF/VOR selector of the EFIS (VOR / OFF / ADF): OFF is the middle position. UNVERIFIED */
inline constexpr int EfisNavOff = 1;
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
