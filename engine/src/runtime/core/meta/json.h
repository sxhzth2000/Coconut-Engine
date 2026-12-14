#pragma once

// 反射系统使用工程统一 JSON 库: nlohmann/json (engine/3rdparty/json)
// Json 是 nlohmann::json 的别名，序列化代码与生成模板全部使用其原生 API。
#include <nlohmann/json.hpp>

using Json = nlohmann::json;
