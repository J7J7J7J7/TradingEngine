#include "utils/TimeUtil.h"

#include <chrono>

namespace trading {

Timestamp nowMicros() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::microseconds>(now).count();
}

} // namespace trading
