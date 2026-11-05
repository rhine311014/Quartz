// 20260916 ZJH M8-T5：见 DiagBundle.h 头注
#include "DiagBundle.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSysInfo>
#include <QTextStream>
#include <QThread>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 挑出要进诊断包的文件（绝对路径），存在的才进，同一文件只进一次
QStringList collectDiagFiles(const DiagSources& src) {
    QStringList lst;  // 20261031 ZJH 挑出来的文件
    // 20261031 ZJH 收一个路径：是存在的文件且还没收过才收
    auto addIfExists = [&lst](const QString& strPath) {
        if (strPath.isEmpty()) return;  // 20261031 ZJH 空路径不收
        const QFileInfo fi(strPath);    // 20261031 ZJH 取文件信息
        // 20261031 ZJH 是文件且没收过才收，按绝对路径去重
        if (fi.isFile() && !lst.contains(fi.absoluteFilePath())) lst << fi.absoluteFilePath();
    };
    // 日志：*.log 按修改时间新→旧取前 N；audit.log 单独保证带上（它也是 .log，可能被 N 挤掉）
    if (!src.strLogsDir.isEmpty()) {
        const QDir dirLogs(src.strLogsDir);  // 20261031 ZJH 日志目录
        // 20260916 ZJH 自己按修改时间新→旧排：QDir::Time 的方向在用例里翻了车（取到的是最旧的那份），不赌它的语义
        QFileInfoList logs = dirLogs.entryInfoList({QStringLiteral("*.log")}, QDir::Files);
        // 20261031 ZJH 按修改时间从新到旧排
        std::sort(logs.begin(), logs.end(), [](const QFileInfo& a, const QFileInfo& b) { return a.lastModified() > b.lastModified(); });
        int nTaken = 0;  // 20261031 ZJH 已取的份数
        // 20261031 ZJH 取最新的 N 份
        for (const QFileInfo& fi : logs) {
            if (nTaken >= qMax(0, src.nMaxLogs)) break;  // 20261031 ZJH 够数就停（N 小于 0 按 0）
            addIfExists(fi.absoluteFilePath());          // 20261031 ZJH 收这一份
            ++nTaken;  // 20261031 ZJH 已取份数加一，够 N 份就停
        }
        addIfExists(dirLogs.filePath(QStringLiteral("audit.log")));  // 20261031 ZJH 审计日志单独保证带上
        // 20261021 ZJH HC13-P5：报警台账（logs/alarms/alarms-<日期>.jsonl）带最近 3 天——「夜里报过什么、谁确认的」要跟日志一起看
        const QDir dirAlarms(dirLogs.filePath(QStringLiteral("alarms")));
        QFileInfoList alarms = dirAlarms.entryInfoList({QStringLiteral("alarms-*.jsonl")}, QDir::Files, QDir::Name);   // 20261021 ZJH 文件名里是日期：按名排就是按日期
        for (qsizetype i = std::max<qsizetype>(0, alarms.size() - 3); i < alarms.size(); ++i) addIfExists(alarms[i].absoluteFilePath());   // 20261021 ZJH 最新的三份
    }
    // 崩溃目录：全部文件（dump + 遗言），子目录递归
    if (!src.strCrashDir.isEmpty() && QDir(src.strCrashDir).exists()) {
        QDirIterator it(src.strCrashDir, QDir::Files, QDirIterator::Subdirectories);  // 20261031 ZJH 递归遍历崩溃目录下的全部文件
        while (it.hasNext()) addIfExists(it.next());  // 20261031 ZJH 逐个收
    }
    // 方案：本体 + 旁边的 .layout.json + 同目录的 *.calib.json
    if (!src.strRecipePath.isEmpty()) {
        addIfExists(src.strRecipePath);  // 20261031 ZJH 方案本体
        QString strBase = src.strRecipePath;  // 20261031 ZJH 去掉扩展名后的方案路径
        if (strBase.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) strBase.chop(5);  // 20261031 ZJH 以 .json 结尾就去掉这 5 个字符
        addIfExists(strBase + QStringLiteral(".layout.json"));  // 20261031 ZJH 旁边的布局文件
        const QDir dirRecipe = QFileInfo(src.strRecipePath).absoluteDir();                    // 20261031 ZJH 方案所在目录
        // 20261031 ZJH 同目录的全部标定文件
        for (const QFileInfo& fi : dirRecipe.entryInfoList({QStringLiteral("*.calib.json")}, QDir::Files)) addIfExists(fi.absoluteFilePath());
    }
    // 配置：用户表（只有盐与哈希）
    if (!src.strConfigDir.isEmpty()) addIfExists(QDir(src.strConfigDir).filePath(QStringLiteral("users.json")));
    return lst;  // 20261031 ZJH 交回挑出来的文件
}

// 20261031 ZJH 诊断包目录名：diag- 加到分钟的时间戳
QString diagDirName(const QDateTime& when) {
    return QStringLiteral("diag-") + when.toString(QStringLiteral("yyyyMMdd-HHmm"));  // 20261031 ZJH 如「diag-20260916-0040」
}

// 20261031 ZJH 环境文本：关于框那几行，空一行，再接系统、内核、CPU、主机名与导出时间
QString diagEnvText(const QString& strAboutText) {
    QStringList lst;  // 20261031 ZJH 逐行拼
    lst << strAboutText;  // 20261031 ZJH 关于框那几行
    lst << QString();     // 20261031 ZJH 空一行
    lst << QStringLiteral("操作系统：%1").arg(QSysInfo::prettyProductName());   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
    lst << QStringLiteral("内核：%1 %2").arg(QSysInfo::kernelType(), QSysInfo::kernelVersion());   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
    lst << QStringLiteral("CPU 架构：%1（逻辑核 %2）").arg(QSysInfo::currentCpuArchitecture()).arg(QThread::idealThreadCount());   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
    lst << QStringLiteral("主机名：%1").arg(QSysInfo::machineHostName());   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
    lst << QStringLiteral("导出时间：%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
    return lst.join(QLatin1Char('\n'));  // 20261031 ZJH 按换行拼成一段
}

// 20261031 ZJH 写诊断包：建目录、逐个拷文件、写环境文本与文件清单，拷不动的记进清单不中断
bool writeDiagBundle(const QString& strOutDir, const QStringList& lstFiles, const QString& strEnvText, QString* pErr) {
    if (pErr) pErr->clear();  // 20261031 ZJH 先清空原因
    if (!QDir().mkpath(strOutDir)) {  // 20261031 ZJH 建不了输出目录：失败
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::DiagBundle", "建不了目录 %1").arg(strOutDir);
        return false;                 // 20261031 ZJH 诊断包出不来
    }
    const QDir dirOut(strOutDir);     // 20261031 ZJH 输出目录
    QStringList lstCopied, lstFailed;  // 20261031 ZJH 拷成的与拷不动的原路径
    // 20261031 ZJH 逐个拷贝
    for (const QString& strSrc : lstFiles) {
        const QFileInfo fi(strSrc);    // 20261031 ZJH 源文件信息
        // 20260916 ZJH 前缀加所在目录名：logs_quartz.log / config_users.json / <方案目录>_t1_demo.json，两份同名文件不互相盖
        const QString strDst = dirOut.filePath(fi.absoluteDir().dirName() + QLatin1Char('_') + fi.fileName());
        if (QFile::exists(strDst)) QFile::remove(strDst);  // 20261031 ZJH 目标已存在先删（拷贝不覆盖已有文件）
        if (QFile::copy(strSrc, strDst)) lstCopied << strSrc; else lstFailed << strSrc;  // 20261031 ZJH 拷成记进成功段，否则记进失败段
    }
    QFile fileEnv(dirOut.filePath(QStringLiteral("env.txt")));  // 20261031 ZJH 环境文本文件
    if (!fileEnv.open(QIODevice::WriteOnly | QIODevice::Truncate)) {                     // 20261031 ZJH 打不开就失败
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::DiagBundle", "写不了 %1").arg(fileEnv.fileName());
        return false;  // 20261031 ZJH 诊断包不完整
    }
    fileEnv.write(strEnvText.toUtf8());  // 20261031 ZJH 写环境文本（UTF-8）
    fileEnv.close();                     // 20261031 ZJH 写完关闭
    QFile fileList(dirOut.filePath(QStringLiteral("files.txt")));  // 20261031 ZJH 原路径清单文件
    if (fileList.open(QIODevice::WriteOnly | QIODevice::Truncate)) {  // 20261031 ZJH 打不开清单就不写（不算失败）
        QTextStream ts(&fileList);        // 20261031 ZJH 文本流写清单
        ts.setEncoding(QStringConverter::Utf8);                       // 20261031 ZJH 按 UTF-8 写
        ts << QStringLiteral("已拷贝：\n");   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
        for (const QString& s : lstCopied) ts << s << '\n';           // 20261031 ZJH 逐行写拷成的原路径
        if (!lstFailed.isEmpty()) {              // 20261031 ZJH 有拷不动的才写这一段
            ts << QStringLiteral("\n未能拷贝：\n");   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
            for (const QString& s : lstFailed) ts << s << '\n';       // 20261031 ZJH 逐行写拷不动的原路径
        }
    }
    return true;  // 20261031 ZJH 诊断包已出
}

}
