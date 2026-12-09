# Shared Bluetooth protocol fixtures

These hexadecimal files contain exact protocol-v1 wire bytes: a four-byte little-endian header length, a UTF-8 JSON object, then the declared binary body. Whitespace between hex pairs is formatting only.

Both Android JVM tests and firmware host tests consume these same files. The token is a fixed test value, not a real credential. `wav_request.hex` contains 250 ms of silent, mono PCM16 audio at 16 kHz. `response_ru.hex` exercises UTF-8 byte lengths with Russian text.

Field order is not a protocol requirement. Readers must preserve the frame semantics and body bytes; encoders may serialize JSON keys in another order.
