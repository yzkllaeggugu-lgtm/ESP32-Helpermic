#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace helpermicbt {

constexpr uint32_t HeaderMax = 1024;
constexpr uint32_t RequestBodyMax = 960044;
constexpr uint32_t ResponseBodyMax = 16384;
constexpr uint32_t RequestIdMax = 2147483647;

inline bool encodeHeaderLength(uint32_t length, uint8_t out[4]) {
  if (!length || length > HeaderMax) return false;
  for (unsigned i = 0; i < 4; ++i) out[i] = uint8_t(length >> (8 * i));
  return true;
}
inline bool decodeHeaderLength(const uint8_t in[4], uint32_t &length) {
  length = uint32_t(in[0]) | (uint32_t(in[1]) << 8) | (uint32_t(in[2]) << 16) | (uint32_t(in[3]) << 24);
  return length > 0 && length <= HeaderMax;
}

// Stops at the end of the JSON header. A caller must validate authentication,
// JSON types and declared body size before consuming any body bytes.
class HeaderAccumulator {
 public:
  size_t consume(const uint8_t *input, size_t count) {
    size_t consumed = 0;
    while (consumed < count && !ready() && !failed_) {
      if (prefixUsed_ < 4) {
        prefix_[prefixUsed_++] = input[consumed++];
        if (prefixUsed_ == 4 && !decodeHeaderLength(prefix_, length_)) failed_ = true;
      } else {
        const size_t remaining = length_ - used_;
        const size_t take = count - consumed < remaining ? count - consumed : remaining;
        memcpy(header_ + used_, input + consumed, take);
        used_ += take;
        consumed += take;
        if (used_ == length_) header_[used_] = '\0';
      }
    }
    return consumed;
  }
  bool ready() const { return !failed_ && prefixUsed_ == 4 && used_ == length_ && length_ != 0; }
  bool failed() const { return failed_; }
  uint32_t length() const { return length_; }
  size_t wanted() const { return failed_ || ready() ? 0 : prefixUsed_ < 4 ? 4 - prefixUsed_ : length_ - used_; }
  const char *data() const { return header_; }
  void reset() { prefixUsed_ = 0; length_ = 0; used_ = 0; failed_ = false; header_[0] = '\0'; }

 private:
  uint8_t prefix_[4]{};
  uint8_t prefixUsed_ = 0;
  uint32_t length_ = 0;
  size_t used_ = 0;
  bool failed_ = false;
  char header_[HeaderMax + 1]{};
};

// UTF-8 and exactly one complete object. The JSON parser still validates the
// interior grammar; this prevents parsers that stop at '}' from accepting an
// appended object, raw NUL, malformed UTF-8 or trailing binary bytes.
inline bool validJsonObjectText(const char *text, size_t length, size_t maximum) {
  if (!text || !length || length > maximum) return false;
  for (size_t i = 0; i < length;) {
    const uint8_t c = uint8_t(text[i++]);
    if (!c) return false;
    if (c < 0x80) continue;
    uint32_t code; unsigned extra; uint32_t minimum;
    if (c >= 0xc2 && c <= 0xdf) { code = c & 0x1f; extra = 1; minimum = 0x80; }
    else if (c >= 0xe0 && c <= 0xef) { code = c & 0x0f; extra = 2; minimum = 0x800; }
    else if (c >= 0xf0 && c <= 0xf4) { code = c & 7; extra = 3; minimum = 0x10000; }
    else return false;
    if (extra > length - i) return false;
    while (extra--) {
      const uint8_t next = uint8_t(text[i++]);
      if ((next & 0xc0) != 0x80) return false;
      code = (code << 6) | (next & 0x3f);
    }
    if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return false;
  }
  bool quoted = false, escaped = false, began = false, ended = false;
  unsigned depth = 0;
  for (size_t i = 0; i < length; ++i) {
    const uint8_t c = uint8_t(text[i]);
    const bool space = c == ' ' || c == '\t' || c == '\n' || c == '\r';
    if (ended) { if (!space) return false; continue; }
    if (!began) { if (space) continue; if (c != '{') return false; began = true; depth = 1; continue; }
    if (quoted) {
      if (c < 0x20) return false;
      if (escaped) escaped = false;
      else if (c == '\\') escaped = true;
      else if (c == '"') quoted = false;
      continue;
    }
    if (c == '"') quoted = true;
    else if (c == '{' || c == '[') ++depth;
    else if (c == '}' || c == ']') {
      if (!depth) return false;
      if (--depth == 0) { if (c != '}') return false; ended = true; }
    }
  }
  return began && ended && !quoted;
}
inline bool validHeaderText(const char *text, size_t length) {
  return validJsonObjectText(text, length, HeaderMax);
}

inline bool validToken(const char *token, size_t length) {
  if (!token || length != 64) return false;
  for (size_t i = 0; i < length; ++i)
    if (!((token[i] >= '0' && token[i] <= '9') || (token[i] >= 'a' && token[i] <= 'f'))) return false;
  return true;
}
inline bool validHello(uint32_t version, uint32_t id, uint32_t length, const char *token, size_t tokenLength) {
  return version == 1 && id == 0 && length == 0 && validToken(token, tokenLength);
}
inline bool validResponse(uint32_t version, uint32_t id, uint32_t length, uint32_t status,
                          uint32_t expectedId, const char *contentType) {
  return version == 1 && id > 0 && id <= RequestIdMax && id == expectedId &&
      length <= ResponseBodyMax && status >= 200 && status <= 599 && contentType &&
      strcmp(contentType, "application/json") == 0;
}

enum class TokenDecision : uint8_t { Reject, Existing, Replace };
inline TokenDecision tokenDecision(const char *saved, size_t savedLength,
                                    const char *supplied, size_t suppliedLength, bool pairingWindow) {
  if (!validToken(supplied, suppliedLength)) return TokenDecision::Reject;
  if (validToken(saved, savedLength)) {
    unsigned difference = 0;
    for (size_t i = 0; i < 64; ++i) difference |= uint8_t(saved[i]) ^ uint8_t(supplied[i]);
    if (!difference) return TokenDecision::Existing;
  }
  return pairingWindow ? TokenDecision::Replace : TokenDecision::Reject;
}

// No transport operations here. A mismatch returns false; the caller must
// close the physical socket. Stale generations never change a new session.
class SessionGuard {
 public:
  uint32_t open() {
    advance(); open_ = true; authenticated_ = false; nextId_ = pendingId_ = 0;
    return generation_;
  }
  void close(uint32_t generation) {
    if (generation != generation_) return;
    advance(); open_ = authenticated_ = false; nextId_ = pendingId_ = 0;
  }
  bool authorize(uint32_t generation) {
    if (!open_ || generation != generation_) return false;
    authenticated_ = true;
    return true;
  }
  bool ready(uint32_t generation) const { return open_ && authenticated_ && generation == generation_; }
  uint32_t generation() const { return generation_; }
  uint32_t beginRequest(uint32_t generation) {
    if (!ready(generation) || pendingId_ || nextId_ == RequestIdMax) return 0;
    pendingId_ = ++nextId_;
    return pendingId_;
  }
  bool finishResponse(uint32_t generation, uint32_t id) {
    if (!ready(generation) || !pendingId_ || pendingId_ != id) return false;
    pendingId_ = 0;
    return true;
  }

 private:
  void advance() { if (++generation_ == 0) ++generation_; }
  uint32_t generation_ = 0, nextId_ = 0, pendingId_ = 0;
  bool open_ = false, authenticated_ = false;
};

}  // namespace helpermicbt
