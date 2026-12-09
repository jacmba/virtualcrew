#pragma once

#include <array>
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
/** Altitude above 1013.25 hPa in feet, independent of the altimeter setting */
inline constexpr std::string_view PressureAltitude = "A:PRESSURE ALTITUDE";
/** 0 dawn, 1 day, 2 dusk, 3 night */
inline constexpr std::string_view TimeOfDay = "E:TIME OF DAY";
/** Altitude selected on the MCP, in feet: index 3 of the simulation variable is the one the Asobo 737 MCP displays */
inline constexpr std::string_view SelectedAltitude = "A:AUTOPILOT ALTITUDE LOCK VAR:3";
/** Input event setting the MCP altitude, in feet (the key event AP_ALT_VAR_SET_ENGLISH is ignored by the aircraft) */
inline constexpr std::string_view McpAltitude = "B:FCC_ALTITUDE_SEL";
inline constexpr std::string_view Heading = "A:PLANE HEADING DEGREES MAGNETIC";
/** Heading selected on the MCP, in degrees */
inline constexpr std::string_view HeadingBug = "A:AUTOPILOT HEADING LOCK DIR";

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

/**
 * Opening of the interactive points of the aircraft (doors and exits: main, cargo, emergency), index 0 to
 * DOOR_POINTS - 1, 0 closed to 1 fully open (units "percent over 100"). The simulator has no count of the points: an
 * index beyond the last one repeats the first point (documented for the legacy simulation variable), which is harmless
 * here, as the crew only asks whether any of them is open.
 */
inline constexpr int DOOR_POINTS = 12;
inline constexpr std::array<std::string_view, DOOR_POINTS> DoorOpen = {
    "A:INTERACTIVE POINT OPEN:0", "A:INTERACTIVE POINT OPEN:1", "A:INTERACTIVE POINT OPEN:2",
    "A:INTERACTIVE POINT OPEN:3", "A:INTERACTIVE POINT OPEN:4", "A:INTERACTIVE POINT OPEN:5",
    "A:INTERACTIVE POINT OPEN:6", "A:INTERACTIVE POINT OPEN:7", "A:INTERACTIVE POINT OPEN:8",
    "A:INTERACTIVE POINT OPEN:9", "A:INTERACTIVE POINT OPEN:10", "A:INTERACTIVE POINT OPEN:11",
};

inline constexpr std::string_view BeaconLight = "A:LIGHT BEACON";
/*
 * Switches of the Asobo 737 driven by input events. The ON/OFF switches are inverted: 0 ON, 1 OFF (see
 * state::switchesOn); the selectors take the positions of the namespaces below.
 */
inline constexpr std::string_view TaxiLight = "B:LIGHTING_TAXI_LIGHT_GEAR";
inline constexpr std::string_view WingLight = "B:LIGHTING_WING_LIGHT";
inline constexpr std::string_view WheelWellLight = "B:LIGHTING_TAXI_LIGHT_WHEEL_WELL";
inline constexpr std::string_view ProbeHeatA = "B:PROBE_HEAT_A";
inline constexpr std::string_view ProbeHeatB = "B:PROBE_HEAT_B";
inline constexpr std::string_view WindowHeatLeftSide = "B:WINDOW_HEAT_L_SIDE";
inline constexpr std::string_view WindowHeatLeftForward = "B:WINDOW_HEAT_L_FWD";
inline constexpr std::string_view WindowHeatRightForward = "B:WINDOW_HEAT_R_FWD";
inline constexpr std::string_view WindowHeatRightSide = "B:WINDOW_HEAT_R_SIDE";
inline constexpr std::string_view HydEngine1Pump = "B:HYD_ENG_1_PUMP";
inline constexpr std::string_view HydElectric1Pump = "B:HYD_ELEC_1_PUMP";
inline constexpr std::string_view HydElectric2Pump = "B:HYD_ELEC_2_PUMP";
inline constexpr std::string_view HydEngine2Pump = "B:HYD_ENG_2_PUMP";
inline constexpr std::string_view Battery = "B:ELECTRICAL_BATTERY";
/** Guard of the battery switch: 0 closed, 1 open */
inline constexpr std::string_view BatteryCover = "B:COMMON_ELECTRICAL_BATTERY_COVER";
/** Ground power switch, see groundPower:: (spring-loaded to neutral) */
inline constexpr std::string_view GroundPower = "B:ELECTRICAL_EXTERNAL_POWER";
inline constexpr std::string_view CabinUtility = "B:ELECTRICAL_CAB_UTIL";
inline constexpr std::string_view IfePassengerSeats = "B:ELECTRICAL_IFE_PASS";
/** Engine start switches, see ignition:: */
inline constexpr std::string_view EngineStartSwitch1 = "B:ENGINE_IGNITION_1";
inline constexpr std::string_view EngineStartSwitch2 = "B:ENGINE_IGNITION_2";
inline constexpr std::string_view WingAntiIce = "B:ANTI_ICE_WING";
inline constexpr std::string_view EngineAntiIce1 = "B:ANTI_ICE_ENG_1";
inline constexpr std::string_view EngineAntiIce2 = "B:ANTI_ICE_ENG_2";
/*
 * Test switches of the preflight, see test::. The push buttons are 0 (neutral) and 1 (pushed); the three-position test
 * switches return to their neutral position.
 */
inline constexpr std::string_view MachAirspeedTest1 = "B:AFT_OVHD_MACH_AIRSPEED_TEST_1";
inline constexpr std::string_view MachAirspeedTest2 = "B:AFT_OVHD_MACH_AIRSPEED_TEST_2";
inline constexpr std::string_view StallWarningTest1 = "B:AFT_OVHD_STALL_WARNING_1";
inline constexpr std::string_view StallWarningTest2 = "B:AFT_OVHD_STALL_WARNING_2";
inline constexpr std::string_view WindowHeatTest = "B:WINDOW_HEAT_OVHT_TEST";
inline constexpr std::string_view TatTest = "B:PROBE_HEAT_TAT_TEST";
inline constexpr std::string_view VoiceRecorderTest = "B:VOICE_TEST";
inline constexpr std::string_view DuctOverheatTest = "B:PNEUMATICS_OVHT_PRESS_TEST";
inline constexpr std::string_view MasterLights = "B:ANNUNCIATION_MASTER_LIGHTS";
inline constexpr std::string_view FireDetectionTest = "B:FIRE_CONTROL_OVHT_DET_TEST";
inline constexpr std::string_view ExtinguisherTest = "B:FIRE_CONTROL_EXT_TEST";
inline constexpr std::string_view CargoFireTest = "B:CARGO_FIRE_TEST";
/** IRS mode selectors, see irs:: */
inline constexpr std::string_view IrsLeft = "B:AFT_OVHD_L_IRS";
inline constexpr std::string_view IrsRight = "B:AFT_OVHD_R_IRS";
/** Pressurization: cruise altitude and landing elevation, in feet (integers) */
inline constexpr std::string_view FlightAltitude = "B:PNEUMATICS_FLT_ALT";
inline constexpr std::string_view LandingAltitude = "B:PNEUMATICS_LAND_ALT";
/** Transponder panel, see xpdr:: */
inline constexpr std::string_view XpdrMode = "B:XPDR_PANEL_XPDR_MODE";
inline constexpr std::string_view TcasOrientation = "B:XPDR_PANEL_ORIENTATION";
inline constexpr std::string_view XpdrOperatingMode = "B:XPDR_PANEL_XPDR_OPERATING_MODE";
/** Speedbrake lever, see speedbrake:: (the armed state is read from SpeedbrakeArmed) */
inline constexpr std::string_view SpeedbrakeLever = "B:HANDLING_SPEED_BRAKES";
/** Position light switch (nav and strobe), input event, see positionLight:: */
inline constexpr std::string_view PositionLight = "B:LIGHTING_POSITION_LIGHT";
/** Fixed landing light switches, input events: 0 ON, 1 OFF */
inline constexpr std::string_view LandingLightLeft = "B:LIGHTING_LANDING_LIGHT_FIXED_L";
inline constexpr std::string_view LandingLightRight = "B:LIGHTING_LANDING_LIGHT_FIXED_R";
/** APU switch, input event, see apu:: */
inline constexpr std::string_view ApuSwitch = "B:ENGINE_APU";
/** Emergency exit lights switch, input event, see exitLights:: */
inline constexpr std::string_view EmergencyExitLights = "B:PASSENGER_EXIT_LIGHTS";
/** Guard of the emergency exit lights switch: 0 closed (holds the switch at ARMED), 1 open, see cover:: */
inline constexpr std::string_view EmergencyExitLightsCover = "B:COMMON_PASSENGER_EXIT_LIGHTS_COVER";
/** Runway turnoff light switches, input events: 0 ON, 1 OFF */
inline constexpr std::string_view RunwayTurnoffLeft = "B:LIGHTING_RUNWAY_TURNOFF_LIGHT_L";
inline constexpr std::string_view RunwayTurnoffRight = "B:LIGHTING_RUNWAY_TURNOFF_LIGHT_R";
/** Autobrake selector, input event: 0 RTO, 1 OFF, 2 to 4 (1 to 3), 5 MAX, see autobrake:: */
inline constexpr std::string_view Autobrake = "B:FWD_PDSTL_AUTOBRAKE";
inline constexpr std::string_view SeatBelts = "A:CABIN SEATBELTS ALERT SWITCH";
inline constexpr std::string_view FuelQuantity = "A:FUEL TOTAL QUANTITY WEIGHT";
/**
 * Fuel in the center tank, in gallons (SimConnect gives a tank quantity as a volume: it cannot be read as a weight), see
 * fuel::CenterMinGallons
 */
inline constexpr std::string_view FuelCenterQuantity = "A:FUEL TANK CENTER QUANTITY";
/** Fuel pump switches, input events: 0 ON, 1 OFF */
inline constexpr std::string_view FuelPumpForward1 = "B:FUEL_PUMP_FWD_1";
inline constexpr std::string_view FuelPumpAft1 = "B:FUEL_PUMP_AFT_1";
inline constexpr std::string_view FuelPumpForward2 = "B:FUEL_PUMP_FWD_2";
inline constexpr std::string_view FuelPumpAft2 = "B:FUEL_PUMP_AFT_2";
inline constexpr std::string_view FuelPumpCenterLeft = "B:FUEL_PUMP_CTR_L";
inline constexpr std::string_view FuelPumpCenterRight = "B:FUEL_PUMP_CTR_R";
/** Flight control panel: yaw damper, input event 0 ON, 1 OFF */
inline constexpr std::string_view YawDamper = "B:FLT_CONTROLS_PANEL_YAW_DAMPER";
/** Passenger signs, input events, see passengerSign:: */
inline constexpr std::string_view NoSmoking = "B:PASSENGER_NO_SMOKING";
inline constexpr std::string_view FastenBelts = "B:PASSENGER_FASTEN_BELTS";
/** Logo light, input event: 0 ON, 1 OFF */
inline constexpr std::string_view LogoLight = "B:LIGHTING_LOGO_LIGHT";
/** MCP (FCC) and EFIS, input events: courses in degrees (captain 1, first officer 2) */
inline constexpr std::string_view Course1 = "B:FCC_COURSE_1";
inline constexpr std::string_view Course2 = "B:FCC_COURSE_2";
/** Flight directors, input events: 0 OFF, 1 ON (not inverted, unlike the other switches) */
inline constexpr std::string_view FlightDirector1 = "B:FCC_FD_1";
inline constexpr std::string_view FlightDirector2 = "B:FCC_FD_2";
/** Autothrottle arm switch, input event: 0 OFF, 1 ON */
inline constexpr std::string_view Autothrottle = "B:FCC_AUTOTHROTTLE";
/** LNAV push button, input event: held at 1 for about 2 s then released to 0 to engage it (not verified in the simulator) */
inline constexpr std::string_view Lnav = "B:FCC_LNAV";
/** Minimums reset push button of the first officer EFIS, input event: 1 pushed, 0 released */
inline constexpr std::string_view EfisMinimumsReset2 = "B:EFIS_RST_2";
/** VOR/ADF pointer selectors of the EFIS, input events (see vorAdf::): pointer 1 and 2 of the captain, then of the first officer */
inline constexpr std::string_view VorAdf1Captain = "B:EFIS_VOR_ADF_1_1";
inline constexpr std::string_view VorAdf2Captain = "B:EFIS_VOR_ADF_2_1";
inline constexpr std::string_view VorAdf1FirstOfficer = "B:EFIS_VOR_ADF_1_2";
inline constexpr std::string_view VorAdf2FirstOfficer = "B:EFIS_VOR_ADF_2_2";
/** RECALL push button of the first officer, input event: 1 pushed, 0 released */
inline constexpr std::string_view Recall2 = "B:ANNUNCIATION_RECALL_2";
/** Weather radar TEST/NORM switch, see weatherRadar:: (two stable positions, not spring-loaded) */
inline constexpr std::string_view WeatherRadarTest = "B:WEATHER_RADAR_WXR_TEST_NORM";
/** Air conditioning panel, input events: recirculation fans 0 ON, 1 OFF; packs, isolation valve, see pack:: and isolationValve:: */
inline constexpr std::string_view RecircFan1 = "B:PNEUMATICS_RECIRC_FAN_1";
inline constexpr std::string_view RecircFan2 = "B:PNEUMATICS_RECIRC_FAN_2";
inline constexpr std::string_view LeftPack = "B:PNEUMATICS_L_PACK";
inline constexpr std::string_view RightPack = "B:PNEUMATICS_R_PACK";
inline constexpr std::string_view IsolationValve = "B:PNEUMATICS_ISOLATION_VALVE";
/** Bleed air switches, input events: 0 ON, 1 OFF */
inline constexpr std::string_view EngineBleed1 = "B:PNEUMATICS_ENGINE_BLEED_1";
inline constexpr std::string_view EngineBleed2 = "B:PNEUMATICS_ENGINE_BLEED_2";
inline constexpr std::string_view ApuBleed = "B:PNEUMATICS_APU_BLEED";
/** Generator switches, input events, see generator:: (spring-loaded: ON is a pulse, they return to neutral) */
inline constexpr std::string_view Generator1 = "B:ELECTRICAL_GENERATOR_1";
inline constexpr std::string_view Generator2 = "B:ELECTRICAL_GENERATOR_2";
/** APU generator switches: assumed to work like the engine generators (not verified) */
inline constexpr std::string_view ApuGenerator1 = "B:ELECTRICAL_APU_GENERATOR_1";
inline constexpr std::string_view ApuGenerator2 = "B:ELECTRICAL_APU_GENERATOR_2";
/** Altimeter setting of the captain, in hectopascals */
inline constexpr std::string_view Qnh = "A:KOHLSMAN SETTING MB:1";
/** Altimeter setting of the first officer, in hectopascals */
inline constexpr std::string_view QnhFirstOfficer = "A:KOHLSMAN SETTING MB:2";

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

/*
 * The load sheet (see LoadSheetBuilder): weights in kilograms, the CG in percent MAC, the date and time (zulu) of the
 * simulation, the payload stations by index (1-based) and the text variables of the flight.
 */
inline constexpr std::string_view TotalWeight = "A:TOTAL WEIGHT";
inline constexpr std::string_view EmptyWeight = "A:EMPTY WEIGHT";
inline constexpr std::string_view MaxGrossWeight = "A:MAX GROSS WEIGHT";
/** Longitudinal CG in percent of the mean aerodynamic chord (unit "percent": 0 to 100) */
inline constexpr std::string_view CgPercent = "A:CG PERCENT";
inline constexpr std::string_view PayloadStationCount = "A:PAYLOAD STATION COUNT";
inline constexpr std::string_view ZuluYear = "A:ZULU YEAR";
inline constexpr std::string_view ZuluMonth = "A:ZULU MONTH OF YEAR";
inline constexpr std::string_view ZuluDay = "A:ZULU DAY OF MONTH";
/** Seconds since midnight, zulu */
inline constexpr std::string_view ZuluTime = "A:ZULU TIME";
inline constexpr std::string_view AtcId = "A:ATC ID";
inline constexpr std::string_view AtcAirline = "A:ATC AIRLINE";
inline constexpr std::string_view AtcFlightNumber = "A:ATC FLIGHT NUMBER";
/** Payload stations read (the simulator has no limit documented; the Asobo 737 uses fewer) */
inline constexpr int PAYLOAD_STATIONS = 20;
inline constexpr std::array<std::string_view, PAYLOAD_STATIONS> PayloadStationWeight = {
    "A:PAYLOAD STATION WEIGHT:1",
    "A:PAYLOAD STATION WEIGHT:2",
    "A:PAYLOAD STATION WEIGHT:3",
    "A:PAYLOAD STATION WEIGHT:4",
    "A:PAYLOAD STATION WEIGHT:5",
    "A:PAYLOAD STATION WEIGHT:6",
    "A:PAYLOAD STATION WEIGHT:7",
    "A:PAYLOAD STATION WEIGHT:8",
    "A:PAYLOAD STATION WEIGHT:9",
    "A:PAYLOAD STATION WEIGHT:10",
    "A:PAYLOAD STATION WEIGHT:11",
    "A:PAYLOAD STATION WEIGHT:12",
    "A:PAYLOAD STATION WEIGHT:13",
    "A:PAYLOAD STATION WEIGHT:14",
    "A:PAYLOAD STATION WEIGHT:15",
    "A:PAYLOAD STATION WEIGHT:16",
    "A:PAYLOAD STATION WEIGHT:17",
    "A:PAYLOAD STATION WEIGHT:18",
    "A:PAYLOAD STATION WEIGHT:19",
    "A:PAYLOAD STATION WEIGHT:20",
};
inline constexpr std::array<std::string_view, PAYLOAD_STATIONS> PayloadStationName = {
    "A:PAYLOAD STATION NAME:1",
    "A:PAYLOAD STATION NAME:2",
    "A:PAYLOAD STATION NAME:3",
    "A:PAYLOAD STATION NAME:4",
    "A:PAYLOAD STATION NAME:5",
    "A:PAYLOAD STATION NAME:6",
    "A:PAYLOAD STATION NAME:7",
    "A:PAYLOAD STATION NAME:8",
    "A:PAYLOAD STATION NAME:9",
    "A:PAYLOAD STATION NAME:10",
    "A:PAYLOAD STATION NAME:11",
    "A:PAYLOAD STATION NAME:12",
    "A:PAYLOAD STATION NAME:13",
    "A:PAYLOAD STATION NAME:14",
    "A:PAYLOAD STATION NAME:15",
    "A:PAYLOAD STATION NAME:16",
    "A:PAYLOAD STATION NAME:17",
    "A:PAYLOAD STATION NAME:18",
    "A:PAYLOAD STATION NAME:19",
    "A:PAYLOAD STATION NAME:20",
};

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

/** Positions of the position light switch (input event LIGHTING_POSITION_LIGHT) */
namespace positionLight {

inline constexpr int Steady = 0;
inline constexpr int Off = 1;
inline constexpr int StrobeAndSteady = 2;

}  // namespace positionLight

/** Positions of the test switches */
namespace test {

/** Push buttons */
inline constexpr int Released = 0;
inline constexpr int Pushed = 1;
/** WINDOW_HEAT_OVHT_TEST */
inline constexpr int WindowPowerTest = 0;
inline constexpr int WindowNeutral = 1;
inline constexpr int WindowOverheat = 2;
/** ANNUNCIATION_MASTER_LIGHTS */
inline constexpr int LightsDim = 0;
inline constexpr int LightsBright = 1;
inline constexpr int LightsTest = 2;
/** FIRE_CONTROL_OVHT_DET_TEST */
inline constexpr int FireFaultInop = 0;
inline constexpr int FireNeutral = 1;
inline constexpr int FireOverheatFire = 2;
/** FIRE_CONTROL_EXT_TEST */
inline constexpr int ExtinguisherEngine1 = 0;
inline constexpr int ExtinguisherNeutral = 1;
inline constexpr int ExtinguisherEngine2 = 2;
/** Time a test switch is held, when the SOP does not say otherwise */
inline constexpr int HoldMs = 3000;

}  // namespace test

/** Positions of the ground power switch */
namespace groundPower {

inline constexpr int On = 0;
inline constexpr int Neutral = 1;
inline constexpr int Off = 2;

}  // namespace groundPower

/** Positions of the guard of the battery switch */
namespace cover {

inline constexpr int Closed = 0;
inline constexpr int Open = 1;

}  // namespace cover

/** Positions of the engine start switches */
namespace ignition {

inline constexpr int Ground = 0;
inline constexpr int Off = 1;
inline constexpr int Continuous = 2;
inline constexpr int Flight = 3;

}  // namespace ignition

/** Order of the engine starts as briefed (briefed::StartSequence) */
namespace startSequence {

inline constexpr int TwoThenOne = 0;
inline constexpr int OneThenTwo = 1;

}  // namespace startSequence

/** Anti-ice after start as briefed (briefed::AntiIce) */
namespace antiIce {

inline constexpr int Off = 0;
inline constexpr int Engine = 1;
inline constexpr int EngineAndWing = 2;

}  // namespace antiIce

/** Positions of the IRS mode selectors */
namespace irs {

inline constexpr int Off = 0;
inline constexpr int Align = 1;
inline constexpr int Nav = 2;
inline constexpr int Att = 3;

}  // namespace irs

/** Positions of the transponder panel */
namespace xpdr {

/** XPDR_PANEL_XPDR_MODE */
inline constexpr int Standby = 0;
inline constexpr int On = 1;
inline constexpr int Auto = 2;
/** XPDR_PANEL_ORIENTATION (TCAS display) */
inline constexpr int Below = 0;
inline constexpr int Normal = 1;
inline constexpr int Above = 2;
/** XPDR_PANEL_XPDR_OPERATING_MODE */
inline constexpr int AltOff = 0;
inline constexpr int Xpndr = 1;
inline constexpr int TaOnly = 2;
inline constexpr int TaRa = 3;

}  // namespace xpdr

/**
 * Positions of the speedbrake lever (HANDLING_SPEED_BRAKES). The inspector of the simulator shows the input event in
 * percent (ARMED 30.00), but SimConnect sets it as a fraction: 30 would be 3000 %, the lever full up.
 */
namespace speedbrake {

inline constexpr double Down = 0.0;
inline constexpr double Armed = 0.30;

}  // namespace speedbrake

/** Positions of the APU switch (input event ENGINE_APU) */
/** Positions of the emergency exit lights switch (input event PASSENGER_EXIT_LIGHTS) */
namespace exitLights {

inline constexpr int On = 0;
inline constexpr int Armed = 1;
inline constexpr int Off = 2;

}  // namespace exitLights

namespace apu {

inline constexpr int On = 0;
inline constexpr int Start = 1;
inline constexpr int Off = 2;

}  // namespace apu

/** Positions of the passenger signs (PASSENGER_NO_SMOKING, PASSENGER_FASTEN_BELTS) */
namespace passengerSign {

inline constexpr int On = 0;
inline constexpr int Auto = 1;
inline constexpr int Off = 2;

}  // namespace passengerSign

/** Flight director and autothrottle switches (FCC_FD_n, FCC_AUTOTHROTTLE): not inverted */
namespace fcc {

inline constexpr int Off = 0;
inline constexpr int On = 1;

}  // namespace fcc

/** Positions of the VOR/ADF pointer selectors (EFIS_VOR_ADF_n_m) */
namespace vorAdf {

inline constexpr int Adf = 0;
inline constexpr int Off = 1;
inline constexpr int Vor = 2;

}  // namespace vorAdf

/**
 * Positions of the weather radar switch (WEATHER_RADAR_WXR_TEST_NORM): there are only TEST and NORM. The crew treats TEST
 * as OFF (the radar does not transmit weather) and NORM as ON.
 */
namespace weatherRadar {

inline constexpr int Test = 0;
inline constexpr int Norm = 1;

}  // namespace weatherRadar

/** Positions of the air conditioning pack switches (PNEUMATICS_L_PACK, PNEUMATICS_R_PACK) */
namespace pack {

inline constexpr int High = 0;
inline constexpr int Auto = 1;
inline constexpr int Off = 2;

}  // namespace pack

/** Positions of the isolation valve switch (PNEUMATICS_ISOLATION_VALVE) */
namespace isolationValve {

inline constexpr int Open = 0;
inline constexpr int Auto = 1;
inline constexpr int Closed = 2;

}  // namespace isolationValve

/** Positions of the generator switches (ELECTRICAL_GENERATOR_n, ELECTRICAL_APU_GENERATOR_n) */
namespace generator {

inline constexpr int On = 0;
inline constexpr int Neutral = 1;
inline constexpr int Off = 2;

}  // namespace generator

/** Fuel pumps of the center tank */
namespace fuel {

/**
 * The center tank pumps are used when the tank holds more than 453 kg (1000 lb): about 150 US gallons of Jet A. Below
 * CenterEmptyGallons the tank is considered empty.
 */
inline constexpr double CenterMinGallons = 150.0;
inline constexpr double CenterEmptyGallons = 15.0;

}  // namespace fuel

/** Packs for the takeoff as briefed (briefed::TakeoffPacks) */
namespace takeoffPacks {

inline constexpr int Off = 0;
inline constexpr int On = 1;

}  // namespace takeoffPacks

/** Positions of the autobrake selector (input event FWD_PDSTL_AUTOBRAKE) */
namespace autobrake {

inline constexpr int Rto = 0;
inline constexpr int Off = 1;
inline constexpr int One = 2;
inline constexpr int Two = 3;
inline constexpr int Three = 4;
inline constexpr int Max = 5;
/** Briefed value of the landing autobrake for MAX (see B38mSop::briefingVariables) */
inline constexpr double BriefedMax = 4.0;

}  // namespace autobrake

/** Briefing fields read by the SOP (numeric values), see B38mBriefing */
namespace briefed {

inline constexpr const char* TakeoffFlaps = "flaps";
inline constexpr const char* LandingFlaps = "flaps";
inline constexpr const char* Autobrake = "autobrake";
/** Takeoff briefing: cruise altitude and landing elevation for the pressurization panel, in feet */
inline constexpr const char* CruiseAltitude = "cruiseAltitude";
inline constexpr const char* LandingElevation = "landingElevation";
/** Takeoff briefing: anti-ice after start, OFF, ENG or ENG+WING (read as antiIce::) */
inline constexpr const char* AntiIce = "antiIce";
/** Takeoff briefing: initial altitude in feet (FL070 = 7000), QNH in hPa and the heading of the runway */
inline constexpr const char* InitialAltitude = "initialAltitude";
inline constexpr const char* Qnh = "qnh";
inline constexpr const char* RunwayHeading = "runwayHeading";
/** Takeoff briefing: packs for the takeoff, OFF or ON (read as takeoffPacks::) */
inline constexpr const char* TakeoffPacks = "packs";
/** Takeoff briefing: order of the engine starts, "2 then 1" or "1 then 2" (read as startSequence::) */
inline constexpr const char* StartSequence = "startSequence";
/** Approach briefing: last flight of the day, 0 NO or 1 YES (the aircraft is secured only then) */
inline constexpr const char* LastFlight = "lastFlight";

}  // namespace briefed

}  // namespace vc::b38m
