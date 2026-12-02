// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Leo Becker
//
// Where Lampe's messages go. Lampe has no logger of its own: the app hands it one function.

#pragma once

#include <functional>

namespace Lampe {

enum class LogLevel { Debug, Info, Warning, Error };

// Call before run(), on the main thread. With no function set (or an empty one), warnings and errors go to stderr
// and the rest is dropped. The message is formatted by Lampe and valid only during the call.
void setLogFunction(std::function<void(LogLevel level, const char* message)> fn);

}
