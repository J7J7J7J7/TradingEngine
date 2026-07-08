#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace trading::storage {

struct MySQLConfig {
    std::string host{"127.0.0.1"};
    int port{3306};
    std::string database{"trading_engine"};
    std::string user{"trading"};
    std::string password{"trading"};
    std::size_t pool_size{4};
};

class MySQLPool {
public:
    bool init(const MySQLConfig& config);
    bool execute(const std::string& sql);
    std::vector<std::vector<std::string>> query(const std::string& sql);
    void close();
    bool available() const { return false; }

private:
    MySQLConfig config_;
};

} // namespace trading::storage
