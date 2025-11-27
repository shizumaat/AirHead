#pragma once

#include <atomic>
#include <cstdarg>
#include <string>
#include <string_view>

/**
 * @brief Lightweight logger that routes messages to X-Plane's debug console
 *        and allows runtime control of verbosity via configuration.
 */
class NPLLogger {
public:
    enum class Level : int {
        Error = 0,
        Warn,
        Info,
        Debug,
        Trace
    };

    /**
     * @brief Sets the current minimum log level.
     */
    static void SetLevel(Level level);

    /**
     * @brief Parses a level name (e.g. "debug") and sets the logger if valid.
     */
    static void SetLevelFromString(const std::string& levelName);

    /**
     * @brief Returns the current log level.
     */
    static Level GetLevel();

    /**
     * @brief Converts a level to its lowercase string name.
     */
    static std::string LevelToString(Level level);

    /**
     * @brief Whether the provided level should be emitted.
     */
    static bool ShouldLog(Level level);

    /**
     * @brief Logs a message at the specified level.
     */
    static void Log(Level level, std::string_view message);

    /**
     * @brief printf-style logging helper.
     */
    static void Logf(Level level, const char* fmt, ...);

    // Convenience helpers ----------------------------------------------------
    static void Error(std::string_view message) { Log(Level::Error, message); }
    static void Warn(std::string_view message)  { Log(Level::Warn, message); }
    static void Info(std::string_view message)  { Log(Level::Info, message); }
    static void Debug(std::string_view message) { Log(Level::Debug, message); }
    static void Trace(std::string_view message) { Log(Level::Trace, message); }

private:
    static std::atomic<int> s_level;
};


