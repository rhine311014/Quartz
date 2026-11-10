#pragma once
// ============================================================================
// 20261109 ZJH CSV 字段转义（纯函数，只此一份）：原在 10应用/存储/RecordExport（quartz::app::csvField，记录导出用），
// CPK 统计 P4 的统计页导出（09界面/统计/CpkExport）也要用，而 09界面 依赖不到 10应用（组合根）——下沉到 00工程底座（同 TreeNoFollow 的先例），
// 两边都经 quartz_foundation 链到同一份；RecordExport.h 里的 quartz::app::csvField 留成转发（老调用点与用例不动）。
// 无状态的纯函数（同 AtomicFile / TreeNoFollow）：留在静态库里，exe 与各 DLL 各链一份没有单例对不上的问题
// ============================================================================
#include <QString>

namespace quartz::foundation {

// 20260927 ZJH CSV 字段转义：含逗号、引号、换行或首尾空白时整体加引号、引号双写（RFC 4180）；
// 20261021 ZJH HC13-P5：以 = + - @ 制表符 回车开头、又不是普通数字的格前面加 ' 并加引号（防公式注入；负数测量值照常是数字）
QString csvField(const QString& s);

}   // namespace quartz::foundation
