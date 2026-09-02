#pragma once
namespace quartz::abi {
enum class ToolStatus { Ok, NotFound, BadInput, ConfigError, Failed, Timeout };
// 20260902 ZJH 日志与清单里显示用；新增枚举值只准追加在末尾并同步这里
inline const char* toolStatusName(ToolStatus s) {
    switch (s) {
    case ToolStatus::Ok:          return "Ok";
    case ToolStatus::NotFound:    return "NotFound";
    case ToolStatus::BadInput:    return "BadInput";
    case ToolStatus::ConfigError: return "ConfigError";
    case ToolStatus::Failed:      return "Failed";
    case ToolStatus::Timeout:     return "Timeout";
    }
    return "?";
}
}
