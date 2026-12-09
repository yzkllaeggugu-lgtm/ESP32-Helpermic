#pragma once

#include <stdint.h>

namespace helpermic {

// Pure policy: callers serialize access and execute returned actions outside
// their lock. Time differences deliberately use unsigned millis arithmetic.
class WifiConnectionState {
 public:
  static constexpr uint32_t RetryMs = 10000;
  static constexpr uint32_t AttemptMs = 30000;
  static constexpr int32_t WatchdogError = -1;

  enum class Phase : uint8_t { Disabled, Starting, Waiting, Connecting, WaitingForIp, Online };
  enum class Action : uint8_t { None, Connect, Restart };

  void start(uint32_t now) {
    phase_ = Phase::Starting;
    started_ = configured_ = false;
    restartRequired_ = true;
    since_ = lastAttempt_ = now;
  }

  void disable() {
    phase_ = Phase::Disabled;
    started_ = configured_ = false;
    restartRequired_ = false;
  }

  void driverStarted(uint32_t now) {
    if (phase_ != Phase::Starting) return;
    started_ = true;
    finishStarting(now);
  }

  void configured(uint32_t now, int32_t error = 0) {
    if (phase_ != Phase::Starting) return;
    if (error) {
      failCommand(now, error, true);
      return;
    }
    configured_ = true;
    finishStarting(now);
  }

  void associated(uint32_t now) {
    if (!acceptLinkEvents()) return;
    if (phase_ == Phase::Online) return;
    // Repeated association notifications must not extend an existing DHCP
    // timeout forever. An actual disconnect starts a new connection attempt.
    if (phase_ != Phase::WaitingForIp) since_ = now;
    phase_ = Phase::WaitingForIp;
  }

  void gotIp(uint32_t now) {
    // IP notifications can outlive a disconnected netif. A fresh association
    // (or a lease update for the current association) must precede readiness.
    if (phase_ != Phase::WaitingForIp && phase_ != Phase::Online) return;
    phase_ = Phase::Online;
    since_ = now;
    lastError_ = 0;
  }

  void lostIp(uint32_t now) {
    if (phase_ != Phase::Online) return;
    phase_ = Phase::WaitingForIp;
    since_ = now;
  }

  void disconnected(uint32_t now, uint8_t reason, bool coreRetried = false) {
    if (!acceptLinkEvents()) return;
    lastReason_ = reason;
    if (coreRetried) {
      // Arduino 2.0.17 performs one initial retry even with auto-reconnect off.
      // It runs before the user callback. Give that attempt its own deadline.
      phase_ = Phase::Connecting;
      since_ = lastAttempt_ = now;
      return;
    }
    if (phase_ == Phase::Online) lastAttempt_ = now;
    phase_ = Phase::Waiting;
    since_ = now;
  }

  void stopped(uint32_t now) {
    // A previous STA_STOP is expected while a new STA_START barrier is pending.
    if (phase_ == Phase::Disabled || phase_ == Phase::Starting) return;
    started_ = configured_ = false;
    failCommand(now, WatchdogError, true);
  }

  void connectResult(uint32_t now, int32_t error, bool alreadyConnecting = false) {
    // Events can arrive before esp_wifi_connect() returns. Never overwrite a
    // newer association, IP, disconnect, or intentional setup transition.
    if (phase_ != Phase::Connecting || !error) return;
    if (alreadyConnecting) {
      lastError_ = error;
      return;
    }
    failCommand(now, error, true);
  }

  Action takeAction(uint32_t now) {
    if (phase_ == Phase::Disabled || phase_ == Phase::Online) return Action::None;
    if (phase_ == Phase::Waiting) {
      if (uint32_t(now - lastAttempt_) < RetryMs) return Action::None;
      if (restartRequired_) {
        start(now);
        return Action::Restart;
      }
      phase_ = Phase::Connecting;
      since_ = lastAttempt_ = now;
      return Action::Connect;
    }
    if (uint32_t(now - since_) >= AttemptMs) {
      lastError_ = WatchdogError;
      start(now);
      return Action::Restart;
    }
    return Action::None;
  }

  Phase phase() const { return phase_; }
  bool ready() const { return phase_ == Phase::Online; }
  uint8_t lastReason() const { return lastReason_; }
  int32_t lastError() const { return lastError_; }
  uint32_t retryInMs(uint32_t now) const {
    if (phase_ != Phase::Waiting) return 0;
    const uint32_t elapsed = now - lastAttempt_;
    return elapsed >= RetryMs ? 0 : RetryMs - elapsed;
  }

 private:
  bool acceptLinkEvents() const {
    return started_ && configured_ && phase_ != Phase::Disabled && phase_ != Phase::Starting;
  }
  void finishStarting(uint32_t now) {
    if (!started_ || !configured_) return;
    phase_ = Phase::Waiting;
    restartRequired_ = false;
    lastAttempt_ = now - RetryMs;  // First attempt is immediate, after both barriers.
    since_ = now;
  }
  void failCommand(uint32_t now, int32_t error, bool restart) {
    lastError_ = error;
    restartRequired_ = restart;
    phase_ = Phase::Waiting;
    since_ = lastAttempt_ = now;
  }

  Phase phase_ = Phase::Disabled;
  bool started_ = false, configured_ = false, restartRequired_ = false;
  uint32_t since_ = 0, lastAttempt_ = 0;
  uint8_t lastReason_ = 0;
  int32_t lastError_ = 0;
};

}  // namespace helpermic
