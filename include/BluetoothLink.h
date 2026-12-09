#pragma once

#include <Arduino.h>
#include <atomic>
#include <esp_gap_bt_api.h>
#include <esp_spp_api.h>
#include <freertos/FreeRTOS.h>
#include "BluetoothFrame.h"

namespace helpermicbt {

// One authenticated Classic SPP server. All callbacks only update bounded
// transport state; application JSON and display work belong to other tasks.
class BluetoothLink {
 public:
  struct Snapshot {
    bool enabled = false, serverReady = false, connected = false, authenticated = false;
    bool pairing = false, confirmation = false;
    uint32_t generation = 0, number = 0, connectedAt = 0;
    int32_t error = 0;
    const char *errorStep = "";  // A static label, safe to copy between tasks.
    bool discoverableReady = false;
  };

  bool begin(const char *name);
  void end();
  void service();
  void setPairing(bool enabled);
  void confirm(bool accept);
  Snapshot snapshot() const;
  int read(uint32_t generation, uint8_t *output, size_t count);
  bool write(uint32_t generation, const uint8_t *data, size_t count,
             uint32_t deadlineStart, uint32_t deadlineMs, const std::atomic<bool> *cancel = nullptr);
  void disconnect(uint32_t generation);
  bool authorize(uint32_t generation);
  uint32_t beginRequest(uint32_t generation);
  bool finishResponse(uint32_t generation, uint32_t id);

 private:
  static constexpr size_t RxCapacity = 32768, TxChunk = 512;
  static BluetoothLink *instance_;
  static void gapCallback(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param);
  static void sppCallback(esp_spp_cb_event_t event, esp_spp_cb_param_t *param);
  void onGap(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param);
  void onSpp(esp_spp_cb_event_t event, esp_spp_cb_param_t *param);
  bool sameConnection(uint32_t generation) const;
  void fail(int32_t error, const char *step);

  mutable portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
  SessionGuard session_;
  uint8_t *rx_ = nullptr;
  size_t rxRead_ = 0, rxWrite_ = 0, rxCount_ = 0;
  uint8_t tx_[TxChunk]{};
  uint32_t handle_ = 0, connectedAt_ = 0, confirmAt_ = 0, number_ = 0;
  esp_bd_addr_t confirmAddress_{};
  bool enabled_ = false, initialized_ = false, serverReady_ = false, startPending_ = false;
  bool uninitialized_ = false, pairing_ = false, confirmation_ = false, closePending_ = false;
  bool congested_ = false, txPending_ = false, txOk_ = false;
  bool scanPending_ = false, discoverableReady_ = false;
  uint32_t scanNextAt_ = 0;
  uint8_t scanRetries_ = 0;
  const char *errorStep_ = "";
  size_t txExpected_ = 0;
  int32_t error_ = 0;
};

}  // namespace helpermicbt
