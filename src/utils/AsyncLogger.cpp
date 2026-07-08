#include "utils/AsyncLogger.h"

#include <sstream>

#include "utils/TimeUtil.h"

namespace trading {

namespace {

const char* toString(LogLevel level) {
    switch (level) {
        case LogLevel::Info:
            return "INFO";
        case LogLevel::Warn:
            return "WARN";
        case LogLevel::Error:
            return "ERROR";
    }
    return "UNKNOWN";
}

} // namespace

AsyncLogger::AsyncLogger(std::string path) : path_(std::move(path)) {}

AsyncLogger::~AsyncLogger() {
    stop();
}

bool AsyncLogger::start() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (running_) {
        return true;
    }

    stream_.open(path_, std::ios::out | std::ios::app);
    if (!stream_.is_open()) {
        return false;
    }

    stopping_ = false;
    running_ = true;
    worker_ = std::thread(&AsyncLogger::run, this);
    return true;
}

void AsyncLogger::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_) {
            if (stream_.is_open()) {
                stream_.flush();
                stream_.close();
            }
            return;
        }
        stopping_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) {
        worker_.join();
    }

    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
    if (stream_.is_open()) {
        stream_.flush();
        stream_.close();
    }
}

void AsyncLogger::flush() {
    for (;;) {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (queue_.empty()) {
                if (stream_.is_open()) {
                    stream_.flush();
                }
                return;
            }
        }
        cv_.notify_all();
        std::this_thread::yield();
    }
}

void AsyncLogger::info(const std::string& message) {
    enqueue(LogLevel::Info, message);
}

void AsyncLogger::warn(const std::string& message) {
    enqueue(LogLevel::Warn, message);
}

void AsyncLogger::error(const std::string& message) {
    enqueue(LogLevel::Error, message);
}

void AsyncLogger::enqueue(LogLevel level, const std::string& message) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!running_ || stopping_) {
            return;
        }
        queue_.push(LogRecord{level, message, nowMicros()});
    }
    cv_.notify_one();
}

void AsyncLogger::run() {
    for (;;) {
        std::vector<LogRecord> batch;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            while (!queue_.empty()) {
                batch.push_back(std::move(queue_.front()));
                queue_.pop();
                if (batch.size() >= 256) {
                    break;
                }
            }
            if (batch.empty() && stopping_) {
                break;
            }
        }

        writeBatch(batch);

        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_ && queue_.empty()) {
            break;
        }
    }
}

void AsyncLogger::writeBatch(const std::vector<LogRecord>& batch) {
    if (!stream_.is_open()) {
        return;
    }
    for (const LogRecord& record : batch) {
        stream_ << record.timestamp << " [" << toString(record.level) << "] "
                << record.message << '\n';
    }
    stream_.flush();
}

} // namespace trading
