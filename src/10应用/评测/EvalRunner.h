// 20260907 ZJH SM Task 11：评测主循环——按配置遍历用例×引擎，跑自然/合成/负样本，落 CSV/summary，判门槛给退出码
#pragma once
#include "EvalConfig.h"
#include "EvalReport.h"
#include <QString>
#include <QTextStream>
#include <QVector>

namespace quartz::app::eval {

class EvalRunner {
public:
    // 20260907 ZJH 入口 1：quartz.exe --eval <file> 直接调这个。0 通过 / 1 配置或运行错误 / 2 门槛未过
    static int runFile(const QString& strConfigPath, QTextStream& out);
    // 20260907 ZJH 入口 2：测试与 runFile 共用的核心循环；strPluginDir 只在配置里出现 "generic" 引擎时才会被扫描加载，
    // pSummaries 非空时把每个 (case, engine) 的汇总原样带出（测试用；runFile 传 nullptr，只关心退出码与 out 里的报告文本）
    static int run(const EvalConfig& cfg, const QString& strPluginDir, QTextStream& out, QVector<EvalSummary>* pSummaries);
};

}   // namespace quartz::app::eval
