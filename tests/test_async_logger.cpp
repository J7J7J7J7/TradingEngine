#include <cassert>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "utils/AsyncLogger.h"

namespace {

std::string readFile(const std::string& path) {
    std::ifstream input(path);
    std::ostringstream buffer;
    buffer << input.rdbuf();
    return buffer.str();
}

} // namespace

int main() {
    const std::string path = "/tmp/tradingengine_test_async_logger.log";
    std::remove(path.c_str());

    trading::AsyncLogger logger(path);
    assert(logger.start());
    logger.info("logger info message");
    logger.warn("logger warn message");
    logger.error("logger error message");
    for (int i = 0; i < 100; ++i) {
        logger.info("bulk log message");
    }
    logger.stop();

    const std::string content = readFile(path);
    assert(content.find("logger info message") != std::string::npos);
    assert(content.find("logger warn message") != std::string::npos);
    assert(content.find("logger error message") != std::string::npos);
    assert(content.find("bulk log message") != std::string::npos);

    std::cout << "test_async_logger passed\n";
    return 0;
}
