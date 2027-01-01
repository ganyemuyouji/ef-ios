#pragma once

// runtime_save_load.h — 存档/读档序列化声明

#include "runtime.h"
#include <string>

namespace efcore {
namespace runtime {

// 序列化/反序列化完整运行时状态
std::string serialize_runtime(const Runtime& rt);
bool deserialize_runtime(const std::string& json_str, Runtime& rt);

} // namespace runtime
} // namespace efcore