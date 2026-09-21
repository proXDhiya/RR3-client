// The runtime of an Android phone, as far as the engine provides it today.
#pragma once

#include <memory>

#include "engine/runtime/Runtime.h"
#include "engine/runtime/libc/Families.h"

namespace rr3::engine {

std::unique_ptr<Runtime> androidRuntime(platform::Memory& memory, const libc::LogSink& log);

}  // namespace rr3::engine
