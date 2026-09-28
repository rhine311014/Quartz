#pragma once

namespace quartz::vision {

// 20260927 ZJH ④ 条件跳过：节点这一轮**为什么没跑**（ToolStatus::Skipped 的细分）。
// 不进插件 ABI：NodeReport / NodeBrief 都是宿主内部结构（quartz_vision 是静态库，不跨 DLL；主从报文 RunRecordMsg 不带节点状态），
// 所以这里加值不牵动 kAbiVersion，也不像 ToolStatus 那样要求只能在末尾追加。
// 界面按它固定三个词（已停用 / 沿用上次 / 不适用），不再靠 bEnabled 或错误串前缀去猜——猜法在第三种跳过出现后就会张冠李戴
enum class SkipReason {
    None,        // 没跳过：真跑了，或者截止 / 停止记下的 Timeout / Aborted
    Disabled,    // 用户停用了这个节点（「已停用」）
    OnlyOther,   // 单节点运行时跑的是别的节点，本节点沿用上一轮的结果（「沿用上次」）
    Branch,      // 条件没放行，这一支本件不适用（「不适用」）——④ P1 起由引擎写
    // 20260928 ZJH ⑤b 逐个检测：源这一件一个都没有（没跑成 / 一个都没找到），区内节点不在模板原位量出假 OK 行（「没有可测」）。
    // 结果表写 skipped={"noinstance", 源}；不进不适用集合（汇合后的 PLC 写照常送出 NG），界面按它另起一个词
    NoInstance,
};

}   // namespace quartz::vision
