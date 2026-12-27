#pragma once

#include <stdexcept>
#include <string>

// A simple error we can catch and turn into an HTTP status code.
// The message is safe to show in the browser. Raw database text stays off the page.
class AppError : public std::runtime_error {
public:
    int status;

    AppError(int statusCode, const std::string& message)
        : std::runtime_error(message), status(statusCode) {}
};
