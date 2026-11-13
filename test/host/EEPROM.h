#pragma once
struct EepromStub {
  unsigned char value = 0;
  unsigned char read(int) { return value; }
  void update(int, unsigned char v) { value = v; }
};
extern EepromStub EEPROM;
