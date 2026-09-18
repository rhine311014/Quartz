#pragma once
namespace quartz::abi {
// 20260918 ZJH Skipped 追加在**末尾**：既有取值的数值一个不动（RunRecord/DisplayPack 经桥传的是枚举值，
// 主从两端版本不一致时插在中间会让状态整体错位）。语义：用户把这个节点勾掉了，引擎压根没调它的 run()——
// 既不是失败（bOk 不该因此变假）也不是中止（bAborted 不置位），界面按「已停用」灰显
enum class ToolStatus { Ok, NotFound, BadInput, ConfigError, Failed, Timeout, Aborted, Skipped };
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
    case ToolStatus::Skipped:     return "Skipped";
    }
    return "?";
}
}
