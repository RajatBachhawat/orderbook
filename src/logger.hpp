#pragma once
#include <source_location>
#include <string_view>
#include <iostream>

class Logger {
public:
    inline void log_error(std::string_view msg, const std::source_location& location = std::source_location::current()) {
        std::cout << std::format("ERROR : {} : {}", std::string_view{location.function_name()}.substr(0, 20), msg);
    }
    inline void log_debug(std::string_view msg, const std::source_location& location = std::source_location::current()) {
        std::cout << std::format("DEBUG : {} : {}", std::string_view{location.function_name()}.substr(0, 20), msg);
    }
};