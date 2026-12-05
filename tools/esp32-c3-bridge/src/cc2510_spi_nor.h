// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "cc2510_usb.h"

namespace CC2510NorUSB
{
constexpr uint8_t selectPin = 0x94; // P1.4
constexpr uint8_t clockPin = 0x95;  // P1.5
constexpr uint8_t outputPin = 0x96; // P1.6
constexpr uint8_t port1 = 0x90;
constexpr uint32_t w25x10cl = 0xef3011;
constexpr uint32_t capacity = 128UL * 1024;
constexpr uint16_t readSize = 512;

void select(bool active)
{
  cc.opcode(active ? 0xc2 : 0xd2, selectPin);
}

uint8_t transfer(uint8_t output)
{
  uint8_t input = 0;
  for (uint8_t mask = 0x80; mask; mask >>= 1)
  {
    cc.opcode((output & mask) ? 0xd2 : 0xc2, outputPin);
    cc.opcode(0xd2, clockPin);
    input = (input << 1) | (cc.opcode(0xe5, port1) >> 7);
    cc.opcode(0xc2, clockPin);
  }
  return input;
}

uint32_t readId()
{
  select(true);
  transfer(0x9f);
  uint32_t result = 0;
  for (uint8_t i = 0; i < 3; ++i)
    result = (result << 8) | transfer(0xff);
  select(false);
  return result;
}

// The fixed routine at F100 reads 512 bytes into F400..F5FF.
// Inputs in R4:R5:R6 are the 24-bit address. Registers are in bank 0.
// It sends only READ (03h), clocks out bytes, raises CS and halts (A5h).
// The mode-0 transfer subroutine starts at F12D.
static const uint8_t readRoutine[] = {
  0xc2, 0xaf, 0x75, 0x81, 0x30,                  // Disable IRQ and set stack
  0xc2, 0x94, 0x74, 0x03, 0x12, 0xf1, 0x2d,      // CS low and READ command
  0xec, 0x12, 0xf1, 0x2d, 0xed, 0x12, 0xf1, 0x2d, // First two address bytes
  0xee, 0x12, 0xf1, 0x2d,                        // Third address byte
  0x90, 0xf4, 0x00, 0x78, 0x00, 0x79, 0x02,      // DPTR=F400; 2 x 256 bytes
  0x74, 0xff, 0x12, 0xf1, 0x2d, 0xf0, 0xa3,      // Clock input byte into XRAM
  0xd8, 0xf7, 0xd9, 0xf5, 0xd2, 0x94, 0xa5,      // Repeat, CS high, breakpoint
  0x7f, 0x08, 0x33, 0x92, 0x96, 0xd2, 0x95,      // Set MOSI and raise clock
  0xa2, 0x97, 0xc2, 0x95, 0xdf, 0xf5, 0x33, 0x22 // Sample MISO, repeat, return
};
static_assert(readSize == 512 && sizeof(readRoutine) == 60, "Unexpected SPI dump layout");

bool readBlock(uint32_t position, uint8_t (&buffer)[readSize])
{
  cc.opcode(0x7c, position >> 16);
  cc.opcode(0x7d, position >> 8);
  cc.opcode(0x7e, position);
  cc.set_pc(0xf100);
  cc.send_cc_cmdS(0x4c);
  const uint32_t started = millis();
  while ((CC2510USB::targetStatus() & 0x2c) != 0x28)
  {
    if (millis() - started >= 500)
      return false;
  }
  cc.read_xdata_memory(0xf400, readSize, buffer);
  return true;
}

void probe(bool dump)
{
  uint16_t id;
  uint8_t status;
  if (!CC2510USB::beginHaltedTarget(id, status))
  {
    cc.reset_cc();
    Serial.printf("ERROR SPI DEBUG %04x %02x\n", id, status);
    return;
  }

  // GPIO mode, CS high, CLK low, MOSI low, P1.0 high, MISO input.
  cc.opcode(0x53, 0xf4, 0x0e);
  select(false);
  cc.opcode(0xc2, clockPin);
  cc.opcode(0xc2, outputPin);
  cc.opcode(0xd2, 0x90);
  cc.opcode(0x53, 0xfe, 0x7f);
  cc.opcode(0x43, 0xfe, 0x71);
  delay(10);
  const uint32_t identity = readId();
  if (identity != readId())
  {
    cc.reset_cc();
    Serial.println("ERROR SPI JEDEC UNSTABLE");
    return;
  }
  Serial.printf("SPI JEDEC %06lx\n", static_cast<unsigned long>(identity));
  if (!dump || identity != w25x10cl)
  {
    cc.reset_cc();
    if (dump)
      Serial.println("ERROR SPI UNRECOGNIZED CAPACITY");
    return;
  }

  uint8_t code[sizeof(readRoutine)];
  memcpy(code, readRoutine, sizeof(code));
  cc.write_xdata_memory(0xf100, sizeof(code), code);
  cc.opcode(0x75, 0xc7, 0x03); // Map XRAM to executable CODE address.
  cc.opcode(0x75, 0xd0, 0x00); // Register bank 0.
  for (uint32_t position = 0; position < capacity; position += readSize)
  {
    uint8_t buffer[readSize];
    if (!readBlock(position, buffer))
    {
      cc.reset_cc();
      Serial.printf("ERROR SPI READ %06lx\n", static_cast<unsigned long>(position));
      return;
    }
    char line[readSize * 2 + 1];
    for (uint16_t i = 0; i < readSize; ++i)
    {
      line[2 * i] = CC2510USB::hexDigits[buffer[i] >> 4];
      line[2 * i + 1] = CC2510USB::hexDigits[buffer[i] & 15];
    }
    line[sizeof(line) - 1] = 0;
    Serial.printf("SPI DATA %06lx %s\n", static_cast<unsigned long>(position), line);
    delay(1);
  }
  cc.reset_cc();
  Serial.println("SPI DONE 131072");
}
}
