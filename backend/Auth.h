#pragma once

#include "picosha2.h"

#include <iomanip>
#include <random>
#include <sstream>
#include <string>

// Makes a random hex string. Used for the password salt and the session token.
inline std::string randomHex(std::size_t byteCount) {
    std::random_device device;
    std::mt19937 generator(device());
    std::uniform_int_distribution<int> dist(0, 255);

    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (std::size_t i = 0; i < byteCount; ++i) {
        out << std::setw(2) << dist(generator);
    }
    return out.str();
}

// Demo-level hash only. SHA-256(salt + password) is fine for a college project.
// A real public website should use a slower hash made for passwords.
inline std::string hashPassword(const std::string& password, const std::string& salt) {
    return picosha2::hash256_hex_string(salt + password);
}
