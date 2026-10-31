// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：BV 配置导入器的编排——系统级 → 平台表 → 每个工位（结构 + 运行数据）→
// 通道合并 → 整体自检 → 不支持项裁决；以及落盘对换（规则与用法见 BvConfigImporter.h）
#include "BvConfigImporter.h"
#include "AlignSolve.h"          // alignPairCount：每侧点数（P1 只做 1v1 / 2v2）
#include "BvImportInternal.h"    // 各文件的导入函数
#include <QCoreApplication>      // QCoreApplication::translate：报错与报告在产生处翻译
#include <QDateTime>             // 备份目录的时间戳
#include <QDir>                  // 目录检查、改名
#include <QFile>                 // 删对换日志
#include <QFileInfo>             // 目录在不在
#include <QHash>                 // 通道签名 → 通道名
#include <QJsonArray>            // 通道数组、对换日志工位表
#include <QSet>                  // 共享通信组内的端点签名

namespace quartz::align {

namespace {

// 20261005 ZJH 写报错（pErr 可空），统一返回假
bool fail(QString* pErr, const QString& strMsg) {
    if (pErr != nullptr) {   // 20261005 ZJH 调用方要原因才写
        *pErr = strMsg;      // 20261005 ZJH 写入报错原文
    }
    return false;            // 20261005 ZJH 恒返回假
}

// 20261005 ZJH 对换日志里的一项：一个工位、原来有没有数据（决定回滚时要不要把备份改回去）
struct JournalEntry {
    QString strName;       // 20261005 ZJH 工位名（也是 align/ 下的目录名）
    bool bHadOld = false;  // 20261005 ZJH 对换前正式目录在不在
};

// 20261005 ZJH 落盘用到的几个路径（全在 recipes/align/ 里，与工位目录同一个卷）
struct CommitPaths {
    QString strAlign;       // 20261005 ZJH recipes/align
    QString strStageRoot;   // 20261005 ZJH 旁路根 align/.bvimport.staging
    QString strBackupRoot;  // 20261005 ZJH 备份根 align/.bvimport.backup
    QString strJournal;     // 20261005 ZJH 对换日志 align/.bvimport.journal.json
};

// 20261005 ZJH 由 recipes 目录算出落盘路径
CommitPaths commitPathsOf(const QString& strRecipesDir) {
    CommitPaths p;                                                                                       // 20261005 ZJH 结果
    p.strAlign = QDir::cleanPath(strRecipesDir) + QStringLiteral("/align");                              // 20261005 ZJH align/
    p.strStageRoot = p.strAlign + QLatin1Char('/') + QString::fromLatin1(kAlignImportStagingName);       // 20261005 ZJH 旁路根
    p.strBackupRoot = p.strAlign + QLatin1Char('/') + QString::fromLatin1(kAlignImportBackupName);       // 20261005 ZJH 备份根
    p.strJournal = p.strAlign + QLatin1Char('/') + QString::fromLatin1(kAlignImportJournalName);         // 20261005 ZJH 对换日志
    return p;                                                                                            // 20261005 ZJH 返回
}

// 20261005 ZJH 日志里的名字能不能当 align/ 下的一级目录名（日志可能被手改：防「..」与路径分隔符把回滚引到别处）
bool isPlainDirName(const QString& strName) {
    // 20261031 ZJH 非空、不以点开头、不含斜杠反斜杠与冒号才算安全
    return !strName.isEmpty() && !strName.startsWith(QLatin1Char('.')) && !strName.contains(QLatin1Char('/')) &&
           !strName.contains(QLatin1Char('\\')) && !strName.contains(QLatin1Char(':'));   // 20261005 ZJH 返回是否安全
}

// 20261005 ZJH 原子写对换日志（state：swapping / committed）
bool writeJournal(const CommitPaths& paths, const QString& strStamp, const char* szState, const QVector<JournalEntry>& vecEntries, QString* pErr) {
    QJsonObject o;                                                       // 20261005 ZJH 日志内容
    alignWriteEnvelope(&o, kAlignKindImportJournal);                     // 20261005 ZJH 版本与种类
    o.insert(QStringLiteral("state"), QString::fromLatin1(szState));     // 20261005 ZJH 状态
    o.insert(QStringLiteral("stamp"), strStamp);                         // 20261005 ZJH 这一批的备份目录名
    QJsonArray arr;                                                      // 20261005 ZJH 工位表
    for (const JournalEntry& e : vecEntries) {                           // 20261005 ZJH 逐项
        QJsonObject oEntry;                                              // 20261005 ZJH 一项
        oEntry.insert(QStringLiteral("name"), e.strName);                // 20261005 ZJH 工位名
        oEntry.insert(QStringLiteral("hadOld"), e.bHadOld);              // 20261005 ZJH 原来有没有数据
        arr.append(oEntry);                                              // 20261005 ZJH 追加
    }
    o.insert(QStringLiteral("entries"), arr);                            // 20261005 ZJH 写入
    return alignWriteJsonFile(paths.strJournal, o, pErr);                // 20261005 ZJH QSaveFile 原子写
}

// 20261005 ZJH 读对换日志（坏了 / 名字不安全一律报错：回滚动的是正式数据，宁可停下来让人看）
bool readJournal(const CommitPaths& paths, QString* pstrStamp, QString* pstrState, QVector<JournalEntry>* pvecEntries, QString* pErr) {
    QJsonObject o;                                                                     // 20261005 ZJH 日志内容
    bool bExists = false;                                                              // 20261005 ZJH 在不在
    if (!alignReadJsonFile(paths.strJournal, &o, &bExists, pErr)) return false;        // 20261005 ZJH 坏 JSON
    AlignJsonIn in(o, paths.strJournal);                                               // 20261005 ZJH 读取器
    if (!alignReadEnvelope(in, kAlignKindImportJournal, nullptr, pErr)) return false;  // 20261005 ZJH 版本与种类
    QString strState;                                                                  // 20261005 ZJH 状态
    QString strStamp;                                                                  // 20261005 ZJH 备份目录名
    if (!in.optString("state", &strState, pErr)) return false;                         // 20261005 ZJH 读状态
    if (!in.optString("stamp", &strStamp, pErr)) return false;                         // 20261005 ZJH 读备份目录名
    if (!isPlainDirName(strStamp)) {                                                   // 20261005 ZJH 不安全的目录名
        // 20261031 ZJH 备份目录名不安全：拒绝，不拿它去回滚
        return fail(pErr, QCoreApplication::translate("BvImport", "对换日志 %1 的 stamp「%2」不是合法的目录名").arg(paths.strJournal, strStamp));
    }
    QJsonArray arr;                                                                    // 20261005 ZJH 工位表
    if (!in.optArray("entries", &arr, nullptr, pErr)) return false;                    // 20261005 ZJH 读工位表
    QVector<JournalEntry> vec;                                                         // 20261005 ZJH 结果
    for (int i = 0; i < arr.size(); ++i) {                                             // 20261005 ZJH 逐项，边界 = 表长
        QJsonObject oEntry;                                                            // 20261005 ZJH 一项
        if (!alignObjectFrom(arr.at(i), alignIndexPath(in.pathOf(QStringLiteral("entries")), i), &oEntry, pErr)) return false;   // 20261005 ZJH 必须是对象
        AlignJsonIn inEntry(oEntry, alignIndexPath(in.pathOf(QStringLiteral("entries")), i));   // 20261005 ZJH 项读取器
        JournalEntry e;                                                                // 20261005 ZJH 一项
        if (!inEntry.optString("name", &e.strName, pErr)) return false;                // 20261005 ZJH 工位名
        if (!inEntry.optBool("hadOld", &e.bHadOld, pErr)) return false;                // 20261005 ZJH 原来有没有
        if (!isPlainDirName(e.strName)) {                                              // 20261005 ZJH 名字不安全
            // 20261031 ZJH 工位名不安全：拒绝，不拿它去回滚
            return fail(pErr, QCoreApplication::translate("BvImport", "对换日志 %1 里的工位名「%2」不是合法的目录名").arg(paths.strJournal, e.strName));
        }
        vec.push_back(e);                                                              // 20261005 ZJH 收下
    }
    *pstrStamp = strStamp;     // 20261005 ZJH 输出
    *pstrState = strState;     // 20261005 ZJH 输出
    *pvecEntries = vec;        // 20261005 ZJH 输出
    return true;               // 20261005 ZJH 成功
}

// 20261005 ZJH 把一个工位退回对换前：按盘上状态判断走到了哪一步，而不是按「做过哪几步」的记忆（进程死掉后记忆就没了）。
//   · 原来有数据而备份里没有它：旧整套还没挪走，正式目录就是旧的 → 什么都不做；
//   · 其余情况正式目录（若在）是这次导入的新整套：先整个改名挪进旁路（原子），再把备份改回正式目录，最后删挪开的新整套。
// 每一步都查返回值；失败如实说旧数据在哪
bool rollbackEntry(const CommitPaths& paths, const QString& strBackupDir, const JournalEntry& e, QString* pErr) {
    const QString strTarget = paths.strAlign + QLatin1Char('/') + e.strName;           // 20261005 ZJH 正式目录
    const QString strBackup = strBackupDir + QLatin1Char('/') + e.strName;             // 20261005 ZJH 备份里的旧整套
    const bool bBackup = QFileInfo(strBackup).isDir();                                 // 20261005 ZJH 旧整套挪走了没有
    if (e.bHadOld && !bBackup) {                                                       // 20261005 ZJH 还没挪走：正式目录就是旧的
        return true;                                                                   // 20261005 ZJH 不动
    }
    if (QFileInfo(strTarget).exists()) {                                               // 20261005 ZJH 正式目录是新整套：整个挪开
        const QString strTrash = paths.strStageRoot + QStringLiteral("/.rollback-") + e.strName;   // 20261005 ZJH 挪去旁路里
        QString strIgnored;                                                            // 20261005 ZJH 清残留失败的原因（下面改名会如实报）
        alignRemoveTree(strTrash, &strIgnored);                                        // 20261005 ZJH 清掉同名残留
        QDir().mkpath(paths.strStageRoot);                                             // 20261005 ZJH 确保旁路根在
        if (!QDir().rename(strTarget, strTrash)) {                                     // 20261005 ZJH 挪不开（被占用）
            // 20261031 ZJH 返回失败，说明新整套挪不开，以及旧数据在哪
            return fail(pErr, e.bHadOld ? QCoreApplication::translate("BvImport", "新的对位数据目录 %1 挪不开（是否被占用？），旧数据仍在 %2").arg(strTarget, strBackup)
                                        : QCoreApplication::translate("BvImport", "新建的对位数据目录 %1 挪不开（是否被占用？）").arg(strTarget));
        }
        alignRemoveTree(strTrash, &strIgnored);                                        // 20261005 ZJH 删新整套（不跟随链接；删不掉留在旁路里，下次清）
    }
    if (e.bHadOld && !QDir().rename(strBackup, strTarget)) {                           // 20261005 ZJH 旧整套改回正式目录
        // 20261031 ZJH 返回失败，说明旧数据还在备份里
        return fail(pErr, QCoreApplication::translate("BvImport", "旧数据还在 %1，没能改回 %2").arg(strBackup, strTarget));
    }
    return true;   // 20261005 ZJH 这个工位回到对换前
}

// 20261005 ZJH 整批回滚（倒序）：一个失败不停，能退的都退回去；全部成功才返回真
bool rollbackAll(const CommitPaths& paths, const QString& strBackupDir, const QVector<JournalEntry>& vecEntries, QString* pErr) {
    QStringList lstFailed;                                                   // 20261005 ZJH 退不回去的原因
    for (int k = static_cast<int>(vecEntries.size()) - 1; k >= 0; --k) {    // 20261005 ZJH 倒序
        QString strErr;                                                      // 20261005 ZJH 这一项的原因
        // 20261031 ZJH 这一项退不回去时
        if (!rollbackEntry(paths, strBackupDir, vecEntries.at(k), &strErr)) {
            lstFailed << strErr;                                             // 20261005 ZJH 记下，继续退别的
        }
    }
    if (!lstFailed.isEmpty()) {                                              // 20261005 ZJH 有退不回去的
        // 20261031 ZJH 把所有失败原因拼成一句返回
        return fail(pErr, lstFailed.join(QStringLiteral("; ")));
    }
    return true;   // 20261005 ZJH 全部退回
}

// 20261005 ZJH 一个工位的导入摘要（报告「导入了什么」）
QString workstationSummary(const AlignWorkstationConfig& ws, const AlignSystemConfig& sys, const QString& strChannelDescribe) {
    const BvUnitExp exp = ws.linkOptions(sys).exp;   // 20261005 ZJH 生效倍率（S-REG-09）
    // 20261031 ZJH 拼一句工位摘要：位置、相机、轴方向、协议、地址与生效倍率
    return QCoreApplication::translate("BvImport", "工位 %1「%2」：位置 %3、相机 %4%5；平台轴方向 X/Y/D = %6/%7/%8、D 轴%9；协议 %10（%11）、基址 %12、临时区 %13、%14；生效倍率 X/Y/D = %15/%16/%17（%18）")
        .arg(ws.strName, ws.strDisplayName)
        .arg(ws.nPositionNum).arg(ws.nCameraNum)
        .arg(ws.bTargetObjectSeparate ? QCoreApplication::translate("BvImport", "、目标对象分离") : QString())
        .arg(ws.platform.sign.nX).arg(ws.platform.sign.nY).arg(ws.platform.sign.nD)
        .arg(ws.platform.eDDrive == DDriveType::Direct ? QCoreApplication::translate("BvImport", "直接驱动")
                                                        : QCoreApplication::translate("BvImport", "直线驱动（臂长 %1 mm）").arg(ws.platform.dRotationLength))
        .arg(ws.comm.nProtocol)
        .arg(strChannelDescribe.isEmpty() ? QCoreApplication::translate("BvImport", "无通道") : strChannelDescribe)
        .arg(ws.comm.nRegAddress).arg(ws.comm.areas.nTempAddr)
        .arg(ws.comm.eRegMode == BvRegMode::DoubleWord ? QCoreApplication::translate("BvImport", "双字") : QCoreApplication::translate("BvImport", "单字"))
        .arg(exp.nX).arg(exp.nY).arg(exp.nD)
        .arg(ws.comm.bUsePlatformComm ? QCoreApplication::translate("BvImport", "UsePlatformComm=1，取工位值")
                                      : QCoreApplication::translate("BvImport", "UsePlatformComm=0，取 Config.xml 系统值"));
}

// 20261005 ZJH 一份运行数据的自检：照 AlignDataStore 的口径，toJson 再 fromJson（能写出的就一定读得回）+ 形状 + 非有限数
bool validateStoreData(const AlignWorkstationConfig& ws, const AlignStoreData& data, QString* pErr) {
    const AlignStoreShape shape = ws.storeShape();                         // 20261005 ZJH 形状
    const int nCount = static_cast<int>(data.products.vecProducts.size());  // 20261005 ZJH 品种数
    if (data.vecCalib.size() != nCount || data.vecSearch.size() != nCount) {   // 20261005 ZJH 必须一一对应
        // 20261031 ZJH 品种、标定、SearchData 三者份数不一致：失败
        return fail(pErr, QCoreApplication::translate("BvImport", "工位 %1：品种 %2 个、标定 %3 份、SearchData %4 份，没有一一对应")
                              .arg(ws.strName).arg(nCount).arg(data.vecCalib.size()).arg(data.vecSearch.size()));
    }
    QString strErr;                                                        // 20261005 ZJH 原因
    const QJsonObject oProducts = data.products.toJson();                  // 20261005 ZJH 品种表 JSON
    const QString strBad = alignFirstNonFinite(oProducts, QStringLiteral("products.json"));   // 20261005 ZJH 非有限数（写出成 null 会读回缺省）
    AlignProductTable tableCheck;                                          // 20261005 ZJH 回读
    // 20261031 ZJH 品种表有非有限数，或写出后读不回
    if (!strBad.isEmpty() || !AlignProductTable::fromJson(oProducts, &tableCheck, &strErr)) {
        // 20261031 ZJH 返回失败，带上首个出错原因
        return fail(pErr, QCoreApplication::translate("BvImport", "工位 %1 品种表自检失败（BV 配置值越界）：%2").arg(ws.strName, strBad.isEmpty() ? strErr : strBad));
    }
    for (int i = 0; i < nCount; ++i) {                                     // 20261005 ZJH 逐品种
        const QJsonObject oCalib = data.vecCalib.at(i).toJson();           // 20261005 ZJH 标定 JSON
        AlignCalibRecord recCheck;                                         // 20261005 ZJH 回读
        const QString strBadCalib = alignFirstNonFinite(oCalib, QStringLiteral("calib"));   // 20261005 ZJH 非有限数（评价表算不出的比值除外，导入的没有评价表）
        // 20261031 ZJH 标定有非有限数、读不回或形状对不上
        if (!strBadCalib.isEmpty() || !AlignCalibRecord::fromJson(oCalib, &recCheck, &strErr) || !recCheck.matchesShape(shape, &strErr)) {
            // 20261031 ZJH 返回失败，带上品种号与原因
            return fail(pErr, QCoreApplication::translate("BvImport", "工位 %1 品种 %2 的标定自检失败（BV 配置值越界）：%3")
                                  .arg(ws.strName, alignProductFileStem(i), strBadCalib.isEmpty() ? strErr : strBadCalib));
        }
        const QJsonObject oSearch = data.vecSearch.at(i).toJson();         // 20261005 ZJH SearchData JSON
        AlignSearchData searchCheck;                                       // 20261005 ZJH 回读
        const QString strBadSearch = alignFirstNonFinite(oSearch, QStringLiteral("search"));   // 20261005 ZJH 非有限数
        // 20261031 ZJH SearchData 有非有限数、读不回或形状对不上
        if (!strBadSearch.isEmpty() || !AlignSearchData::fromJson(oSearch, &searchCheck, &strErr) || !searchCheck.matchesShape(shape, &strErr)) {
            // 20261031 ZJH 返回失败，带上品种号与原因
            return fail(pErr, QCoreApplication::translate("BvImport", "工位 %1 品种 %2 的 SearchData 自检失败：%3")
                                  .arg(ws.strName, alignProductFileStem(i), strBadSearch.isEmpty() ? strErr : strBadSearch));
        }
    }
    return true;   // 20261005 ZJH 通过
}

}  // namespace

// 20261031 ZJH 一条模板记录写成 JSON，存进品种或标定的 extra 里
QJsonObject BvTemplateRef::toJson() const {
    QJsonObject o;                                                // 20261005 ZJH 结果
    o.insert(QStringLiteral("kind"), strKind);                    // 20261005 ZJH 模板类
    o.insert(QStringLiteral("pos"), nPos);                        // 20261005 ZJH 位置号
    o.insert(QStringLiteral("candidate"), nCandidate);            // 20261005 ZJH 候补号
    o.insert(QStringLiteral("toolType"), nToolType);              // 20261005 ZJH 工具类型
    o.insert(QStringLiteral("modelXml"), strModelXml);            // 20261005 ZJH Model.xml 相对路径
    o.insert(QStringLiteral("modelImage"), strModelImage);        // 20261005 ZJH Model.bmp 相对路径
    return o;   // 20261005 ZJH 返回
}

// 20261031 ZJH 读整个 BV 配置目录，转成方案 align 段、comm 段与各工位运行数据
bool BvConfigImporter::importDir(const QString& strVsConfigDir, const BvImportOptions& opt, BvImportResult* pOut, QString* pErr) {
    if (pOut == nullptr) {   // 20261005 ZJH 防御：调用方写错
        // 20261031 ZJH 返回失败，输出指针为空
        return fail(pErr, QCoreApplication::translate("BvImport", "BvConfigImporter::importDir：输出指针为空"));
    }
    BvImportResult res;                                                       // 20261005 ZJH 先在局部组装，成功才整体输出
    res.strSourceDir = QDir::cleanPath(QDir(strVsConfigDir).absolutePath());  // 20261005 ZJH 绝对、规范化
    // 20261005 ZJH 失败出口：*pOut 只留报告（界面据此列出全部原因）
    const auto fnFail = [&res, pOut, pErr](const QString& strMsg) {
        BvImportResult failed;                    // 20261005 ZJH 空结果
        failed.strSourceDir = res.strSourceDir;   // 20261005 ZJH 来源目录
        failed.report = res.report;               // 20261005 ZJH 报告
        *pOut = failed;                           // 20261005 ZJH 输出
        return fail(pErr, strMsg);                // 20261005 ZJH 报错
    };
    if (!QDir(res.strSourceDir).exists()) {   // 20261005 ZJH 目录不在
        // 20261031 ZJH 返回失败，写明找不到的目录
        return fnFail(QCoreApplication::translate("BvImport", "BV 配置目录不存在：%1").arg(res.strSourceDir));
    }
    bvimport::Ctx ctx;                        // 20261005 ZJH 上下文
    ctx.strRoot = res.strSourceDir;           // 20261005 ZJH 根
    ctx.pOpt = &opt;                          // 20261005 ZJH 选项
    ctx.pReport = &res.report;                // 20261005 ZJH 报告
    QString strErr;                           // 20261005 ZJH 原因
    // 20261005 ZJH ① 系统级 Config.xml
    bvimport::SystemInfo sys;                 // 20261005 ZJH 系统级
    // 20261031 ZJH 读系统级配置，失败即整体失败
    if (!bvimport::readSystemConfig(ctx, &sys, &strErr)) return fnFail(strErr);
    // 20261005 ZJH ② 平台表（当前系统）
    QVector<bvimport::PlatformRow> vecRows;   // 20261005 ZJH 平台表
    // 20261031 ZJH 读平台表，失败即整体失败
    if (!bvimport::readPlatformTable(ctx, sys, &vecRows, &strErr)) return fnFail(strErr);
    if (vecRows.isEmpty()) {                  // 20261005 ZJH 没有工位
        // 20261031 ZJH 返回失败，平台表里没有工位
        return fnFail(QCoreApplication::translate("BvImport", "平台表里当前系统没有工位"));
    }
    if (vecRows.size() > kAlignMaxWorkstations) {   // 20261005 ZJH 每系统最多 6 个平台（S-CFG-09）
        // 20261031 ZJH 返回失败，工位数超上限
        return fnFail(QCoreApplication::translate("BvImport", "当前系统有 %1 个工位，超过上限 %2（S-CFG-09）").arg(vecRows.size()).arg(kAlignMaxWorkstations));
    }
    AlignConfig cfg;                                                     // 20261005 ZJH 方案 align 段
    cfg.system = sys.sys;                                                // 20261005 ZJH 系统级
    cfg.extra.insert(QStringLiteral("bvSourceDir"), res.strSourceDir);   // 20261005 ZJH 来源目录（P1-5 据此找模板 Model.bmp 重训）
    QVector<bvimport::ChannelDraft> vecDrafts;                           // 20261005 ZJH 各工位的通道草稿
    // 20261005 ZJH ③ 每个工位：结构配置 + 运行数据
    for (const bvimport::PlatformRow& row : vecRows) {                   // 20261005 ZJH 逐个工位
        AlignWorkstationConfig ws;                                       // 20261005 ZJH 结构配置
        bvimport::ChannelDraft draft;                                    // 20261005 ZJH 通道草稿
        // 20261031 ZJH 读这个工位的结构配置与通道草稿
        if (!bvimport::readWorkstation(ctx, sys, row, &ws, &draft, &strErr)) return fnFail(strErr);
        // 20261005 ZJH 每侧点数：P1 求解只做 1v1 / 2v2（3v3 起归 P2，QU-13）。
        // 20261006 ZJH P2-2a 起 3v3 / 4v4 / 5v5 已接进引擎；只剩位置数与分离的组合没有对应 NvsN（BV 分派 default 返回 FALSE）仍报不支持
        const int nPairs = alignPairCount(ws.layout());                  // 20261005 ZJH 每侧点数
        if (nPairs < 1) {                                                // 20261006 ZJH 没有对应的对位方式
            QStringList lstCodes;                                        // 20261005 ZJH 标识
            for (const QJsonValue& v : ws.extra.value(QStringLiteral("bvUnsupported")).toArray()) lstCodes << v.toString();   // 20261005 ZJH 已有的
            // 20261031 ZJH 记为不支持项，写明位置数与分离与否
            bvimport::flagUnsupported(ctx, row.strWhere + QStringLiteral("/PosNum"), QStringLiteral("PosNum"),
                                      QCoreApplication::translate("BvImport", "位置数 %1（%2）没有对应的对位方式（只有每侧 1..5 个点的 1v1…5v5）")
                                          .arg(ws.nPositionNum)
                                          .arg(ws.bTargetObjectSeparate ? QCoreApplication::translate("BvImport", "目标对象分离")
                                                                        : QCoreApplication::translate("BvImport", "不分离")),
                                      &lstCodes);
            bvimport::writeUnsupportedCodes(&ws.extra, lstCodes);        // 20261005 ZJH 写回
        }
        AlignStoreData data;                                             // 20261005 ZJH 运行数据
        // 20261031 ZJH 读这个工位的运行数据，顺带收集模板引用
        if (!bvimport::readStoreData(ctx, sys, row, &ws, &data, &res.vecTemplates, &strErr)) return fnFail(strErr);
        cfg.vecWorkstations.push_back(ws);                               // 20261005 ZJH 收下结构
        res.vecData.push_back(data);                                     // 20261005 ZJH 收下数据
        vecDrafts.push_back(draft);                                      // 20261005 ZJH 收下草稿
    }
    // 20261005 ZJH ④ 通道：缺省与 BV 一致——每个工位一条（BV 每工位各开一条连接）；平台表 ShareCommEnable 同组的合为一条
    // （BV 同组共用一条连接）；选项 bMergeSameEndpoint 开时同一 PLC 端点合为一条（Quartz 形态）。生成方案 comm 段、回填各工位的通道名
    QJsonArray arrChannels;                                              // 20261005 ZJH 通道数组
    QHash<QString, QString> mapKeyToName;                                // 20261005 ZJH 合并键 → 通道名
    QHash<QString, QStringList> mapNameToWs;                             // 20261005 ZJH 通道名 → 用它的工位（报告合并情况）
    QHash<QString, bool> mapNameIsShare;                                 // 20261005 ZJH 通道名 → 是不是 BV 共享通信组合出来的（报告口径不同）
    QHash<int, QSet<QString>> mapShareEndpoints;                         // 20261005 ZJH 共享组编号 → 组内出现过的端点签名（不一致要报）
    QStringList lstEndpointKeys;                                         // 20261005 ZJH 每个工位的物理端点（寄存器区重叠按它比，与通道合没合无关）
    for (int i = 0; i < cfg.vecWorkstations.size(); ++i) {              // 20261005 ZJH 逐个工位
        AlignWorkstationConfig& ws = cfg.vecWorkstations[i];             // 20261005 ZJH 工位
        const bvimport::ChannelDraft& d = vecDrafts.at(i);               // 20261005 ZJH 草稿
        const bvimport::PlatformRow& row = vecRows.at(i);                // 20261005 ZJH 平台表那一行（共享通信设置）
        lstEndpointKeys << (d.bValid ? d.signature() : QString());       // 20261005 ZJH 端点（没有通道 = 空，不参与重叠比较）
        if (d.bValid) {                                                  // 20261005 ZJH 有通道（协议能映射）
            QString strKey;                                              // 20261005 ZJH 合并键
            if (opt.bMergeSameEndpoint) {                                // 20261005 ZJH Quartz 形态：同端点一条
                strKey = QStringLiteral("endpoint|") + d.signature();    // 20261031 ZJH 合并键按端点签名
            } else if (row.bShareComm) {                                 // 20261005 ZJH BV 共享通信组：组内一条（同组端点不一致在下面报不支持）
                strKey = QStringLiteral("share|%1|").arg(row.nShareCommIndex) + d.signature();  // 20261031 ZJH 合并键按共享组号加端点签名
                mapShareEndpoints[row.nShareCommIndex].insert(d.signature());   // 20261005 ZJH 记下组内端点
            } else {                                                     // 20261005 ZJH 与 BV 一致：每个工位一条
                strKey = QStringLiteral("ws|") + ws.strName;             // 20261031 ZJH 合并键按工位名，每个工位单独一条
            }
            if (!mapKeyToName.contains(strKey)) {                        // 20261005 ZJH 新端点：建一条通道
                const QString strName = opt.strChannelPrefix + QString::number(mapKeyToName.size() + 1);   // 20261005 ZJH bv_plc1、bv_plc2…
                QJsonObject oChannel;                                    // 20261005 ZJH 通道（键名照 04 通信 CommConfig）
                oChannel.insert(QStringLiteral("name"), strName);                                    // 20261005 ZJH 名字
                oChannel.insert(QStringLiteral("kind"), QStringLiteral("master"));                   // 20261005 ZJH 视觉是主站
                oChannel.insert(QStringLiteral("transport"), d.transport);                           // 20261005 ZJH 传输
                oChannel.insert(QStringLiteral("protocol"), d.protocol);                             // 20261005 ZJH 帧
                oChannel.insert(QStringLiteral("addrPrefix"), d.strAddrPrefix);                      // 20261005 ZJH 区
                oChannel.insert(QStringLiteral("requestTimeoutMs"), kBvChannelRequestTimeoutMs);     // 20261005 ZJH 800 ms
                oChannel.insert(QStringLiteral("reconnectIntervalMs"), kBvChannelReconnectIntervalMs);   // 20261005 ZJH 1500 ms 固定重连（BV 心跳）
                oChannel.insert(QStringLiteral("keepLinkOnTimeout"), true);                          // 20261005 ZJH 读超时不断链（BV 口径，D-018）
                arrChannels.append(oChannel);                            // 20261005 ZJH 追加
                mapKeyToName.insert(strKey, strName);                    // 20261005 ZJH 登记
                mapNameIsShare.insert(strName, !opt.bMergeSameEndpoint && row.bShareComm);   // 20261005 ZJH 记合并口径
            }
            ws.comm.strChannel = mapKeyToName.value(strKey);             // 20261005 ZJH 回填通道名
            mapNameToWs[ws.comm.strChannel] << ws.strName;               // 20261005 ZJH 记用户
        }
        // 20261031 ZJH 报告记一条：这个工位导入了什么
        res.report.add(BvImportItemKind::Imported, ws.strName,
                       workstationSummary(ws, cfg.system, d.bValid ? (ws.comm.strChannel + QStringLiteral(": ") + d.strDescribe) : QString()));
    }
    for (auto it = mapNameToWs.cbegin(); it != mapNameToWs.cend(); ++it) {   // 20261005 ZJH 合并了多个工位的通道：说明口径
        if (it.value().size() <= 1) {                                    // 20261005 ZJH 只有一个工位用：没有合并
            continue;                                                    // 20261005 ZJH 下一条
        }
        if (mapNameIsShare.value(it.key())) {                            // 20261005 ZJH BV 共享通信组：与 BV 一致
            // 20261031 ZJH 报告记一条：同组共用连接，与 BV 一致
            res.report.add(BvImportItemKind::Imported, it.key(),
                           QCoreApplication::translate("BvImport", "工位 %1 在 BV 里是同一共享通信组（ShareCommEnable=1），共用一条连接：导入成一条通道（与 BV 一致）")
                                   .arg(it.value().join(QStringLiteral(", "))));
        } else {                                                         // 20261005 ZJH 导入选项开了同端点合并：与 BV 不同，PLC 看得到
            // 20261031 ZJH 报告记一条告警：合并后与 BV 收发方式不同
            res.report.add(BvImportItemKind::Warning, it.key(),
                           QCoreApplication::translate("BvImport", "工位 %1 共用这条通道：BV 每个工位各开一条连接、并行收发，Quartz 同一 PLC 端点合为一条通道、事务串行（导入选项开了同端点合并；关掉即与 BV 一致）")
                                   .arg(it.value().join(QStringLiteral(", "))));
        }
    }
    for (int i = 0; i < cfg.vecWorkstations.size(); ++i) {              // 20261005 ZJH 共享通信组里端点配置不一致：BV 组内用谁的连接取决于启动顺序，P1 不映射
        const bvimport::PlatformRow& row = vecRows.at(i);                // 20261005 ZJH 平台表那一行
        // 20261031 ZJH 选项合并、不在共享组、或组内端点一致时不用报
        if (opt.bMergeSameEndpoint || !row.bShareComm || mapShareEndpoints.value(row.nShareCommIndex).size() <= 1) {
            continue;                                                    // 20261005 ZJH 没有不一致
        }
        AlignWorkstationConfig& ws = cfg.vecWorkstations[i];             // 20261005 ZJH 工位
        QStringList lstCodes;                                            // 20261005 ZJH 这个工位已有的不支持标识
        // 20261031 ZJH 收集这个工位已有的不支持标识
        for (const QJsonValue& v : ws.extra.value(QStringLiteral("bvUnsupported")).toArray()) lstCodes << v.toString();
        // 20261031 ZJH 记为不支持项：共享组内端点不一致
        bvimport::flagUnsupported(ctx, row.strWhere + QStringLiteral("/ShareCommEnable"), QStringLiteral("ShareCommEnable"),
                                  QCoreApplication::translate("BvImport", "共享通信组 %1 里各工位的 PLC 端点配置不一致：BV 组内共用一条连接、用哪个工位的配置取决于启动顺序，P1 不映射")
                                          .arg(row.nShareCommIndex), &lstCodes);
        bvimport::writeUnsupportedCodes(&ws.extra, lstCodes);            // 20261005 ZJH 写回
    }
    QJsonObject oComm;                                                    // 20261005 ZJH 方案 comm 段
    oComm.insert(QStringLiteral("channels"), arrChannels);                // 20261005 ZJH 通道数组（没有能映射的协议时为空数组）
    res.comm = oComm;                                                     // 20261005 ZJH 输出
    // 20261005 ZJH ⑤ 寄存器区重叠只告警（QZ-14；样例 WS0 的 T=200 与 WS1 的 B=200 重合，07-Q-03）。按物理端点比：
    // 每个工位各开一条通道时通道名都不同，只比通道名会把同一台 PLC 上的重叠漏掉
    for (const QString& strWarn : cfg.overlapWarnings(lstEndpointKeys)) {   // 20261005 ZJH 逐条
        // 20261031 ZJH 每条重叠告警进报告，附上处置提示
        res.report.add(BvImportItemKind::Warning, QString(), strWarn + QCoreApplication::translate("BvImport", "（QZ-14：只告警，请对照 PLC 程序核对）"));
    }
    // 20261005 ZJH ⑥ 兜底：A 阶段的 P1 范围检查若还有没被上面点名的（正常不会），照样记为不支持
    for (const AlignWorkstationConfig& ws : cfg.vecWorkstations) {       // 20261005 ZJH 逐个工位
        if (ws.extra.contains(QStringLiteral("bvUnsupported"))) {         // 20261005 ZJH 已点名过
            continue;                                                     // 20261005 ZJH 下一个
        }
        for (const QString& strReason : ws.unsupportedReasons()) {        // 20261005 ZJH A 阶段的原因
            // 20261031 ZJH 记为不支持项，归在 P1 范围类
            res.report.add(BvImportItemKind::Unsupported, ws.strName, strReason, QStringLiteral("P1Scope"));
        }
    }
    // 20261005 ZJH ⑦ 自检：结构配置与每份运行数据都按 A 阶段的读入规则回读一遍（越界 / 组合不对 / 非有限数在这里兜住）
    {
        const QJsonObject oCfg = cfg.toJson();                            // 20261005 ZJH align 段
        AlignConfig cfgCheck;                                             // 20261005 ZJH 回读
        if (!AlignConfig::fromJson(oCfg, &cfgCheck, &strErr)) {           // 20261005 ZJH 不通过
            // 20261031 ZJH 返回失败，带上回读时的原因
            return fnFail(QCoreApplication::translate("BvImport", "导入结果自检失败（BV 配置值越界或组合不合法）：%1").arg(strErr));
        }
        for (int i = 0; i < cfg.vecWorkstations.size(); ++i) {           // 20261005 ZJH 逐工位运行数据
            // 20261031 ZJH 每份运行数据回读自检，失败即整体失败
            if (!validateStoreData(cfg.vecWorkstations.at(i), res.vecData.at(i), &strErr)) return fnFail(strErr);
        }
    }
    // 20261005 ZJH ⑧ 不支持项裁决：缺省拒绝导入（一次列全），选项放行时照导、只标记
    const QVector<BvImportItem> vecUnsupported = res.report.items(BvImportItemKind::Unsupported);   // 20261005 ZJH 全部不支持项
    if (!vecUnsupported.isEmpty() && !opt.bAllowUnsupported) {            // 20261031 ZJH 有不支持项且没选放行时拒绝
        QStringList lstLines;                                             // 20261005 ZJH 明细
        for (const BvImportItem& item : vecUnsupported) {                 // 20261005 ZJH 逐条
            lstLines << QStringLiteral("%1: %2").arg(item.strWhere, item.strMessage);  // 20261031 ZJH 一条：位置加说明
        }
        // 20261031 ZJH 返回失败，一次列全所有不支持项
        return fnFail(QCoreApplication::translate("BvImport", "有 %1 项暂不支持的功能，未导入（不静默忽略；确需预演迁移可选「仍然导入并标记」）：\n%2")
                          .arg(vecUnsupported.size()).arg(lstLines.join(QLatin1Char('\n'))));
    }
    res.config = cfg;   // 20261005 ZJH 结构配置
    *pOut = res;        // 20261005 ZJH 整体输出
    return true;        // 20261005 ZJH 成功
}

// 20261031 ZJH 预览各工位现有的对位数据目录：在不在、是不是链接、有多少文件
QVector<BvExistingStore> BvConfigImporter::existingStores(const BvImportResult& result, const QString& strRecipesDir) {
    QVector<BvExistingStore> vec;                                                          // 20261005 ZJH 结果（与工位一一对应）
    const QString strRecipes = QDir::cleanPath(strRecipesDir);                             // 20261005 ZJH 规范化
    for (const AlignWorkstationConfig& ws : result.config.vecWorkstations) {               // 20261005 ZJH 逐个工位
        BvExistingStore s;                                                                 // 20261005 ZJH 一个目录
        s.strWorkstation = ws.strName;                                                     // 20261005 ZJH 工位名
        s.strDir = AlignDataStore::dirFor(strRecipes, ws.strName);                         // 20261005 ZJH 正式目录
        s.bLink = alignIsLink(s.strDir);                                                   // 20261005 ZJH 链接 / 联接点
        s.bExists = s.bLink || QFileInfo(s.strDir).exists();                               // 20261005 ZJH 在不在（悬空链接也算在：commit 会拒绝它）
        if (s.bExists && !s.bLink) {                                                       // 20261005 ZJH 实目录：数一数里面有什么
            QJsonObject oProducts;                                                         // 20261005 ZJH 品种表内容
            bool bFile = false;                                                            // 20261005 ZJH 品种表在不在
            QString strIgnored;                                                            // 20261005 ZJH 读不了的原因（预览不报错，品种数记 −1）
            // 20261031 ZJH 品种表读得到才数品种数
            if (alignReadJsonFile(s.strDir + QStringLiteral("/products.json"), &oProducts, &bFile, &strIgnored) && bFile) {
                s.nProducts = static_cast<int>(oProducts.value(QStringLiteral("products")).toArray().size());   // 20261005 ZJH 品种数
            }
            const QStringList lstJson{QStringLiteral("*.json")};                           // 20261005 ZJH 数据文件
            s.nCalibFiles = static_cast<int>(QDir(s.strDir + QStringLiteral("/calib")).entryList(lstJson, QDir::Files).size());    // 20261005 ZJH 标定文件数
            s.nSearchFiles = static_cast<int>(QDir(s.strDir + QStringLiteral("/search")).entryList(lstJson, QDir::Files).size());  // 20261005 ZJH SearchData 文件数
            s.nNewestVersion = alignNewestVersionIn(s.strDir, nullptr);                    // 20261005 ZJH 最高格式版本
        }
        vec.push_back(s);                                                                  // 20261005 ZJH 收下
    }
    return vec;   // 20261005 ZJH 返回
}

// 20261031 ZJH 启动或导入前检查上次有没有中断的对换，有就整批回滚
bool BvConfigImporter::recoverInterruptedCommit(const QString& strRecipesDir, QStringList* pWarn, QString* pErr) {
    const CommitPaths paths = commitPathsOf(strRecipesDir);                                // 20261005 ZJH 落盘路径
    if (!QFileInfo::exists(paths.strJournal)) {                                            // 20261005 ZJH 没有日志：没有中断的导入
        return true;                                                                       // 20261005 ZJH 成功
    }
    QString strStamp;                                                                      // 20261005 ZJH 那一批的备份目录名
    QString strState;                                                                      // 20261005 ZJH 日志状态
    QVector<JournalEntry> vecEntries;                                                      // 20261005 ZJH 那一批的工位
    QString strErr;                                                                        // 20261005 ZJH 原因
    if (!readJournal(paths, &strStamp, &strState, &vecEntries, &strErr)) {                 // 20261005 ZJH 日志坏了：不猜，停下来让人看
        // 20261031 ZJH 返回失败，请人工核对
        return fail(pErr, QCoreApplication::translate("BvImport", "上次 BV 导入的对换日志读不了（%1），无法自动回滚：请人工核对 %2 下各工位目录与 %3")
                              .arg(strErr, paths.strAlign, paths.strBackupRoot));
    }
    QString strIgnored;                                                                    // 20261005 ZJH 清理失败的原因（不影响数据）
    if (strState == QString::fromLatin1(kAlignJournalStateCommitted)) {                    // 20261005 ZJH 上次已全部换好、只差删日志
        if (!QFile::remove(paths.strJournal)) {                                            // 20261005 ZJH 还是删不掉
            // 20261031 ZJH 返回失败，请手工删日志
            return fail(pErr, QCoreApplication::translate("BvImport", "上次 BV 导入已完成，但对换日志 %1 删不掉，请手工删除").arg(paths.strJournal));
        }
        alignRemoveTree(paths.strStageRoot, &strIgnored);                                  // 20261005 ZJH 清旁路
        return true;                                                                       // 20261005 ZJH 数据本来就完整
    }
    const QString strBackupDir = paths.strBackupRoot + QLatin1Char('/') + strStamp;        // 20261005 ZJH 那一批的备份目录
    if (!rollbackAll(paths, strBackupDir, vecEntries, &strErr)) {                          // 20261005 ZJH 整批回滚
        // 20261031 ZJH 返回失败，日志保留供下次再回滚
        return fail(pErr, QCoreApplication::translate("BvImport", "上次 BV 导入在对换途中中断，回滚没有完成：%1（对换日志 %2 已保留）").arg(strErr, paths.strJournal));
    }
    if (!QFile::remove(paths.strJournal)) {                                                // 20261005 ZJH 回滚完了删日志
        // 20261031 ZJH 返回失败，请手工删日志
        return fail(pErr, QCoreApplication::translate("BvImport", "上次 BV 导入已回滚，但对换日志 %1 删不掉，请手工删除").arg(paths.strJournal));
    }
    alignRemoveTree(paths.strStageRoot, &strIgnored);                                      // 20261005 ZJH 清旁路（删不掉无害）
    QDir().rmdir(strBackupDir);                                                            // 20261005 ZJH 备份目录已空：删掉（不空 rmdir 自然失败，留着）
    QStringList lstNames;                                                                  // 20261005 ZJH 回滚的工位
    for (const JournalEntry& e : vecEntries) lstNames << e.strName;                        // 20261005 ZJH 收集名字
    if (pWarn != nullptr) {                                                                // 20261005 ZJH 告诉调用方发生过什么
        // 20261031 ZJH 告诉调用方回滚了哪些工位
        *pWarn << QCoreApplication::translate("BvImport", "上次 BV 导入在对换途中中断，已整批回滚为导入前的数据（%1）").arg(lstNames.join(QStringLiteral(", ")));
    }
    return true;   // 20261005 ZJH 恢复完成
}

// 20261031 ZJH 把导入结果落盘：先写旁路，再逐个对换，失败整批回滚
bool BvConfigImporter::commit(const BvImportResult& result, const QString& strRecipesDir, QString* pErr, BvCommitOutcome* pOutcome) {
    const QVector<AlignWorkstationConfig>& vecWs = result.config.vecWorkstations;   // 20261005 ZJH 工位
    if (vecWs.size() != result.vecData.size()) {                                     // 20261005 ZJH 结果不完整（调用方拼错了）
        // 20261031 ZJH 返回失败，工位数与运行数据份数不符
        return fail(pErr, QCoreApplication::translate("BvImport", "导入结果不完整：工位 %1 个、运行数据 %2 套").arg(vecWs.size()).arg(result.vecData.size()));
    }
    const QString strRecipes = QDir::cleanPath(strRecipesDir);                       // 20261005 ZJH 规范化
    const CommitPaths paths = commitPathsOf(strRecipes);                             // 20261005 ZJH 落盘路径（全在 align/ 里，同一个卷）
    BvCommitOutcome outcome;                                                         // 20261005 ZJH 落盘结果
    QString strErr;                                                                  // 20261005 ZJH 各步的原因
    QString strIgnored;                                                              // 20261005 ZJH 清理失败的原因（不影响结果）
    // 20261005 ZJH ⓪ 上次中断的导入先整批回滚（否则这次的备份会把半新半旧的数据当成「旧数据」）
    if (!recoverInterruptedCommit(strRecipes, &outcome.lstWarnings, &strErr)) {
        // 20261031 ZJH 返回失败，上次的中断回滚不了
        return fail(pErr, QCoreApplication::translate("BvImport", "导入未落盘：%1").arg(strErr));
    }
    // 20261005 ZJH ① 任一工位目录是链接、或盘上任一文件是更新版本程序存的：一个都不动
    for (const AlignWorkstationConfig& ws : vecWs) {                                 // 20261005 ZJH 逐个
        const QString strTarget = AlignDataStore::dirFor(strRecipes, ws.strName);    // 20261005 ZJH 正式目录
        if (alignIsLink(strTarget)) {                                                // 20261005 ZJH 链接 / 联接点：改名会把数据搬回本机、删除会删到链接目标
            // 20261031 ZJH 返回失败，链接目录不整套替换
            return fail(pErr, QCoreApplication::translate("BvImport", "导入未落盘：对位数据目录 %1 是符号链接或联接点，整套替换会破坏链接指向的目录；请改成实目录后再导入")
                                  .arg(strTarget));
        }
        QString strNewestFile;                                                       // 20261005 ZJH 版本最高的文件
        const int nVersion = alignNewestVersionIn(strTarget, &strNewestFile);        // 20261005 ZJH 整套里任一文件的最高版本（不只 products.json）
        if (nVersion > kAlignDataFormatVersion) {                                    // 20261005 ZJH 更新版本
            // 20261031 ZJH 返回失败，不覆盖更新版本存的数据
            return fail(pErr, QCoreApplication::translate("BvImport", "导入未落盘：对位数据文件 %1 是更新版本（格式 %2）的程序存的，本程序（格式 %3）不覆盖它；现有对位数据未改动")
                                  .arg(strNewestFile).arg(nVersion).arg(kAlignDataFormatVersion));
        }
    }
    // 20261005 ZJH ② 全部工位写进旁路（writeAll 自带逐文件校验与原子写）；任何一个失败：删旁路，正式目录一个字节都没动
    if (!QDir().mkpath(paths.strAlign)) {                                            // 20261005 ZJH 确保 align/ 在
        // 20261031 ZJH 返回失败，建不了 align 目录
        return fail(pErr, QCoreApplication::translate("BvImport", "导入未落盘：对位数据目录建不了：%1").arg(paths.strAlign));
    }
    if (!alignRemoveTree(paths.strStageRoot, &strErr)) {                             // 20261005 ZJH 清上次残留的旁路（不跟随链接）
        // 20261031 ZJH 返回失败，旁路残留清不掉
        return fail(pErr, QCoreApplication::translate("BvImport", "导入未落盘：清不掉上次残留的导入临时目录（%1）；现有对位数据未改动").arg(strErr));
    }
    for (int i = 0; i < vecWs.size(); ++i) {                                         // 20261005 ZJH 逐个工位
        const AlignWorkstationConfig& ws = vecWs.at(i);                              // 20261005 ZJH 工位
        // 20261031 ZJH 写这个工位的整套运行数据进旁路
        if (!AlignDataStore::writeAll(paths.strStageRoot + QLatin1Char('/') + ws.strName, ws.storeShape(), result.vecData.at(i), &strErr)) {
            alignRemoveTree(paths.strStageRoot, &strIgnored);                        // 20261005 ZJH 清掉写了一半的
            // 20261031 ZJH 返回失败，写明是哪个工位
            return fail(pErr, QCoreApplication::translate("BvImport", "导入未落盘：工位 %1 写临时目录失败（%2）；现有对位数据未改动").arg(ws.strName, strErr));
        }
    }
    // 20261005 ZJH ③ 对换日志：这一批换哪些工位、各自原来有没有数据；备份目录名用时间戳（同一秒内多次导入加序号）
    const QString strStampBase = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));   // 20261005 ZJH 时间戳
    QString strStamp = strStampBase;                                                 // 20261005 ZJH 这一批的备份目录名
    for (int n = 1; QFileInfo::exists(paths.strBackupRoot + QLatin1Char('/') + strStamp); ++n) {   // 20261005 ZJH 撞名加序号
        strStamp = strStampBase + QStringLiteral("-%1").arg(n);                      // 20261031 ZJH 改用时间戳加序号
    }
    const QString strBackupDir = paths.strBackupRoot + QLatin1Char('/') + strStamp;  // 20261005 ZJH 这一批的备份目录
    QVector<JournalEntry> vecEntries;                                                // 20261005 ZJH 日志项
    bool bAnyOld = false;                                                            // 20261005 ZJH 有没有要替换的现有数据
    for (const AlignWorkstationConfig& ws : vecWs) {                                 // 20261005 ZJH 逐个工位
        JournalEntry e;                                                              // 20261005 ZJH 一项
        e.strName = ws.strName;                                                      // 20261005 ZJH 工位名
        e.bHadOld = QFileInfo(AlignDataStore::dirFor(strRecipes, ws.strName)).exists();   // 20261005 ZJH 原来有没有
        bAnyOld = bAnyOld || e.bHadOld;                                              // 20261005 ZJH 汇总
        vecEntries.push_back(e);                                                     // 20261005 ZJH 收下
    }
    if (bAnyOld && !QDir().mkpath(strBackupDir)) {                                   // 20261005 ZJH 备份目录建不了
        alignRemoveTree(paths.strStageRoot, &strIgnored);                            // 20261005 ZJH 清旁路
        // 20261031 ZJH 返回失败，建不了备份目录
        return fail(pErr, QCoreApplication::translate("BvImport", "导入未落盘：备份目录建不了：%1；现有对位数据未改动").arg(strBackupDir));
    }
    if (!writeJournal(paths, strStamp, kAlignJournalStateSwapping, vecEntries, &strErr)) {   // 20261005 ZJH 日志写不了：不开始对换
        alignRemoveTree(paths.strStageRoot, &strIgnored);                            // 20261005 ZJH 清旁路
        QDir().rmdir(strBackupDir);                                                  // 20261005 ZJH 空备份目录删掉
        // 20261031 ZJH 返回失败，日志写不了不开始对换
        return fail(pErr, QCoreApplication::translate("BvImport", "导入未落盘：对换日志写不了（%1）；现有对位数据未改动").arg(strErr));
    }
    // 20261005 ZJH ④ 逐个对换：正式 → 备份，旁路 → 正式；任何一步失败整批回滚（按盘上状态逐个退，回滚本身每步查返回值）
    const auto fnAbortSwap = [&](const QString& strReason) {
        QString strRollbackErr;                                                      // 20261005 ZJH 回滚失败的原因
        if (!rollbackAll(paths, strBackupDir, vecEntries, &strRollbackErr)) {        // 20261005 ZJH 回滚不完整：日志留着，下次再回滚
            // 20261031 ZJH 返回失败，回滚没完成，日志保留
            return fail(pErr, strReason + QCoreApplication::translate("BvImport", "；回滚没有完成：%1。对换日志 %2 已保留，下次导入或启动恢复时会再回滚")
                                              .arg(strRollbackErr, paths.strJournal));
        }
        QFile::remove(paths.strJournal);                                             // 20261005 ZJH 回滚完了删日志（删不掉也无害：再回滚一次是空操作）
        alignRemoveTree(paths.strStageRoot, &strIgnored);                            // 20261005 ZJH 清旁路
        QDir().rmdir(strBackupDir);                                                  // 20261005 ZJH 备份目录已空：删掉
        // 20261031 ZJH 返回失败，已整批回滚
        return fail(pErr, strReason + QCoreApplication::translate("BvImport", "；已整批回滚，现有对位数据未改动"));
    };
    for (const JournalEntry& e : vecEntries) {                                       // 20261005 ZJH 逐个工位
        const QString strTarget = AlignDataStore::dirFor(strRecipes, e.strName);     // 20261005 ZJH 正式目录
        const QString strStaged = paths.strStageRoot + QLatin1Char('/') + e.strName;  // 20261005 ZJH 旁路里的新整套
        if (e.bHadOld && !QDir().rename(strTarget, strBackupDir + QLatin1Char('/') + e.strName)) {   // 20261005 ZJH 旧整套挪不进备份（被占用）
            // 20261031 ZJH 中止对换并整批回滚
            return fnAbortSwap(QCoreApplication::translate("BvImport", "导入未落盘：对位数据目录 %1 改名失败（是否被别的程序占用？）").arg(strTarget));
        }
        if (!QDir().rename(strStaged, strTarget)) {                                  // 20261005 ZJH 新整套就位失败
            // 20261031 ZJH 中止对换并整批回滚
            return fnAbortSwap(QCoreApplication::translate("BvImport", "导入未落盘：新的对位数据目录 %1 就位失败").arg(strTarget));
        }
        (e.bHadOld ? outcome.lstReplaced : outcome.lstCreated) << e.strName;         // 20261005 ZJH 记一笔
    }
    // 20261005 ZJH ⑤ 收尾：先删日志（这一步之后数据就是这次导入的），再清旁路、修剪旧备份；被替换的旧整套留在备份里
    if (!QFile::remove(paths.strJournal)) {                                          // 20261005 ZJH 日志删不掉：改成「已完成」，免得下次把这次的结果回滚
        // 20261031 ZJH 删不掉就把日志改成已完成
        if (!writeJournal(paths, strStamp, kAlignJournalStateCommitted, vecEntries, &strErr)) {
            // 20261031 ZJH 改也改不了：返回失败，要人工删日志
            return fail(pErr, QCoreApplication::translate("BvImport", "导入已落盘，但对换日志 %1 删不掉也改不了：请手工删除它，否则下次导入或启动恢复会把这次的结果回滚")
                                  .arg(paths.strJournal));
        }
        // 20261031 ZJH 记一条告警：日志留到下次清理
        outcome.lstWarnings << QCoreApplication::translate("BvImport", "对换日志 %1 删不掉，已标成「已完成」，下次导入时清理").arg(paths.strJournal);
    }
    if (!alignRemoveTree(paths.strStageRoot, &strErr)) {                             // 20261005 ZJH 清旁路（删不掉无害：下次导入开头再清）
        outcome.lstWarnings << strErr;  // 20261031 ZJH 记一条告警，不影响结果
    }
    if (bAnyOld) {                                                                   // 20261005 ZJH 有旧整套被替换
        outcome.strBackupDir = strBackupDir;                                         // 20261005 ZJH 告诉调用方备份在哪
    }
    QStringList lstBackups = QDir(paths.strBackupRoot).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);   // 20261005 ZJH 现有备份（时间戳名，按名排序 = 按时间）
    while (lstBackups.size() > kBvImportBackupKeep) {                                // 20261005 ZJH 只留最近几份
        const QString strOldest = paths.strBackupRoot + QLatin1Char('/') + lstBackups.takeFirst();   // 20261005 ZJH 最旧的一份
        if (!alignRemoveTree(strOldest, &strErr)) {                                  // 20261005 ZJH 删不掉：记告警，不影响这次导入
            outcome.lstWarnings << strErr;  // 20261031 ZJH 记下原因
        }
    }
    if (pOutcome != nullptr) {                                                       // 20261005 ZJH 调用方要结果
        *pOutcome = outcome;                                                         // 20261005 ZJH 输出
    }
    return true;   // 20261005 ZJH 成功：各工位目录都是导入的那一套
}

}  // namespace quartz::align
