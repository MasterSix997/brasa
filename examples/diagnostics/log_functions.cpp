#include <brasa_log/brasa_log.hpp>

// Define a log category, that can be optionally attached to log.
LOG_CATEGORY(Network);

int main() {
    // Common log macros
    LOG_TRACE("Trace, generally used for detailed debugging information.");
    LOG_INFO("Info, generally used for any type of information you want to display.");
    LOG_WARNING("Warning, generally used for unexpected situations that are not necessarily errors.");
    LOG_ERROR("Error, Error, generally used to report errors or unexpected situations.");

    // Log with category
    LOG_INFO(Network, "This is a log message with a category.");

    // Log with dynamic severity
    LOG(brasa::log::LogLevel::Info, "This is a log message with dynamic `info` severity.");

    // Log with formatted string
    int player_life = 50;
    int player_max_life = 100;
    LOG_INFO("Player Infos:\n"
        "Player Id: {}\n"
        "Player life: '{}/{}'",
        007, player_life, player_max_life
    );

    // Get global logger instance
    brasa::log::global_logger().log(brasa::log::LogLevel::Info, "This is a log message using directly a logger instance.");
}