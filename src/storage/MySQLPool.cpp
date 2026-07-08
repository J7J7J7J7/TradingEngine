#include "storage/MySQLPool.h"

namespace trading::storage {

bool MySQLPool::init(const MySQLConfig& config) {
    config_ = config;
    return false;
}

bool MySQLPool::execute(const std::string& sql) {
    (void)sql;
    return false;
}

std::vector<std::vector<std::string>> MySQLPool::query(const std::string& sql) {
    (void)sql;
    return {};
}

void MySQLPool::close() {}

} // namespace trading::storage
