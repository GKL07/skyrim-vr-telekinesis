#pragma once

#define NOMINMAX

#include "RE/Skyrim.h"
#include "SKSE/SKSE.h"

#ifdef GetObject
#	undef GetObject
#endif

#include <spdlog/sinks/basic_file_sink.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <limits>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using namespace std::literals;
