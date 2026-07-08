#pragma once

#include <condition_variable>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <queue>
#include <string>
#include <thread>
#include <vector>

namespace trading {

enum class LogLevel {
    Info,
    Warn,
    Error
};

class AsyncLogger {
public:
    explicit AsyncLogger(std::string path);
    ~AsyncLogger();

    AsyncLogger(const AsyncLogger&) = delete;
    AsyncLogger& operator=(const AsyncLogger&) = delete;

    bool start();
    void stop();
    void flush();

    void info(const std::string& message);
    void warn(const std::string& message);
    void error(const std::string& message);

private:
    struct LogRecord {
        LogLevel level{LogLevel::Info};
        std::string message;
        std::int64_t timestamp{0};
    };

    void enqueue(LogLevel level, const std::string& message);
    void run();
    void writeBatch(const std::vector<LogRecord>& batch);

    std::string path_;
    std::ofstream stream_;
    std::thread worker_;
    std::mutex mutex_;
    std::condition_variable cv_;
    std::queue<LogRecord> queue_;
    bool running_{false};
    bool stopping_{false};
};

} // namespace trading
