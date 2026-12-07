#include "imu_lsm6dso32.h"

namespace {
constexpr uint8_t kWhoAmI = 0x0F;
constexpr uint8_t kWhoAmIValue = 0x6C;
constexpr uint8_t kCtrl1Xl = 0x10;   // accelerometer ODR and full scale
constexpr uint8_t kCtrl2G = 0x11;    // gyro ODR and full scale
constexpr uint8_t kCtrl3C = 0x12;    // BDU, auto-increment
constexpr uint8_t kOutTempL = 0x20;  // then gyro x/y/z, then accel x/y/z, all little-endian

constexpr uint8_t kOdr416Hz = 0x60;
constexpr uint8_t kAccelFs32g = 0x04;  // FS_XL = 01 on the DSO32
constexpr uint8_t kGyroFs500 = 0x04;   // FS_G = 01
constexpr uint8_t kBduIfInc = 0x44;    // block data update + register auto-increment
constexpr uint8_t kSwReset = 0x01;     // CTRL3_C SW_RESET, clears itself when done (~50 us)

int16_t le16(const uint8_t* p) { return static_cast<int16_t>(p[0] | (p[1] << 8)); }
}  // namespace

bool Lsm6dso32::begin(TwoWire& wire, uint8_t addr) {
    wire_ = &wire;
    addr_ = addr;
    uint8_t id = 0;
    if (!read_regs(kWhoAmI, &id, 1) || id != kWhoAmIValue) return false;

    // Start from the reset state whatever happened before (a brown-out can leave it anywhere).
    // ST's procedure powers the gyro down before the software reset.
    if (!write_reg(kCtrl2G, 0x00) || !write_reg(kCtrl3C, kSwReset)) return false;
    bool reset_done = false;
    for (int i = 0; i < 10 && !reset_done; ++i) {
        delayMicroseconds(50);
        uint8_t c = kSwReset;
        if (!read_regs(kCtrl3C, &c, 1)) return false;   // a bus error: don't wait out more timeouts
        reset_done = (c & kSwReset) == 0;
    }
    if (!reset_done) return false;

    const uint8_t want[3] = {kOdr416Hz | kAccelFs32g, kOdr416Hz | kGyroFs500, kBduIfInc};
    if (!write_reg(kCtrl3C, want[2]) || !write_reg(kCtrl1Xl, want[0]) || !write_reg(kCtrl2G, want[1])) return false;

    // Trust the configuration only once it reads back (CTRL1_XL, CTRL2_G, CTRL3_C are consecutive).
    uint8_t got[3] = {0, 0, 0};
    return read_regs(kCtrl1Xl, got, sizeof got) && got[0] == want[0] && got[1] == want[1] && got[2] == want[2];
}

void i2c_bus_clear(int sda, int scl) {
    pinMode(sda, INPUT_PULLUP);
    // Make SCL a GPIO and latch it high before it becomes an output, so it isn't pulled low at
    // once (digitalWrite is ignored on a pin that isn't set up as a GPIO).
    pinMode(scl, INPUT_PULLUP);
    digitalWrite(scl, HIGH);
    pinMode(scl, OUTPUT_OPEN_DRAIN);
    for (int i = 0; i < 9; ++i) {   // clock out whatever byte a slave is stuck in
        delayMicroseconds(5);
        digitalWrite(scl, LOW);
        delayMicroseconds(5);
        digitalWrite(scl, HIGH);
    }
    // STOP: SDA rises while SCL is high
    delayMicroseconds(5);
    digitalWrite(scl, LOW);
    digitalWrite(sda, LOW);
    pinMode(sda, OUTPUT_OPEN_DRAIN);
    delayMicroseconds(5);
    digitalWrite(scl, HIGH);
    delayMicroseconds(5);
    digitalWrite(sda, HIGH);
    delayMicroseconds(5);
    pinMode(sda, INPUT);
    pinMode(scl, INPUT);
}

bool Lsm6dso32::read(hl::ImuRaw& out) {
    uint8_t b[14];
    if (!read_regs(kOutTempL, b, sizeof b)) return false;
    out.temp = le16(&b[0]);
    out.gx = le16(&b[2]);
    out.gy = le16(&b[4]);
    out.gz = le16(&b[6]);
    out.ax = le16(&b[8]);
    out.ay = le16(&b[10]);
    out.az = le16(&b[12]);
    return true;
}

bool Lsm6dso32::write_reg(uint8_t reg, uint8_t value) {
    wire_->beginTransmission(addr_);
    wire_->write(reg);
    wire_->write(value);
    return wire_->endTransmission() == 0;
}

bool Lsm6dso32::read_regs(uint8_t reg, uint8_t* buf, size_t n) {
    wire_->beginTransmission(addr_);
    wire_->write(reg);
    if (wire_->endTransmission(false) != 0) return false;
    if (wire_->requestFrom(addr_, n) != n) return false;
    for (size_t i = 0; i < n; ++i) buf[i] = static_cast<uint8_t>(wire_->read());
    return true;
}
