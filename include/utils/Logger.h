#pragma once

#include <string>

namespace trading {

class Logger {
public:
    void info(const std::string&) {}
    void error(const std::string&) {}
};

} // namespace trading
