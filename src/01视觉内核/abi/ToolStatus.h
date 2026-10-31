#pragma once
namespace quartz::abi {
// 20260918 ZJH Skipped 追加在**末尾**：既有取值的数值一个不动（RunRecord/DisplayPack 经桥传的是枚举值，
// 主从两端版本不一致时插在中间会让状态整体错位）。语义：用户把这个节点勾掉了，引擎压根没调它的 run()——
// 既不是失败（bOk 不该因此变假）也不是中止（bAborted 不置位），界面按「已停用」灰显
enum class ToolStatus { Ok, NotFound, BadInput, ConfigError, Failed, Timeout, Aborted, Skipped };
// 20260903 ZJH Aborted：算子在长循环里看见 stopRequested() 主动退出。它不是失败，引擎把它记成「本轮被停止」而非 NG
inline const char* toolStatusName(ToolStatus s) {
    switch (s) {  // 20261031 ZJH 按状态码给出英文名，用于日志与诊断
    case ToolStatus::Ok:          return "Ok";  // 20261031 ZJH 正常完成
    case ToolStatus::NotFound:    return "NotFound";  // 20261031 ZJH 没找到目标
    case ToolStatus::BadInput:    return "BadInput";  // 20261031 ZJH 输入不合法，例如缺图或上游没给数据
    case ToolStatus::ConfigError: return "ConfigError";  // 20261031 ZJH 参数配置有误
    case ToolStatus::Failed:      return "Failed";       // 20261031 ZJH 运行失败
    case ToolStatus::Timeout:     return "Timeout";      // 20261031 ZJH 超出时限
    case ToolStatus::Aborted:     return "Aborted";      // 20261031 ZJH 被停止请求打断后主动退出
    case ToolStatus::Skipped:     return "Skipped";      // 20261031 ZJH 节点被用户停用、引擎没调它
    }
    return "?";  // 20261031 ZJH 未知取值（新旧版本枚举对不上时）返回问号
}
}
