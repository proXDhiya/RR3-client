// The runtime of an Android phone, as far as the engine provides it today.
#pragma once

#include <memory>

#include "engine/runtime/Runtime.h"
#include "engine/runtime/libc/Families.h"

namespace rr3::engine {

// The memory, files and paths outlive the runtime.
std::unique_ptr<Runtime> androidRuntime(platform::Memory& memory, platform::Files& files,
                                        const AndroidPaths& paths, const libc::LogSink& log);

}  // namespace rr3::engine
