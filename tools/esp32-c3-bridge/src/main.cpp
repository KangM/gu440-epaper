// SPDX-License-Identifier: GPL-3.0-only
#include <Arduino.h>
#include "cc2510_usb.h"
#include "cc2510_spi_nor.h"

static bool ready = false;

void setup()
{
  pinMode(CCDEBUG_CLK, INPUT);
  pinMode(CCDEBUG_DATA, INPUT);
  pinMode(CCDEBUG_RESET, INPUT_PULLUP);
  Serial.setRxBufferSize(1024);
  Serial.begin(115200);
}

void loop()
{
  const int command = Serial.read();
  if (command == 'U')
  {
    ready = true;
    Serial.println("USB CC2510 READY");
    return;
  }
  if (!ready || command < 0)
  {
    delay(1);
    return;
  }

  switch (command)
  {
    case 'I':
    case 'R':
      CC2510USB::readTarget(command == 'R');
      break;
    case 'P':
      CC2510USB::writeTarget();
      break;
    case 'J':
    case 'D':
      CC2510NorUSB::probe(command == 'D');
      break;
    case 'X':
      CC2510USB::readDiagnostics();
      break;
    case 'T':
      CC2510USB::readPacketTrace();
      break;
    case 'H':
    case 'L':
      CC2510USB::setBenchLamp(command == 'H');
      break;
    case 'M':
      CC2510USB::samplePins();
      break;
    case 'W':
      ready = false;
      // Retain the host client's existing session-close acknowledgement.
      Serial.println("STARTING WEB");
      break;
    default:
      break;
  }
}
