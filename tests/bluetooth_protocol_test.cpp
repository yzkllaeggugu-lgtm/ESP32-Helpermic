#include "BluetoothFrame.h"
#include <ArduinoJson.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace helpermicbt;
std::string fixtureDirectory;

void expect(bool condition, const char* expression, int line) {
  if (!condition) throw std::runtime_error("line " + std::to_string(line) + ": " + expression);
}
#define EXPECT(expression) expect((expression), #expression, __LINE__)

std::vector<uint8_t> fixture(const char* name) {
  std::ifstream input(fixtureDirectory + "/" + name + ".hex");
  if (!input) throw std::runtime_error(std::string("Missing shared fixture: ") + name);
  const std::string source((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
  std::string hex;
  for (const char ch : source) if (!std::isspace(static_cast<unsigned char>(ch))) hex += ch;
  EXPECT(hex.size() % 2 == 0);
  std::vector<uint8_t> result;
  for (size_t i = 0; i < hex.size(); i += 2) result.push_back(uint8_t(std::stoul(hex.substr(i, 2), nullptr, 16)));
  return result;
}

void sharedGoldenFrames() {
  for (const char* name : {"hello", "hello_ack", "health_request", "response_ru", "wav_request"}) {
    const auto bytes = fixture(name);
    HeaderAccumulator reader;
    const size_t consumed = reader.consume(bytes.data(), bytes.size());
    EXPECT(reader.ready());
    EXPECT(!reader.failed());
    EXPECT(consumed == reader.length() + 4);
    EXPECT(validHeaderText(reader.data(), reader.length()));
    JsonDocument document;
    EXPECT(!deserializeJson(document, reader.data(), reader.length()));
    EXPECT(document["v"].as<unsigned>() == 1);
    EXPECT(document["length"].as<size_t>() == bytes.size() - consumed);
    const std::string type = document["type"].as<std::string>();
    if (type == "hello") {
      const std::string token = document["token"].as<std::string>();
      EXPECT(validHello(1, document["id"], document["length"], token.data(), token.size()));
    } else if (type == "response") {
      EXPECT(validResponse(1, document["id"], document["length"], document["status"], 2, document["content_type"]));
      JsonDocument body;
      EXPECT(!deserializeJson(body, bytes.data() + consumed, bytes.size() - consumed));
      EXPECT(body["transcript"].as<std::string>() == "Привет, мир. Проверка шёпота.");
    } else if (document["content_type"] == "audio/wav") {
      EXPECT(bytes.size() - consumed == 8044);
      EXPECT(std::string(reinterpret_cast<const char*>(bytes.data() + consumed), 4) == "RIFF");
    }
    uint8_t prefix[4]{};
    EXPECT(encodeHeaderLength(reader.length(), prefix));
    for (size_t i = 0; i < 4; ++i) EXPECT(prefix[i] == bytes[i]);
  }
}

void fragmentedHeaderStopsBeforeBinaryPayload() {
  const auto bytes = fixture("wav_request");
  for (const size_t fragment : {size_t(1), size_t(3), size_t(17), bytes.size()}) {
    HeaderAccumulator reader;
    size_t consumed = 0;
    while (!reader.ready() && consumed < bytes.size()) {
      const size_t count = std::min(fragment, bytes.size() - consumed);
      const size_t taken = reader.consume(bytes.data() + consumed, count);
      EXPECT(taken > 0);
      consumed += taken;
    }
    EXPECT(reader.ready());
    EXPECT(consumed == reader.length() + 4);
    EXPECT(bytes.size() - consumed == 8044);
    EXPECT(reader.consume(bytes.data() + consumed, bytes.size() - consumed) == 0);
  }
}

void truncatedFramesNeverBecomeReadyAndResetStartsFresh() {
  const auto bytes = fixture("hello");
  for (size_t end = 0; end < bytes.size(); ++end) {
    HeaderAccumulator reader;
    EXPECT(reader.consume(bytes.data(), end) == end);
    EXPECT(!reader.ready());
    reader.reset();
    EXPECT(reader.consume(bytes.data(), bytes.size()) == bytes.size());
    EXPECT(reader.ready());
  }
}

void headerAndBodyBoundsRejectOverflow() {
  for (const uint32_t length : {uint32_t(0), uint32_t(1025), uint32_t(0x80000000), uint32_t(0xffffffff)}) {
    const uint8_t bytes[] = {uint8_t(length), uint8_t(length >> 8), uint8_t(length >> 16), uint8_t(length >> 24), 123};
    HeaderAccumulator reader;
    EXPECT(reader.consume(bytes, sizeof(bytes)) == 4);
    EXPECT(reader.failed());
    EXPECT(!reader.ready());
    uint8_t encoded[4]{};
    EXPECT(!encodeHeaderLength(length, encoded));
  }
  std::vector<uint8_t> largest(4 + HeaderMax, ' ');
  EXPECT(encodeHeaderLength(HeaderMax, largest.data()));
  HeaderAccumulator reader;
  EXPECT(reader.consume(largest.data(), largest.size()) == largest.size());
  EXPECT(reader.ready());
  EXPECT(reader.length() == HeaderMax);
  EXPECT(reader.data()[HeaderMax] == '\0');
  EXPECT(RequestBodyMax == 960044);
  EXPECT(validResponse(1, 1, ResponseBodyMax, 200, 1, "application/json"));
  EXPECT(!validResponse(1, 1, ResponseBodyMax + 1, 200, 1, "application/json"));
}

void authenticationCannotBeChangedOutsidePhysicalSetup() {
  const std::string saved(64, 'a');
  const std::string replacement(64, 'b');
  EXPECT(tokenDecision(saved.data(), saved.size(), saved.data(), saved.size(), false) == TokenDecision::Existing);
  EXPECT(tokenDecision(saved.data(), saved.size(), replacement.data(), replacement.size(), false) == TokenDecision::Reject);
  EXPECT(tokenDecision(saved.data(), saved.size(), replacement.data(), replacement.size(), true) == TokenDecision::Replace);
  EXPECT(tokenDecision(nullptr, 0, replacement.data(), replacement.size(), false) == TokenDecision::Reject);
  EXPECT(tokenDecision(nullptr, 0, replacement.data(), replacement.size(), true) == TokenDecision::Replace);
  const std::string uppercase(64, 'A');
  EXPECT(tokenDecision(saved.data(), saved.size(), uppercase.data(), uppercase.size(), true) == TokenDecision::Reject);
  EXPECT(!validHello(1, 0, 0, replacement.data(), 63));
  EXPECT(!validHello(2, 0, 0, replacement.data(), replacement.size()));
  EXPECT(!validHello(1, 1, 0, replacement.data(), replacement.size()));
  EXPECT(!validHello(1, 0, 1, replacement.data(), replacement.size()));
}

void malformedHeaderTextCannotHideTrailingDataOrInvalidUtf8() {
  const std::string valid = R"({"text":"скобки } { \" [ ]","nested":[{"x":1}]})";
  EXPECT(validHeaderText(valid.data(), valid.size()));
  const std::string whitespace = valid + "\r\n\t ";
  EXPECT(validHeaderText(whitespace.data(), whitespace.size()));
  for (const std::string& invalid : {std::string("[]"), std::string("{}{}"), std::string("{}x"),
       std::string("{}\0", 3), std::string("{\"x\":\"line\nline\"}")}) {
    EXPECT(!validHeaderText(invalid.data(), invalid.size()));
  }
  const std::vector<std::vector<uint8_t>> invalidUtf8 = {
    {0xc0, 0xaf}, {0xed, 0xa0, 0x80}, {0xf4, 0x90, 0x80, 0x80}, {0xe2, 0x82}, {0x80},
  };
  for (const auto& bytes : invalidUtf8) {
    const std::string text = "{\"x\":\"" + std::string(bytes.begin(), bytes.end()) + "\"}";
    EXPECT(!validHeaderText(text.data(), text.size()));
  }
}

void responseMustMatchOutstandingRequestAndBodyType() {
  EXPECT(validResponse(1, 4, 0, 202, 4, "application/json"));
  EXPECT(!validResponse(1, 3, 0, 202, 4, "application/json"));
  EXPECT(!validResponse(1, 0, 0, 202, 0, "application/json"));
  EXPECT(!validResponse(1, 0x80000000, 0, 202, 0x80000000, "application/json"));
  EXPECT(!validResponse(1, 4, 0, 199, 4, "application/json"));
  EXPECT(!validResponse(1, 4, 0, 600, 4, "application/json"));
  EXPECT(!validResponse(1, 4, 0, 202, 4, "text/plain"));
}

void onlyOneAuthenticatedRequestCanBeOutstanding() {
  SessionGuard session;
  const uint32_t generation = session.open();
  EXPECT(!session.ready(generation));
  EXPECT(session.beginRequest(generation) == 0);
  EXPECT(session.authorize(generation));
  EXPECT(session.beginRequest(generation) == 1);
  EXPECT(session.beginRequest(generation) == 0);
  EXPECT(!session.finishResponse(generation, 2));
  EXPECT(session.beginRequest(generation) == 0);
  EXPECT(session.finishResponse(generation, 1));
  EXPECT(session.beginRequest(generation) == 2);
  session.close(generation);
  EXPECT(!session.ready(generation));
  EXPECT(!session.finishResponse(generation, 2));
}

void oldWorkersCannotReuseAReconnectedSession() {
  SessionGuard session;
  const uint32_t previous = session.open();
  EXPECT(session.authorize(previous));
  EXPECT(session.beginRequest(previous) == 1);
  session.close(previous);
  const uint32_t current = session.open();
  EXPECT(current != previous);
  EXPECT(!session.authorize(previous));
  EXPECT(session.authorize(current));
  EXPECT(session.beginRequest(current) == 1);
  session.close(previous);
  EXPECT(session.ready(current));
  EXPECT(!session.finishResponse(previous, 1));
  EXPECT(session.beginRequest(previous) == 0);
  EXPECT(session.beginRequest(current) == 0);
  EXPECT(session.finishResponse(current, 1));
}
} // namespace

int main(int argc, char** argv) {
  if (argc != 2) { std::cerr << "Expected shared fixture directory\n"; return 2; }
  fixtureDirectory = argv[1];
  const struct Test { const char* name; void (*run)(); } tests[] = {
    {"shared Android/firmware golden frames", sharedGoldenFrames},
    {"fragmented header and payload boundary", fragmentedHeaderStopsBeforeBinaryPayload},
    {"truncation and fresh parser reset", truncatedFramesNeverBecomeReadyAndResetStartsFresh},
    {"frame length bounds", headerAndBodyBoundsRejectOverflow},
    {"physical setup authorizes token replacement", authenticationCannotBeChangedOutsidePhysicalSetup},
    {"strict UTF-8 and single JSON header", malformedHeaderTextCannotHideTrailingDataOrInvalidUtf8},
    {"response ID, status and content type", responseMustMatchOutstandingRequestAndBodyType},
    {"authenticated single outstanding request", onlyOneAuthenticatedRequestCanBeOutstanding},
    {"disconnected workers cannot reuse a session", oldWorkersCannotReuseAReconnectedSession},
  };
  unsigned failed = 0;
  for (const Test& test : tests) {
    try { test.run(); std::cout << "PASS " << test.name << '\n'; }
    catch (const std::exception& error) { ++failed; std::cerr << "FAIL " << test.name << ": " << error.what() << '\n'; }
  }
  const unsigned count = sizeof(tests) / sizeof(tests[0]);
  std::cout << count - failed << '/' << count << " Bluetooth regression scenarios passed\n";
  return failed ? 1 : 0;
}
