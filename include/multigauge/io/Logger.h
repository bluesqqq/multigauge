#pragma once

#include <cstdarg>
#include <cstdint>

namespace mg::io {

enum class LogLevel : uint8_t {
    Debug,
    Info,
    Warn,
    Error
};

/// Host-owned diagnostic sink. A borrower does not destroy the logger.
/// Shared sinks must support the host's execution model; configure the minimum
/// level before sharing the sink across tasks.
class Logger {
    private:
        LogLevel minLevel = LogLevel::Debug;

    protected:
        virtual void _log(LogLevel level, const char* tag, const char* fmt, va_list args) = 0;

    public:
        virtual ~Logger() = default;

        /// Initializes the sink; repeated initialization must be safe.
        virtual bool init();

        void log(LogLevel level, const char* tag, const char* fmt, ...);

        void setMinLevel(LogLevel l);
};

} // namespace mg::io
