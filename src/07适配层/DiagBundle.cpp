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

QStringList collectDiagFiles(const DiagSources& src) {
    QStringList lst;
    auto addIfExists = [&lst](const QString& strPath) {
        if (strPath.isEmpty()) return;
        const QFileInfo fi(strPath);
        if (fi.isFile() && !lst.contains(fi.absoluteFilePath())) lst << fi.absoluteFilePath();
    };
    // 日志：*.log 按修改时间新→旧取前 N；audit.log 单独保证带上（它也是 .log，可能被 N 挤掉）
    if (!src.strLogsDir.isEmpty()) {
        const QDir dirLogs(src.strLogsDir);
        // 20260916 ZJH 自己按修改时间新→旧排：QDir::Time 的方向在用例里翻了车（取到的是最旧的那份），不赌它的语义
        QFileInfoList logs = dirLogs.entryInfoList({QStringLiteral("*.log")}, QDir::Files);
        std::sort(logs.begin(), logs.end(), [](const QFileInfo& a, const QFileInfo& b) { return a.lastModified() > b.lastModified(); });
        int nTaken = 0;
        for (const QFileInfo& fi : logs) {
            if (nTaken >= qMax(0, src.nMaxLogs)) break;
            addIfExists(fi.absoluteFilePath());
            ++nTaken;
        }
        addIfExists(dirLogs.filePath(QStringLiteral("audit.log")));
        // 20261021 ZJH HC13-P5：报警台账（logs/alarms/alarms-<日期>.jsonl）带最近 3 天——「夜里报过什么、谁确认的」要跟日志一起看
        const QDir dirAlarms(dirLogs.filePath(QStringLiteral("alarms")));
        QFileInfoList alarms = dirAlarms.entryInfoList({QStringLiteral("alarms-*.jsonl")}, QDir::Files, QDir::Name);   // 20261021 ZJH 文件名里是日期：按名排就是按日期
        for (qsizetype i = std::max<qsizetype>(0, alarms.size() - 3); i < alarms.size(); ++i) addIfExists(alarms[i].absoluteFilePath());   // 20261021 ZJH 最新的三份
    }
    // 崩溃目录：全部文件（dump + 遗言），子目录递归
    if (!src.strCrashDir.isEmpty() && QDir(src.strCrashDir).exists()) {
        QDirIterator it(src.strCrashDir, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) addIfExists(it.next());
    }
    // 方案：本体 + 旁边的 .layout.json + 同目录的 *.calib.json
    if (!src.strRecipePath.isEmpty()) {
        addIfExists(src.strRecipePath);
        QString strBase = src.strRecipePath;
        if (strBase.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) strBase.chop(5);
        addIfExists(strBase + QStringLiteral(".layout.json"));
        const QDir dirRecipe = QFileInfo(src.strRecipePath).absoluteDir();
        for (const QFileInfo& fi : dirRecipe.entryInfoList({QStringLiteral("*.calib.json")}, QDir::Files)) addIfExists(fi.absoluteFilePath());
    }
    // 配置：用户表（只有盐与哈希）
    if (!src.strConfigDir.isEmpty()) addIfExists(QDir(src.strConfigDir).filePath(QStringLiteral("users.json")));
    return lst;
}

QString diagDirName(const QDateTime& when) {
    return QStringLiteral("diag-") + when.toString(QStringLiteral("yyyyMMdd-HHmm"));
}

QString diagEnvText(const QString& strAboutText) {
    QStringList lst;
    lst << strAboutText;
    lst << QString();
    lst << QStringLiteral("操作系统：%1").arg(QSysInfo::prettyProductName());   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
    lst << QStringLiteral("内核：%1 %2").arg(QSysInfo::kernelType(), QSysInfo::kernelVersion());   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
    lst << QStringLiteral("CPU 架构：%1（逻辑核 %2）").arg(QSysInfo::currentCpuArchitecture()).arg(QThread::idealThreadCount());   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
    lst << QStringLiteral("主机名：%1").arg(QSysInfo::machineHostName());   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
    lst << QStringLiteral("导出时间：%1").arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")));   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
    return lst.join(QLatin1Char('\n'));
}

bool writeDiagBundle(const QString& strOutDir, const QStringList& lstFiles, const QString& strEnvText, QString* pErr) {
    if (pErr) pErr->clear();
    if (!QDir().mkpath(strOutDir)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::DiagBundle", "建不了目录 %1").arg(strOutDir);
        return false;
    }
    const QDir dirOut(strOutDir);
    QStringList lstCopied, lstFailed;
    for (const QString& strSrc : lstFiles) {
        const QFileInfo fi(strSrc);
        // 20260916 ZJH 前缀加所在目录名：logs_quartz.log / config_users.json / <方案目录>_t1_demo.json，两份同名文件不互相盖
        const QString strDst = dirOut.filePath(fi.absoluteDir().dirName() + QLatin1Char('_') + fi.fileName());
        if (QFile::exists(strDst)) QFile::remove(strDst);
        if (QFile::copy(strSrc, strDst)) lstCopied << strSrc; else lstFailed << strSrc;
    }
    QFile fileEnv(dirOut.filePath(QStringLiteral("env.txt")));
    if (!fileEnv.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::DiagBundle", "写不了 %1").arg(fileEnv.fileName());
        return false;
    }
    fileEnv.write(strEnvText.toUtf8());
    fileEnv.close();
    QFile fileList(dirOut.filePath(QStringLiteral("files.txt")));
    if (fileList.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QTextStream ts(&fileList);
        ts.setEncoding(QStringConverter::Utf8);
        ts << QStringLiteral("已拷贝：\n");   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
        for (const QString& s : lstCopied) ts << s << '\n';
        if (!lstFailed.isEmpty()) {
            ts << QStringLiteral("\n未能拷贝：\n");   // 20260930 ZJH P6f：诊断包文件内容（i18n: skip）
            for (const QString& s : lstFailed) ts << s << '\n';
        }
    }
    return true;
}

}
