# HelperMic Bluetooth protocol v1 (firmware / Android 0.4.2)

## Purpose and roles

Bluetooth carries configuration, microphone WAV data and results between the stick and phone. Recognition and external HTTP/HTTPS API calls continue in the phone app using its normal network, including the user's VPN. The VPN application and its settings are not changed. The previous Wi-Fi transport remains an optional mode.

The stick is an authenticated and encrypted Bluetooth Classic SPP server. Android opens a **secure** RFCOMM socket with service UUID `00001101-0000-1000-8000-00805f9b34fb`. Do not use the insecure RFCOMM factory or stock SPP `SEC_NONE`. Pairing uses numeric comparison: display the same six digits on the stick and Android; large M5 accepts, small B rejects. New pairing is permitted only while a physical setup window is open. Legacy PIN pairing is rejected.

Android's system Bluetooth settings perform discovery/pairing. HelperMic selects from already bonded devices; it requests Bluetooth Connect permission on Android 12+, without doing app-level discovery or location access.

Android initiates the connection and sends the handshake. Afterward the **stick sends requests** and the **phone sends responses** on the same persistent stream. At most one request is outstanding. JSON job routes and response bodies are the same as the existing HTTP protocol, including WAV validation, local recognition, optional external API and polling of accepted jobs.

## Frames

Every frame consists of:

1. Four bytes: unsigned little-endian length of the UTF-8 JSON header, from 1 through **1024**.
2. Exactly that many bytes of JSON header (no terminator).
3. Exactly `length` bytes of binary body.

The header must be a JSON object. `v`, `id`, `length` and `status` are integer values (no numeric strings, fractional values, negatives or booleans). `v` is **1**. Maximum request body is **960044** bytes; maximum response body is **16384** bytes. Handshake frames have `length: 0`.

Validate the header, role, session state and type-specific body size **before allocating or reading a body**. Unsupported version, malformed/truncated frame, extra or invalid payload declaration, mismatched response ID, timeout or lost connection closes that session. Never attempt to find a new frame boundary inside a partially received WAV. A fresh connection always begins with a fresh handshake.

## Handshake

Phone to stick:

```json
{"v":1,"type":"hello","id":0,"length":0,"token":"64_lowercase_hex_characters"}
```

The token is the existing app pairing token, persisted before any connection. The stick accepts an already saved matching token in normal operation. It may create or replace a token **only in the physical Bluetooth setup window**. A Bluetooth bond alone does not permit replacing a saved token during ordinary operation.

On a successful setup handshake, persist `transport: "bluetooth"` and the token in the existing single `phone_cfg` JSON value; preserve any existing Wi-Fi details. A Bluetooth configuration may have an empty SSID. Switching from direct API mode to Bluetooth enables companion mode. In saved Bluetooth mode Wi-Fi is off, and the known phone can reconnect after a reboot without opening a new pairing window.

Stick to phone, success:

```json
{"v":1,"type":"hello_ack","id":0,"length":0,"ok":true,"device":"HelperMic","version":"0.4.2","device_id":"AA:BB:CC:DD:EE:FF"}
```

Failure:

```json
{"v":1,"type":"hello_ack","id":0,"length":0,"ok":false,"error":"Hold B for Bluetooth setup"}
```

After failure, close the session. Android marks the device paired in app settings only after a valid success acknowledgment. Its selected physical device must already have an Android bond. Do not send API keys or Wi-Fi passwords in this handshake.

For Bluetooth handshakes, `device_id` is the stick's **Bluetooth MAC address** (not its Wi-Fi MAC). Android compares it, case-insensitively, with the selected bonded device address. Firmware obtains this from the Bluetooth controller / `ESP_MAC_BT` without enabling Wi-Fi.

## Requests from stick to phone

IDs are positive integers 1 through 2147483647, increasing within a session. A new session resets IDs. Metadata names are exact:

```json
{"v":1,"type":"request","id":1,"method":"GET","path":"/v1/health","content_type":"","length":0}
```

```json
{"v":1,"type":"request","id":2,"method":"POST","path":"/v1/jobs","content_type":"audio/wav","length":32044}
```

For `POST /v1/jobs`, the binary body is the same PCM16 mono 16 kHz WAV used by HTTP. GET requests and inbox acknowledgments have no body. Allowed routes:

- `GET /v1/health`
- `POST /v1/jobs`, `content_type: "audio/wav"`
- `GET /v1/jobs/{32_lowercase_hex_id}`
- `GET /v1/inbox`
- `POST /v1/inbox/{32_lowercase_hex_id}/ack`

Handshake authenticates this connection; the token is not repeated in each frame. The Android Bluetooth adapter dispatches authenticated requests through the same job handler as HTTP and updates the same last-seen indicator. It must not turn a rejected or truncated frame into an accepted request.

## Responses from phone to stick

```json
{"v":1,"type":"response","id":2,"status":202,"content_type":"application/json","length":41}
```

The binary body is UTF-8 JSON from the existing endpoint. `id` matches the outstanding request. Status is an integer from 200 through 599. The example body's actual byte length must always be computed by the sender (do not hardcode example lengths).

## Timeouts and reconnect

- Handshake deadline: 20 seconds after RFCOMM connection is established. System pairing occurs before that secure socket becomes usable.
- Frame/header idle deadline: 90 seconds; body/read/write deadline: at most 90 seconds for a complete frame. Health requests normally occur every 10 seconds when idle.
- Cancel, service stop, Bluetooth-off, lost link, overflow and timeouts close the socket/session. Android closes the underlying BluetoothSocket to interrupt blocking connect/read calls.
- The phone reconnects to the saved bonded device every 10 seconds after a failed/disconnected session, while the foreground link service is enabled. No hidden parallel connection loops.
- A lost `POST /v1/jobs` acknowledgment never triggers an automatic WAV resubmission or Wi-Fi fallback. The user can check history. GET polling of a known accepted job may resume after reconnection.
- Firmware checks a connection generation before and during transfer; an old worker cannot write into a newly opened session. Callback buffers and writes are bounded, and failures are surfaced rather than silently dropping bytes.

## Device setup controls

Hold B for five seconds to open Bluetooth pairing. A short B on the Bluetooth setup screen switches to the previous Wi-Fi setup; a short B on the Wi-Fi setup screen switches back. While a numeric confirmation is displayed, M5 accepts and B rejects instead of switching modes. Keep these radio modes separate during setup to limit internal RAM use. Outside setup, recording and scrolling controls remain unchanged.

The app's existing paired Wi-Fi settings migrate as Wi-Fi. New installations can default to Bluetooth. Selecting a transport closes the previous link and does not change external API configuration. In Bluetooth mode no phone hotspot is required.

## Verification scope

Automated checks cover framing, bounds, partial reads, failed authentication/setup, request IDs, disconnect behavior and request replay rules. Compilation and host tests do not establish radio throughput, SSP dialogs or background operation on the user's actual devices; those require a phone and stick test.
