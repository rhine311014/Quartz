#pragma once
// 20261026 ZJH P2-e1 单机整线条的那一句（设计 docs/superpowers/specs/2026-10-26-quartz-p2e-production-design.md 裁定 P2e-5）：纯函数，用例钉
#include "LineVerdict.h"   // 20261026 ZJH vision::LineVerdict

#include <QString>

namespace quartz::ui {

// 20261026 ZJH 「整线 件号 42 OK · 按件号 · 通过 40 / 共 42」/「整线 第 17 件 NG：B NG；缺 C · 按计数 · 通过 15 / 共 17」
QString lineVerdictBarText(const vision::LineVerdict& v, quint64 nPass, quint64 nTotal);

}   // namespace quartz::ui
