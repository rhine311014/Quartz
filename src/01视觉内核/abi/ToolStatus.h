#pragma once
namespace quartz::abi {
enum class ToolStatus { Ok, NotFound, BadInput, ConfigError, Failed, Timeout, Aborted };
// 20260903 ZJH Aborted：算子在长循环里看见 stopRequested() 主动退出。它不是失败，引擎把它记成「本轮被停止」而非 NG
inline const char* toolStatusName(ToolStatus s) {
    switch (s) {
    case ToolStatus::Ok:          return "Ok";
    case ToolStatus::NotFound:    return "NotFound";
    case ToolStatus::BadInput:    return "BadInput";
    case ToolStatus::ConfigError: return "ConfigError";
    case ToolStatus::Failed:      return "Failed";
    case ToolStatus::Timeout:     return "Timeout";
    case ToolStatus::Aborted:     return "Aborted";
    }
    return "?";
}
}
