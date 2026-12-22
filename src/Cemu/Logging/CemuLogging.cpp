#include "CemuLogging.h"
#include "Common/precompiled.h"
#include "util/helpers/helpers.h"
#include "config/CemuConfig.h"
#include "config/ActiveSettings.h"
#include "config/LaunchSettings.h"

#include <atomic>

#include "log_sink.h"

#include <fmt/printf.h>

uint64 s_loggingFlagMask = cemuLog_getFlag(LogType::Force);

class LoggingDispatcher
{
  private:
	static inline class DefaultLoggingCallbacks : public LoggingCallbacks
	{
	} s_defaultCallbacks;

	// No lock: every thread that logs reads this, and a reader-writer lock
	// there was a shared lock on every line. The callbacks are statics that
	// outlive any line still being dispatched to them after a switch.
	std::atomic<LoggingCallbacks*> m_loggingCallbacks{&s_defaultCallbacks};

  public:
	void Log(std::string_view filter, std::string_view message)
	{
		m_loggingCallbacks.load(std::memory_order_acquire)->Log(filter, message);
	}

	void Log(std::string_view message)
	{
		Log("", message);
	}

	void Log(std::string_view filter, std::wstring_view message)
	{
		m_loggingCallbacks.load(std::memory_order_acquire)->Log(filter, message);
	}

	void Log(std::wstring_view message)
	{
		Log("", message);
	}

	void setCallbacks(LoggingCallbacks* loggingCallbacks)
	{
		cemu_assert_debug(m_loggingCallbacks.load() == &s_defaultCallbacks);
		m_loggingCallbacks.store(loggingCallbacks, std::memory_order_release);
	}

	void clearCallbacks()
	{
		cemu_assert_debug(m_loggingCallbacks.load() != &s_defaultCallbacks);
		m_loggingCallbacks.store(&s_defaultCallbacks, std::memory_order_release);
	}
} s_loggingDispatcher;

void cemuLog_setCallbacks(LoggingCallbacks* loggingCallbacks)
{
	s_loggingDispatcher.setCallbacks(loggingCallbacks);
}

void cemuLog_clearCallbacks()
{
	s_loggingDispatcher.clearCallbacks();
}

// log.txt (log_sink.c), ready before anything can open it
[[maybe_unused]] static const bool s_logSinkReady = log_sink_init();

bool cemuLog_advancedPPCLoggingEnabled()
{
	return GetConfig().advanced_ppc_logging;
}

fs::path cemuLog_GetLogFilePath()
{
    return ActiveSettings::GetUserDataPath("log.txt");
}

void cemuLog_setFileLoggingEnabled(bool enabled)
{
	if (log_sink_set_enabled(enabled) == enabled)
		return;
	if (enabled)
	{
		cemuLog_createLogFile(false);
		return;
	}
	log_sink_close();
}

void cemuLog_createLogFile(bool triggeredByCrash)
{
	// A crash still writes one: the frontend's log is the first thing a report
	// leaves out, and this is the file that says what happened.
	if (!triggeredByCrash && !log_sink_enabled())
		return;
	if (log_sink_is_open())
		return;
	if (!log_sink_open(_pathToUtf8(cemuLog_GetLogFilePath()).c_str()))
		cemu_assert_debug(false);
}

void cemuLog_writeLineToLog(std::string_view text, bool date, bool new_line)
{
	log_sink_line(text.data(), text.size(), date, new_line);
}

bool cemuLog_log(LogType type, std::string_view text)
{
	if (!cemuLog_isLoggingEnabled(type))
		return false;

	if (LaunchSettings::Verbose())
		std::cout << text << std::endl;

	cemuLog_writeLineToLog(text);

	const char* filter = log_sink_type_name((int)type);
	if (!filter)
		s_loggingDispatcher.Log(text);
	else
		s_loggingDispatcher.Log(filter, text);

	return true;
}

bool cemuLog_log(LogType type, std::u8string_view text)
{
	std::basic_string_view<char> s((char*)text.data(), text.size());
	return cemuLog_log(type, s);
}

void cemuLog_logHexDump(LogType type, const void* data, size_t size, size_t lineSize)
{
	static const char hex[] = "0123456789ABCDEF";
	const uint8* dataU8 = static_cast<const uint8*>(data);
	char hexLine[6 + 64 * 3];
	if (lineSize == 0 || lineSize > 64)
		lineSize = 64;
	for (size_t i = 0; i < size; i += lineSize)
	{
		snprintf(hexLine, sizeof(hexLine), "%04X: ", (int)i);
		size_t remainingSize = std::min<size_t>(lineSize, size - i);
		for (size_t j = 0; j < remainingSize; j++)
		{
			hexLine[6 + j * 3] = hex[dataU8[j] >> 4];
			hexLine[6 + j * 3 + 1] = hex[dataU8[j] & 15];
			hexLine[6 + j * 3 + 2] = ' ';
		}
		dataU8 += remainingSize;
		cemuLog_log(type, std::string_view(hexLine, 6 + remainingSize * 3));
	}
}

// Nothing is held back in the process any more - a line is written as it is
// logged - so all this still does is make sure there is a file to have been
// written to.
void cemuLog_waitForFlush()
{
	cemuLog_createLogFile(false);
}

void cemuLog_setActiveLoggingFlags(uint64 flagMask)
{
	s_loggingFlagMask = flagMask | cemuLog_getFlag(LogType::Force);
}
