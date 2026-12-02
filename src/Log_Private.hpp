// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// Lampe's own messages, formatted with snprintf and handed to the app's log function (Log.hpp).

#pragma once

#include <Lampe/Log.hpp>

namespace Lampe::Detail {

#if defined(__GNUC__) || defined(__clang__)
	__attribute__((format(printf, 2, 3)))
#endif
void log(LogLevel level, const char* format, ...);

}
