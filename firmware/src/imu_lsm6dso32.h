// LSM6DSO32 driver over I2C (design §7): configures +-32 g / +-500 dps at 416 Hz and reads
// one sample. Register access only; conversion is in lib/headlight_core (imu_convert), and
// when to (re)configure it is decided by lib/headlight_core (imu_watch).
#pragma once

#include <Wire.h>

#include "imu_convert.h"

class Lsm6dso32 {
public:
    // Checks WHO_AM_I, software-resets the IMU, writes the configuration and reads it back
    // (firmware-spec §2, IMU lost). Returns false if any step fails. Safe to call again at
    // any time to re-initialise an IMU that lost power.
    bool begin(TwoWire& wire, uint8_t addr);
    // Reads temperature, gyro and accelerometer in one burst. Returns false on a bus error.
    bool read(hl::ImuRaw& out);

private:
    bool write_reg(uint8_t reg, uint8_t value);
    bool read_regs(uint8_t reg, uint8_t* buf, size_t n);

    TwoWire* wire_ = nullptr;
    uint8_t addr_ = 0;
};

// Frees an I2C bus that a slave holds by SDA low: 9 SCL pulses, then a STOP. Call with the
// Wire peripheral stopped (Wire.end()); it leaves both pins as inputs.
void i2c_bus_clear(int sda, int scl);
