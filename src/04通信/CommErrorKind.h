#pragma once
// 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段 第 5 条）：一次读写失败的**分类**。
//
// 为什么要它：通道读写的失败原因原来只有一句已翻译的文案（QString），上层不许拿文案做判断——
// 换语言就判错。BV 语义层要按类处置（05 §11.1）：链路断了等下一次心跳重连、超时本笔作废、
// PLC 明确拒绝（基恩士 E 码、MC 结束码）要区分出来（串口 62 的 E1 开链路就靠它），编码 / 解码错是我方或报文格式问题。
//
// 只加在 quartz::comm::ICommChannel（宿主侧接口）上，**不动 abi::ICommAccess**（插件 ABI，加虚函数要升 kAbiVersion）
#include <QtGlobal>

namespace quartz::comm {

// 20261005 ZJH 失败分类。取值的先后没有含义，只按名字用；不持久化，所以以后加值不影响兼容
enum class CommErrorKind {
    None,       // 成功（或调用方没问分类）
    LinkDown,   // 链路不通：没连上 / 对端断开 / 写不出去 / 通道没在运行
    Timeout,    // 发出去了但在请求时限内没收全一帧应答（含调用方等通道线程超时）
    PlcNak,     // 收到了完整应答，但 PLC 明确拒绝（基恩士 E0/E1…、MC 结束码非 0、Modbus 异常应答）
    Encode,     // 我方编不出请求（地址解析不了、字数越界、数量不为正、从站映像越界）
    Decode      // 收到了一帧，但格式不对（点数不符、非法数字、长度不符）
};

// 20261005 ZJH 分类名：日志与用例失败信息用（英文标识符，不进界面，所以不翻译）
inline const char* commErrorKindName(CommErrorKind eKind) {
    switch (eKind) {                                     // 20261005 ZJH 枚举全覆盖、不写 default：漏值时 /w44062 会报出来
        case CommErrorKind::None:     return "None";      // 成功
        case CommErrorKind::LinkDown: return "LinkDown";  // 链路不通
        case CommErrorKind::Timeout:  return "Timeout";   // 应答超时
        case CommErrorKind::PlcNak:   return "PlcNak";    // PLC 拒绝
        case CommErrorKind::Encode:   return "Encode";    // 编码失败
        case CommErrorKind::Decode:   return "Decode";    // 解码失败
    }
    return "None";   // 20261005 ZJH 兜底：上面已全覆盖，这行只为消掉「不是所有路径都返回值」
}

}   // namespace quartz::comm
