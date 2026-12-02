// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker

#include "Log_Private.hpp"

#include <cstdarg>
#include <cstdio>
#include <utility>

namespace Lampe {

namespace {
	std::function<void(LogLevel, const char*)> logFunction;
}

void setLogFunction(std::function<void(LogLevel level, const char* message)> fn){
	logFunction = std::move(fn);
}

namespace Detail {

	void log(LogLevel level, const char* format, ...){
		if(!logFunction && level != LogLevel::Warning && level != LogLevel::Error) return;

		char message[1024];
		va_list args;
		va_start(args, format);
		std::vsnprintf(message, sizeof(message), format, args);
		va_end(args);

		if(logFunction) logFunction(level, message);
		else std::fprintf(stderr, "[Lampe] %s: %s\n", level == LogLevel::Error ? "error" : "warning", message);
	}

}

}
