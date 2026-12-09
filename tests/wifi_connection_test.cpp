#include "WifiConnectionState.h"

#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace {

using State = helpermic::WifiConnectionState;
using Action = State::Action;
using Phase = State::Phase;

constexpr uint8_t AuthExpired = 2;
constexpr uint8_t BeaconTimeout = 200;
constexpr uint8_t NoAccessPoint = 201;

void expect(bool condition, const char* expression, int line) {
    if (!condition) {
        throw std::runtime_error("line " + std::to_string(line) + ": " + expression);
    }
}

#define EXPECT(expression) expect((expression), #expression, __LINE__)

// The driver is asynchronous: configuring it is not proof of association or IP.
void beginAttempt(State& state, uint32_t now) {
    state.start(now);
    state.driverStarted(now);
    state.configured(now);
    EXPECT(state.takeAction(now) == Action::Connect);
    state.connectResult(now, 0);
    EXPECT(!state.ready());
}

void waitsForBothDriverAndConfiguration() {
    State configuredFirst;
    configuredFirst.start(0);
    configuredFirst.configured(10);
    EXPECT(configuredFirst.takeAction(20) == Action::None);
    configuredFirst.driverStarted(30);
    EXPECT(configuredFirst.takeAction(30) == Action::Connect);
    EXPECT(configuredFirst.takeAction(31) == Action::None);

    State startedFirst;
    startedFirst.start(0);
    startedFirst.driverStarted(10);
    EXPECT(startedFirst.takeAction(20) == Action::None);
    startedFirst.configured(30);
    EXPECT(startedFirst.takeAction(30) == Action::Connect);
}

void absentHotspotRetriesWithoutAConnectionStorm() {
    State state;
    beginAttempt(state, 0);
    state.disconnected(1000, NoAccessPoint);
    EXPECT(!state.ready());
    EXPECT(state.lastReason() == NoAccessPoint);
    EXPECT(state.retryInMs(1000) == 9000);
    EXPECT(state.takeAction(9999) == Action::None);
    EXPECT(state.takeAction(10000) == Action::Connect);
    state.connectResult(10000, 0);
    EXPECT(state.takeAction(10001) == Action::None);
    state.disconnected(11000, NoAccessPoint);
    EXPECT(state.takeAction(19999) == Action::None);
    EXPECT(state.takeAction(20000) == Action::Connect);
}

void slowDhcpSurvivesTheTenSecondRetryInterval() {
    State state;
    beginAttempt(state, 0);
    state.associated(1000);
    EXPECT(state.phase() == Phase::WaitingForIp);
    EXPECT(!state.ready());
    EXPECT(state.takeAction(10000) == Action::None);
    EXPECT(state.takeAction(20000) == Action::None);
    state.gotIp(25000);
    EXPECT(state.ready());
    EXPECT(state.takeAction(60000) == Action::None);
}

void associationReceivesAFullDhcpGracePeriod() {
    State state;
    beginAttempt(state, 0);
    state.associated(29000);
    EXPECT(state.takeAction(30000) == Action::None);
    EXPECT(state.takeAction(58999) == Action::None);
    EXPECT(state.takeAction(59000) == Action::Restart);
    EXPECT(!state.ready());
}

void authExpiryInvalidatesTheConnectionAndSchedulesRecovery() {
    State state;
    beginAttempt(state, 0);
    state.associated(100);
    state.gotIp(200);
    EXPECT(state.ready());
    // Arduino 2.x can retain WL_CONNECTED for AUTH_EXPIRE. The controller must
    // trust this event rather than waiting for that cached status to change.
    state.disconnected(60000, AuthExpired);
    EXPECT(!state.ready());
    EXPECT(state.lastReason() == AuthExpired);
    EXPECT(state.takeAction(69999) == Action::None);
    EXPECT(state.takeAction(70000) == Action::Connect);
    state.connectResult(70000, 0);
    EXPECT(!state.ready());
    state.associated(71000);
    state.gotIp(72000);
    EXPECT(state.ready());
}

void hotspotCanDisappearAndReturnAfterLongUptime() {
    State state;
    beginAttempt(state, 0);
    state.associated(400);
    state.gotIp(500);
    state.disconnected(3600000, BeaconTimeout);
    EXPECT(state.retryInMs(3600000) == 10000);
    EXPECT(state.takeAction(3609999) == Action::None);
    EXPECT(state.takeAction(3610000) == Action::Connect);
    state.connectResult(3610000, 0);
    state.associated(3610500);
    state.gotIp(3611000);
    EXPECT(state.ready());
}

void portalSuppressesAllStationRetriesAndLateEvents() {
    State state;
    beginAttempt(state, 0);
    state.disable();
    state.disconnected(100, BeaconTimeout);
    state.stopped(200);
    state.driverStarted(300);
    state.configured(400);
    state.associated(500);
    state.gotIp(600);
    state.lostIp(700);
    state.connectResult(800, -7);
    EXPECT(state.phase() == Phase::Disabled);
    EXPECT(!state.ready());
    EXPECT(state.takeAction(300000) == Action::None);

    beginAttempt(state, 300001);
    state.associated(300400);
    state.gotIp(300500);
    EXPECT(state.ready());
}

void hungAssociationRestartsTheDriverAndCanRecover() {
    State state;
    beginAttempt(state, 0);
    EXPECT(state.takeAction(10000) == Action::None);
    EXPECT(state.takeAction(29999) == Action::None);
    EXPECT(state.takeAction(30000) == Action::Restart);
    EXPECT(!state.ready());
    EXPECT(state.takeAction(30001) == Action::None);
    state.driverStarted(30100);
    state.configured(30200);
    EXPECT(state.takeAction(30200) == Action::Connect);
    state.connectResult(30200, 0);
    state.associated(30300);
    state.gotIp(30400);
    EXPECT(state.ready());
}

void failedDriverStartupHasABoundedRecoveryDeadline() {
    State state;
    state.start(10);
    EXPECT(state.takeAction(30009) == Action::None);
    EXPECT(state.takeAction(30010) == Action::Restart);
    EXPECT(state.takeAction(30011) == Action::None);
    EXPECT(state.takeAction(60009) == Action::None);
    EXPECT(state.takeAction(60010) == Action::Restart);
}

void ipLossAllowsDhcpRecoveryBeforeRestarting() {
    State state;
    beginAttempt(state, 0);
    state.associated(500);
    state.gotIp(1000);
    state.lostIp(60000);
    EXPECT(!state.ready());
    EXPECT(state.takeAction(70000) == Action::None);
    state.gotIp(80000);
    EXPECT(state.ready());
    state.lostIp(100000);
    EXPECT(state.takeAction(129999) == Action::None);
    EXPECT(state.takeAction(130000) == Action::Restart);
}

void rejectedConnectCommandRetriesInsteadOfPretendingOnline() {
    State state;
    beginAttempt(state, 0);
    state.connectResult(100, -7);
    EXPECT(!state.ready());
    EXPECT(state.lastError() == -7);
    EXPECT(state.takeAction(10099) == Action::None);
    EXPECT(state.takeAction(10100) == Action::Restart);
    state.driverStarted(10200);
    state.configured(10200);
    EXPECT(state.takeAction(10200) == Action::Connect);
    state.connectResult(10200, 0);
    state.associated(10400);
    state.gotIp(10500);
    EXPECT(state.ready());
}

void alreadyConnectingDoesNotAbortAnInFlightAttempt() {
    State state;
    beginAttempt(state, 0);
    state.connectResult(100, -7, true);
    EXPECT(state.takeAction(10000) == Action::None);
    state.associated(15000);
    state.gotIp(20000);
    EXPECT(state.ready());
}

void hiddenArduinoRetryGetsItsOwnConnectionGracePeriod() {
    State state;
    beginAttempt(state, 0);
    state.disconnected(2000, NoAccessPoint, true);
    EXPECT(!state.ready());
    EXPECT(state.takeAction(10000) == Action::None);
    EXPECT(state.takeAction(30000) == Action::None);
    EXPECT(state.takeAction(31999) == Action::None);
    EXPECT(state.takeAction(32000) == Action::Restart);
}

void lateCommandResultCannotOverwriteNewerLinkEvents() {
    State online;
    beginAttempt(online, 0);
    online.associated(50);
    online.gotIp(100);
    online.connectResult(101, -7);
    EXPECT(online.ready());
    EXPECT(online.takeAction(30101) == Action::None);

    State disconnected;
    beginAttempt(disconnected, 0);
    disconnected.disconnected(100, NoAccessPoint);
    disconnected.connectResult(101, -7);
    EXPECT(disconnected.takeAction(10000) == Action::Connect);

    State disabled;
    beginAttempt(disabled, 0);
    disabled.disable();
    disabled.connectResult(101, -7);
    EXPECT(disabled.takeAction(30101) == Action::None);
    EXPECT(disabled.phase() == Phase::Disabled);
}

void unexpectedDriverStopAndConfigurationErrorRecover() {
    State stopped;
    beginAttempt(stopped, 0);
    stopped.associated(50);
    stopped.gotIp(100);
    stopped.stopped(60000);
    EXPECT(!stopped.ready());
    EXPECT(stopped.takeAction(69999) == Action::None);
    EXPECT(stopped.takeAction(70000) == Action::Restart);
    // The old stop notification can be queued during the deliberate restart.
    stopped.stopped(70001);
    stopped.configured(70100);
    stopped.driverStarted(70200);
    EXPECT(stopped.takeAction(70200) == Action::Connect);

    State configurationError;
    configurationError.start(0);
    configurationError.driverStarted(100);
    configurationError.configured(200, -7);
    EXPECT(!configurationError.ready());
    EXPECT(configurationError.takeAction(10199) == Action::None);
    EXPECT(configurationError.takeAction(10200) == Action::Restart);
}

void delayedIpAndDuplicateAssociationDoNotLieAboutConnectionState() {
    State state;
    beginAttempt(state, 0);
    state.associated(100);
    state.gotIp(200);
    state.disconnected(1000, BeaconTimeout);
    // An IP notification queued before the disconnect must not revive it.
    state.gotIp(1001);
    EXPECT(!state.ready());
    EXPECT(state.takeAction(10999) == Action::None);
    EXPECT(state.takeAction(11000) == Action::Connect);
    state.gotIp(11001);
    EXPECT(!state.ready());
    state.associated(11100);
    state.gotIp(11200);
    EXPECT(state.ready());
    state.associated(11300);
    EXPECT(state.ready());
    EXPECT(state.takeAction(100000) == Action::None);
}

void retryAndWatchdogDeadlinesSurviveMillisRollover() {
    const uint32_t origin = std::numeric_limits<uint32_t>::max() - 500;
    State waiting;
    beginAttempt(waiting, origin);
    waiting.disconnected(origin + uint32_t(1000), NoAccessPoint);
    EXPECT(waiting.retryInMs(origin + uint32_t(1000)) == 9000);
    EXPECT(waiting.takeAction(origin + uint32_t(9999)) == Action::None);
    EXPECT(waiting.takeAction(origin + uint32_t(10000)) == Action::Connect);

    State connecting;
    beginAttempt(connecting, origin);
    EXPECT(connecting.takeAction(origin + uint32_t(29999)) == Action::None);
    EXPECT(connecting.takeAction(origin + uint32_t(30000)) == Action::Restart);
}

} // namespace

int main() {
    const struct Test {
        const char* name;
        void (*run)();
    } tests[] = {
        {"driver/configuration event order", waitsForBothDriverAndConfiguration},
        {"absent hotspot: ten-second retries", absentHotspotRetriesWithoutAConnectionStorm},
        {"slow DHCP is not aborted at ten seconds", slowDhcpSurvivesTheTenSecondRetryInterval},
        {"full DHCP grace after association", associationReceivesAFullDhcpGracePeriod},
        {"AUTH_EXPIRE clears stale connection", authExpiryInvalidatesTheConnectionAndSchedulesRecovery},
        {"hotspot disappearance and return", hotspotCanDisappearAndReturnAfterLongUptime},
        {"setup portal suppresses station activity", portalSuppressesAllStationRetriesAndLateEvents},
        {"hung connection restarts and recovers", hungAssociationRestartsTheDriverAndCanRecover},
        {"driver startup watchdog", failedDriverStartupHasABoundedRecoveryDeadline},
        {"IP loss grace and timeout", ipLossAllowsDhcpRecoveryBeforeRestarting},
        {"connect command error", rejectedConnectCommandRetriesInsteadOfPretendingOnline},
        {"already-connecting command result", alreadyConnectingDoesNotAbortAnInFlightAttempt},
        {"Arduino first-connect hidden retry", hiddenArduinoRetryGetsItsOwnConnectionGracePeriod},
        {"late command result/event ordering", lateCommandResultCannotOverwriteNewerLinkEvents},
        {"driver stop and configuration error", unexpectedDriverStopAndConfigurationErrorRecover},
        {"delayed IP and duplicate association", delayedIpAndDuplicateAssociationDoNotLieAboutConnectionState},
        {"millis rollover", retryAndWatchdogDeadlinesSurviveMillisRollover},
    };

    unsigned failed = 0;
    for (const Test& test : tests) {
        try {
            test.run();
            std::cout << "PASS " << test.name << '\n';
        } catch (const std::exception& error) {
            ++failed;
            std::cerr << "FAIL " << test.name << ": " << error.what() << '\n';
        }
    }
    const unsigned count = sizeof(tests) / sizeof(tests[0]);
    std::cout << count - failed << '/' << count << " Wi-Fi regression scenarios passed\n";
    return failed == 0 ? 0 : 1;
}
