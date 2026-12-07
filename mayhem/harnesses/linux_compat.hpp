// Force-included (-include) into every RE-UE4SS TU this layer compiles on Linux. Upstream builds only
// with MSVC/clang-cl on Windows, so two portability gaps show up here that are not bugs:
//  * Helpers/String.hpp uses std::lock_guard without including <mutex> (MSVC pulls it in transitively).
#pragma once
#include <mutex>
