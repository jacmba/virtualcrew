#include <gtest/gtest.h>

#include <algorithm>

#include "application/probe/AircraftProbe.h"
#include "application/probe/ProbeCandidates.h"
#include "fakes/Fakes.h"

using namespace vc;
using namespace vc::app;

namespace {

class FakeProbePort final : public ProbePort {
public:
    void probeSubscribe(const std::vector<VariableSpec>& variables) override { subscribed = variables; }
    [[nodiscard]] const domain::VariableReader& probeValues() const override { return values; }
    std::vector<std::string> takeProbeProblems() override { return std::exchange(problems, {}); }
    std::vector<VariableSpec> subscribed;
    domain::VariableSnapshot values;
    std::vector<std::string> problems;
};

class FakeProbeLog final : public ProbeLog {
public:
    std::string open() override { return "probe.log"; }
    void write(const std::string& line) override { lines.push_back(line); }
    void close() override { closed = true; }
    [[nodiscard]] bool has(const std::string& text) const {
        return std::any_of(lines.begin(), lines.end(), [&](const auto& l) { return l.find(text) != std::string::npos; });
    }
    std::vector<std::string> lines;
    bool closed = false;
};

class FakeDiagnostics final : public DiagnosticLog {
public:
    void info(const std::string& m) override { infos.push_back(m); }
    void warning(const std::string& m) override { infos.push_back(m); }
    std::vector<std::string> infos;
};

struct Fixture {
    test::FakeSimulator simulator;
    FakeProbePort port;
    FakeProbeLog log;
    FakeDiagnostics diagnostics;
    test::FakeClock clock;
    AircraftProbe probe{simulator, port, log, diagnostics, clock};
    std::vector<VariableSpec> vars{{"L:A", "number"}, {"L:B", "number"}};
};

}  // namespace

TEST(ProbeCandidates, ParsesLocalAndSimulationVariables) {
    const auto parsed = parseProbeCandidates(
        "\xEF\xBB\xBF# comment\r\nL:S_OH_EXT_LT_BEACON  # trailing\r\n\r\nA:ENG N1 RPM:1, percent\r\nA:SIM ON GROUND\r\nL:S_OH_EXT_LT_BEACON\r\n");
    ASSERT_TRUE(parsed.errors.empty());
    ASSERT_EQ(parsed.variables.size(), 3u);
    EXPECT_EQ(parsed.variables[0], (VariableSpec{"L:S_OH_EXT_LT_BEACON", "number"}));
    EXPECT_EQ(parsed.variables[1], (VariableSpec{"A:ENG N1 RPM:1", "percent"}));
    EXPECT_EQ(parsed.variables[2], (VariableSpec{"A:SIM ON GROUND", "number"}));
}

TEST(ProbeCandidates, ReportsBadLines) {
    const auto parsed = parseProbeCandidates("L:OK\nFOO\nL:\n");
    EXPECT_EQ(parsed.variables.size(), 1u);
    ASSERT_EQ(parsed.errors.size(), 2u);
    EXPECT_NE(parsed.errors[0].find("line 2"), std::string::npos);
}

TEST(ProbeChanges, DetectsInitialAndChanges) {
    ProbeChangeDetector detector;
    EXPECT_EQ(detector.observe("L:A", std::nan("")).kind, ProbeObservation::Kind::None);
    EXPECT_EQ(detector.observe("L:A", 0).kind, ProbeObservation::Kind::Initial);
    EXPECT_EQ(detector.observe("L:A", 0).kind, ProbeObservation::Kind::None);
    const auto change = detector.observe("L:A", 1);
    EXPECT_EQ(change.kind, ProbeObservation::Kind::Changed);
    EXPECT_EQ(change.previous, 0);
    EXPECT_EQ(change.current, 1);
}

TEST(ProbeChanges, FormatsValues) {
    EXPECT_EQ(formatProbeValue(1.0), "1");
    EXPECT_EQ(formatProbeValue(-0.0), "0");
    EXPECT_EQ(formatProbeValue(0.25), "0.25");
    EXPECT_EQ(formatProbeValue(132475.0), "132475");
}

TEST(AircraftProbe, LogsInitialValuesAndChanges) {
    Fixture f;
    f.simulator.identity = AircraftIdentity{"A320", "FNX A320", "Fenix"};
    ASSERT_TRUE(f.probe.start(f.vars, "test.txt"));
    EXPECT_EQ(f.port.subscribed.size(), 2u);
    EXPECT_TRUE(f.log.has("PROBE aircraft title=\"Fenix\""));

    f.port.values.set("L:A", 0);
    f.probe.tick();
    EXPECT_TRUE(f.log.has("PROBE initial L:A = 0"));
    f.port.values.set("L:A", 1);
    f.probe.tick();
    EXPECT_TRUE(f.log.has("PROBE L:A 0 -> 1"));
    EXPECT_FALSE(f.diagnostics.infos.empty());  // also in the application log

    f.probe.stop();
    EXPECT_TRUE(f.port.subscribed.empty());
    EXPECT_TRUE(f.log.closed);
}

TEST(AircraftProbe, ReportsMissingValuesAndProblems) {
    Fixture f;
    f.probe.start(f.vars, "t");
    f.port.problems = {"the simulator rejected A:X"};
    f.port.values.set("L:A", 1);
    f.clock.now = AircraftProbe::NO_VALUE_MS;
    f.probe.tick();
    EXPECT_TRUE(f.log.has("problem: the simulator rejected A:X"));
    EXPECT_TRUE(f.log.has("no value received for 1 variables"));
}

TEST(AircraftProbe, WriteSetLogsAndReadsBack) {
    Fixture f;
    f.probe.start(f.vars, "t");
    EXPECT_EQ(f.probe.writeTest("A", 1.0, ProbeWriteMode::Set), "");
    ASSERT_EQ(f.simulator.executed.size(), 1u);
    EXPECT_EQ(f.simulator.executed[0], domain::CockpitAction::setVariable("L:A", 1.0));
    EXPECT_TRUE(f.log.has("PROBE write L:A = 1 (set)"));

    f.port.values.set("L:A", 1);
    f.clock.now = AircraftProbe::READ_BACK_MS;
    f.probe.tick();
    EXPECT_TRUE(f.log.has("PROBE readback L:A = 1"));
}

TEST(AircraftProbe, PulseWritesOneThenZero) {
    Fixture f;
    f.probe.start(f.vars, "t");
    EXPECT_EQ(f.probe.writeTest("L:B", 5.0, ProbeWriteMode::Pulse), "");
    ASSERT_EQ(f.simulator.executed.size(), 1u);
    EXPECT_EQ(f.simulator.executed[0].value, 1.0);
    f.clock.now = AircraftProbe::PULSE_MS - 1;
    f.probe.tick();
    EXPECT_EQ(f.simulator.executed.size(), 1u);
    f.clock.now = AircraftProbe::PULSE_MS;
    f.probe.tick();
    ASSERT_EQ(f.simulator.executed.size(), 2u);
    EXPECT_EQ(f.simulator.executed[1].value, 0.0);
}

TEST(AircraftProbe, StepAddsToTheCurrentValueAndAddsUnlistedVariables) {
    Fixture f;
    f.probe.start(f.vars, "t");
    f.port.values.set("L:B", 10);
    EXPECT_EQ(f.probe.writeTest("L:B", 3.0, ProbeWriteMode::Step), "");
    EXPECT_EQ(f.simulator.executed.back().value, 13.0);

    // a variable outside the list is added to the probe; its value is not known yet
    EXPECT_NE(f.probe.writeTest("L:NEW", 1.0, ProbeWriteMode::Step), "");
    EXPECT_EQ(f.port.subscribed.size(), 3u);
    EXPECT_EQ(f.probe.writeTest("L:NEW", 1.0, ProbeWriteMode::Set), "");
}

TEST(AircraftProbe, WriteNeedsTheProbeOn) {
    Fixture f;
    EXPECT_NE(f.probe.writeTest("L:A", 1.0, ProbeWriteMode::Set), "");
    EXPECT_TRUE(f.simulator.executed.empty());
}
