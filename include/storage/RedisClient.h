#pragma once

namespace trading::storage {

class RedisClient {
public:
    bool available() const { return false; }
};

} // namespace trading::storage
