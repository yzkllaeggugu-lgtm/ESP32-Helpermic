#include "BluetoothLink.h"

#include <esp_bt.h>
#include <esp_bt_device.h>
#include <esp_bt_main.h>
#include <esp_heap_caps.h>

namespace helpermicbt {

BluetoothLink *BluetoothLink::instance_ = nullptr;

void BluetoothLink::fail(int32_t error, const char *step) {
  portENTER_CRITICAL(&mux_);
  error_ = error;
  errorStep_ = step;
  portEXIT_CRITICAL(&mux_);
}

bool BluetoothLink::begin(const char *name) {
  if (snapshot().enabled) return true;
  instance_ = this;
  if (!rx_) rx_ = static_cast<uint8_t *>(heap_caps_malloc(RxCapacity, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!rx_) { fail(ESP_ERR_NO_MEM, "BT RX MEMORY"); return false; }
  esp_err_t result = ESP_OK;
  const char *step = "CTRL INIT";
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_IDLE) {
    esp_bt_controller_config_t config = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    config.mode = ESP_BT_MODE_CLASSIC_BT;
    result = esp_bt_controller_init(&config);
  }
  if (result == ESP_OK && esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED) {
    step = "CTRL ENABLE";
    result = esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT);
  }
  if (result == ESP_OK && esp_bt_controller_get_status() != ESP_BT_CONTROLLER_STATUS_ENABLED) {
    step = "CTRL STATE"; result = ESP_ERR_INVALID_STATE;
  }
  if (result == ESP_OK && esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_UNINITIALIZED) {
    step = "BD INIT"; result = esp_bluedroid_init();
  }
  if (result == ESP_OK && esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_INITIALIZED) {
    step = "BD ENABLE"; result = esp_bluedroid_enable();
  }
  if (result == ESP_OK && esp_bluedroid_get_status() != ESP_BLUEDROID_STATUS_ENABLED) {
    step = "BD STATE"; result = ESP_ERR_INVALID_STATE;
  }
  if (result == ESP_OK) { step = "GAP CALLBACK"; result = esp_bt_gap_register_callback(gapCallback); }
  if (result == ESP_OK) { step = "SPP CALLBACK"; result = esp_spp_register_callback(sppCallback); }
  if (result == ESP_OK) { step = "DEVICE NAME"; result = esp_bt_dev_set_device_name(name); }
  esp_bt_io_cap_t capability = ESP_BT_IO_CAP_IO;  // DisplayYesNo, six-digit comparison.
  if (result == ESP_OK) { step = "SSP SECURITY"; result = esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &capability, sizeof(capability)); }
  if (result != ESP_OK) { fail(result, step); end(); return false; }
  portENTER_CRITICAL(&mux_);
  enabled_ = true; initialized_ = false; uninitialized_ = false;
  serverReady_ = startPending_ = pairing_ = confirmation_ = closePending_ = false;
  scanPending_ = discoverableReady_ = false; scanNextAt_ = 0; scanRetries_ = 0;
  rxRead_ = rxWrite_ = rxCount_ = 0; error_ = 0; errorStep_ = "";
  portEXIT_CRITICAL(&mux_);
  result = esp_spp_init(ESP_SPP_MODE_CB);
  if (result != ESP_OK) { fail(result, "SPP INIT"); end(); return false; }
  return true;
}

void BluetoothLink::end() {
  const Snapshot previous = snapshot();
  confirm(false);
  disconnect(previous.generation);
  portENTER_CRITICAL(&mux_);
  enabled_ = pairing_ = confirmation_ = serverReady_ = startPending_ = false;
  scanPending_ = discoverableReady_ = false;
  const bool hadSpp = initialized_ || previous.enabled;
  portEXIT_CRITICAL(&mux_);
  if (hadSpp && esp_spp_deinit() == ESP_OK) {
    const uint32_t started = millis();
    while (millis() - started < 2000) {
      portENTER_CRITICAL(&mux_);
      const bool complete = uninitialized_;
      portEXIT_CRITICAL(&mux_);
      if (complete) break;
      delay(5);
    }
  }
  if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_ENABLED) esp_bluedroid_disable();
  if (esp_bluedroid_get_status() == ESP_BLUEDROID_STATUS_INITIALIZED) esp_bluedroid_deinit();
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED) esp_bt_controller_disable();
  if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_INITED) esp_bt_controller_deinit();
  portENTER_CRITICAL(&mux_);
  initialized_ = false;
  portEXIT_CRITICAL(&mux_);
  // Keep the small PSRAM ring allocated: late callbacks cannot touch freed
  // memory, and re-entering Bluetooth setup does not fragment the audio heap.
}

BluetoothLink::Snapshot BluetoothLink::snapshot() const {
  portENTER_CRITICAL(&mux_);
  Snapshot state;
  state.enabled = enabled_; state.serverReady = serverReady_; state.connected = handle_ != 0;
  state.generation = session_.generation(); state.authenticated = session_.ready(state.generation);
  state.pairing = pairing_; state.confirmation = confirmation_; state.number = number_;
  state.connectedAt = connectedAt_; state.error = error_;
  state.errorStep = errorStep_; state.discoverableReady = discoverableReady_;
  portEXIT_CRITICAL(&mux_);
  return state;
}

void BluetoothLink::setPairing(bool enabled) {
  if (!enabled) confirm(false);
  portENTER_CRITICAL(&mux_);
  pairing_ = enabled && enabled_;
  // Do NOT touch GAP scan mode while SPP is still initializing. It may return
  // ESP_ERR_INVALID_STATE (0x103). Apply the desired mode only after SPP_START.
  if (enabled_) { scanPending_ = true; scanNextAt_ = 0; scanRetries_ = 0; }
  portEXIT_CRITICAL(&mux_);
}

void BluetoothLink::confirm(bool accept) {
  esp_bd_addr_t address{};
  portENTER_CRITICAL(&mux_);
  const bool pending = confirmation_;
  const bool permit = accept && pairing_ && enabled_ && millis() - confirmAt_ < 30000;
  memcpy(address, confirmAddress_, sizeof(address));
  confirmation_ = false;
  portEXIT_CRITICAL(&mux_);
  if (pending) {
    const esp_err_t result = esp_bt_gap_ssp_confirm_reply(address, permit);
    if (result != ESP_OK) fail(result, "SSP CONFIRM");
  }
}

void BluetoothLink::service() {
  const uint32_t now = millis();
  portENTER_CRITICAL(&mux_);
  const bool start = enabled_ && startPending_;
  startPending_ = false;
  const bool scan = enabled_ && serverReady_ && scanPending_ && int32_t(now - scanNextAt_) >= 0;
  const bool discoverable = pairing_;
  if (scan) scanPending_ = false;
  const bool expired = confirmation_ && now - confirmAt_ >= 30000;
  const bool close = closePending_;
  closePending_ = false;
  const uint32_t generation = session_.generation();
  portEXIT_CRITICAL(&mux_);
  if (expired) confirm(false);
  if (close) disconnect(generation);
  if (start) {
    const esp_err_t result = esp_spp_start_srv(ESP_SPP_SEC_AUTHENTICATE | ESP_SPP_SEC_ENCRYPT,
        ESP_SPP_ROLE_SLAVE, 0, "HelperMic");
    if (result != ESP_OK) fail(result, "SPP START");
  }
  if (scan) {
    const esp_err_t result = esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE,
        discoverable ? ESP_BT_GENERAL_DISCOVERABLE : ESP_BT_NON_DISCOVERABLE);
    if (result != ESP_OK) {
      fail(result, "SCAN MODE");
      portENTER_CRITICAL(&mux_);
      // In case the BT host becomes ready shortly after SPP_START, retry this
      // *mode change* without tearing down the entire Bluetooth controller.
      if (enabled_ && serverReady_ && scanRetries_ < 6) {
        ++scanRetries_; scanPending_ = true; scanNextAt_ = now + 500;
      }
      portEXIT_CRITICAL(&mux_);
    } else {
      portENTER_CRITICAL(&mux_);
      discoverableReady_ = true; scanRetries_ = 0;
      if (strcmp(errorStep_, "SCAN MODE") == 0) { error_ = 0; errorStep_ = ""; }
      portEXIT_CRITICAL(&mux_);
    }
  }
}

void BluetoothLink::disconnect(uint32_t generation) {
  portENTER_CRITICAL(&mux_);
  uint32_t handle = 0;
  if (session_.generation() == generation) {
    handle = handle_; handle_ = 0; session_.close(generation);
    rxRead_ = rxWrite_ = rxCount_ = 0; txPending_ = txOk_ = congested_ = false;
  }
  portEXIT_CRITICAL(&mux_);
  if (handle) esp_spp_disconnect(handle);
}

bool BluetoothLink::sameConnection(uint32_t generation) const {
  portENTER_CRITICAL(&mux_);
  const bool same = enabled_ && handle_ && session_.generation() == generation && !closePending_;
  portEXIT_CRITICAL(&mux_);
  return same;
}

int BluetoothLink::read(uint32_t generation, uint8_t *output, size_t count) {
  portENTER_CRITICAL(&mux_);
  if (!enabled_ || !handle_ || generation != session_.generation() || closePending_) {
    portEXIT_CRITICAL(&mux_); return -1;
  }
  const size_t take = count < rxCount_ ? count : rxCount_;
  const size_t first = take < RxCapacity - rxRead_ ? take : RxCapacity - rxRead_;
  if (first) memcpy(output, rx_ + rxRead_, first);
  if (take > first) memcpy(output + first, rx_, take - first);
  rxRead_ = (rxRead_ + take) % RxCapacity; rxCount_ -= take;
  portEXIT_CRITICAL(&mux_);
  return int(take);
}

bool BluetoothLink::write(uint32_t generation, const uint8_t *data, size_t count,
                          uint32_t deadlineStart, uint32_t deadlineMs, const std::atomic<bool> *cancel) {
  size_t offset = 0;
  while (offset < count) {
    if (!sameConnection(generation)) return false;
    if ((cancel && cancel->load()) || millis() - deadlineStart >= deadlineMs) { disconnect(generation); return false; }
    portENTER_CRITICAL(&mux_);
    const bool blocked = congested_ || txPending_;
    const uint32_t handle = handle_;
    portEXIT_CRITICAL(&mux_);
    if (blocked) { vTaskDelay(pdMS_TO_TICKS(5)); continue; }
    const size_t length = count - offset < TxChunk ? count - offset : TxChunk;
    memcpy(tx_, data + offset, length);
    portENTER_CRITICAL(&mux_);
    if (session_.generation() != generation || handle_ != handle) {
      portEXIT_CRITICAL(&mux_); return false;
    }
    txPending_ = true; txOk_ = false; txExpected_ = length;
    portEXIT_CRITICAL(&mux_);
    const esp_err_t result = esp_spp_write(handle, int(length), tx_);
    if (result != ESP_OK) { fail(result, "SPP WRITE"); disconnect(generation); return false; }
    const uint32_t chunkStarted = millis();
    bool done = false;
    while (sameConnection(generation)) {
      if ((cancel && cancel->load()) || millis() - deadlineStart >= deadlineMs || millis() - chunkStarted >= 5000) break;
      portENTER_CRITICAL(&mux_);
      done = !txPending_;
      const bool success = txOk_;
      portEXIT_CRITICAL(&mux_);
      if (done) {
        if (!success) { disconnect(generation); return false; }
        break;
      }
      vTaskDelay(pdMS_TO_TICKS(2));
    }
    if (!done || !sameConnection(generation)) { disconnect(generation); return false; }
    offset += length;
  }
  return sameConnection(generation);
}

bool BluetoothLink::authorize(uint32_t generation) {
  portENTER_CRITICAL(&mux_);
  const bool result = handle_ && session_.authorize(generation);
  portEXIT_CRITICAL(&mux_);
  return result;
}
uint32_t BluetoothLink::beginRequest(uint32_t generation) {
  portENTER_CRITICAL(&mux_);
  const uint32_t id = handle_ ? session_.beginRequest(generation) : 0;
  portEXIT_CRITICAL(&mux_);
  return id;
}
bool BluetoothLink::finishResponse(uint32_t generation, uint32_t id) {
  portENTER_CRITICAL(&mux_);
  const bool result = handle_ && session_.finishResponse(generation, id);
  portEXIT_CRITICAL(&mux_);
  return result;
}

void BluetoothLink::gapCallback(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param) {
  if (instance_) instance_->onGap(event, param);
}
void BluetoothLink::sppCallback(esp_spp_cb_event_t event, esp_spp_cb_param_t *param) {
  if (instance_) instance_->onSpp(event, param);
}

void BluetoothLink::onGap(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param) {
  if (event == ESP_BT_GAP_CFM_REQ_EVT) {
    portENTER_CRITICAL(&mux_);
    const bool permit = enabled_ && pairing_ && !confirmation_ && !handle_;
    if (permit) {
      confirmation_ = true; number_ = param->cfm_req.num_val; confirmAt_ = millis();
      memcpy(confirmAddress_, param->cfm_req.bda, sizeof(confirmAddress_));
    }
    portEXIT_CRITICAL(&mux_);
    if (!permit) esp_bt_gap_ssp_confirm_reply(param->cfm_req.bda, false);
  } else if (event == ESP_BT_GAP_PIN_REQ_EVT) {
    esp_bt_pin_code_t pin{};
    esp_bt_gap_pin_reply(param->pin_req.bda, false, 0, pin);  // No legacy 1234 fallback.
  } else if (event == ESP_BT_GAP_KEY_REQ_EVT) {
    esp_bt_gap_ssp_passkey_reply(param->key_req.bda, false, 0);
  } else if (event == ESP_BT_GAP_AUTH_CMPL_EVT) {
    portENTER_CRITICAL(&mux_);
    confirmation_ = false;
    if (param->auth_cmpl.stat != ESP_BT_STATUS_SUCCESS) {
      // 0xA000..0xA0FF are app diagnostics: low byte is *real* BT auth status.
      // Previously every failed pairing was misleadingly displayed as 0x0103.
      error_ = 0xA000 | uint8_t(param->auth_cmpl.stat);
      errorStep_ = "PAIR AUTH";
    } else if (strcmp(errorStep_, "PAIR AUTH") == 0) {
      error_ = 0; errorStep_ = "";
    }
    portEXIT_CRITICAL(&mux_);
  }
}

void BluetoothLink::onSpp(esp_spp_cb_event_t event, esp_spp_cb_param_t *param) {
  uint32_t reject = 0;
  portENTER_CRITICAL(&mux_);
  switch (event) {
    case ESP_SPP_INIT_EVT:
      initialized_ = param->init.status == ESP_SPP_SUCCESS;
      startPending_ = initialized_ && enabled_;
      if (!initialized_) { error_ = ESP_FAIL; errorStep_ = "SPP INIT CB"; }
      break;
    case ESP_SPP_UNINIT_EVT: uninitialized_ = true; initialized_ = false; serverReady_ = false; break;
    case ESP_SPP_START_EVT:
      serverReady_ = enabled_ && param->start.status == ESP_SPP_SUCCESS;
      if (serverReady_) {
        // Only now is the SPP server ready to be advertised.
        scanPending_ = true; scanNextAt_ = 0; scanRetries_ = 0;
      } else { error_ = ESP_FAIL; errorStep_ = "SPP START CB"; }
      break;
    case ESP_SPP_SRV_OPEN_EVT:
      if (param->srv_open.status != ESP_SPP_SUCCESS) { error_ = ESP_FAIL; errorStep_ = "SPP OPEN"; break; }
      if (!enabled_ || handle_) { reject = param->srv_open.handle; break; }
      handle_ = param->srv_open.handle; session_.open(); connectedAt_ = millis();
      rxRead_ = rxWrite_ = rxCount_ = 0;
      congested_ = txPending_ = txOk_ = closePending_ = false; error_ = 0; errorStep_ = "";
      break;
    case ESP_SPP_CLOSE_EVT:
      if (param->close.handle == handle_) {
        handle_ = 0; session_.close(session_.generation());
        rxRead_ = rxWrite_ = rxCount_ = 0; txPending_ = congested_ = false;
      }
      break;
    case ESP_SPP_CONG_EVT:
      if (param->cong.handle == handle_) congested_ = param->cong.cong;
      break;
    case ESP_SPP_WRITE_EVT:
      if (param->write.handle == handle_ && txPending_) {
        txPending_ = false;
        txOk_ = param->write.status == ESP_SPP_SUCCESS && param->write.len >= 0 && size_t(param->write.len) == txExpected_;
        congested_ = param->write.cong;
      }
      break;
    case ESP_SPP_DATA_IND_EVT:
      if (param->data_ind.handle != handle_ || !enabled_ || closePending_) break;
      if (param->data_ind.status != ESP_SPP_SUCCESS || param->data_ind.len > RxCapacity - rxCount_) {
        error_ = ESP_ERR_NO_MEM; errorStep_ = "RX OVERFLOW"; closePending_ = true; break;
      }
      {
        const size_t count = param->data_ind.len;
        const size_t first = count < RxCapacity - rxWrite_ ? count : RxCapacity - rxWrite_;
        memcpy(rx_ + rxWrite_, param->data_ind.data, first);
        if (count > first) memcpy(rx_, param->data_ind.data + first, count - first);
        rxWrite_ = (rxWrite_ + count) % RxCapacity; rxCount_ += count;
      }
      break;
    default: break;
  }
  portEXIT_CRITICAL(&mux_);
  if (reject) esp_spp_disconnect(reject);
}

}  // namespace helpermicbt
