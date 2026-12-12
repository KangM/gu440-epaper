// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "cc_interface.h"
#include "pins.h"
#include <cstdlib>
#include <cstring>
#include <mbedtls/sha256.h>
#include <memory>

namespace CC2510USB
{
constexpr uint16_t flashSize = 32768;
constexpr uint16_t readBlockSize = 256;
constexpr uint16_t writeBlockSize = 64;
constexpr uint8_t lockBit = 0x04;
constexpr uint8_t haltedBit = 0x20;
constexpr char hexDigits[] = "0123456789abcdef";

bool identified(uint16_t id, uint8_t status)
{
  return (id >> 8) == 0x81 && status != 0xff;
}

uint16_t beginTarget()
{
  return cc.begin(CCDEBUG_CLK, CCDEBUG_DATA, CCDEBUG_RESET, false);
}

uint8_t targetStatus()
{
  return cc.send_cc_cmdS(0x34);
}

void reportTarget(uint16_t id, uint8_t status)
{
  Serial.printf("ID %04x STATUS %02x\n", id, status);
}

void readTarget(bool readFlash)
{
  const uint16_t id = beginTarget();
  uint8_t status = targetStatus();
  if (identified(id, status) && (status & lockBit) != 0)
  {
    const uint8_t before = status;
    // SWRS055G section 11.3 defines NOP as a way to refresh DEBUG_LOCKED.
    cc.opcode(0x00);
    const uint8_t refreshed = targetStatus();
    const bool responds = (refreshed & (lockBit | haltedBit)) == haltedBit &&
                          cc.opcode(0x74, 0xa6) == 0xa6 &&
                          cc.opcode(0x74, 0x59) == 0x59;
    Serial.printf("LOCK RAW %02x REFRESHED %02x ECHO %u\n", before, refreshed, responds);
    if (responds)
      status = refreshed;
  }
  reportTarget(id, status);
  if (readFlash && identified(id, status) && (status & lockBit) == 0)
  {
    for (uint16_t offset = 0; offset < flashSize; offset += readBlockSize)
    {
      uint8_t block[readBlockSize];
      char hex[readBlockSize * 2 + 1];
      cc.read_code_memory(offset, readBlockSize, block);
      for (uint16_t i = 0; i < readBlockSize; ++i)
      {
        hex[2 * i] = hexDigits[block[i] >> 4];
        hex[2 * i + 1] = hexDigits[block[i] & 0x0f];
      }
      hex[readBlockSize * 2] = 0;
      Serial.printf("DATA %04x %s\n", offset, hex);
      delay(1);
    }
    Serial.println("DONE 32768");
  }
  cc.reset_cc();
}

bool beginHaltedTarget(uint16_t& id, uint8_t& status)
{
  id = beginTarget();
  status = targetStatus();
  if (identified(id, status) && (status & lockBit) != 0)
  {
    cc.opcode(0x00);  // Refresh the DEBUG_LOCKED indication, as documented by TI.
    status = targetStatus();
  }
  return identified(id, status) && (status & (lockBit | haltedBit)) == haltedBit;
}

void readDiagnostics()
{
  uint16_t id;
  uint8_t status;
  if (beginHaltedTarget(id, status))
  {
    constexpr uint16_t address = 0xf080;
    uint8_t block[21];
    char hex[sizeof(block) * 2 + 1];
    cc.read_xdata_memory(address, sizeof(block), block);
    for (uint16_t i = 0; i < sizeof(block); ++i)
    {
      hex[2 * i] = hexDigits[block[i] >> 4];
      hex[2 * i + 1] = hexDigits[block[i] & 0x0f];
    }
    hex[sizeof(block) * 2] = 0;
    Serial.printf("XDATA %04x %s\n", address, hex);
  }
  else
    Serial.printf("ERROR XDATA ID %04x STATUS %02x\n", id, status);
  cc.reset_cc();
}

void readPacketTrace()
{
  constexpr uint16_t start = 0xf100;
  constexpr uint16_t length = 16 + 256 * 4;
  constexpr uint16_t blockSize = 32;
  uint16_t id;
  uint8_t status;
  if (!beginHaltedTarget(id, status))
  {
    cc.reset_cc();
    Serial.printf("ERROR TRACE ID %04x STATUS %02x\n", id, status);
    return;
  }

  uint8_t trace[length];
  cc.read_xdata_memory(start, length, trace);
  cc.reset_cc();
  for (uint16_t offset = 0; offset < length; offset += blockSize)
  {
    const uint16_t count = min(static_cast<uint16_t>(length - offset), blockSize);
    char hex[blockSize * 2 + 1];
    for (uint16_t i = 0; i < count; ++i)
    {
      const uint8_t value = trace[offset + i];
      hex[i * 2] = hexDigits[value >> 4];
      hex[i * 2 + 1] = hexDigits[value & 0x0f];
    }
    hex[count * 2] = 0;
    Serial.printf("TRACE %04x %s\n", start + offset, hex);
  }
  Serial.println("TRACE DONE");
}

void setBenchLamp(bool on)
{
  constexpr uint16_t address = 0xf0f0;
  constexpr uint8_t marker = 0xb7;
  const uint8_t mode = on ? 1 : 0;
  uint16_t id;
  uint8_t status;
  if (!beginHaltedTarget(id, status))
  {
    cc.reset_cc();
    Serial.printf("ERROR LAMP ID %04x STATUS %02x\n", id, status);
    return;
  }

  uint8_t option[] = {marker, mode};
  uint8_t expected[sizeof(option)];
  cc.write_xdata_memory(address, sizeof(option), option);
  cc.read_xdata_memory(address, sizeof(expected), expected);
  cc.reset_cc();
  if (expected[0] != marker || expected[1] != mode)
  {
    Serial.println("ERROR LAMP VERIFY");
    return;
  }
  Serial.printf("LAMP %u\n", mode);
}

void samplePins()
{
  // Only observe the target's outputs after reset_cc has released DC and DD.
  pinMode(CCDEBUG_CLK, INPUT);
  pinMode(CCDEBUG_DATA, INPUT);
  const uint32_t started = millis();
  int previous = -1;
  while (millis() - started < 2800)
  {
    const int value = (digitalRead(CCDEBUG_CLK) << 1) | digitalRead(CCDEBUG_DATA);
    if (value != previous)
    {
      Serial.printf("PINS %lu %d %d\n", (unsigned long)(millis() - started),
                    value >> 1, value & 1);
      previous = value;
    }
    delay(1);
  }
  Serial.println("PINS DONE");
}

bool allErased(const uint8_t* data, uint16_t size)
{
  for (uint16_t i = 0; i < size; ++i)
    if (data[i] != 0xff)
      return false;
  return true;
}

bool eraseVerified(uint16_t expectedId, uint16_t start, uint16_t len)
{
  constexpr uint8_t eraseDone = 0x80;
  constexpr uint8_t oscillatorStable = 0x02;
  bool unlocked = false;
  for (uint8_t attempt = 0; attempt < 2 && !unlocked; ++attempt)
  {
    cc.enable_cc_debug();
    delay(12);
    const uint8_t pre = targetStatus();
    Serial.printf("ERASE PRE %02x TRY %u\n", pre, attempt + 1);
    if (!identified(expectedId, pre) ||
        (pre & (oscillatorStable | haltedBit)) != (oscillatorStable | haltedBit))
      return false;

    // SWRA124 also gives a sequence starting with a debug NOP.
    if (attempt != 0)
      cc.opcode(0x00);
    const uint32_t started = millis();
    const uint8_t reply = cc.send_cc_cmdS(0x14);
    uint8_t status = targetStatus();
    const uint8_t first = status;
    bool sawBusy = reply != 0xff && (reply & eraseDone) == 0;
    while (millis() - started < 2000)
    {
      if (status != 0xff)
      {
        if ((status & eraseDone) == 0)
          sawBusy = true;
        else if (sawBusy || millis() - started >= 300)
          break;
      }
      delay(2);
      status = targetStatus();
    }
    Serial.printf("ERASE REPLY %02x FIRST %02x LAST %02x BUSY %u MS %lu\n",
                  reply, first, status, sawBusy, (unsigned long)(millis() - started));
    if (status == 0xff || (status & eraseDone) == 0)
      return false;

    // Retain the debug session while the controller and lock byte settle.
    delay(250);
    cc.opcode(0x00);
    status = targetStatus();
    const uint16_t id = cc.send_cc_cmd(0x68);
    Serial.printf("ERASE REFRESH ID %04x STATUS %02x\n", id, status);
    if (id != expectedId || !identified(id, status) || (status & haltedBit) == 0)
      return false;
    unlocked = (status & lockBit) == 0;
    if (unlocked && (cc.opcode(0x74, 0xa6) != 0xa6 || cc.opcode(0x74, 0x59) != 0x59))
    {
      Serial.println("DEBUG INSTRUCTION ECHO FAILED");
      return false;
    }
    if (!unlocked && sawBusy)
      return false;
  }
  if (!unlocked)
    return false;

  // Blank check only the window that is about to be written: the rest of the
  // Flash keeps whatever the previous firmware left there and is never read
  // back, so checking it only costs time.
  uint8_t blank[readBlockSize];
  for (uint32_t offset = start; offset < (uint32_t)start + len; offset += readBlockSize)
  {
    cc.read_code_memory((uint16_t)offset, readBlockSize, blank);
    if (!allErased(blank, readBlockSize))
    {
      Serial.printf("BLANK CHECK FAILED IN BLOCK %04x\n", (uint16_t)offset);
      return false;
    }
  }
  return cc.send_cc_cmd(0x68) == expectedId;
}

bool prepareFlashTiming()
{
  // Use the documented reset clock and flash timing for the 13 MHz HS RCOSC.
  cc.opcode(0x75, 0xc6, 0xc9);
  const uint32_t started = millis();
  while ((cc.opcode(0xe5, 0xc6) & 0x47) != 0x41 ||
         (cc.opcode(0xe5, 0xbe) & 0x20) == 0)
  {
    if (millis() - started >= 100)
      return false;
    delay(1);
  }
  cc.opcode(0x75, 0xab, 0x11);
  return cc.opcode(0xe5, 0xab) == 0x11;
}
bool programVerified(uint8_t* image, uint16_t expectedId, uint16_t start, uint16_t len)
{
  if (!prepareFlashTiming())
  {
    Serial.println("ERROR flash timing setup failed after erase");
    return false;
  }
  const uint32_t end = (uint32_t)start + len;
  for (uint32_t offset = start; offset < end; offset += writeBlockSize)
  {
    // Blank stretch stays blank: skipping it is what keeps the write phase
    // proportional to the image rather than to the whole 32 KiB.
    if (!allErased(image + offset, writeBlockSize) &&
        cc.write_code_memory((uint16_t)offset, image + offset, writeBlockSize) != 0)
    {
      Serial.printf("ERROR write failed at %04x\n", (uint16_t)offset);
      return false;
    }
  }
  Serial.println("VERIFYING");
  for (uint32_t offset = start; offset < end; offset += readBlockSize)
  {
    if (cc.verify_code_memory((uint16_t)offset, image + offset, readBlockSize) != 0)
    {
      Serial.printf("ERROR readback differs at block %04x\n", (uint16_t)offset);
      return false;
    }
  }
  if (cc.send_cc_cmd(0x68) != expectedId || (targetStatus() & (haltedBit | lockBit)) != haltedBit)
  {
    Serial.println("ERROR target changed before completion");
    return false;
  }
  return true;
}

bool receiveImage(uint8_t* image, uint16_t len)
{
  for (uint32_t offset = 0; offset < len; offset += readBlockSize)
  {
    if (Serial.readBytes(image + offset, readBlockSize) != readBlockSize)
      return false;
    Serial.printf("STAGED %04x\n", (uint16_t)offset);
  }
  return true;
}

/* The host names the window it actually filled in: an Intel HEX image starts at
   0x0000 but ends before 0x6000, and touching the untouched tail is pure cost.
   Older hosts send a bare 'P' and keep the whole-chip behaviour. */
struct ImageRange
{
  uint16_t start;
  uint16_t len;
};

ImageRange readImageRange()
{
  ImageRange range = {0, flashSize};
  Serial.setTimeout(200);
  String line = Serial.readStringUntil('\n');
  Serial.setTimeout(12000);
  line.trim();
  const int split = line.indexOf(' ');
  if (split <= 0)
    return range;
  const long start = strtol(line.substring(0, split).c_str(), nullptr, 16);
  const long len = strtol(line.substring(split + 1).c_str(), nullptr, 16);
  if (start < 0 || len <= 0 || start + len > flashSize)
    return range;
  range.start = (uint16_t)start & ~(readBlockSize - 1);
  range.len = (uint16_t)((len + readBlockSize - 1) & ~(readBlockSize - 1));
  if ((uint32_t)range.start + range.len > flashSize)
    range.len = flashSize - range.start;
  return range;
}

void writeTarget()
{
  const ImageRange range = readImageRange();
  std::unique_ptr<uint8_t[]> image(new (std::nothrow) uint8_t[flashSize]);
  if (!image)
  {
    Serial.println("ERROR staging buffer unavailable");
    return;
  }
  uint8_t expectedHash[32];
  uint8_t imageHash[32];
  Serial.setTimeout(12000);
  memset(image.get(), 0xff, flashSize);
  Serial.printf("IMAGE %04x %04x\n", range.start, range.len);
  if (Serial.readBytes(expectedHash, sizeof(expectedHash)) != sizeof(expectedHash) ||
      !receiveImage(image.get() + range.start, range.len) ||
      mbedtls_sha256_ret(image.get() + range.start, range.len, imageHash, 0) != 0 ||
      memcmp(imageHash, expectedHash, sizeof(imageHash)) != 0 ||
      allErased(image.get() + range.start, range.len))
  {
    Serial.println("ERROR invalid or incomplete image");
    return;
  }

  Serial.println("IMAGE VERIFIED");
  char commit = 0;
  if (Serial.readBytes(&commit, 1) != 1 || commit != 'C')
  {
    Serial.println("ERROR no erase confirmation");
    return;
  }
  const uint16_t id = beginTarget();
  const uint8_t status = targetStatus();
  reportTarget(id, status);
  if (!identified(id, status) || (status & haltedBit) == 0)
  {
    cc.reset_cc();
    Serial.println("ERROR target identification failed");
    return;
  }

  Serial.println("ERASING");
  if (!eraseVerified(id, range.start, range.len))
  {
    cc.reset_cc();
    Serial.println("ERROR erase or blank check failed");
    return;
  }
  Serial.println("PROGRAMMING");
  const bool programmed = programVerified(image.get(), id, range.start, range.len);
  cc.reset_cc();
  if (programmed)
    Serial.printf("DONE VERIFIED %u\n", range.len);
}
}
