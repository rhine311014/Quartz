#pragma once
// 20260916 ZJH M8-T5（缺口存档 O-15「诊断包一键导出」）的纯逻辑层：挑哪些文件、环境文本、落到一个时间戳目录。
// 挑的规则：最近 N 份 *.log + audit.log（都在 logs/）；崩溃目录里的全部文件（dump + 遗言）；当前方案文件与它旁边的
// .layout.json、同目录的 *.calib.json；config/users.json（只有盐与哈希，没有口令）。存在的才进，缺哪样不算错——
// 现场的机器什么都可能缺，诊断包要"有什么装什么"。
// zip 不在这里：Qt 没有 zip；界面那层用 PowerShell Compress-Archive 兜，失败就留目录。用例用临时目录钉住挑选规则与落盘
#include <QDateTime>
#include <QString>
#include <QStringList>

namespace quartz::ui {

struct DiagSources {
    QString strLogsDir;      // Paths::logs()
    QString strCrashDir;     // CrashGuard::crashDir()
    QString strRecipePath;   // RecipeManager::currentPath()（空 = 内建方案，不带）
    QString strConfigDir;    // Paths::config()
    int     nMaxLogs = 5;    // 最近几份 *.log
};

QStringList collectDiagFiles(const DiagSources& src);   // 绝对路径；存在的文件才进；日志按修改时间新→旧取前 N
QString     diagDirName(const QDateTime& when);          // "diag-20260916-0040"
QString     diagEnvText(const QString& strAboutText);    // 关于框那几行 + 操作系统 / 内核 / CPU 架构 / 主机名 / 逻辑核数
// 20260916 ZJH 建目录、逐个拷贝（文件名前缀加它所在目录名，两份 users.json 不会互相盖）、写 env.txt 与 files.txt（原路径清单）。
// 任一文件拷不动记进 files.txt 的"未能拷贝"段而不中断——诊断包宁可缺一份也要出得来
bool        writeDiagBundle(const QString& strOutDir, const QStringList& lstFiles, const QString& strEnvText, QString* pErr);

}
