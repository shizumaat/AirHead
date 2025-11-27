#include "NPLLogger.h"

#include <XPLMUtilities.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>

namespace {
constexpr std::array<const char*, 5> kLevelNames = {"error", "warn", "info", "debug", "trace"};
}

std::atomic<int> NPLLogger::s_level{static_cast<int>(NPLLogger::Level::Info)};

void NPLLogger::SetLevel(Level level) {
    s_level.store(static_cast<int>(level), std::memory_order_relaxed);
}

void NPLLogger::SetLevelFromString(const std::string& levelName) {
    std::string lower = levelName;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    for (size_t i = 0; i < kLevelNames.size(); ++i) {
        if (lower == kLevelNames[i]) {
            SetLevel(static_cast<Level>(i));
            return;
        }
    }
}

NPLLogger::Level NPLLogger::GetLevel() {
    return static_cast<Level>(s_level.load(std::memory_order_relaxed));
}

std::string NPLLogger::LevelToString(Level level) {
    const size_t idx = static_cast<size_t>(level);
    if (idx < kLevelNames.size()) {
        return kLevelNames[idx];
    }
    return "unknown";
}

bool NPLLogger::ShouldLog(Level level) {
    return static_cast<int>(level) <= s_level.load(std::memory_order_relaxed);
}

void NPLLogger::Log(Level level, std::string_view message) {
    if (!ShouldLog(level)) {
        return;
    }

    std::string line = "[AirHead] ";
    line += LevelToString(level);
    line += ": ";
    line.append(message.data(), message.size());
    line.push_back('\n');
    XPLMDebugString(line.c_str());
}

void NPLLogger::Logf(Level level, const char* fmt, ...) {
    if (!ShouldLog(level)) {
        return;
    }

    char buffer[512];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, args);
    va_end(args);

    Log(level, buffer);
}


