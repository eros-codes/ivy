// Common interface for the accelerometers the firmware supports.
#pragma once

namespace drv {

struct Accel {
  float x, y, z;  // g
};

class IImu {
 public:
  virtual ~IImu() = default;
  // All complete samples from the FIFO; -1 when it overflowed and was reset.
  virtual int readFifo(Accel* out, int maxOut) = 0;  // caller holds the I2C lock
  virtual bool ok() const = 0;
  virtual const char* name() const = 0;
};

}  // namespace drv
