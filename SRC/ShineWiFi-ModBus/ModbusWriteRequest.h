#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>

struct ModbusWriteRequest {
  uint8_t function;
  uint16_t address;
  uint16_t values[2];
  uint16_t count;
};

inline bool parseModbusWriteWord(const char* text, uint16_t& result) {
  if (!text || !*text) return false;
  uint16_t value = 0;
  for (const char* cursor = text; *cursor; ++cursor) {
    if (*cursor < '0' || *cursor > '9') return false;
    const unsigned digit = *cursor - '0';
    if (value > (65535u - digit) / 10u) return false;
    value = static_cast<uint16_t>(value * 10u + digit);
  }
  result = value;
  return true;
}

inline bool parseModbusWriteRequest(const char* function, const char* address,
                                   const char* first, const char* second,
                                   ModbusWriteRequest& result) {
  ModbusWriteRequest parsed{};
  if (!function || std::strcmp(function, "6") == 0) {
    parsed.function = 6;
    parsed.count = 1;
    if (second) return false;
  } else if (std::strcmp(function, "16") == 0) {
    parsed.function = 16;
    parsed.count = 2;
    if (!parseModbusWriteWord(second, parsed.values[1])) return false;
  } else {
    return false;
  }
  if (!parseModbusWriteWord(address, parsed.address) ||
      !parseModbusWriteWord(first, parsed.values[0]) ||
      (parsed.count == 2 && parsed.address == 65535)) return false;
  result = parsed;
  return true;
}

// Keep the full body length: framework argument decoding can discard bare keys
// or preserve embedded NULs that disappear at a later C-string boundary.
struct ModbusWriteBody {
  const char* data;
  size_t length;
  const char* contentType;
  size_t contentTypeLength;
  const char* contentLength;
  size_t contentLengthLength;
  bool queryArguments;
};

inline bool parseModbusWriteBody(const ModbusWriteBody& input, ModbusWriteRequest& result) {
  constexpr size_t maxBody = 512;
  if (!input.data || !input.length || input.length > maxBody || input.queryArguments ||
      !input.contentType || input.contentTypeLength != 10 ||
      std::memcmp(input.contentType, "text/plain", 10) != 0 ||
      !input.contentLength || !input.contentLengthLength) return false;
  size_t declared = 0;
  for (size_t i = 0; i < input.contentLengthLength; ++i) {
    const char digit = input.contentLength[i];
    if (digit < '0' || digit > '9' || declared > (maxBody - (digit - '0')) / 10) return false;
    declared = declared * 10 + (digit - '0');
  }
  if (declared != input.length) return false;
  char body[maxBody + 1];
  for (size_t i = 0; i < input.length; ++i) {
    const char c = input.data[i];
    // Canonical ASCII fields only: no URL decoding or truncation is permitted.
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
          (c >= '0' && c <= '9') || c == '&' || c == '=')) return false;
    body[i] = c;
  }
  body[input.length] = 0;
  const char* names[] = {"operation","registerType","type","function","reg","val","val2"};
  char* fields[7]{};
  for (char* cursor = body; cursor;) {
    char* next = std::strchr(cursor, '&');
    if (next) *next++ = 0;
    char* equal = std::strchr(cursor, '=');
    if (!equal) return false;
    *equal++ = 0;
    if (std::strchr(equal, '=')) return false;
    size_t index = 0;
    while (index < 7 && std::strcmp(cursor,names[index]) != 0) ++index;
    if (index == 7 || fields[index]) return false;
    fields[index] = equal;
    cursor = next;
  }
  if (!fields[0] || std::strcmp(fields[0], "W") != 0 ||
      !fields[1] || std::strcmp(fields[1], "H") != 0 ||
      !fields[2] || std::strcmp(fields[2], "16b") != 0) return false;
  return parseModbusWriteRequest(fields[3],fields[4],fields[5],fields[6],result);
}

// A true return means the request was valid; modbusResult still determines success.
template<class Inverter>
bool executeModbusWriteBody(Inverter& inverter, const ModbusWriteBody& input,
                           ModbusWriteRequest& request, uint8_t& modbusResult) {
  if (!parseModbusWriteBody(input,request)) return false;
  modbusResult = request.function == 16
      ? inverter.WriteHoldingRegPair(request.address,request.values[0],request.values[1])
      : inverter.WriteHoldingReg(request.address,request.values[0]);
  return true;
}
