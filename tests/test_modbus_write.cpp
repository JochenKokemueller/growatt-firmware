#include <Arduino.h>
#include <ModbusMaster.h>
#include "Growatt.h"
#include "AdapterDiagnostics.h"

#include <cstdlib>
#include <iostream>
#include <vector>

extern ModbusMaster Modbus;

#include "ReplyStream.h"

int main() {
  const std::vector<uint8_t> request = {0x01, 0x06, 0x0b, 0xe8,
                                        0x00, 0x64, 0x0a, 0x31};
  struct Case {
    const char* name;
    std::vector<uint8_t> reply;
    uint8_t expected;
  };
  const Case cases[] = {
      {"illegal value survives to caller", {1, 0x86, 3, 0x02, 0x61}, 0x03},
      {"illegal address survives to caller", {1, 0x86, 2, 0xc3, 0xa1}, 0x02},
      {"library timeout survives to caller", {}, 0xe2},
      {"successful write remains code zero", request, 0x00},
  };
  for (const auto& test : cases) {
    ReplyStream stream(test.reply);
    Modbus.begin(1, stream);
    Growatt inverter;
    AdapterDiagnostics::TraceSnapshot before{};
    AdapterDiagnostics::copySnapshot(before);
    const uint8_t actual = inverter.WriteHoldingReg(3048, 100);
#if ADAPTER_DIAGNOSTICS == 1
    AdapterDiagnostics::TraceSnapshot after{};
    AdapterDiagnostics::copySnapshot(after);
    if (after.count != before.count + 2 || after.events[after.count-1].result != test.expected ||
        after.events[after.count-1].function != 6 || after.events[after.count-1].address != 3048 ||
        after.events[after.count-1].count != 1 || after.events[after.count-1].source != AdapterDiagnostics::DirectWrite) { std::cerr << "FAIL: missing or incorrect write transaction trace\n"; return 2; }
#endif
    if (actual != test.expected || stream.transmitted != request) {
      std::cerr << "FAIL: " << test.name << ": expected code "
                << unsigned(test.expected) << ", got " << unsigned(actual)
                << "; request matches: " << (stream.transmitted == request)
                << '\n';
      return EXIT_FAILURE;
    }
    std::cout << "PASS: " << test.name << '\n';
  }
  struct ReadCase { const char* name; std::vector<uint8_t> reply; bool wide; bool success; uint8_t code; uint32_t value; };
  const ReadCase reads[] = {
    {"single input word", {1,4,2,0,9,0x79,0x36}, false, true, 0, 9},
    {"two input words", {1,4,4,0,9,0x12,0x34,0x26,0xf1}, true, true, 0, 0x00091234},
    {"read exception", {1,0x84,3,3,1}, false, false, 3, 0},
    {"read CRC error", {1,4,2,0,9,0,0}, false, false, 0xe3, 0},
    {"read timeout", {}, false, false, 0xe2, 0},
  };
  for (const auto& test : reads) {
    ReplyStream stream(test.reply); Modbus.begin(1, stream); Growatt inverter;
    uint16_t narrow = 0; uint32_t wide = 0;
    const bool success = test.wide ? inverter.ReadInputReg(3171, &wide) : inverter.ReadInputReg(3171, &narrow);
    const std::vector<uint8_t> expected = test.wide ? std::vector<uint8_t>{1,4,0x0c,0x63,0,2,0x82,0x85} : std::vector<uint8_t>{1,4,0x0c,0x63,0,1,0xc2,0x84};
    if (success != test.success || stream.transmitted != expected || (success && (test.wide ? wide : narrow) != test.value)) {
      std::cerr << "FAIL: " << test.name << " success=" << success << " value=" << (test.wide ? wide : narrow) << '\n'; return 3;
    }
#if ADAPTER_DIAGNOSTICS == 1
    AdapterDiagnostics::TraceSnapshot snapshot{}; AdapterDiagnostics::copySnapshot(snapshot);
    const auto& end = snapshot.events[snapshot.count-1];
    if (end.result != test.code || end.address != 3171 || end.function != 4 || end.count != (test.wide ? 2 : 1) || end.source != AdapterDiagnostics::DirectRead) return 4;
    if (test.code == 0xe2 && end.elapsed_ms < 2000) return 5;
#endif
    std::cout << "PASS: " << test.name << '\n';
  }
  // Breaks caught: FC06 substitution, reversed/stale words, duplicate requests,
  // bool conversion of raw exceptions, wrong trace count/function and address wrap.
  const std::vector<uint8_t> pairRequest =
      {1,0x10,0x0b,0xde,0,2,4,0xa0,0,0x17,0x3b,0x60,0x6c};
  const Case pairCases[] = {
      {"pair success", {1,0x10,0x0b,0xde,0,2,0x23,0xd6}, 0},
      {"pair illegal function", {1,0x90,1,0x8d,0xc0}, 1},
      {"pair illegal address", {1,0x90,2,0xcd,0xc1}, 2},
      {"pair illegal value", {1,0x90,3,0x0c,1}, 3},
      {"pair CRC error", {1,0x10,0x0b,0xde,0,2,0,0}, 0xe3},
      {"pair real timeout", {}, 0xe2},
  };
  for (const auto& test : pairCases) {
    ReplyStream stream(test.reply); Modbus.begin(1, stream); Growatt inverter;
    AdapterDiagnostics::TraceSnapshot before{}, after{};
    AdapterDiagnostics::copySnapshot(before);
    const auto started = millis();
    const uint8_t actual = inverter.WriteHoldingRegPair(3038,40960,5947);
    AdapterDiagnostics::copySnapshot(after);
    if (actual != test.expected || stream.transmitted != pairRequest ||
        (test.expected == 0xe2 && millis()-started < 2000)) {
      std::cerr << "FAIL: " << test.name << '\n'; return 6;
    }
#if ADAPTER_DIAGNOSTICS == 1
    if (after.count != before.count+2) return 7;
    const auto& begin = after.events[after.count-2];
    const auto& end = after.events[after.count-1];
    if (begin.kind != AdapterDiagnostics::ModbusBegin ||
        end.kind != AdapterDiagnostics::ModbusEnd || end.seq != begin.seq+1 ||
        begin.source != AdapterDiagnostics::DirectWrite || end.source != begin.source ||
        begin.function != 16 || end.function != 16 ||
        begin.address != 3038 || end.address != 3038 ||
        begin.count != 2 || end.count != 2 || end.result != test.expected ||
        (test.expected == 0xe2 && end.elapsed_ms < 2000)) return 8;
#else
    if (after.count != 0 || before.count != 0) return 9;
#endif
    std::cout << "PASS: " << test.name << '\n';
  }
  {
    ReplyStream stream({1,0x10,0x0b,0xde,0,2,0x23,0xd6});
    Modbus.begin(1,stream); Modbus.setTransmitBuffer(0,0x1111); Modbus.setTransmitBuffer(1,0x2222);
    Growatt inverter;
    const auto result = inverter.WriteHoldingRegPair(3038,0,5947);
    const std::vector<uint8_t> expected = {1,0x10,0x0b,0xde,0,2,4,0,0,0x17,0x3b,0x42,0x6c};
    if (result != 0 || stream.transmitted != expected) return 10;
    std::cout << "PASS: pair overwrites both transmit words\n";
  }
  {
    ReplyStream stream({}); Modbus.begin(1,stream); Growatt inverter;
    AdapterDiagnostics::TraceSnapshot before{}, after{}; AdapterDiagnostics::copySnapshot(before);
    const auto result = inverter.WriteHoldingRegPair(65535,0,65535);
    AdapterDiagnostics::copySnapshot(after);
    if (result != 2 || !stream.transmitted.empty() || after.count != before.count) return 11;
    std::cout << "PASS: pair address wrap rejected locally without UART or trace\n";
  }
  {
    ReplyStream stream({1,0x10,0xff,0xfe,0,2,0x10,0x2c});
    Modbus.begin(1,stream); Growatt inverter;
    const auto result = inverter.WriteHoldingRegPair(65534,65535,0);
    const std::vector<uint8_t> expected = {1,0x10,0xff,0xfe,0,2,4,0xff,0xff,0,0,0x38,0xb7};
    if (result != 0 || stream.transmitted != expected) return 12;
    std::cout << "PASS: pair highest valid start and word boundaries\n";
  }
  std::cout << "18 Modbus cases passed (real library, emulated UART).\n";
}
