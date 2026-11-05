// 20261012 ZJH Q8 机台示意的组合根接线（见 AsmMachineWiring.h）
#include "AsmMachineWiring.h"
#include "AsmCalibStore.h"   // 没装配上读盘：标定库
#include "AsmCalibCore.h"    // 20261026 ZJH P2-f2b 评审重要 4 asmCalibFingerprints：读盘的标定也按此刻的平台 / 方式核
#include "AsmDxf.h"          // 工件外形：读入（导入前核）、缓存读（示意）、导入后预热缓存
#include "AsmRuntime.h"      // 装配上了：运行时手里的标定与引擎变量
#include "AsmVars.h"         // 没装配上读盘：引擎变量、asmSafeDirName
#include "Audit.h"           // 审计（照旧中文）
#include "Solution.h"        // 方案：工位定义
#include "RecipeDoc.h"       // 20261102 ZJH 第 2 刀 P2 vision::assetPrefixOf：引擎变量按当前配方的资产前缀找

#include <QCoreApplication>     // QCoreApplication::translate
#include <QCryptographicHash>   // 20261012 ZJH Q8 评审 A-I2：工件外形文件按内容命名
#include <QDateTime>            // 读盘缓存：修改时刻
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QSaveFile>            // 拷进数据目录：原子换上

namespace quartz::app {

namespace {

// 20261012 ZJH 报错：写进 pErr
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261012 ZJH 写出原因
    return false;               // 20261012 ZJH 统一返回失败
}

// 20261012 ZJH 只出一条说明的示意
assembly::AsmMachineScene noteOnly(const QString& strNote) {
    assembly::AsmMachineScene s;   // 20261012 ZJH 空示意
    s.lstNotes << strNote;         // 20261031 ZJH 唯一一条说明，示意只显示这句话
    return s;                      // 20261031 ZJH 交回只有说明的示意
}

// 20261012 ZJH Q8 评审 A-I2：工件外形在工位数据目录里的文件名 = workpiece-<内容 SHA-1 前 12 位>.dxf。
// 数据目录按工位名全局共用（换型的几份方案里可能都有「装配1」），按内容命名才不互相覆盖；同内容重导自然同名、不重拷
QString dxfFileNameOf(const QByteArray& baContent) {
    const QString strHash = QString::fromLatin1(QCryptographicHash::hash(baContent, QCryptographicHash::Sha1).toHex().left(12));   // 20261012 ZJH 内容指纹
    return QStringLiteral("workpiece-%1.dxf").arg(strHash);   // 20261012 ZJH 交回
}

// 20261012 ZJH 一个文件此刻的「大小 + 修改时刻」（不存在 = −1 / 0）
struct FileStamp {
    qint64 nSize = -1;    // 20261012 ZJH 大小（−1 = 不存在）
    qint64 nMtime = 0;    // 20261012 ZJH 修改时刻（毫秒）
    bool operator==(const FileStamp&) const = default;  // 20261031 ZJH 两个戳逐字段相等才算文件没变
};
// 20261031 ZJH 取一个文件此刻的大小与修改时刻
FileStamp stampOf(const QString& strPath) {
    const QFileInfo fi(strPath);   // 20261012 ZJH 每次现取
    if (!fi.isFile()) return FileStamp();  // 20261031 ZJH 不是文件（不存在）给缺省戳，大小为 −1
    return FileStamp{fi.size(), fi.lastModified().toMSecsSinceEpoch()};   // 20261012 ZJH 交回
}

// 20261012 ZJH 位置表的签名（迁旧标定按它换键：表变了缓存作废）
QString positionsSig(const assembly::AssemblyDef& def) {
    QStringList lst;   // 20261012 ZJH 每个位置一行
    // 20261031 ZJH 逐个位置拼「名字、相机、角色」一行
    for (const assembly::AsmPosition& p : def.vecPositions) {
        lst << p.strName + QLatin1Char('|') + p.strCamera + QLatin1Char('|') + QString::number(static_cast<int>(p.eRole));  // 20261031 ZJH 竖线分隔三项，任一项变了签名就变
    }
    return lst.join(QLatin1Char('\n'));   // 20261012 ZJH 交回
}

// 20261012 ZJH 没装配上时读盘的那两份（按工位数据目录缓存）：文件没变不重读——示意每秒取一次，坏文件也不会每秒另存一次 .bad
struct DiskInputs {
    FileStamp stampCalib;                             // 20261012 ZJH 读时 calib.json 的戳
    QString strVarsFile;                              // 20261012 ZJH 读的是哪个品种的文件
    FileStamp stampVars;                              // 20261012 ZJH 读时它的戳
    QString strPositionsSig;                          // 20261012 ZJH 读时位置表的签名（迁旧标定用）
    std::shared_ptr<assembly::AsmCalibStore> pCalib;  // 20261012 ZJH 标定库（读好的）
    assembly::AsmVarsData vars;                       // 20261012 ZJH 引擎变量（读好的）
};
QMutex s_mutexDisk;                          // 20261012 ZJH 保护下面这张表（钩子只在界面线程调，锁是保险）
QHash<QString, DiskInputs> s_mapDisk;        // 20261012 ZJH 工位数据目录 → 读好的两份

// 20261012 ZJH 取没装配上那条路的标定与引擎变量：戳与位置表没变给缓存的，变了重读（load 遇到坏文件照旧另存 .bad，但只在文件变了之后一次）
// 20261102 ZJH 第 2 刀 P2（U1）：引擎变量文件由调用方按配方给（strVarsFile）；标定照旧在工位数据目录
DiskInputs diskInputs(const QString& strDir, const QString& strVarsFile, const assembly::AssemblyDef& def) {
    const QString strCalibFile = strDir + QStringLiteral("/calib.json");                         // 20261012 ZJH 标定文件
    const FileStamp stampCalib = stampOf(strCalibFile);   // 20261012 ZJH 此刻的戳
    const FileStamp stampVars = stampOf(strVarsFile);     // 20261031 ZJH 引擎变量文件此刻的戳
    const QString strSig = positionsSig(def);             // 20261012 ZJH 此刻的位置表
    QMutexLocker lock(&s_mutexDisk);                      // 20261031 ZJH 守住读盘缓存表
    auto it = s_mapDisk.find(strDir);                     // 20261031 ZJH 按工位数据目录找缓存
    // 20261031 ZJH 缓存有标定，且两份文件的戳与位置表签名都没变
    if (it != s_mapDisk.end() && it->pCalib && it->stampCalib == stampCalib && it->strVarsFile == strVarsFile && it->stampVars == stampVars
        && it->strPositionsSig == strSig) {
        it->pCalib->setFingerprints(assembly::asmCalibFingerprints(def));   // 20261026 ZJH 评审重要 4：平台改了（位置表没变）也按此刻的核
        return *it;   // 20261012 ZJH 都没变：给缓存的
    }
    DiskInputs d;   // 20261012 ZJH 重读
    d.stampCalib = stampCalib;  // 20261031 ZJH 记下这次读时的标定戳
    d.strVarsFile = strVarsFile;  // 20261031 ZJH 记下读的是哪个品种的变量文件
    d.stampVars = stampVars;      // 20261031 ZJH 记下变量文件的戳
    d.strPositionsSig = strSig;   // 20261031 ZJH 记下位置表签名
    d.pCalib = std::make_shared<assembly::AsmCalibStore>(strCalibFile);  // 20261031 ZJH 按标定文件路径建标定库
    d.pCalib->load(nullptr);   // 20261012 ZJH 不存在 = 空（同向导的取标定）
    // 20261012 ZJH Q8 评审 A-M6：Q1 的 v1 旧条目按位置表在内存里迁一次（不落盘；装配上那条路由运行时迁并落盘）——两条路画得一样
    QStringList lstMigrate;   // 20261012 ZJH 迁移告警（示意不显示，装配时运行时会报）
    d.pCalib->migrateLegacy(def, &lstMigrate);                        // 20261031 ZJH v1 旧条目按位置表在内存里迁移，不落盘
    d.pCalib->setFingerprints(assembly::asmCalibFingerprints(def));   // 20261026 ZJH P2-f2b 评审重要 4：与运行时同一口径（平台 / 方式改过的当没标）
    assembly::AsmVarsStore store(strVarsFile, QString());   // 20261102 ZJH 当前配方那份引擎变量（只读：不核 owner）
    store.load(nullptr);                                     // 20261012 ZJH 不存在 = 空（还没迁过的老数据：装配上之后运行时迁）
    d.vars = store.snapshot();                // 20261031 ZJH 取引擎变量的快照
    s_mapDisk.insert(strDir, d);              // 20261031 ZJH 记进缓存，下次文件没变就直接用
    return d;   // 20261012 ZJH 交回
}

// 20261012 ZJH 机台设置的一句话（审计用，照旧中文）。20261012 ZJH Q8 评审 A-M7：用户起的文件名与数字一次替换（文件名里带 %1 也不串）
QString machineSummary(const assembly::AsmMachineDef& m) {
    QString strDxf;   // 20261012 ZJH 工件外形那半句
    if (m.strDxfFile.isEmpty()) {          // 20261031 ZJH 没导入工件外形
        strDxf = QStringLiteral("外形：无");   // i18n: skip（审计照旧中文）
    } else {          // 20261031 ZJH 导入了：拼文件名、摆放与转角
        const QString strName = m.strDxfSource.isEmpty() ? m.strDxfFile : m.strDxfSource;   // 20261012 ZJH 显示原文件名
        const QString strPlace = m.bDxfFollow ? QStringLiteral("跟随目标质心")   // i18n: skip（审计照旧中文）
                                              : QStringLiteral("放在 (%1, %2)").arg(QString::number(m.dDxfX), QString::number(m.dDxfY));   // i18n: skip（审计照旧中文）
        strDxf = QStringLiteral("外形：%1（%2，转 %3°）").arg(strName, strPlace, QString::number(m.dDxfDeg));   // i18n: skip（审计照旧中文）
    }
    const QString strRobot = m.bRobot ? QStringLiteral("机械手范围：基座 (%1, %2)，半径 %3–%4 mm")   // i18n: skip（审计照旧中文）
                                            .arg(QString::number(m.dRobotX), QString::number(m.dRobotY), QString::number(m.dRobotRMin), QString::number(m.dRobotRMax))
                                      : QStringLiteral("机械手范围：关");   // i18n: skip（审计照旧中文）
    return strDxf + QStringLiteral("；") + strRobot;   // i18n: skip（审计照旧中文）
}

// 20261012 ZJH 核工位：在方案里、是装配工位、定义读得出（写出定义）；后两条由 assemblyDefOf 判
bool stationDef(const vision::Solution& sol, const QString& strStation, assembly::AssemblyDef* pDef, QString* pErr) {
    const vision::StationDef* pSt = sol.station(strStation);   // 20261012 ZJH 工位
    if (!pSt) return fail(pErr, QCoreApplication::translate("AsmMachineWiring", "工位「%1」不在方案里").arg(strStation));  // 20261031 ZJH 工位不在方案里，点名拒
    return assembly::assemblyDefOf(*pSt, pDef, pErr);   // 20261012 ZJH 读定义（不是装配工位它会点名拒）
}

}   // namespace

// 20261031 ZJH 工位数据目录：配方根下 assembly 目录里按工位名的安全目录
QString assemblyDataDir(const QString& strRecipesRoot, const QString& strStation) {
    return strRecipesRoot + QStringLiteral("/assembly/") + assembly::asmSafeDirName(strStation);   // 20261012 ZJH 同装配器 dataDirOf
}

// 20261031 ZJH 现算一个装配工位的机台示意，装配上了取运行时的数据，没装配上读盘
assembly::AsmMachineScene assemblyMachineScene(const vision::Solution& sol, const QString& strStation, const QString& strRecipesRoot,
                                                const std::shared_ptr<assembly::AsmRuntime>& pRt) {
    assembly::AssemblyDef def;   // 20261012 ZJH 方案里的定义（界面线程上的真源）
    QString strErr;              // 20261012 ZJH 读不出的原因
    if (!stationDef(sol, strStation, &def, &strErr)) return noteOnly(strErr);  // 20261031 ZJH 工位不合格：示意只出一条说明
    const QString strDir = assemblyDataDir(strRecipesRoot, strStation);   // 20261012 ZJH 工位数据目录
    assembly::AsmMachineInput in;   // 20261012 ZJH 示意的输入
    in.pDef = &def;                  // 20261031 ZJH 定义交给示意
    DiskInputs disk;                 // 20261012 ZJH 没装配上时读盘的两份（按文件戳缓存）
    assembly::AsmVarsData vars;      // 20261012 ZJH 引擎变量快照
    if (pRt) {                       // 20261031 ZJH 装配上了：标定与变量取运行时手里的
        in.pCalib = &pRt->calib();          // 20261012 ZJH 装配上了：运行时手里那份（带锁）
        vars = pRt->vars().snapshot();      // 20261012 ZJH 快照（带锁）
    } else {  // 20261031 ZJH 没装配上：读盘，按文件戳缓存
        // 20261102 ZJH 第 2 刀 P2：引擎变量按当前配方的资产前缀找（同装配器）
        disk = diskInputs(strDir, assembly::asmRecipeVarsFile(strRecipesRoot, vision::assetPrefixOf(sol), strStation), def);   // 20261012 ZJH 文件与位置表没变不重读
        in.pCalib = disk.pCalib.get();      // 20261031 ZJH 标定库来自读盘缓存
        vars = disk.vars;                   // 20261031 ZJH 引擎变量来自读盘缓存
    }
    in.pVars = &vars;              // 20261031 ZJH 引擎变量快照交给示意
    // 20261012 ZJH 工件外形：设置合法才去读（文件名带路径的不碰），读不出交原因给示意说
    assembly::AsmDxfShape shape;   // 20261012 ZJH 轮廓
    if (!def.machine.strDxfFile.isEmpty() && def.machine.validate(nullptr)) {  // 20261031 ZJH 设置了外形文件且机台设置合法才去读
        QString strDxfErr;   // 20261012 ZJH 读不出的原因
        if (assembly::asmDxfCached(strDir + QLatin1Char('/') + def.machine.strDxfFile, &shape, &strDxfErr)) in.pDxf = &shape;  // 20261031 ZJH 读出来就交给示意画
        else in.strDxfErr = strDxfErr;      // 20261031 ZJH 读不出：把原因交给示意去说
    }
    return assembly::asmMachineScene(in);   // 20261012 ZJH 现算
}

// 20261031 ZJH 改机台设置：写进方案并在有变化时记审计，失败方案不动
bool setAssemblyMachineSettings(vision::Solution* pSol, const QString& strStation, const assembly::AsmMachineDef& machine, QString* pErr) {
    if (!pSol) return fail(pErr, QCoreApplication::translate("AsmMachineWiring", "没有方案"));  // 20261031 ZJH 没有方案，无从改
    assembly::AssemblyDef def;   // 20261012 ZJH 改之前的定义（审计的「改前」）
    if (!stationDef(*pSol, strStation, &def, pErr)) return false;                       // 20261031 ZJH 工位不合格，原因已写
    if (!assembly::setAssemblyMachine(pSol, strStation, machine, pErr)) return false;   // 20261012 ZJH 校验不过 / 写不进：方案不动
    if (!(def.machine == machine)) {  // 20261031 ZJH 设置真变了才记审计
        foundation::Audit::record(QStringLiteral("机台设置/%1").arg(strStation), machineSummary(def.machine), machineSummary(machine));   // i18n: skip（审计照旧中文）
    }
    return true;   // 20261012 ZJH 成功
}

// 20261031 ZJH 导入 DXF 工件外形：先核再按内容命名拷进数据目录，最后写方案并记审计
bool importAssemblyDxf(vision::Solution* pSol, const QString& strStation, const QString& strRecipesRoot, const QString& strSrcPath, QString* pErr) {
    if (!pSol) return fail(pErr, QCoreApplication::translate("AsmMachineWiring", "没有方案"));  // 20261031 ZJH 没有方案，无从导入
    assembly::AssemblyDef def;   // 20261012 ZJH 现行定义
    if (!stationDef(*pSol, strStation, &def, pErr)) return false;  // 20261031 ZJH 工位不合格，原因已写
    const QFileInfo fi(strSrcPath);   // 20261012 ZJH 源文件
    if (!fi.isFile()) {               // 20261031 ZJH 源文件不存在
        return fail(pErr, QCoreApplication::translate("AsmMachineWiring", "要导入的文件「%1」不存在").arg(QDir::toNativeSeparators(strSrcPath)));  // 20261031 ZJH 点名源文件，报不存在
    }
    // 20261012 ZJH Q8 评审 A-M4：先核现有设置（坏了先改好再导入：不白读 HALCON）——文件名换成合法的占位，只核其余字段
    {
        assembly::AsmMachineDef mCheck = def.machine;   // 20261012 ZJH 现有设置
        mCheck.strDxfFile = QStringLiteral("workpiece.dxf");  // 20261031 ZJH 文件名换成合法占位，只核其余字段
        if (!mCheck.validate(pErr)) return false;             // 20261031 ZJH 现有设置不合法，先改好再导入
    }
    assembly::AsmDxfShape shape;   // 20261012 ZJH 读得出才拷（大小上限、格式都在 asmReadDxf 里核）
    if (!assembly::asmReadDxf(strSrcPath, &shape, pErr)) return false;  // 20261031 ZJH 读不出或超大小上限，原因已写
    QFile src(strSrcPath);         // 20261012 ZJH 源文件内容（已核过 ≤ 20 MB）
    if (!src.open(QIODevice::ReadOnly)) {  // 20261031 ZJH 打不开源文件
        return fail(pErr, QCoreApplication::translate("AsmMachineWiring", "打不开「%1」：%2").arg(fi.fileName(), src.errorString()));  // 20261031 ZJH 点名文件，交出打不开的原因
    }
    const QByteArray baContent = src.readAll();  // 20261031 ZJH 整个读进内存，算指纹并拷贝
    src.close();  // 20261031 ZJH 读完立即关掉源文件
    assembly::AsmMachineDef m = def.machine;   // 20261012 ZJH 新设置：只换文件，摆放保持原样
    m.strDxfFile = dxfFileNameOf(baContent);    // 20261012 ZJH 按内容命名（A-I2）
    m.strDxfSource = fi.fileName();             // 20261031 ZJH 记下原文件名，供显示与审计
    const QString strDir = assemblyDataDir(strRecipesRoot, strStation);   // 20261012 ZJH 工位数据目录
    if (!QDir().mkpath(strDir)) {               // 20261031 ZJH 数据目录建不出来
        return fail(pErr, QCoreApplication::translate("AsmMachineWiring", "建不了工位数据目录「%1」").arg(QDir::toNativeSeparators(strDir)));  // 20261031 ZJH 点名目录，报建不了
    }
    const QString strDst = strDir + QLatin1Char('/') + m.strDxfFile;   // 20261012 ZJH 目标
    // 20261012 ZJH 同名 = 同内容：已经在了就不拷（从数据目录里再导一次自己也走这条）
    if (!QFileInfo::exists(strDst)) {
        QSaveFile dst(strDst);   // 20261012 ZJH 先写临时文件，提交时一次换上
        // 20261031 ZJH 打开临时文件、整份写入、提交换上，任一步失败都放弃
        if (!dst.open(QIODevice::WriteOnly) || dst.write(baContent) != baContent.size() || !dst.commit()) {
            return fail(pErr, QCoreApplication::translate("AsmMachineWiring", "拷不进工位数据目录（%1）").arg(dst.errorString()));  // 20261031 ZJH 交出拷贝失败的原因
        }
    }
    assembly::asmDxfCachePrime(strDst, shape);   // 20261012 ZJH Q8 评审 A-M4：刚读过，示意那边不再读第二遍
    if (!assembly::setAssemblyMachine(pSol, strStation, m, pErr)) return false;   // 20261012 ZJH 前面都核过，这里只剩写方案
    foundation::Audit::record(QStringLiteral("机台设置/%1").arg(strStation), machineSummary(def.machine),   // i18n: skip（审计照旧中文）
                              QStringLiteral("导入 %1（%2 条轮廓、%3 点）")   // i18n: skip（审计照旧中文）
                                  .arg(fi.fileName(), QString::number(shape.vecPolylines.size()), QString::number(shape.nPoints)));
    return true;   // 20261012 ZJH 成功
}

}   // namespace quartz::app
