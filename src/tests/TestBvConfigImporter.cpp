// 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：BV 配置导入器 BvConfigImporter 的规格用例。
//
// 夹具：tests_data/bv_import/ok/ 是我们自己手写的最小 VSConfig 目录（1 个工位、2 个品种、2 个标定方案、SearchData、相机、模板），
// 值是编的、不拷 BV 样例；各用例先把它拷进 QTemporaryDir，再按需改坏 / 改值，绝不改夹具原件。
// 另有一条可选用例：本机有 BV 的 Bin/x64/VSConfig 时整套导入并核对 07 章 §10 的样例值，没有就 doctest::skip。
//
// 覆盖：正常导入（结构、品种、标定、SearchData、模板、通道、报告）、XML 按名查找与顺序无关（C-01）、缺键取结构缺省（S-CFG-10/12）、
// 假缺省（X-96）、跨位置 / 跨槽复用（X-97）、必需键缺失 / 坏 XML / 缺文件 / 越界报错不导入（S-CFG-17）、不支持开关一次列全
// 与放行标记（S-CFG-09、S-CAL-13）、单字标记（P1b）、协议号映射与通道 BV 口径、同端点合并与寄存器区重叠告警（QZ-14）、
// 落盘失败不覆盖现有数据（S-RT-11）、CheckModeOnly（C-10）、品种与标定数量不等（S-CFG-16）、平台表回退（07 §4.5）。
#include <doctest/doctest.h>
#include "AlignDataStore.h"     // 落盘后回读
#include "AlignEngineTestSupport.h"   // 20261006 ZJH P2-2b 评审 M7：导入的工位 extra 交给引擎台架起一次
#include "AlignHomography.h"    // projectH：样例 H 投影核对（07-R-36）
#include "AlignTestSupport.h"   // ALIGN_CHECK_NEAR、样例 H（与 02 章同一份数）
#include "BvConfigImporter.h"   // 被测
#include "BvParamDecode.h"      // 20261006 ZJH kBvMultiTargetMax：多目标槽组数
#include "BvXmlTree.h"          // 用例里把 XML 改写成「倒序 + CRLF + BOM」
#include "CommConfig.h"         // 导入器产出的 comm 段要能被 04 通信接受
#include <QCoreApplication>     // 可执行文件目录（找夹具）
#include <QDir>                 // 目录操作
#include <QDirIterator>         // 递归拷贝 / 列文件
#include <QFile>                // 读写文件
#include <QFileInfo>            // 路径
#include <QHash>                // 落盘前后的字节快照
#include <QJsonArray>           // 通道数组
#include <QJsonDocument>        // JSON 比对
#include <QProcess>             // mklink /J 建联接点
#include <QTemporaryDir>        // 一次性目录
#include <QXmlStreamWriter>     // 改写 XML
#include <string>               // INFO 打印

using namespace quartz::align;

namespace {

// 20261005 ZJH BV 样例目录（只读；存在才跑可选用例）
const QString kSampleDir = QStringLiteral("E:/DevelopmentTools/参考软件/BetterVision/Bin/x64/VSConfig");

// 20261005 ZJH QString → std::string（INFO 里打印中文路径与报错）
std::string s(const QString& str) {
    return str.toStdString();   // 20261005 ZJH 返回 UTF-8
}

// 20261005 ZJH 手写夹具目录：从可执行文件目录往上找 tests_data/bv_import/ok（与仓库其余真图用例同一做法）
QString fixtureRoot() {
    QDir dir(QCoreApplication::applicationDirPath());                       // 20261005 ZJH 从 exe 目录起
    for (int i = 0; i < 8; ++i) {                                            // 20261005 ZJH 最多往上 8 层
        const QString strTry = dir.absoluteFilePath(QStringLiteral("tests_data/bv_import/ok"));   // 20261005 ZJH 候选
        if (QFileInfo::exists(strTry + QStringLiteral("/Config.xml"))) {    // 20261005 ZJH 找到
            return strTry;                                                   // 20261005 ZJH 返回
        }
        if (!dir.cdUp()) {                                                   // 20261005 ZJH 到根了
            break;                                                           // 20261005 ZJH 停
        }
    }
    return QString();   // 20261005 ZJH 没找到
}

// 20261005 ZJH 递归拷贝目录
void copyTree(const QString& strSrc, const QString& strDst) {
    QDirIterator it(strSrc, QDir::Files, QDirIterator::Subdirectories);       // 20261005 ZJH 全部文件
    while (it.hasNext()) {                                                    // 20261005 ZJH 逐个
        const QString strFile = it.next();                                    // 20261005 ZJH 源文件
        const QString strTo = strDst + QLatin1Char('/') + QDir(strSrc).relativeFilePath(strFile);   // 20261005 ZJH 目标
        QDir().mkpath(QFileInfo(strTo).absolutePath());                       // 20261005 ZJH 建父目录
        REQUIRE(QFile::copy(strFile, strTo));                                 // 20261005 ZJH 拷贝必须成功
        QFile::setPermissions(strTo, QFile::ReadOwner | QFile::WriteOwner);   // 20261005 ZJH 去掉只读（夹具检出可能只读）
    }
}

// 20261005 ZJH 读文本（UTF-8）
QString readText(const QString& strPath) {
    QFile f(strPath);                                       // 20261005 ZJH 文件
    REQUIRE(f.open(QIODevice::ReadOnly));                   // 20261005 ZJH 必须能读
    return QString::fromUtf8(f.readAll());                  // 20261005 ZJH 返回
}

// 20261005 ZJH 写字节
void writeBytes(const QString& strPath, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());                 // 20261005 ZJH 建父目录
    QFile f(strPath);                                                 // 20261005 ZJH 文件
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));      // 20261005 ZJH 必须能写
    f.write(bytes);                                                   // 20261005 ZJH 写入
}

// 20261005 ZJH 读字节（不存在返回空）
QByteArray fileBytes(const QString& strPath) {
    QFile f(strPath);                                       // 20261005 ZJH 文件
    if (!f.open(QIODevice::ReadOnly)) {                     // 20261005 ZJH 打不开
        return QByteArray();                                // 20261005 ZJH 空
    }
    return f.readAll();                                     // 20261005 ZJH 全部字节
}

// 20261005 ZJH 文件里把 strFrom 全部换成 strTo（strFrom 必须出现，免得改了个寂寞、用例假绿）
void replaceAll(const QString& strPath, const QString& strFrom, const QString& strTo) {
    QString strText = readText(strPath);                                 // 20261005 ZJH 原文
    INFO("文件 ", s(strPath), " 里找不到「", s(strFrom), "」");
    REQUIRE(strText.contains(strFrom));                                  // 20261005 ZJH 必须找得到
    strText.replace(strFrom, strTo);                                     // 20261005 ZJH 替换
    writeBytes(strPath, strText.toUtf8());                               // 20261005 ZJH 写回
}

// 20261005 ZJH 只换第一处
void replaceFirst(const QString& strPath, const QString& strFrom, const QString& strTo) {
    QString strText = readText(strPath);                                 // 20261005 ZJH 原文
    const qsizetype nPos = strText.indexOf(strFrom);                     // 20261005 ZJH 第一处
    INFO("文件 ", s(strPath), " 里找不到「", s(strFrom), "」");
    REQUIRE(nPos >= 0);                                                  // 20261005 ZJH 必须找得到
    strText.replace(nPos, strFrom.size(), strTo);                        // 20261005 ZJH 替换
    writeBytes(strPath, strText.toUtf8());                               // 20261005 ZJH 写回
}

// 20261005 ZJH 一份夹具副本
struct Fixture {
    QTemporaryDir tmp;   // 20261005 ZJH 一次性目录（析构自动删）
    QString strRoot;     // 20261005 ZJH VSConfig 副本根

    Fixture() {
        REQUIRE(tmp.isValid());                                          // 20261005 ZJH 临时目录建得起来
        const QString strSrc = fixtureRoot();                            // 20261005 ZJH 夹具原件
        REQUIRE_MESSAGE(!strSrc.isEmpty(), "找不到 tests_data/bv_import/ok");   // 20261005 ZJH 找不到就响亮地失败
        strRoot = tmp.path() + QStringLiteral("/VSConfig");              // 20261005 ZJH 副本根
        copyTree(strSrc, strRoot);                                       // 20261005 ZJH 拷贝
    }
    // 20261005 ZJH 副本里某个文件的绝对路径
    QString p(const QString& strRel) const { return strRoot + QLatin1Char('/') + strRel; }
};

// 20261005 ZJH 跑一次导入（bMerge 缺省假：与导入器缺省一致，每个工位一条通道，同 BV）
bool runImport(const QString& strRoot, BvImportResult* pRes, QString* pErr, bool bAllowUnsupported = false, bool bMerge = false) {
    BvImportOptions opt;                          // 20261005 ZJH 选项
    opt.bAllowUnsupported = bAllowUnsupported;    // 20261005 ZJH 放行不支持项
    opt.bMergeSameEndpoint = bMerge;              // 20261005 ZJH 同端点合并
    return BvConfigImporter::importDir(strRoot, opt, pRes, pErr);   // 20261005 ZJH 导入
}

// 20261005 ZJH 某一类报告条目里有没有出处含 strWhere 的
bool hasItemAt(const BvImportReport& report, BvImportItemKind eKind, const QString& strWhere) {
    for (const BvImportItem& item : report.vecItems) {                       // 20261005 ZJH 逐条
        if (item.eKind == eKind && item.strWhere.contains(strWhere)) {       // 20261005 ZJH 命中
            return true;                                                     // 20261005 ZJH 有
        }
    }
    return false;   // 20261005 ZJH 没有
}

// 20261005 ZJH JSON → 紧凑字节（比对用）
QByteArray bytesOf(const QJsonObject& o) {
    return QJsonDocument(o).toJson(QJsonDocument::Compact);   // 20261005 ZJH 返回
}

// 20261005 ZJH 递归把元素树按「子元素倒序」写出（QXmlStreamWriter 会转义；空叶子写成 <X></X> 或 <X/> 交替）
void writeReversed(QXmlStreamWriter& xw, const BvXmlNode& node, int* pnLeafCount) {
    if (node.vecChildren.isEmpty()) {                               // 20261005 ZJH 叶子
        if (node.strText.isEmpty() && ((*pnLeafCount)++ % 2) == 0) {   // 20261005 ZJH 空叶子一半写成 <X/>
            xw.writeEmptyElement(node.strTag);
        } else {
            xw.writeTextElement(node.strTag, node.strText);         // 20261005 ZJH <X>文本</X>（空文本时 <X></X>）
        }
        return;                                                     // 20261005 ZJH 完
    }
    xw.writeStartElement(node.strTag);                              // 20261005 ZJH 开始
    for (qsizetype i = node.vecChildren.size() - 1; i >= 0; --i) {  // 20261005 ZJH 子元素倒序
        writeReversed(xw, node.vecChildren.at(i), pnLeafCount);     // 20261005 ZJH 递归
    }
    xw.writeEndElement();                                           // 20261005 ZJH 结束
}

// 20261005 ZJH 把目录下全部 XML 改写成：子元素倒序、无声明、CRLF、带 UTF-8 BOM（07-R-02 / S-CFG-02 的几种合法写法）
void rewriteAllXmlReversed(const QString& strRoot) {
    QDirIterator it(strRoot, {QStringLiteral("*.xml")}, QDir::Files, QDirIterator::Subdirectories);   // 20261005 ZJH 全部 XML
    while (it.hasNext()) {                                                      // 20261005 ZJH 逐个
        const QString strPath = it.next();                                      // 20261005 ZJH 路径
        BvXmlNode root;                                                         // 20261005 ZJH 元素树
        QString strErr;                                                         // 20261005 ZJH 原因
        REQUIRE(bvParseXml(fileBytes(strPath), &root, &strErr));                // 20261005 ZJH 夹具必须能解析
        QByteArray out;                                                         // 20261005 ZJH 输出
        QXmlStreamWriter xw(&out);                                              // 20261005 ZJH 写出器（不写声明）
        xw.setAutoFormatting(true);                                             // 20261005 ZJH 换行缩进
        int nLeaf = 0;                                                          // 20261005 ZJH 空叶子计数
        writeReversed(xw, root, &nLeaf);                                        // 20261005 ZJH 倒序写
        out.replace("\n", "\r\n");                                              // 20261005 ZJH CRLF
        writeBytes(strPath, QByteArray("\xEF\xBB\xBF") + out);                  // 20261005 ZJH 加 BOM 写回
    }
}

// 20261005 ZJH 样例目录存在才跑（用 QDir 判断，不写死成必须存在）
bool sampleMissing() {
    return !QDir(kSampleDir).exists();   // 20261005 ZJH 返回是否缺失
}

}  // namespace

TEST_CASE("S-CFG-01 BV 导入：手写夹具整套导入（工位结构、品种、标定、SearchData、模板、comm 段、报告）") {
    Fixture fx;                       // 20261005 ZJH 夹具副本
    BvImportResult res;               // 20261005 ZJH 结果
    QString strErr;                   // 20261005 ZJH 原因
    const bool bOk = runImport(fx.strRoot, &res, &strErr);
    INFO("报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
    REQUIRE(bOk);                                                  // 20261005 ZJH 导入成功
    // 20261005 ZJH ---- 系统级（S-REG-09 的系统倍率、S-CFG-08 的品种数、C-10、未知键原样）----
    CHECK(res.config.system.unitExp.nXY == 3);                     // 20261005 ZJH CommXYUnitExp
    CHECK(res.config.system.unitExp.nD == 4);                      // 20261005 ZJH CommDUnitExp
    CHECK(res.config.system.nMaxFaJobNums == 3);                   // 20261005 ZJH nMaxFAJobNums
    CHECK(res.config.system.nMaxChildJobNums == 1);                // 20261005 ZJH MaxChildJobNums
    CHECK(res.config.system.bCheckModeOnly);                       // 20261005 ZJH 键在（值 0）即真
    CHECK(res.config.system.extra.value(QStringLiteral("bvConfig")).toObject().value(QStringLiteral("FixtureUnknownKey")).toString() == QStringLiteral("keep-me"));
    CHECK(res.config.system.extra.value(QStringLiteral("bvConfig")).toObject().value(QStringLiteral("CommTimeOut")).toString() == QStringLiteral("30"));   // 20261005 ZJH QZ-13 保留原值
    // 20261005 ZJH ---- 工位结构 ----
    REQUIRE(res.config.vecWorkstations.size() == 1);               // 20261005 ZJH 1 个工位
    REQUIRE(res.vecData.size() == 1);                              // 20261005 ZJH 一套运行数据
    const AlignWorkstationConfig& ws = res.config.vecWorkstations.at(0);   // 20261005 ZJH 工位
    CHECK(ws.strName == QStringLiteral("WS0"));                    // 20261005 ZJH 工位名 = BV 目录名
    CHECK(ws.strDisplayName == QStringLiteral("夹具工位"));         // 20261005 ZJH 自定义显示名
    CHECK(ws.nPositionNum == 2);
    CHECK(ws.nCameraNum == 1);
    CHECK(ws.eTargetMove == TargetMoveType::MoveByPlatform);       // 20261005 ZJH 平台表 AlignerTargetMoveType=1
    CHECK(ws.platform.sign.nX == 1);                               // 20261005 ZJH PlatInfo 方向
    CHECK(ws.platform.sign.nY == -1);
    CHECK(ws.platform.sign.nD == 1);                               // 20261005 ZJH 平台本体 D=+1（与中间平台 −1 相反，QF-03）
    CHECK(ws.platform.eDDrive == DDriveType::Line);                // 20261005 ZJH 直线驱动
    CHECK(ws.platform.eDLine == DDriveLineType::Shift);            // 20261005 ZJH 滑动型
    CHECK(ws.platform.dRotationLength == 85.5);                    // 20261005 ZJH 臂长
    CHECK(ws.midPlatform.sign.nD == -1);                           // 20261005 ZJH 中间平台 D
    CHECK(ws.midPlatform.eDDrive == DDriveType::Direct);
    CHECK(ws.comm.nProtocol == 65);                                // 20261005 ZJH 协议号
    CHECK(ws.comm.nRegAddress == 500);                             // 20261005 ZJH 基址 B
    CHECK(ws.comm.areas.nTempAddr == 900);                         // 20261005 ZJH 临时区 T
    CHECK(ws.comm.areas.nOnlineOffsetAddr == 3300);                // 20261005 ZJH 在线补偿区
    CHECK(ws.comm.areas.nRwObjAddr == 1500);                       // 20261005 ZJH 跨工位区
    CHECK(ws.comm.areas.nCamAxisAddr == 2500);                     // 20261005 ZJH 相机轴区
    CHECK(ws.comm.areas.nCimPlatformXydAddr == 6000);              // 20261005 ZJH CIM 区
    CHECK(ws.comm.nMaxWriteRegs == 150);                           // 20261005 ZJH 单次写上限
    CHECK(ws.comm.bVisionOnlineStatus);                            // 20261005 ZJH 平台选项里的通信项
    CHECK(ws.comm.nRePlcSymbol == 3);
    CHECK(ws.comm.nRePlcSymbolFtoc == 1);
    CHECK(ws.comm.strChannel == QStringLiteral("bv_plc1"));        // 20261005 ZJH 回填的通道名
    CHECK_FALSE(ws.comm.bUsePlatformComm);
    const BvUnitExp exp = ws.linkOptions(res.config.system).exp;   // 20261005 ZJH 生效倍率：UsePlatformComm=0 取系统 3/3/4
    CHECK(exp.nX == 3);
    CHECK(exp.nY == 3);
    CHECK(exp.nD == 4);
    CHECK(ws.options.moveLimit.dMaxX == 20.0);                     // 20261005 ZJH 防撞上下限
    CHECK(ws.options.moveLimit.dMinD == -3.0);
    CHECK(ws.options.bAlignAfterSearch);                           // 20261005 ZJH 拍完即对位
    CHECK(ws.options.bAutoCopyCalibData);
    CHECK(ws.options.bSearchRetry);
    CHECK(ws.options.nSearchTimes == 3);
    CHECK(ws.options.bSearchCandidate);                            // 20261005 ZJH 原拼写 EnableSearchCindidate
    CHECK(ws.options.offsetMax.dD == 1.0);
    CHECK(ws.options.extra.value(QStringLiteral("VersusOffsetMaxX")).toString() == QStringLiteral("0.010000"));   // 20261005 ZJH P2 键原样
    // 20261005 ZJH S-CFG-12 / 07-R-20：夹具没写这几项，取 BV 结构缺省（RePick 10、标定验证 2.0、扩展三项 1）并记报告
    CHECK(ws.options.vRePickOffsetMax.dX == 10.0);
    CHECK(ws.options.vRePickOffsetMax.dY == 10.0);
    CHECK(ws.options.calibCheckRange.dX == 2.0);
    CHECK(ws.options.calibCheckRange.dD == 2.0);
    CHECK(ws.options.bObjectSearchExProduct);
    CHECK(ws.options.bTargetSearchExProduct);
    CHECK(ws.options.bAlignExProduct);
    CHECK(hasItemAt(res.report, BvImportItemKind::Defaulted, QStringLiteral("PlatformOptionInfo/RePickOffsetMaxX")));
    CHECK(hasItemAt(res.report, BvImportItemKind::Defaulted, QStringLiteral("PlatformOptionInfo/CalibrateCheckAxisMoveRangeD")));
    CHECK(hasItemAt(res.report, BvImportItemKind::Defaulted, QStringLiteral("PlatformOptionInfo/AlignExProduct")));
    REQUIRE(ws.vecPositions.size() == 2);                          // 20261005 ZJH 两个位置
    CHECK(ws.vecPositions.at(1).extra.value(QStringLiteral("bvCamDisp")).toObject().value(QStringLiteral("MH")).toString() == QStringLiteral("1"));
    CHECK(ws.vecPositions.at(1).target.nCandidateCount == 2);      // 20261005 ZJH TargetModels/Pos1_M2
    CHECK(ws.vecPositions.at(0).target.nCandidateCount == 0);
    CHECK_FALSE(ws.extra.contains(QStringLiteral("bvUnsupported")));   // 20261005 ZJH 没有不支持项
    CHECK(ws.extra.value(QStringLiteral("bvWorkStation")).toObject().contains(QStringLiteral("LogParam")));   // 20261005 ZJH 其余段原样
    CHECK_FALSE(ws.extra.value(QStringLiteral("bvWorkStation")).toObject().contains(QStringLiteral("AuthorizeManagement")));   // 20261005 ZJH 权限树不导入
    // 20261005 ZJH ---- 品种（S-CFG-14 / 07-R-25；S-CFG-08 补齐到 3 个）----
    const AlignStoreData& data = res.vecData.at(0);                // 20261005 ZJH 运行数据
    REQUIRE(data.products.vecProducts.size() == 3);                // 20261005 ZJH 2 个 + 补齐 1 个
    REQUIRE(data.vecCalib.size() == 3);
    REQUIRE(data.vecSearch.size() == 3);
    CHECK(data.products.nCurrentIndex == 1);                       // 20261005 ZJH CurIndex 0 起：当前 002
    const AlignProduct& p0 = data.products.vecProducts.at(0);      // 20261005 ZJH 品种 001
    CHECK(p0.strName == QStringLiteral("品种甲"));
    CHECK(data.products.vecProducts.at(1).strName == QStringLiteral("品种乙"));
    CHECK(data.products.vecProducts.at(2).strName == alignDefaultProductName());   // 20261005 ZJH 补齐的缺省品种
    CHECK(p0.precision.nMaxTimes == 3);
    CHECK(p0.precision.dX == 0.005);                               // 20261005 ZJH 6 位小数原样（S-CFG-04）
    CHECK(p0.precision.dD == 0.007);
    CHECK(p0.nTargetSearchDelayMs == 50);
    CHECK(p0.nObjectSearchDelay2Ms == 70);
    CHECK(p0.bObjectSearchDelay2Enable);
    CHECK(p0.offsetFlags.bReverseX);                               // 20261005 ZJH 补偿 X 取反
    CHECK(p0.offsetFlags.bSwapXY);                                 // 20261005 ZJH XSetting
    CHECK(p0.eOffsetCoord == OffsetCoordType::PlatformCoord);
    CHECK(p0.baseOffset.dY == 0.2);
    CHECK(p0.arrOffset[2].dX == 0.01);                             // 20261005 ZJH 补偿表第 3 组
    CHECK(p0.arrOffsetTip[2] == QStringLiteral("第三组"));
    CHECK(p0.arrBenchOffset[0].dD == 3.0);                         // 20261005 ZJH 下料补偿
    CHECK(p0.bTargetOffsetEnable);
    CHECK(p0.vTargetOffset.dY == -0.125);
    REQUIRE(p0.vecChecks.size() == 1);                             // 20261005 ZJH 检查组
    CHECK(p0.vecChecks.at(0).nCheckMode == 1);
    CHECK(p0.vecChecks.at(0).arrTargetDis[5] == 35.0);
    CHECK(p0.vecChecks.at(0).arrNewTargetDis[1] == 31.5);
    CHECK(p0.solve.e2v2 == Align2v2Mode::AuxPosCenter);            // 20261005 ZJH 存枚举值 7
    CHECK(p0.solve.dWeight == 0.6);
    CHECK(p0.solve.eVertical == VerticalMode::Plus90);             // 20261005 ZJH 原拼写 AlignAngleVecticalMode
    CHECK(p0.outputReverse.bReverseY);
    CHECK(p0.target.bCandidateEnable);
    CHECK(p0.target.arrCandidateValid[1]);                         // 20261005 ZJH 候补 1 有效
    CHECK_FALSE(p0.target.arrCandidateValid[3]);
    REQUIRE(p0.target.vecShutters.size() == 2);                    // 20261005 ZJH 模板级曝光按位置
    CHECK(p0.target.vecShutters.at(1)[0].bShutterEnable);
    CHECK(p0.target.vecShutters.at(1)[0].dShutterMs == 6.5);
    REQUIRE(p0.vecCameras.size() == 1);                            // 20261005 ZJH 品种级相机（S-CFG-13）
    CHECK(p0.vecCameras.at(0).dShutterMs == 12.5);
    CHECK(p0.vecCameras.at(0).dGain == 1.5);
    REQUIRE(p0.vecCameras.at(0).optGamma.has_value());
    CHECK(*p0.vecCameras.at(0).optGamma == 0.8);
    REQUIRE(p0.vecCameras.at(0).optTriggerMode.has_value());
    CHECK(*p0.vecCameras.at(0).optTriggerMode == -1);
    CHECK_FALSE(p0.vecCameras.at(0).optCalibTargetShutterMs.has_value());   // 20261005 ZJH 文件没写 = 未设
    CHECK(p0.vecCameras.at(0).extra.value(QStringLiteral("DeviceID")).toString() == QStringLiteral("FIXTURE-CAM(SN000)"));
    CHECK(data.products.vecProducts.at(1).vecCameras.isEmpty());   // 20261005 ZJH 002 没有 Camera.xml：切品种不改相机
    const QJsonObject oBv = p0.extra.value(QStringLiteral("bvAlignParam")).toObject();   // 20261005 ZJH P2 字段原样（10 章 §1.3）
    // 20261006 ZJH P2-2a：AlignPosSet 接进 solve.posSet（键全部读掉，不再留在 extra），四组 P2-2a 字段落进品种
    CHECK_FALSE(oBv.contains(QStringLiteral("AlignPosSet")));
    CHECK(p0.solve.posSet.arrEnableObject[0]);                     // 20261006 ZJH 夹具 Pos0 = 1
    CHECK(p0.solve.posSet.arrEnableObject[1]);                     // 20261006 ZJH 夹具 Pos1 = 1
    CHECK(p0.solve.posSet.nObjectPos == 0);                        // 20261006 ZJH eObjectAlignPos = 0
    CHECK(p0.nPositionMode == 0);                                  // 20261006 ZJH PositionModeInfo
    CHECK_FALSE(p0.size.bOffsetXYEnable);                          // 20261006 ZJH ProductSizeInfo
    CHECK_FALSE(p0.eightShape.bEnable);                            // 20261006 ZJH EnableEightShapeAlign
    CHECK_FALSE(p0.regionOffset.bEnable);                          // 20261006 ZJH AlignOffsetByArea（关着也照读）
    CHECK(p0.regionOffset.nRows == 1);
    CHECK(p0.regionOffset.dStartX == 10.0);
    CHECK(p0.regionOffset.dWidth == 300.0);
    CHECK_FALSE(oBv.contains(QStringLiteral("AlignOffsetByArea")));
    CHECK_FALSE(oBv.contains(QStringLiteral("ProductSizeInfo")));
    CHECK(oBv.contains(QStringLiteral("WeldInfo")));
    CHECK(oBv.value(QStringLiteral("ProductOffsetInfo")).toObject().value(QStringLiteral("EnableProductOffsetDSetting")).toString() == QStringLiteral("1"));
    CHECK(p0.extra.value(QStringLiteral("bvJobConfig")).toObject().contains(QStringLiteral("CalibDMcodeParam")));
    CHECK(p0.extra.value(QStringLiteral("bvTemplates")).toArray().size() == 3);   // 20261005 ZJH 三个模板记录
    // 20261005 ZJH ---- 标定（S-CFG-15；X-97 跨位置 / 跨槽复用）----
    const AlignCalibRecord& c0 = data.vecCalib.at(0);              // 20261005 ZJH 标定 001
    CHECK(c0.strName == QStringLiteral("标定甲"));
    REQUIRE(c0.vecPositions.size() == 2);
    CHECK(c0.vecPositions.at(0).param.poseStep.dX == 2.5);
    CHECK(c0.vecPositions.at(0).param.poseStep.dDeg == 3.0);
    CHECK(c0.vecPositions.at(0).param.nRefineTimes == 2);
    CHECK(c0.vecPositions.at(0).param.nSearchDelayMs == 300);
    CHECK(c0.vecPositions.at(1).param.poseStep.dX == 2.5);         // 20261005 ZJH CalibParam1 没写 PlatMove：沿用位置 0（X-97）
    CHECK(c0.vecPositions.at(1).param.dRefineMoveDeg == 1.5);
    CHECK(c0.vecPositions.at(1).param.nSearchDelayMs == 400);
    CHECK(c0.vecPositions.at(0).vImageSize.dY == 1024.0);          // 20261005 ZJH CalibMoveImagePos 图像尺寸
    CHECK(c0.vecPositions.at(1).vImageSize.dY == 960.0);
    REQUIRE(c0.vecSlots.size() == 2);                              // 20261005 ZJH N ×（1 + 0）
    const CalibInfo& s0 = c0.vecSlots.at(0).info;                  // 20261005 ZJH 槽 0
    CHECK(s0.bValid);
    CHECK(s0.h.arrH[0] == 0.0501);                                 // 20261005 ZJH H 行主序、6 位小数原样
    CHECK(s0.h.arrH[1] == -0.0002);
    CHECK(s0.h.arrH[6] == 0.00001);
    CHECK(s0.h.arrH[7] == -0.00002);
    CHECK(s0.vBenchPlatform.dX == -5.123456);
    CHECK(s0.vBenchImage.dY == 240.25);
    CHECK(s0.axisBench.dD == 0.5);
    CHECK(s0.vRefineOffset.dY == -0.034);
    CHECK(s0.arrObjectImg[11].dX == 331.5);                        // 20261005 ZJH 12 个走位像点
    CHECK(c0.vecSlots.at(0).extra.contains(QStringLiteral("CalibBoardSize")));   // 20261005 ZJH P6 数据原样
    const CalibInfo& s1 = c0.vecSlots.at(1).info;                  // 20261005 ZJH 槽 1
    CHECK(s1.h.arrH[0] == 0.0502);
    CHECK(s1.vRefineOffset.dX == 0.0);                             // 20261005 ZJH 槽 1 没写 PlatRefineOffset：BV 显式置 0，不沿用槽 0 的 0.012
    CHECK(c0.extra.value(QStringLiteral("bvTemplates")).toArray().size() == 1);   // 20261005 ZJH 标定模板
    CHECK(data.vecCalib.at(1).strName == QStringLiteral("标定乙"));
    CHECK(data.vecCalib.at(1).eDof == HomographyDof::Project);
    CHECK_FALSE(data.vecCalib.at(1).isCalibrated());               // 20261005 ZJH 002 未标定
    CHECK_FALSE(data.vecCalib.at(2).isCalibrated());               // 20261005 ZJH 补齐的
    // 20261005 ZJH ---- SearchData（S-SNP-10：重启恢复 OK 状态）----
    const AlignSearchData& sd = data.vecSearch.at(0);              // 20261005 ZJH 品种 001
    REQUIRE(sd.vecTarget.size() == 2);
    REQUIRE(sd.vecObject.size() == 2);
    CHECK(sd.vecTarget.at(0).bValid);
    CHECK(sd.vecTarget.at(0).coord.vPos.dX == 100.5);
    CHECK(sd.vecTarget.at(0).coord.dAngle == -0.03);
    CHECK(sd.vecTarget.at(0).axisPlatform.dY == -2.25);
    CHECK(sd.vecTarget.at(0).coord.arrAux[2].dX == 3.25);
    CHECK_FALSE(sd.vecObject.at(0).bValid);
    CHECK(sd.vecObject.at(1).bValid);
    CHECK(sd.extra.contains(QStringLiteral("ProducetMultiExTarget0")));   // 20261005 ZJH 原拼写的扩展节点原样
    // 20261005 ZJH ---- 模板记录（P1-5 重训）----
    REQUIRE(res.vecTemplates.size() == 4);
    int nTool301 = 0;                                              // 20261005 ZJH 301 模板个数
    for (const BvTemplateRef& ref : res.vecTemplates) {
        if (ref.nToolType == 301) {
            ++nTool301;
            CHECK(ref.strModelImage.isEmpty());                    // 20261005 ZJH 这个没有 Model.bmp
        }
    }
    CHECK(nTool301 == 1);
    // 20261005 ZJH ---- comm 段（计划 P1-3：65 → tcpClient + pcLinkBv；BV 口径通道键）----
    const QJsonArray arrCh = res.comm.value(QStringLiteral("channels")).toArray();   // 20261005 ZJH 通道
    REQUIRE(arrCh.size() == 1);
    const QJsonObject ch = arrCh.at(0).toObject();
    CHECK(ch.value(QStringLiteral("name")).toString() == QStringLiteral("bv_plc1"));
    CHECK(ch.value(QStringLiteral("transport")).toObject().value(QStringLiteral("type")).toString() == QStringLiteral("tcpClient"));
    CHECK(ch.value(QStringLiteral("transport")).toObject().value(QStringLiteral("host")).toString() == QStringLiteral("192.168.10.5"));
    CHECK(ch.value(QStringLiteral("transport")).toObject().value(QStringLiteral("port")).toInt() == 8501);
    CHECK(ch.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString() == QStringLiteral("pcLinkBv"));
    CHECK(ch.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("terminator")).toString() == QStringLiteral("CR"));
    CHECK(ch.value(QStringLiteral("addrPrefix")).toString() == QStringLiteral("DM"));
    CHECK(ch.value(QStringLiteral("keepLinkOnTimeout")).toBool());
    CHECK(ch.value(QStringLiteral("reconnectIntervalMs")).toInt() == 1500);
    CHECK(ch.value(QStringLiteral("requestTimeoutMs")).toInt() == 800);
    quartz::comm::CommConfig cc;                                   // 20261005 ZJH 04 通信要能接受这份 comm 段
    QString strCommErr;
    INFO("CommConfig::fromJson：", s(strCommErr));
    REQUIRE(quartz::comm::CommConfig::fromJson(res.comm, &cc, &strCommErr));
    REQUIRE(cc.channels.size() == 1);
    CHECK(cc.channels.at(0).bKeepLinkOnTimeout);
    CHECK(cc.channels.at(0).nReconnectIntervalMs == 1500);
    CHECK(cc.channels.at(0).nRequestTimeoutMs == 800);
    CHECK(cc.channels.at(0).pcLinkBv.nMaxWordsPerRequest == 200);
    // 20261005 ZJH ---- 报告 ----
    CHECK(res.report.count(BvImportItemKind::Unsupported) == 0);
    CHECK(res.report.count(BvImportItemKind::Imported) >= 2);
    bool bPadded = false;                                          // 20261005 ZJH 补齐品种那一条（S-CFG-08）
    for (const BvImportItem& item : res.report.items(BvImportItemKind::Defaulted)) {
        if (item.strMessage.contains(QStringLiteral("S-CFG-08"))) {
            bPadded = true;
        }
    }
    CHECK(bPadded);
    CHECK(hasItemAt(res.report, BvImportItemKind::Warning, QStringLiteral("Pos1_M2")));    // 20261005 ZJH 没有 Model.bmp
    // 20261007 ZJH P2-4b（D-087 订正）：镜像 / 旋转改为支持（组合根把 bvCamDisp 写成定位节点的取图变换参数），导入器不再告警；原值照样进 bvCamDisp
    CHECK_FALSE(hasItemAt(res.report, BvImportItemKind::Warning, QStringLiteral("CamDisp1")));
    CHECK_FALSE(res.report.toText().isEmpty());
    CHECK(res.report.toJson().value(QStringLiteral("counts")).toObject().value(QStringLiteral("unsupported")).toInt() == 0);
    // 20261005 ZJH ---- 结构配置能被 A 阶段原样读回（方案 align 段）----
    AlignConfig cfgBack;
    QString strBackErr;
    REQUIRE(AlignConfig::fromJson(res.config.toJson(), &cfgBack, &strBackErr));
    CHECK(bytesOf(cfgBack.toJson()) == bytesOf(res.config.toJson()));
}

TEST_CASE("S-CFG-02 / C-01 BV 导入：XML 按名查找与顺序无关（子元素倒序、CRLF、BOM、<X/> 与 <X></X>）结果逐字节相同") {
    Fixture fx;                                                     // 20261005 ZJH 夹具副本
    BvImportResult resA;                                            // 20261005 ZJH 原样导入
    QString strErr;
    REQUIRE(runImport(fx.strRoot, &resA, &strErr));
    rewriteAllXmlReversed(fx.strRoot);                              // 20261005 ZJH 全部 XML 改成倒序 + CRLF + BOM（Jobs.xml 的 FaJobName 跑到 ChdJobList 之后）
    CHECK(readText(fx.p(QStringLiteral("WS0/Jobs/Jobs.xml"))).indexOf(QStringLiteral("<FaJobName>")) >
          readText(fx.p(QStringLiteral("WS0/Jobs/Jobs.xml"))).indexOf(QStringLiteral("<ChdJobList>")));   // 20261005 ZJH 确认真换了序
    BvImportResult resB;                                            // 20261005 ZJH 改写后导入
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &resB, &strErr));
    CHECK(bytesOf(resA.config.toJson()) == bytesOf(resB.config.toJson()));   // 20261005 ZJH 结构配置一样
    CHECK(bytesOf(resA.comm) == bytesOf(resB.comm));                         // 20261005 ZJH comm 段一样
    REQUIRE(resA.vecData.size() == resB.vecData.size());
    for (int i = 0; i < resA.vecData.size(); ++i) {                          // 20261005 ZJH 运行数据一样
        CHECK(bytesOf(resA.vecData.at(i).products.toJson()) == bytesOf(resB.vecData.at(i).products.toJson()));
        REQUIRE(resA.vecData.at(i).vecCalib.size() == resB.vecData.at(i).vecCalib.size());
        REQUIRE(resA.vecData.at(i).vecSearch.size() == resA.vecData.at(i).vecCalib.size());   // 20261005 ZJH 下面按标定数取 SearchData 下标：先核长度
        REQUIRE(resB.vecData.at(i).vecSearch.size() == resB.vecData.at(i).vecCalib.size());
        for (int j = 0; j < resA.vecData.at(i).vecCalib.size(); ++j) {
            CHECK(bytesOf(resA.vecData.at(i).vecCalib.at(j).toJson()) == bytesOf(resB.vecData.at(i).vecCalib.at(j).toJson()));
            CHECK(bytesOf(resA.vecData.at(i).vecSearch.at(j).toJson()) == bytesOf(resB.vecData.at(i).vecSearch.at(j).toJson()));
        }
    }
}

TEST_CASE("S-CFG-10 / 07-R-17 BV 导入：平台本体缺键取 XYD 结构缺省（删 RLength 得 100），报告记缺省") {
    Fixture fx;                                                                  // 20261005 ZJH 夹具副本
    const QString strWs = fx.p(QStringLiteral("WS0/WorkStationConfig.xml"));     // 20261005 ZJH 工位配置
    replaceAll(strWs, QStringLiteral("<RLength>85.500000</RLength>\n"), QString());   // 20261005 ZJH 只有 PlatInfo 是 85.5
    replaceAll(strWs, QStringLiteral("<DDType>1</DDType>\n"), QString());             // 20261005 ZJH 只有 PlatInfo 是 1
    replaceAll(strWs, QStringLiteral("<DDLineType>1</DDLineType>\n"), QString());
    replaceFirst(strWs, QStringLiteral("<DCType>1</DCType>\n"), QString());          // 20261005 ZJH PlatInfo 的 D 方向（缺省 −1）
    BvImportResult res;
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr));
    REQUIRE(res.config.vecWorkstations.size() == 1);
    const PlatformParam& p = res.config.vecWorkstations.at(0).platform;          // 20261005 ZJH 平台本体
    CHECK(p.dRotationLength == 100.0);                                           // 20261005 ZJH 结构缺省 100
    CHECK(p.eDDrive == DDriveType::Direct);                                      // 20261005 ZJH 直驱
    CHECK(p.eDLine == DDriveLineType::Fixed);                                    // 20261005 ZJH 固定型
    CHECK(p.sign.nD == -1);                                                      // 20261005 ZJH D=−1
    CHECK(p.sign.nX == 1);                                                       // 20261005 ZJH 写了的照用
    CHECK(hasItemAt(res.report, BvImportItemKind::Defaulted, QStringLiteral("PlatInfo/RLength")));   // 20261005 ZJH 报告记了缺省
    CHECK(hasItemAt(res.report, BvImportItemKind::Defaulted, QStringLiteral("PlatInfo/DCType")));
}

TEST_CASE("S-CFG-12 / 07-R-20 BV 导入：RePlcSymbol 缺键 2、RePlcSymbolFTOC 缺键 0；取值越界按「BV 配置值越界」拒绝") {
    {
        Fixture fx;                                                              // 20261005 ZJH 缺键
        const QString strWs = fx.p(QStringLiteral("WS0/WorkStationConfig.xml"));
        replaceAll(strWs, QStringLiteral("<RePlcSymbol>3</RePlcSymbol>\n"), QString());
        replaceAll(strWs, QStringLiteral("<RePlcSymbolFTOC>1</RePlcSymbolFTOC>\n"), QString());
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        REQUIRE(res.config.vecWorkstations.size() == 1);
        CHECK(res.config.vecWorkstations.at(0).comm.nRePlcSymbol == 2);          // 20261005 ZJH BV 显式缺省 2
        CHECK(res.config.vecWorkstations.at(0).comm.nRePlcSymbolFtoc == 0);      // 20261005 ZJH BV 显式缺省 0
        CHECK(hasItemAt(res.report, BvImportItemKind::Defaulted, QStringLiteral("PlatformOptionInfo/RePlcSymbol")));
    }
    // 20261005 ZJH 越界：BV 只在界面钳位、文件原值照用；Quartz 拒绝并点名
    const struct { const char* szFrom; const char* szTo; const char* szWhere; } aCases[] = {
        {"<RePlcSymbol>3</RePlcSymbol>", "<RePlcSymbol>4</RePlcSymbol>", "PlatformOptionInfo/RePlcSymbol"},
        {"<SearchTimes>3</SearchTimes>", "<SearchTimes>11</SearchTimes>", "PlatformOptionInfo/SearchTimes"},
        {"<XCType>1</XCType>", "<XCType>2</XCType>", "PlatInfo/XCType"},
        {"<AxisMoveMaxXLowerLimit>-20.000000</AxisMoveMaxXLowerLimit>", "<AxisMoveMaxXLowerLimit>30.000000</AxisMoveMaxXLowerLimit>", "AxisMoveMaxX"},
    };
    for (const auto& c : aCases) {
        Fixture fx;                                                              // 20261005 ZJH 每例一份副本
        replaceFirst(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QString::fromUtf8(c.szFrom), QString::fromUtf8(c.szTo));
        BvImportResult res;
        QString strErr;
        INFO("用例：", std::string(c.szTo), "  报错：", s(strErr));
        CHECK_FALSE(runImport(fx.strRoot, &res, &strErr));                       // 20261005 ZJH 拒绝
        CHECK(strErr.contains(QStringLiteral("BV 配置值越界")));                 // i18n: skip
        CHECK(strErr.contains(QString::fromUtf8(c.szWhere)));                    // 20261005 ZJH 点名
        CHECK(res.config.vecWorkstations.isEmpty());                             // 20261005 ZJH 失败时结果只有报告
    }
}

TEST_CASE("X-96 / 07 §2.4 BV 导入：假缺省（Tip、NewTargetDis、PlatTMH 元素、ChdJob 映射）取 BV 先赋的值并提示核对") {
    Fixture fx;                                                                  // 20261005 ZJH 夹具副本
    replaceAll(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")),
               QStringLiteral("<AlignOffset5><X>0.000000</X><Y>0.000000</Y><D>0.000000</D><Tip>------</Tip></AlignOffset5>"),
               QStringLiteral("<AlignOffset5><X>0.000000</X><Y>0.000000</Y><D>0.000000</D></AlignOffset5>"));
    replaceAll(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<NewTargetDis2>32.500000</NewTargetDis2>"), QString());
    replaceAll(fx.p(QStringLiteral("WS0/JobCalibs/001/JobCalib.xml")), QStringLiteral("<h7>-0.000021</h7>"), QString());   // 20261005 ZJH 只有槽 1 是这个值
    replaceAll(fx.p(QStringLiteral("WS0/Jobs/Jobs.xml")), QStringLiteral("<ChdJob1>1</ChdJob1>\n"), QString());           // 20261005 ZJH 品种 002 的映射
    BvImportResult res;
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr));
    REQUIRE(res.vecData.size() == 1);
    const AlignStoreData& data = res.vecData.at(0);
    REQUIRE(data.products.vecProducts.size() >= 2);
    CHECK(data.products.vecProducts.at(0).arrOffsetTip[5] == QStringLiteral("---"));    // 20261005 ZJH BV 先赋的 "---"
    REQUIRE(data.products.vecProducts.at(0).vecChecks.size() >= 1);                     // 20261005 ZJH 取下标前确认长度
    CHECK(data.products.vecProducts.at(0).vecChecks.at(0).arrNewTargetDis[2] == 0.0);   // 20261005 ZJH BV 先赋的 0.00
    CHECK(data.products.vecProducts.at(1).strName == alignDefaultProductName());        // 20261005 ZJH 映射缺失：不建映射
    REQUIRE(data.vecCalib.size() >= 1);                                                 // 20261005 ZJH 取下标前确认长度
    REQUIRE(data.vecCalib.at(0).vecSlots.size() == 2);
    CHECK(data.vecCalib.at(0).vecSlots.at(1).info.h.arrH[7] == 0.0);                    // 20261005 ZJH BV 的 h[] 每槽先清零（局部数组），不是槽 0 的 −0.00002
    CHECK(data.vecCalib.at(0).vecSlots.at(1).info.h.arrH[6] == 0.000011);               // 20261005 ZJH 同槽写了的元素照用
    CHECK(hasItemAt(res.report, BvImportItemKind::FakeDefault, QStringLiteral("AlignOffset5/Tip")));
    CHECK(hasItemAt(res.report, BvImportItemKind::FakeDefault, QStringLiteral("NewTargetDis2")));
    CHECK(hasItemAt(res.report, BvImportItemKind::FakeDefault, QStringLiteral("CalibedResult1/PlatTMH/h7")));
    CHECK(hasItemAt(res.report, BvImportItemKind::FakeDefault, QStringLiteral("FaJob2/ChdJobList/ChdJob1")));
}

// 20261029 ZJH 全仓审核 A1-4：大小品种模式下 ChdJob 映射缺一条时导入按假缺省跳过它（不建映射），修前 LastChdIndex 却按原序号存——
// 跳过的在它前面时序号静默错位（指向下一个小品种），越出剩下的个数时回读自检判越界、整份导入被拒（报「BV 配置值越界」，而不是本意的「告警后继续」）
TEST_CASE("A1-4 审核 大小品种 ChdJob 映射缺一条：LastChdIndex 随跳过的条目前移；正指向被跳过的那条时钳进有效范围并告警") {
    // 20261029 ZJH 一种缺法：大品种 1 有 3 个小品种（ChdJob1..3 → 品种 0 / 0 / 1），去掉其中一条映射，LastChdIndex 指定
    struct Case {
        const char* szName;     // 20261029 ZJH 情形说明
        int nMissing;           // 20261029 ZJH 缺的是第几条（1 起）
        int nLast;              // 20261029 ZJH 文件里的 LastChdIndex（0 起，按原序号）
        int nExpectLast;        // 20261029 ZJH 导入后期望的上次小品种（在剩下的里面，0 起）
        bool bWarnLast;         // 20261029 ZJH 期望对 LastChdIndex 告警（指向被跳过的那条）
    };
    const Case aCases[] = {
        {"缺第 1 条、指向第 3 条：前移一位（修前 2 越界、整份导入被拒）", 1, 2, 1, false},
        {"缺第 1 条、指向第 2 条：前移一位（修前静默指向第 3 条）", 1, 1, 0, false},
        {"缺第 2 条、正指向它：钳到剩下的下一条并告警（修前不告警）", 2, 1, 1, true},
    };
    for (const Case& c : aCases) {
        INFO("情形：", std::string(c.szName));
        Fixture fx;                                                                   // 20261029 ZJH 每种情形一份副本
        // 20261029 ZJH 开大小品种模式（大品种才进品种表）
        replaceAll(fx.p(QStringLiteral("UserCustomPlatformInfo.xml")), QStringLiteral("<EnableProductFaChd>0</EnableProductFaChd>"),
                   QStringLiteral("<EnableProductFaChd>1</EnableProductFaChd>"));
        // 20261029 ZJH 大品种 1 改成 3 个小品种，逐条写映射，缺的那条整条不写
        QString strList;                                                              // 20261029 ZJH ChdJobList 的内容
        const int aMap[] = {0, 0, 1};                                                 // 20261029 ZJH 3 个小品种映射的全局品种下标
        for (int j = 1; j <= 3; ++j) {
            if (j == c.nMissing) continue;                                            // 20261029 ZJH 这条映射缺失
            strList += QStringLiteral("<ChdJob%1>%2</ChdJob%1>\n<ChdJobName%1>小%1</ChdJobName%1>\n").arg(j).arg(aMap[j - 1]);
        }
        replaceAll(fx.p(QStringLiteral("WS0/Jobs/Jobs.xml")),
                   QStringLiteral("<ChdJobNum>1</ChdJobNum>\n<LastChdIndex>0</LastChdIndex>\n<ChdJobList>\n<ChdJob1>0</ChdJob1>\n<ChdJobName1>品种甲</ChdJobName1>\n</ChdJobList>"),
                   QStringLiteral("<ChdJobNum>3</ChdJobNum>\n<LastChdIndex>%1</LastChdIndex>\n<ChdJobList>\n%2</ChdJobList>").arg(c.nLast).arg(strList));
        BvImportResult res;
        QString strErr;
        const bool bOk = runImport(fx.strRoot, &res, &strErr);                       // 20261029 ZJH 导入
        INFO("报错：", s(strErr));
        REQUIRE(bOk);                                                                 // 20261029 ZJH 缺一条映射只告警、不拒绝整份
        REQUIRE(res.vecData.size() == 1);
        const QVector<AlignProductFamily>& vecFam = res.vecData.at(0).products.vecFamilies;   // 20261029 ZJH 大品种表
        REQUIRE(vecFam.size() == 2);                                                  // 20261029 ZJH 两个大品种都进了表
        CHECK(vecFam.at(0).vecChildren.size() == 2);                                  // 20261029 ZJH 缺的那条没建映射
        CHECK(vecFam.at(0).nLastChild == c.nExpectLast);                              // 20261029 ZJH 上次小品种在剩下的里面
        CHECK(hasItemAt(res.report, BvImportItemKind::FakeDefault, QStringLiteral("FaJob1/ChdJobList/ChdJob%1").arg(c.nMissing)));   // 20261029 ZJH 缺失照常报
        CHECK(hasItemAt(res.report, BvImportItemKind::Warning, QStringLiteral("FaJob1/LastChdIndex")) == c.bWarnLast);              // 20261029 ZJH 只有指向被跳过的那条才告警
    }
}

TEST_CASE("X-97 BV 导入：标定参数与结果跨位置 / 跨槽复用，缺键沿用上一位置 / 上一槽并在报告里注明；BV 显式给缺省的键不沿用") {
    Fixture fx;                                                                  // 20261005 ZJH 夹具：CalibParam1 只写了延时、槽 1 没写 PlatRefineOffset
    BvImportResult res;
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr));
    REQUIRE(res.vecData.size() == 1);
    REQUIRE(res.vecData.at(0).vecCalib.size() >= 1);                             // 20261005 ZJH 取下标前确认长度
    const AlignCalibRecord& rec = res.vecData.at(0).vecCalib.at(0);              // 20261005 ZJH 标定 001
    REQUIRE(rec.vecPositions.size() == 2);
    CHECK(rec.vecPositions.at(1).param.poseStep.dY == 2.5);                      // 20261005 ZJH 沿用位置 0（「if (FindElem) 读」的键）
    CHECK(rec.vecPositions.at(1).param.nRefineTimes == 2);
    CHECK(rec.vecPositions.at(1).param.eMarkPattern == CalibMarkPatternMode::Traditional);   // 20261005 ZJH CalibMarkPatternMode 缺：BV 显式 0
    REQUIRE(rec.vecSlots.size() == 2);
    CHECK(rec.vecSlots.at(1).info.vRefineOffset.dX == 0.0);                      // 20261005 ZJH PlatRefineOffset 缺：BV 显式置 0，不沿用槽 0 的 (0.012, −0.034)
    CHECK(rec.vecSlots.at(1).info.vRefineOffset.dY == 0.0);
    bool bHint = false;                                                          // 20261005 ZJH 报告里注明了 X-97
    for (const BvImportItem& item : res.report.items(BvImportItemKind::Defaulted)) {
        if (item.strWhere.contains(QStringLiteral("CalibParam1/PlatMove/DX")) && item.strMessage.contains(QStringLiteral("X-97"))) {
            bHint = true;
        }
    }
    CHECK(bHint);
    bool bZeroHint = false;                                                      // 20261005 ZJH PlatRefineOffset 的报告说的是「显式置 0、不沿用」，不是 X-97 沿用
    for (const BvImportItem& item : res.report.items(BvImportItemKind::Defaulted)) {
        if (item.strWhere.contains(QStringLiteral("CalibedResult1/PlatRefineOffset/X"))) {
            bZeroHint = item.strMessage.contains(QStringLiteral("不沿用")) && !item.strMessage.contains(QStringLiteral("X-97"));   // i18n: skip
        }
    }
    CHECK(bZeroHint);
    CHECK(hasItemAt(res.report, BvImportItemKind::Defaulted, QStringLiteral("CalibParam1/CalibMarkPatternMode")));
}

TEST_CASE("X-97 BV 导入：CalibParam<k> 缺 CalibMarkPatternMode 时取 0（不沿用位置 0 的二维码标定）") {
    Fixture fx;                                                                  // 20261005 ZJH 位置 0 改成二维码标定（P6，放行导入）
    replaceFirst(fx.p(QStringLiteral("WS0/JobCalibs/001/JobCalib.xml")),
                 QStringLiteral("<IsEnableDisCor>0</IsEnableDisCor></DistorCorrParam><CalibMarkPatternMode>0</CalibMarkPatternMode></CalibParam0>"),
                 QStringLiteral("<IsEnableDisCor>0</IsEnableDisCor></DistorCorrParam><CalibMarkPatternMode>2</CalibMarkPatternMode></CalibParam0>"));
    BvImportResult res;
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr, true));
    REQUIRE(res.vecData.size() == 1);
    REQUIRE(res.vecData.at(0).vecCalib.size() >= 1);
    const AlignCalibRecord& rec = res.vecData.at(0).vecCalib.at(0);
    REQUIRE(rec.vecPositions.size() == 2);
    CHECK(rec.vecPositions.at(0).param.eMarkPattern == CalibMarkPatternMode::WholeDmCodeBoard);   // 20261005 ZJH 写了的照用
    CHECK(rec.vecPositions.at(1).param.eMarkPattern == CalibMarkPatternMode::Traditional);        // 20261005 ZJH 没写：0，不是沿用来的 2
    CHECK(res.report.hasCode(BvImportItemKind::Unsupported, QStringLiteral("CalibMarkPatternMode"), QStringLiteral("CalibParam0")));
    CHECK_FALSE(res.report.hasCode(BvImportItemKind::Unsupported, QStringLiteral("CalibMarkPatternMode"), QStringLiteral("CalibParam1")));
}

TEST_CASE("X-97 BV 导入：PosInfo<k>.CamIndex 与 CamDisp<k> 的镜像 / 旋转跨位置沿用（BV 的 posInfo / imageROI 在循环外复用）") {
    {
        Fixture fx;                                                              // 20261005 ZJH 两台相机：位置 0 用相机 1，位置 1 的 PosInfo 段在但没写 CamIndex
        replaceAll(fx.p(QStringLiteral("UserCustomPlatformInfo.xml")), QStringLiteral("<CamNum>1</CamNum>"), QStringLiteral("<CamNum>2</CamNum>"));
        const QString strWs = fx.p(QStringLiteral("WS0/WorkStationConfig.xml"));
        replaceFirst(strWs, QStringLiteral("<PosInfo0>\n<PosEnable>1</PosEnable>\n<CamIndex>0</CamIndex>"),
                     QStringLiteral("<PosInfo0>\n<PosEnable>1</PosEnable>\n<CamIndex>1</CamIndex>"));
        replaceFirst(strWs, QStringLiteral("<PosInfo1>\n<PosEnable>1</PosEnable>\n<CamIndex>0</CamIndex>"),
                     QStringLiteral("<PosInfo1>\n<PosEnable>1</PosEnable>"));
        // 20261005 ZJH 位置 0 开水平镜像、位置 1 不写 MH：BV 的生效值是沿用来的 1
        replaceFirst(strWs, QStringLiteral("<CamDisp0>\n<MH>0</MH>"), QStringLiteral("<CamDisp0>\n<MH>1</MH>"));
        replaceFirst(strWs, QStringLiteral("<CamDisp1>\n<MH>1</MH>\n"), QStringLiteral("<CamDisp1>\n"));
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        REQUIRE(res.config.vecWorkstations.size() == 1);
        const AlignWorkstationConfig& ws = res.config.vecWorkstations.at(0);
        REQUIRE(ws.vecPositions.size() == 2);
        CHECK(ws.vecPositions.at(0).nCamIndex == 1);
        CHECK(ws.vecPositions.at(1).nCamIndex == 1);                             // 20261005 ZJH 沿用位置 0 的相机 1（不是结构缺省 0）
        CHECK(ws.vecPositions.at(1).extra.value(QStringLiteral("bvCamDisp")).toObject().value(QStringLiteral("MH")).toString() == QStringLiteral("1"));   // 20261005 ZJH 补上生效值
        CHECK(hasItemAt(res.report, BvImportItemKind::Defaulted, QStringLiteral("CamDisp/CamDisp1")));    // 20261005 ZJH 沿用记报告
        // 20261007 ZJH P2-4b（D-087 订正）：镜像 / 旋转已支持，不再告警；生效值（含沿用来的）就是组合根写进节点的取图变换
        CHECK_FALSE(hasItemAt(res.report, BvImportItemKind::Warning, QStringLiteral("CamDisp/CamDisp0")));
        CHECK_FALSE(hasItemAt(res.report, BvImportItemKind::Warning, QStringLiteral("CamDisp/CamDisp1")));
    }
    {
        Fixture fx;                                                              // 20261005 ZJH PosInfo1 整段缺：结构缺省相机 0，不沿用
        replaceAll(fx.p(QStringLiteral("UserCustomPlatformInfo.xml")), QStringLiteral("<CamNum>1</CamNum>"), QStringLiteral("<CamNum>2</CamNum>"));
        const QString strWs = fx.p(QStringLiteral("WS0/WorkStationConfig.xml"));
        replaceFirst(strWs, QStringLiteral("<PosInfo0>\n<PosEnable>1</PosEnable>\n<CamIndex>0</CamIndex>"),
                     QStringLiteral("<PosInfo0>\n<PosEnable>1</PosEnable>\n<CamIndex>1</CamIndex>"));
        replaceFirst(strWs, QStringLiteral("<PosInfo1>\n<PosEnable>1</PosEnable>\n<CamIndex>0</CamIndex>\n</PosInfo1>\n"), QString());
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        REQUIRE(res.config.vecWorkstations.size() == 1);
        REQUIRE(res.config.vecWorkstations.at(0).vecPositions.size() == 2);
        CHECK(res.config.vecWorkstations.at(0).vecPositions.at(1).nCamIndex == 0);
    }
}

TEST_CASE("S-CFG-09 / 10 §1.3 BV 导入：品种级在线补偿 / 位置虚拟模式受平台级总开关管——平台关时只标记照导；在线补偿平台开时判不支持；"
          "P2-3 起位置虚拟平台开时照导（不分离工位告警：BV 每次对位都失败）") {
    const QString strJob = QStringLiteral("WS0/Jobs/001/Job.xml");               // 20261005 ZJH 品种 001
    const QString strWs = QStringLiteral("WS0/WorkStationConfig.xml");           // 20261005 ZJH 平台选项
    {
        Fixture fx;                                                              // 20261005 ZJH 品种开、平台关（夹具平台选项没写 EnableOnlineOffset = 关）
        replaceFirst(fx.p(strJob), QStringLiteral("<OnlineOffsetInfo><EnableOnlineOffset>0</EnableOnlineOffset>"),
                     QStringLiteral("<OnlineOffsetInfo><EnableOnlineOffset>1</EnableOnlineOffset>"));
        replaceFirst(fx.p(strJob), QStringLiteral("<EnableObjectPositionVirtualMode>0</EnableObjectPositionVirtualMode>"),
                     QStringLiteral("<EnableObjectPositionVirtualMode>1</EnableObjectPositionVirtualMode>"));
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));                           // 20261005 ZJH 缺省（不放行）也能导：BV 里它就是普通品种
        CHECK(res.report.count(BvImportItemKind::Unsupported) == 0);
        CHECK(res.report.hasCode(BvImportItemKind::Marked, QStringLiteral("OnlineOffsetInfo"), QStringLiteral("WS0/Jobs/001")));
        CHECK(res.report.hasCode(BvImportItemKind::Marked, QStringLiteral("ProductPositionVirtualInfo"), QStringLiteral("WS0/Jobs/001")));
        REQUIRE(res.vecData.size() == 1);
        REQUIRE(res.vecData.at(0).products.vecProducts.size() >= 1);
        CHECK_FALSE(res.vecData.at(0).products.vecProducts.at(0).extra.contains(QStringLiteral("bvUnsupported")));   // 20261005 ZJH 引擎切到它不会拒绝
    }
    {
        Fixture fx;                                                              // 20261005 ZJH 品种开、平台也开：在线补偿判不支持
        replaceFirst(fx.p(strJob), QStringLiteral("<OnlineOffsetInfo><EnableOnlineOffset>0</EnableOnlineOffset>"),
                     QStringLiteral("<OnlineOffsetInfo><EnableOnlineOffset>1</EnableOnlineOffset>"));
        replaceFirst(fx.p(strWs), QStringLiteral("<EnableTargetAndObjectPositionVirtualMode>0</EnableTargetAndObjectPositionVirtualMode>"),
                     QStringLiteral("<EnableTargetAndObjectPositionVirtualMode>0</EnableTargetAndObjectPositionVirtualMode>\n<EnableOnlineOffset>1</EnableOnlineOffset>"));
        BvImportResult res;
        QString strErr;
        CHECK_FALSE(runImport(fx.strRoot, &res, &strErr));                      // 20261005 ZJH 缺省拒绝
        INFO("报错：", s(strErr));
        CHECK(res.report.hasCode(BvImportItemKind::Unsupported, QStringLiteral("OnlineOffsetInfo"), QStringLiteral("WS0/Jobs/001")));
        BvImportResult resAllowed;                                               // 20261005 ZJH 放行：品种层打标识
        REQUIRE(runImport(fx.strRoot, &resAllowed, &strErr, true));
        REQUIRE(resAllowed.vecData.size() == 1);
        REQUIRE(resAllowed.vecData.at(0).products.vecProducts.size() >= 1);
        CHECK(resAllowed.vecData.at(0).products.vecProducts.at(0).extra.value(QStringLiteral("bvUnsupported")).toArray().contains(QStringLiteral("OnlineOffsetInfo")));
    }
    {
        Fixture fx;                                                              // 20261006 ZJH P2-3 位置虚拟：品种开、平台总开关也开 → 照导（不再判不支持）
        replaceFirst(fx.p(strJob), QStringLiteral("<EnableTargetPositionVirtualMode>0</EnableTargetPositionVirtualMode>"),
                     QStringLiteral("<EnableTargetPositionVirtualMode>1</EnableTargetPositionVirtualMode>"));
        replaceFirst(fx.p(strWs), QStringLiteral("<EnableTargetAndObjectPositionVirtualMode>0</EnableTargetAndObjectPositionVirtualMode>"),
                     QStringLiteral("<EnableTargetAndObjectPositionVirtualMode>1</EnableTargetAndObjectPositionVirtualMode>"));
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        CHECK(res.report.count(BvImportItemKind::Unsupported) == 0);
        CHECK_FALSE(res.report.hasCode(BvImportItemKind::Marked, QStringLiteral("ProductPositionVirtualInfo"), QStringLiteral("WS0/Jobs/001")));
        REQUIRE(res.config.vecWorkstations.size() == 1);
        CHECK(res.config.vecWorkstations.at(0).options.bPositionVirtualMode);
        REQUIRE(res.vecData.size() == 1);
        REQUIRE(res.vecData.at(0).products.vecProducts.size() >= 1);
        CHECK(res.vecData.at(0).products.vecProducts.at(0).positionVirtual.bTargetEnable);
        CHECK(res.report.toText().contains(QStringLiteral("不是目标对象分离")));   // 20261006 ZJH 夹具是不分离 2 位：告警
    }
}

TEST_CASE("P2 收口 m2 D-216 BV 导入：分区域补偿的平台选项开关（EnableAlignOffsetMarkByAera）BV 只控制界面按钮——照导、说清楚不影响运行（不再说「P1 不执行」）；"
          "没做的项按实际期次标、报告不带过时期次") {
    const QString strWs = QStringLiteral("WS0/WorkStationConfig.xml");           // 20261007 ZJH 平台选项
    Fixture fx;
    // 20261007 ZJH 平台选项打开分区域补偿按钮开关与「对位一次发送多个结果」（拾取多结果，P3）
    replaceFirst(fx.p(strWs), QStringLiteral("<EnableTargetAndObjectPositionVirtualMode>0</EnableTargetAndObjectPositionVirtualMode>"),
                 QStringLiteral("<EnableTargetAndObjectPositionVirtualMode>0</EnableTargetAndObjectPositionVirtualMode>\n<EnableAlignOffsetMarkByAera>1</EnableAlignOffsetMarkByAera>"
                                "\n<SendMulAlignResult>1</SendMulAlignResult>"));
    BvImportResult res;
    QString strErr;
    REQUIRE(runImport(fx.strRoot, &res, &strErr, true));                         // 20261007 ZJH 放行（SendMulAlignResult 不支持）
    INFO("报告：", s(res.report.toText()));
    REQUIRE(res.config.vecWorkstations.size() == 1);
    CHECK(res.config.vecWorkstations.at(0).options.extra.value(QStringLiteral("EnableAlignOffsetMarkByAera")).toString() == QStringLiteral("1"));   // 20261007 ZJH 原样保留
    bool bMarked = false;   // 20261007 ZJH 找到分区域补偿开关那一条
    for (const BvImportItem& it : res.report.items(BvImportItemKind::Marked)) {
        if (it.strCode != QStringLiteral("EnableAlignOffsetMarkByAera")) continue;
        bMarked = true;
        CHECK(it.strMessage.contains(QStringLiteral("只控制")));                  // 20261007 ZJH 如实说：只管界面按钮
        CHECK_FALSE(it.strMessage.contains(QStringLiteral("P1")));                // 20261007 ZJH 不带过时期次
        CHECK_FALSE(it.strMessage.contains(QStringLiteral("不执行")));            // 20261007 ZJH 修前「原样保留，P1 不执行」
    }
    CHECK(bMarked);
    bool bUnsupported = false;   // 20261007 ZJH 找到 SendMulAlignResult 那一条
    for (const BvImportItem& it : res.report.items(BvImportItemKind::Unsupported)) {
        if (it.strCode != QStringLiteral("SendMulAlignResult")) continue;
        bUnsupported = true;
        CHECK(it.strMessage.contains(QStringLiteral("P3")));                      // 20261007 ZJH 实际期次（修前标「P2」）
        CHECK(it.strMessage.contains(QStringLiteral("暂不支持")));                // 20261007 ZJH 修前「P1 不支持」
    }
    CHECK(bUnsupported);
    CHECK_FALSE(res.report.toText().contains(QStringLiteral("P1 不")));          // 20261007 ZJH 报告里不再有「P1 不支持 / P1 不执行」
}

TEST_CASE("S-CFG-12 / 07-R-20 BV 导入：补偿上限 Y / D 可为负（BV 界面允许、FOFS 恒失败）照导并告警；X 为负拒绝") {
    {
        Fixture fx;                                                              // 20261005 ZJH Y、D 写负数
        const QString strWs = fx.p(QStringLiteral("WS0/WorkStationConfig.xml"));
        replaceFirst(strWs, QStringLiteral("<OffsetMaxY>2.000000</OffsetMaxY>"), QStringLiteral("<OffsetMaxY>-1.500000</OffsetMaxY>"));
        replaceFirst(strWs, QStringLiteral("<OffsetMaxD>1.000000</OffsetMaxD>"), QStringLiteral("<OffsetMaxD>-0.200000</OffsetMaxD>"));
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));                           // 20261005 ZJH 不拒绝整套导入
        REQUIRE(res.config.vecWorkstations.size() == 1);
        CHECK(res.config.vecWorkstations.at(0).options.offsetMax.dY == -1.5);    // 20261005 ZJH 原值照导
        CHECK(res.config.vecWorkstations.at(0).options.offsetMax.dD == -0.2);
        CHECK(hasItemAt(res.report, BvImportItemKind::Warning, QStringLiteral("PlatformOptionInfo/OffsetMaxY")));
        CHECK(hasItemAt(res.report, BvImportItemKind::Warning, QStringLiteral("PlatformOptionInfo/OffsetMaxD")));
        AlignConfig cfgBack;                                                     // 20261005 ZJH A 阶段模型同样接受（方案存取不丢）
        QString strBackErr;
        CHECK(AlignConfig::fromJson(res.config.toJson(), &cfgBack, &strBackErr));
    }
    {
        Fixture fx;                                                              // 20261005 ZJH X 写负数：BV 界面存不出来，按越界拒绝
        replaceFirst(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<OffsetMaxX>2.000000</OffsetMaxX>"),
                     QStringLiteral("<OffsetMaxX>-1.000000</OffsetMaxX>"));
        BvImportResult res;
        QString strErr;
        CHECK_FALSE(runImport(fx.strRoot, &res, &strErr));
        INFO("报错：", s(strErr));
        CHECK(strErr.contains(QStringLiteral("OffsetMaxX")));
    }
}

TEST_CASE("S-CFG-17 / 07-R-35 BV 导入：必需键缺失、文件缺失、坏 XML、值越界、CamPlatType 不符一律报错点名、不导入") {
    const struct {
        const char* szFile;   // 20261005 ZJH 改哪个文件（相对 VSConfig）
        const char* szFrom;   // 20261005 ZJH 原文（空 = 删文件；"TRUNCATE" = 截断一半）
        const char* szTo;     // 20261005 ZJH 新文
        const char* szNeedle;  // 20261005 ZJH 报错里必须出现的点名
    } aCases[] = {
        {"WS0/Jobs/001/Job.xml", "<AlignMaxTime>3</AlignMaxTime>", "", "WS0/Jobs/001/Job.xml#JobConfig/AlignParam/AlignMaxTime"},
        {"WS0/Jobs/001/Job.xml", "<AlignMaxTime>3</AlignMaxTime>", "<AlignMaxTime>51</AlignMaxTime>", "AlignMaxTime"},
        {"WS0/Jobs/001/Job.xml", "<AlignerWeight>0.600000</AlignerWeight>", "<AlignerWeight>1.500000</AlignerWeight>", "AlignerWeight"},
        {"WS0/Jobs/001/Job.xml", "<AlignOffset7><X>0.000000</X><Y>0.000000</Y><D>0.000000</D><Tip>------</Tip></AlignOffset7>", "", "AlignOffset7"},
        {"WS0/Jobs/001/Job.xml", "<SearchDelayTime>50</SearchDelayTime>", "<SearchDelayTime>-5</SearchDelayTime>", "SearchDelayTime"},
        {"WS0/Jobs/002/Job.xml", "", "", "WS0/Jobs/002/Job.xml"},
        {"WS0/Jobs/Jobs.xml", "", "", "WS0/Jobs/Jobs.xml"},
        {"WS0/Jobs/Jobs.xml", "<PlatType>0</PlatType>", "<PlatType>1</PlatType>", "Jobs/PlatType"},
        {"WS0/JobCalibs/001/JobCalib.xml", "TRUNCATE", "", "JobCalib.xml"},
        {"WS0/JobCalibs/001/JobCalib.xml", "<Anlge>0.000000</Anlge>", "<Angle>0.000000</Angle>", "Anlge"},
        {"WS0/JobCalibs/001/JobCalib.xml", "<CamPlatType>0</CamPlatType>", "<CamPlatType>1</CamPlatType>", "CamPlatType"},
        {"WS0/JobCalibs/001/JobCalib.xml", "<h3>0.000300</h3>", "<h3>abc</h3>", "PlatTMH/h3"},
        {"WS0/WorkStationConfig.xml", "", "", "WS0/WorkStationConfig.xml"},
        {"Config.xml", "", "", "Config.xml"},
        {"UserCustomPlatformInfo.xml", "<PosNum>2</PosNum>", "<PosNum>9</PosNum>", "S-CFG-09"},
        {"UserCustomPlatformInfo.xml", "<EnableMultiCalibExtension>0</EnableMultiCalibExtension>", "<EnableMultiCalibExtension>1</EnableMultiCalibExtension>", "S-CFG-09"},
    };
    for (const auto& c : aCases) {
        Fixture fx;                                                              // 20261005 ZJH 每例一份副本
        const QString strPath = fx.p(QString::fromUtf8(c.szFile));               // 20261005 ZJH 被改的文件
        const QString strFrom = QString::fromUtf8(c.szFrom);                     // 20261005 ZJH 原文
        if (strFrom.isEmpty()) {                                                 // 20261005 ZJH 删文件
            REQUIRE(QFile::remove(strPath));
        } else if (strFrom == QStringLiteral("TRUNCATE")) {                      // 20261005 ZJH 截断一半：坏 XML
            const QByteArray bytes = fileBytes(strPath);
            writeBytes(strPath, bytes.left(bytes.size() / 2));
        } else {                                                                 // 20261005 ZJH 改值 / 删键
            replaceFirst(strPath, strFrom, QString::fromUtf8(c.szTo));
        }
        BvImportResult res;
        QString strErr;
        const bool bOk = runImport(fx.strRoot, &res, &strErr, true);            // 20261005 ZJH 即便放行不支持项也必须失败
        INFO("用例：", std::string(c.szFile), " ", std::string(c.szFrom), " -> ", std::string(c.szTo), "\n报错：", s(strErr));
        CHECK_FALSE(bOk);
        CHECK(strErr.contains(QString::fromUtf8(c.szNeedle)));                   // 20261005 ZJH 点名
        CHECK(res.config.vecWorkstations.isEmpty());                             // 20261005 ZJH 不产出半套
        CHECK(res.vecData.isEmpty());
    }
}

TEST_CASE("S-CFG-09 / S-CAL-13 / 10 §1.3 BV 导入：P1 不支持的开关一次列全、缺省拒绝；放行时照导并标记到各层 extra") {
    Fixture fx;                                                                  // 20261005 ZJH 夹具副本
    replaceFirst(fx.p(QStringLiteral("WS0/JobCalibs/001/JobCalib.xml")), QStringLiteral("<IsEnableDisCor>0</IsEnableDisCor>"),
                 QStringLiteral("<IsEnableDisCor>1</IsEnableDisCor>"));          // 20261005 ZJH 畸变校正启用（S-CAL-13）
    replaceAll(fx.p(QStringLiteral("UserCustomPlatformInfo.xml")), QStringLiteral("<MidPlatformType>0</MidPlatformType>"),
               QStringLiteral("<MidPlatformType>1</MidPlatformType>"));         // 20261005 ZJH 非 XYD 中间平台
    // 20261006 ZJH P2-3：虚拟模式 / 虚拟对象 Mark 已支持，不再在这张「不支持」清单里（见 P2-3 的导入用例）
    // 20261007 ZJH P2-3 评审 m7：品种层的不支持项换成目标多标记点模式（BV 不分离工位根本不读 CalibTargetMarkEnable，夹具是不分离，原来那项是误报）
    replaceAll(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<TargetMultiMarkMode><nMultiMarkMode>0</nMultiMarkMode>"),
               QStringLiteral("<TargetMultiMarkMode><nMultiMarkMode>1</nMultiMarkMode>"));   // 20261007 ZJH 目标多标记点模式（P2 未做）：品种层仍有一个不支持项
    replaceAll(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<ProtocolType>65</ProtocolType>"),
               QStringLiteral("<ProtocolType>13</ProtocolType>"));              // 20261005 ZJH Modbus TCP（P7）
    const QStringList lstCodes = {QStringLiteral("IsEnableDisCor"), QStringLiteral("MidPlatformType"), QStringLiteral("TargetMultiMarkMode"),
                                  QStringLiteral("ProtocolType")};   // 20261005 ZJH 应点名的标识（20261006 ZJH P2-3 虚拟两项移出；20261007 ZJH 评审 m7 换成目标多标记点模式）
    {
        BvImportResult res;                                                      // 20261005 ZJH 缺省：拒绝
        QString strErr;
        INFO("报错：", s(strErr));
        CHECK_FALSE(runImport(fx.strRoot, &res, &strErr));
        for (const QString& strCode : lstCodes) {                                // 20261005 ZJH 一次列全
            INFO("标识：", s(strCode));
            CHECK(res.report.hasCode(BvImportItemKind::Unsupported, strCode));
        }
        CHECK(strErr.contains(QStringLiteral("IsEnableDisCor")));               // 20261005 ZJH 报错正文里也列了
        CHECK(strErr.contains(QStringLiteral("TargetMultiMarkMode")));         // 20261007 ZJH 评审 m7 换项
        CHECK(res.config.vecWorkstations.isEmpty());                             // 20261005 ZJH 没导入
    }
    BvImportResult res;                                                          // 20261005 ZJH 放行：照导、只标记
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr, true));
    REQUIRE(res.config.vecWorkstations.size() == 1);
    const AlignWorkstationConfig& ws = res.config.vecWorkstations.at(0);
    const QJsonArray arrWs = ws.extra.value(QStringLiteral("bvUnsupported")).toArray();   // 20261005 ZJH 工位层
    CHECK(arrWs.contains(QStringLiteral("MidPlatformType")));
    CHECK_FALSE(arrWs.contains(QStringLiteral("EnableTargetAndObjectPositionVirtualMode")));   // 20261006 ZJH P2-3 起支持
    CHECK(arrWs.contains(QStringLiteral("ProtocolType")));
    CHECK(ws.midPlatform.eType == PlatformType::X1X2Y);
    CHECK_FALSE(ws.unsupportedReasons().isEmpty());                              // 20261005 ZJH 装配期 A 阶段同样会拒
    CHECK(ws.comm.strChannel.isEmpty());                                         // 20261005 ZJH 协议不能映射：没有通道
    CHECK(res.comm.value(QStringLiteral("channels")).toArray().isEmpty());
    REQUIRE(res.vecData.size() == 1);
    REQUIRE(res.vecData.at(0).products.vecProducts.size() >= 1);                 // 20261005 ZJH 取下标前确认长度
    REQUIRE(res.vecData.at(0).vecCalib.size() >= 1);
    const QJsonArray arrProd = res.vecData.at(0).products.vecProducts.at(0).extra.value(QStringLiteral("bvUnsupported")).toArray();   // 20261005 ZJH 品种层
    CHECK(arrProd.size() == 1);
    CHECK(arrProd.contains(QStringLiteral("TargetMultiMarkMode")));            // 20261007 ZJH 评审 m7 换项
    const QJsonArray arrCalib = res.vecData.at(0).vecCalib.at(0).extra.value(QStringLiteral("bvUnsupported")).toArray();   // 20261005 ZJH 标定层
    CHECK(arrCalib.contains(QStringLiteral("IsEnableDisCor")));
    REQUIRE(res.vecData.at(0).vecCalib.at(0).vecPositions.size() >= 1);
    CHECK(res.vecData.at(0).vecCalib.at(0).vecPositions.at(0).param.nEnableDisCor == 1);   // 20261005 ZJH 原值照导
}

TEST_CASE("P2-2a S-CFG-09 BV 导入：多目标 / 居中基准 / 多标定扩展放行；AlignPosSet、PositionModeInfo、ProductSizeInfo、八字、AlignOffsetByArea 逐字段进品种；"
          "SearchData 的 ProducetMultiEx* 与 MutiTargetResult* 读进扩展槽 / 多目标槽；分区域补偿开着而行列非法拒绝导入") {
    Fixture fx;                                                                  // 20261006 ZJH 夹具副本
    replaceFirst(fx.p(QStringLiteral("UserCustomPlatformInfo.xml")), QStringLiteral("<EnableMultiCalibExtension>0</EnableMultiCalibExtension>"),
                 QStringLiteral("<EnableMultiCalibExtension>1</EnableMultiCalibExtension>"));   // 20261006 ZJH 多标定扩展
    replaceFirst(fx.p(QStringLiteral("UserCustomPlatformInfo.xml")), QStringLiteral("<MultiCalibExtensionMaxNum>0</MultiCalibExtensionMaxNum>"),
                 QStringLiteral("<MultiCalibExtensionMaxNum>1</MultiCalibExtensionMaxNum>"));   // 20261006 ZJH 扩展数 1
    replaceFirst(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<BenchTarget>1</BenchTarget>"),
                 QStringLiteral("<BenchTarget>1</BenchTarget><EnableMutiTarget>1</EnableMutiTarget><EnableAlignBenchCenter>1</EnableAlignBenchCenter>"));
    // 20261006 ZJH 扩展数 1：标定结果槽要 N ×（1 + 1）= 4 个（BV 必需）——把槽 0 / 1 复制成槽 2 / 3
    for (const QString& strCalib : {QStringLiteral("WS0/JobCalibs/001/JobCalib.xml"), QStringLiteral("WS0/JobCalibs/002/JobCalib.xml")}) {
        const QString strText = readText(fx.p(strCalib));   // 20261006 ZJH 原文
        QString strExtra;                                     // 20261006 ZJH 要补的两个槽
        for (int c = 0; c < 2; ++c) {
            const QString strOpen = QStringLiteral("<CalibedResult%1>").arg(c);    // 20261006 ZJH 开标签
            const QString strClose = QStringLiteral("</CalibedResult%1>").arg(c);  // 20261006 ZJH 闭标签
            const qsizetype nBeg = strText.indexOf(strOpen);
            const qsizetype nEnd = strText.indexOf(strClose);
            REQUIRE(nBeg >= 0);
            REQUIRE(nEnd > nBeg);
            QString strSlot = strText.mid(nBeg, nEnd - nBeg + strClose.size());   // 20261006 ZJH 整个槽
            strSlot.replace(strOpen, QStringLiteral("<CalibedResult%1>").arg(c + 2));
            strSlot.replace(strClose, QStringLiteral("</CalibedResult%1>").arg(c + 2));
            strExtra += strSlot;
        }
        replaceFirst(fx.p(strCalib), QStringLiteral("</CalibedResult>"), strExtra + QStringLiteral("</CalibedResult>"));
    }
    const QString strJob = fx.p(QStringLiteral("WS0/Jobs/001/Job.xml"));         // 20261006 ZJH 品种 001
    replaceFirst(strJob, QStringLiteral("<eObjectAlignPos>0</eObjectAlignPos></AlignPosSet>"),
                 QStringLiteral("<eObjectAlignPos>0</eObjectAlignPos><List_EnableTargetPos><Pos3>1</Pos3></List_EnableTargetPos>"
                                "<eTargetAlignAngle>-1</eTargetAlignAngle><OnlyUsedObject>0</OnlyUsedObject></AlignPosSet>"));
    replaceFirst(strJob, QStringLiteral("<PositionModeInfo>0</PositionModeInfo>"), QStringLiteral("<PositionModeInfo>1</PositionModeInfo>"));
    replaceFirst(strJob, QStringLiteral("<ObjectL1>0.000000</ObjectL1>"), QStringLiteral("<ObjectL1>120.500000</ObjectL1>"));
    replaceFirst(strJob, QStringLiteral("<OffsetXYEnable>0</OffsetXYEnable>"), QStringLiteral("<OffsetXYEnable>1</OffsetXYEnable>"));
    replaceFirst(strJob, QStringLiteral("<EnableEightShapeAlign>0</EnableEightShapeAlign><EightShapeAlignMode>0</EightShapeAlignMode><EightShapeAngle>0.000000</EightShapeAngle>"),
                 QStringLiteral("<EnableEightShapeAlign>1</EnableEightShapeAlign><EightShapeAlignMode>3</EightShapeAlignMode><EightShapeAngle>12.500000</EightShapeAngle>"));
    replaceFirst(strJob, QStringLiteral("<AlignOffsetByArea><Enable>0</Enable><AreaRowNum>1</AreaRowNum><AreaColNum>1</AreaColNum><SearchStartX>10.000000</SearchStartX>"),
                 QStringLiteral("<AlignOffsetByArea><Enable>1</Enable><AreaRowNum>2</AreaRowNum><AreaColNum>3</AreaColNum><SearchStartX>5.500000</SearchStartX>"));
    replaceFirst(strJob, QStringLiteral("<SearchType>0</SearchType></AlignOffsetByArea>"), QStringLiteral("<SearchType>1</SearchType></AlignOffsetByArea>"));
    // 20261006 ZJH SearchData：扩展 1 的目标槽 0（像点 X 改成 321.5）、多目标第 3 组的目标槽 1 + OK
    const QString strSd = fx.p(QStringLiteral("WS0/Jobs/001/SearchData.xml"));
    const QString strSdText = readText(strSd);
    const qsizetype nT0 = strSdText.indexOf(QStringLiteral("<TargetResult0>"));
    const qsizetype nT0End = strSdText.indexOf(QStringLiteral("</TargetResult0>"));
    const qsizetype nT1 = strSdText.indexOf(QStringLiteral("<TargetResult1>"));
    const qsizetype nT1End = strSdText.indexOf(QStringLiteral("</TargetResult1>"));
    REQUIRE(nT0 >= 0);
    REQUIRE(nT0End > nT0);
    REQUIRE(nT1 >= 0);
    REQUIRE(nT1End > nT1);
    QString strTar0 = strSdText.mid(nT0, nT0End - nT0 + QStringLiteral("</TargetResult0>").size());   // 20261006 ZJH 原样的目标槽 0
    strTar0.replace(QStringLiteral("<ImageX>100.500000</ImageX>"), QStringLiteral("<ImageX>321.500000</ImageX>"));
    const QString strTar1 = strSdText.mid(nT1, nT1End - nT1 + QStringLiteral("</TargetResult1>").size());   // 20261006 ZJH 原样的目标槽 1
    replaceFirst(strSd, QStringLiteral("<ProducetMultiExTarget0><Note>keep</Note></ProducetMultiExTarget0>"),
                 QStringLiteral("<ProducetMultiExTarget1>") + strTar0 + QStringLiteral("</ProducetMultiExTarget1>") +
                 QStringLiteral("<MutiTargetResult2>") + strTar1 + QStringLiteral("<TargetResultOK>1</TargetResultOK></MutiTargetResult2>"));
    BvImportResult res;
    QString strErr;
    const bool bOk = runImport(fx.strRoot, &res, &strErr);                       // 20261006 ZJH 不放行不支持项：必须照样导得进
    INFO("报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
    REQUIRE(bOk);
    REQUIRE(res.config.vecWorkstations.size() == 1);
    const AlignWorkstationConfig& ws = res.config.vecWorkstations.at(0);
    CHECK(ws.options.bEnableMultiTarget);
    CHECK(ws.options.bEnableAlignBenchCenter);
    CHECK(ws.nCalibExtensionNum == 1);
    CHECK(ws.unsupportedReasons().isEmpty());
    CHECK_FALSE(res.report.hasCode(BvImportItemKind::Unsupported, QStringLiteral("EnableMutiTarget")));
    CHECK_FALSE(res.report.hasCode(BvImportItemKind::Unsupported, QStringLiteral("EnableAlignBenchCenter")));
    CHECK_FALSE(res.report.hasCode(BvImportItemKind::Unsupported, QStringLiteral("EnableMultiCalibExtension")));
    REQUIRE(res.vecData.size() == 1);
    const AlignStoreData& data = res.vecData.at(0);
    REQUIRE(data.products.vecProducts.size() >= 1);
    const AlignProduct& p0 = data.products.vecProducts.at(0);
    CHECK(p0.solve.posSet.arrEnableObject[1]);                     // 20261006 ZJH 夹具原有
    CHECK(p0.solve.posSet.arrEnableTarget[3]);                     // 20261006 ZJH 新加的 Pos3
    CHECK(p0.solve.posSet.nTargetAngle == -1);
    CHECK_FALSE(p0.solve.posSet.bOnlyUsedObject);
    CHECK(p0.nPositionMode == 1);
    CHECK(p0.size.dObjectL1 == 120.5);
    CHECK(p0.size.bOffsetXYEnable);
    CHECK(p0.eightShape.bEnable);
    CHECK(p0.eightShape.nMode == 1);                               // 20261006 ZJH 非 0 一律逆八字（BV 只判 == 0）
    CHECK(p0.eightShape.dAngleDeg == 12.5);
    CHECK(p0.regionOffset.bEnable);
    CHECK(p0.regionOffset.nRows == 2);
    CHECK(p0.regionOffset.nCols == 3);
    CHECK(p0.regionOffset.dStartX == 5.5);
    CHECK(p0.regionOffset.nSearchType == 1);
    REQUIRE(data.vecCalib.size() >= 1);
    CHECK(data.vecCalib.at(0).vecSlots.size() == 4);              // 20261006 ZJH N ×（1 + 1）
    REQUIRE(data.vecSearch.size() >= 1);
    const AlignSearchData& sd = data.vecSearch.at(0);
    REQUIRE(sd.vecEx.size() == 2);                                 // 20261006 ZJH 1 + 扩展数
    REQUIRE(sd.vecEx[1].vecTarget.size() == 2);
    CHECK(sd.vecEx[1].vecTarget[0].bValid);
    CHECK(sd.vecEx[1].vecTarget[0].coord.vPos.dX == 321.5);
    CHECK(sd.vecEx[1].vecTarget[0].axisPlatform.dY == -2.25);
    CHECK_FALSE(sd.vecEx[0].vecTarget[0].bValid);                  // 20261006 ZJH 文件里没有的组保持空
    REQUIRE(sd.vecMultiTarget.size() == kBvMultiTargetMax);
    CHECK(sd.vecMultiTarget[2].bOk);
    CHECK_FALSE(sd.vecMultiTarget[0].bOk);
    REQUIRE(sd.vecMultiTarget[2].vecTarget.size() == 2);
    CHECK(sd.vecMultiTarget[2].vecTarget[1].coord.vPos.dX == 900.5);
    CHECK_FALSE(sd.extra.contains(QStringLiteral("ProducetMultiExTarget1")));   // 20261006 ZJH 读掉了，不再原样留着
    CHECK_FALSE(sd.extra.contains(QStringLiteral("MutiTargetResult2")));
    // 20261006 ZJH 分区域补偿开着、行数 0（BV 运行时除零）：拒绝导入并点名
    Fixture fx2;
    replaceFirst(fx2.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<AlignOffsetByArea><Enable>0</Enable><AreaRowNum>1</AreaRowNum>"),
                 QStringLiteral("<AlignOffsetByArea><Enable>1</Enable><AreaRowNum>0</AreaRowNum>"));
    BvImportResult res2;
    QString strErr2;
    CHECK_FALSE(runImport(fx2.strRoot, &res2, &strErr2, true));
    CHECK(strErr2.contains(QStringLiteral("AlignOffsetByArea")));
}

TEST_CASE("P2-2b S-CFG-09 BV 导入：跨 PC 目标（TargetInfoCommunicationModeInDifferentPC）与手动选点三项放行并读成有类型字段；跨 PC 模式越出 0..2 拒绝并点名") {
    Fixture fx;                                                                  // 20261006 ZJH 夹具副本
    replaceFirst(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<BenchTarget>1</BenchTarget>"),
                 QStringLiteral("<BenchTarget>1</BenchTarget><TargetInfoCommunicationModeInDifferentPC>2</TargetInfoCommunicationModeInDifferentPC>"
                                "<ManualAfTarSearchFail>1</ManualAfTarSearchFail><ManualAfObjSearchFail>1</ManualAfObjSearchFail>"
                                "<SetVisionManualSearchToPLC>1</SetVisionManualSearchToPLC>"));
    BvImportResult res;
    QString strErr;
    const bool bOk = runImport(fx.strRoot, &res, &strErr);                       // 20261006 ZJH 不放行不支持项：必须照样导得进
    INFO("报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
    REQUIRE(bOk);
    REQUIRE(res.config.vecWorkstations.size() == 1);
    const AlignPlatformOptions& o = res.config.vecWorkstations.at(0).options;
    CHECK(o.nTarInfoCommModeInDiffPc == 2);
    CHECK(o.bManualAfTarSearchFail);
    CHECK(o.bManualAfObjSearchFail);
    CHECK(o.bSetVisionManualSearchToPlc);
    CHECK(o.nManualPickTimeoutMs == 60000);                                      // 20261006 ZJH BV 没有这一项：取 Quartz 缺省
    CHECK(res.report.count(BvImportItemKind::Unsupported) == 0);
    CHECK_FALSE(res.config.vecWorkstations.at(0).extra.contains(QStringLiteral("bvUnsupported")));
    // 20261006 ZJH 越界值：拒绝并点名（BV 按 0 走，导入后会让现场误以为开着跨 PC）
    Fixture fx2;
    replaceFirst(fx2.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<BenchTarget>1</BenchTarget>"),
                 QStringLiteral("<BenchTarget>1</BenchTarget><TargetInfoCommunicationModeInDifferentPC>3</TargetInfoCommunicationModeInDifferentPC>"));
    BvImportResult res2;
    QString strErr2;
    CHECK_FALSE(runImport(fx2.strRoot, &res2, &strErr2, true));
    CHECK(strErr2.contains(QStringLiteral("TargetInfoCommunicationModeInDifferentPC")));
}

TEST_CASE("P2-3 S-PIX-09 07 §6 BV 导入：VObjectEnable / VObjectOffset / ProductPositionVirtualInfo 读成有类型字段（偏移表按 N·(1+扩展数) 补零、"
          "缺的项为 0）；位置虚拟总开关读成 positionVirtualMode；虚拟对象开着不再判不支持；位置虚拟模式越出 0..3、缺键拒绝并点名") {
    const QString strJob = QStringLiteral("WS0/Jobs/001/Job.xml");               // 20261006 ZJH 品种 001
    const QString strWs = QStringLiteral("WS0/WorkStationConfig.xml");           // 20261006 ZJH 平台选项
    {
        Fixture fx;   // 20261006 ZJH 虚拟对象开、只写 Offset1（Offset0 缺：按 0）、位置虚拟品种开（平台关：只标记）
        replaceFirst(fx.p(strJob), QStringLiteral("<VObjectEnable>0</VObjectEnable><VObjectPatNum>2</VObjectPatNum>"),
                     QStringLiteral("<VObjectEnable>1</VObjectEnable><VObjectPatNum>2</VObjectPatNum>"
                                    "<VObjectOffset><Offset1><X>-8.201499</X><Y>-8.317946</Y><D>0.000000</D><Extra>7</Extra></Offset1></VObjectOffset>"));
        replaceFirst(fx.p(strJob), QStringLiteral("<ObjectPositionVirtualMode>0</ObjectPositionVirtualMode><TargetPositionVirtualMode>0</TargetPositionVirtualMode>"),
                     QStringLiteral("<ObjectPositionVirtualMode>2</ObjectPositionVirtualMode><TargetPositionVirtualMode>3</TargetPositionVirtualMode>"));
        // 20261007 ZJH P2-5b D-175：平台选项 ShowVirtualObjectTemplate 关着时使能按 BV 稳态导成 0——这条用例看的是字段读取，把平台选项打开
        replaceFirst(fx.p(strWs), QStringLiteral("<ShowBend>0</ShowBend>"),
                     QStringLiteral("<ShowBend>0</ShowBend>\n<ShowVirtualObjectTemplate>1</ShowVirtualObjectTemplate>"));
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));                           // 20261006 ZJH 缺省（不放行）也能导
        CHECK(res.report.count(BvImportItemKind::Unsupported) == 0);
        REQUIRE(res.vecData.size() == 1);
        REQUIRE(res.vecData.at(0).products.vecProducts.size() >= 1);
        const AlignProduct& p = res.vecData.at(0).products.vecProducts.at(0);
        CHECK(p.bVirtualObjectEnable);
        REQUIRE(p.vecVirtualObjectOffset.size() == 2);                           // 20261006 ZJH N = 2、没开扩展：2 项
        CHECK(p.vecVirtualObjectOffset.at(0).dX == 0.0);                         // 20261006 ZJH 缺的 Offset0 按 0
        CHECK(p.vecVirtualObjectOffset.at(1).dX == -8.201499);
        CHECK(p.vecVirtualObjectOffset.at(1).dY == -8.317946);
        CHECK(p.positionVirtual.nObjectMode == 2);
        CHECK(p.positionVirtual.nTargetMode == 3);
        CHECK_FALSE(p.positionVirtual.bObjectEnable);
        CHECK_FALSE(p.extra.contains(QStringLiteral("bvUnsupported")));
        const QJsonObject oBv = p.extra.value(QStringLiteral("bvAlignParam")).toObject();   // 20261006 ZJH 原样部分
        CHECK_FALSE(oBv.contains(QStringLiteral("VObjectEnable")));             // 20261006 ZJH 有类型成员，不再原样留
        CHECK_FALSE(oBv.contains(QStringLiteral("ProductPositionVirtualInfo")));
        CHECK(oBv.value(QStringLiteral("VObjectOffset")).toObject().value(QStringLiteral("Offset1")).toObject().contains(QStringLiteral("Extra")));   // 20261006 ZJH 多出来的键原样
        CHECK_FALSE(res.config.vecWorkstations.at(0).options.bPositionVirtualMode);
    }
    {
        Fixture fx;   // 20261006 ZJH 位置虚拟模式 4：越界拒绝并点名
        replaceFirst(fx.p(strJob), QStringLiteral("<TargetPositionVirtualMode>0</TargetPositionVirtualMode>"),
                     QStringLiteral("<TargetPositionVirtualMode>4</TargetPositionVirtualMode>"));
        BvImportResult res;
        QString strErr;
        CHECK_FALSE(runImport(fx.strRoot, &res, &strErr));
        INFO("报错：", s(strErr));
        CHECK(strErr.contains(QStringLiteral("TargetPositionVirtualMode")));
    }
    {
        Fixture fx;   // 20261006 ZJH 缺 ObjectPositionVirtualMode：BV goto LoadFailed，拒绝并点名
        replaceFirst(fx.p(strJob), QStringLiteral("<ObjectPositionVirtualMode>0</ObjectPositionVirtualMode>"), QString());
        BvImportResult res;
        QString strErr;
        CHECK_FALSE(runImport(fx.strRoot, &res, &strErr));
        INFO("报错：", s(strErr));
        CHECK(strErr.contains(QStringLiteral("ObjectPositionVirtualMode")));
    }
    {
        Fixture fx;   // 20261006 ZJH 位置虚拟总开关：读成有类型字段（不分离工位告警）
        replaceFirst(fx.p(strWs), QStringLiteral("<EnableTargetAndObjectPositionVirtualMode>0</EnableTargetAndObjectPositionVirtualMode>"),
                     QStringLiteral("<EnableTargetAndObjectPositionVirtualMode>1</EnableTargetAndObjectPositionVirtualMode>"));
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        REQUIRE(res.config.vecWorkstations.size() == 1);
        CHECK(res.config.vecWorkstations.at(0).options.bPositionVirtualMode);
        CHECK_FALSE(res.config.vecWorkstations.at(0).options.extra.contains(QStringLiteral("EnableTargetAndObjectPositionVirtualMode")));
        CHECK(res.config.vecWorkstations.at(0).unsupportedReasons().isEmpty());
    }
}

TEST_CASE("P2-3 评审 m6 / P2-5b D-175 BV 导入：品种开了虚拟对象（VObjectEnable = 1）而平台选项 ShowVirtualObjectTemplate 关着（缺键按 0）——"
          "按 BV 稳态导成 0（BV GetVirtualObjectMarkEnable 把内存里的使能改成 0、之后存品种落盘 0）并告警点名；平台选项开着照 1 导、品种没开都不告警") {
    const QString strJob = QStringLiteral("WS0/Jobs/001/Job.xml");               // 20261007 ZJH 品种 001
    const QString strWs = QStringLiteral("WS0/WorkStationConfig.xml");           // 20261007 ZJH 平台选项
    struct Case {
        bool bVirtual;   // 20261007 ZJH 品种开虚拟对象
        bool bShow;      // 20261007 ZJH 平台选项 ShowVirtualObjectTemplate = 1
        bool bWarn;      // 20261007 ZJH 应告警
    };
    const Case aCases[] = {{true, false, true}, {true, true, false}, {false, false, false}};   // 20261007 ZJH 开 + 关 告警；开 + 开、不开 + 关 不告警
    // 20261007 ZJH 逐个组合
    for (const Case& c : aCases) {
        INFO("VObjectEnable=", c.bVirtual, " ShowVirtualObjectTemplate=", c.bShow);
        Fixture fx;                                                              // 20261007 ZJH 夹具副本（平台选项里没有 ShowVirtualObjectTemplate 键）
        // 20261007 ZJH 品种开虚拟对象
        if (c.bVirtual) {
            replaceFirst(fx.p(strJob), QStringLiteral("<VObjectEnable>0</VObjectEnable>"), QStringLiteral("<VObjectEnable>1</VObjectEnable>"));
        }
        // 20261007 ZJH 平台选项加 ShowVirtualObjectTemplate = 1
        if (c.bShow) {
            replaceFirst(fx.p(strWs), QStringLiteral("<ShowBend>0</ShowBend>"),
                         QStringLiteral("<ShowBend>0</ShowBend>\n<ShowVirtualObjectTemplate>1</ShowVirtualObjectTemplate>"));
        }
        BvImportResult res;                                                      // 20261007 ZJH 导入结果
        QString strErr;                                                          // 20261007 ZJH 失败原因
        INFO("报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));                           // 20261007 ZJH 只告警，照导
        CHECK(res.report.hasCode(BvImportItemKind::Warning, QStringLiteral("ShowVirtualObjectTemplate"), QStringLiteral("WS0/Jobs/001")) == c.bWarn);   // 20261007 ZJH 告警点名在品种 001
        REQUIRE(res.vecData.size() == 1);
        REQUIRE(res.vecData.at(0).products.vecProducts.size() >= 1);
        // 20261007 ZJH P2-5b D-175 主会话裁定：有效值 = VObjectEnable ∧ ShowVirtualObjectTemplate（BV 运行页刷新即关掉，与 BV 稳态一致）
        CHECK(res.vecData.at(0).products.vecProducts.at(0).bVirtualObjectEnable == (c.bVirtual && c.bShow));
    }
}

TEST_CASE("P2-3 评审 m7 BV 导入：CalibTargetMark* 四键只在目标对象分离工位读（BV LoadProductDataInfo 关联模板段只在 m_bTargetObjectCamSeparate 时读）——"
          "不分离工位开着关联标定不判不支持（原值原样留着）、四键缺了也照导") {
    const QString strJob = QStringLiteral("WS0/Jobs/001/Job.xml");               // 20261007 ZJH 品种 001
    {
        Fixture fx;   // 20261007 ZJH 不分离 + 关联标定开着：BV 不读，照导（修前误报不支持）
        replaceAll(fx.p(strJob), QStringLiteral("<CalibTargetMarkEnable>0</CalibTargetMarkEnable>"), QStringLiteral("<CalibTargetMarkEnable>1</CalibTargetMarkEnable>"));
        BvImportResult res;                                                      // 20261007 ZJH 导入结果
        QString strErr;                                                          // 20261007 ZJH 失败原因
        INFO("报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));                           // 20261007 ZJH 不放行不支持项也导得进
        CHECK(res.report.count(BvImportItemKind::Unsupported) == 0);             // 20261007 ZJH 没有不支持项
        REQUIRE(res.vecData.size() == 1);
        REQUIRE(res.vecData.at(0).products.vecProducts.size() >= 1);
        CHECK_FALSE(res.vecData.at(0).products.vecProducts.at(0).extra.contains(QStringLiteral("bvUnsupported")));
        const QJsonObject oBv = res.vecData.at(0).products.vecProducts.at(0).extra.value(QStringLiteral("bvAlignParam")).toObject();   // 20261007 ZJH 原样部分
        CHECK(oBv.value(QStringLiteral("CalibTargetMarkEnable")).toString().trimmed() == QStringLiteral("1"));   // 20261007 ZJH 原值留着（存回 BV 不丢）
    }
    {
        Fixture fx;   // 20261007 ZJH 不分离 + 四键全缺：BV 不找，照导（修前按必需段拒绝）
        replaceFirst(fx.p(strJob), QStringLiteral("<CalibTargetMarkEnable>0</CalibTargetMarkEnable>"), QString());
        replaceFirst(fx.p(strJob), QStringLiteral("<CalibTargetMarkPatternMode>0</CalibTargetMarkPatternMode>"), QString());
        replaceFirst(fx.p(strJob), QStringLiteral("<CalibTargetDMCodeOutLineEnable>0</CalibTargetDMCodeOutLineEnable>"), QString());
        replaceFirst(fx.p(strJob), QStringLiteral("<CalibTargetDMCodeOutLinePercent>0.050000</CalibTargetDMCodeOutLinePercent>"), QString());
        BvImportResult res;                                                      // 20261007 ZJH 导入结果
        QString strErr;                                                          // 20261007 ZJH 失败原因
        INFO("报错：", s(strErr));
        CHECK(runImport(fx.strRoot, &res, &strErr));                             // 20261007 ZJH 照导（修前报 CalibTargetMarkEnable 缺失）
    }
    // 20261007 ZJH 分离工位那一支（开着判不支持、缺键拒绝）照旧，夹具只有不分离 2 位（分离要 ≥ 4 位、≥ 2 台相机，各文件按位置数成套改），这里不另造
}

TEST_CASE("P2-2b 评审 M7 R-088 BV 导入：系统级 TargetInDifferentComputer / ObjectInDifferentComputer 只标记、原值照导（BV 运行时不读，只界面层用）；"
          "引擎正常起，跨 PC 指令照常可用") {
    Fixture fx;                                                                  // 20261006 ZJH 夹具副本
    replaceFirst(fx.p(QStringLiteral("UserCustomPlatformInfo.xml")), QStringLiteral("<EnableGlue>0</EnableGlue>"),
                 QStringLiteral("<EnableGlue>0</EnableGlue><TargetInDifferentComputer>1</TargetInDifferentComputer>"
                                "<ObjectInDifferentComputer>1</ObjectInDifferentComputer>"));   // 20261006 ZJH 平台表两个分机开关
    replaceFirst(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<BenchTarget>1</BenchTarget>"),
                 QStringLiteral("<BenchTarget>1</BenchTarget><TargetInfoCommunicationModeInDifferentPC>2</TargetInfoCommunicationModeInDifferentPC>"));
    BvImportResult res;
    QString strErr;
    const bool bOk = runImport(fx.strRoot, &res, &strErr);                       // 20261006 ZJH 不放行不支持项：必须照样导得进（修前报不支持被拒）
    INFO("报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
    REQUIRE(bOk);
    CHECK(res.report.hasCode(BvImportItemKind::Marked, QStringLiteral("TargetInDifferentComputer")));
    CHECK(res.report.hasCode(BvImportItemKind::Marked, QStringLiteral("ObjectInDifferentComputer")));
    CHECK(res.report.count(BvImportItemKind::Unsupported) == 0);
    REQUIRE(res.config.vecWorkstations.size() == 1);
    const AlignWorkstationConfig& ws = res.config.vecWorkstations.at(0);
    CHECK_FALSE(ws.extra.contains(QStringLiteral("bvUnsupported")));
    const QJsonObject oRaw = ws.extra.value(QStringLiteral("bvPlatformTable")).toObject();   // 20261006 ZJH 平台表原值
    CHECK(oRaw.value(QStringLiteral("TargetInDifferentComputer")).toString() == QStringLiteral("1"));
    CHECK(oRaw.value(QStringLiteral("ObjectInDifferentComputer")).toString() == QStringLiteral("1"));
    // 20261006 ZJH 引擎：带着导入写下的工位 extra 与跨 PC 模式起得来，FGTP（拍目标写临时区）照常回成功
    quartz::test::AlignEngineRig rig;                                            // 20261006 ZJH 台架（不分离 2 位、假端口）
    rig.ws.extra = ws.extra;
    rig.ws.options.nTarInfoCommModeInDiffPc = ws.options.nTarInfoCommModeInDiffPc;
    QString strStart;
    const bool bStarted = rig.start(&strStart);
    INFO("启动：", s(strStart));
    REQUIRE(bStarted);
    const quartz::test::PlcReply r = rig.runCommand(93, {5});                    // 20261006 ZJH FGTP 码 4：全部位置
    REQUIRE(r.bDone);
    CHECK(r.nCode == 93);
    CHECK(r.nR == 0);
}

TEST_CASE("S-REG-01 S-REG-12 P2-2c BV 导入：单字模式（RegiterType=0）正常装配——照导为单字、不再记「P1 不执行」，也不算不支持") {
    Fixture fx;                                                                  // 20261005 ZJH 夹具副本
    replaceAll(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<RegiterType>1</RegiterType>"),
               QStringLiteral("<RegiterType>0</RegiterType>"));
    BvImportResult res;
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr));                              // 20261005 ZJH 不放行也能导
    REQUIRE(res.config.vecWorkstations.size() == 1);
    CHECK(res.config.vecWorkstations.at(0).comm.eRegMode == BvRegMode::SingleWord);
    CHECK_FALSE(res.report.hasCode(BvImportItemKind::Marked, QStringLiteral("RegiterType")));   // 20261006 ZJH P2-2c：单字已执行，不再标记
    CHECK(res.report.count(BvImportItemKind::Unsupported) == 0);
    // 20261006 ZJH 导入的单字工位写成方案 align 段再读回，字宽不丢（regType = 0）
    AlignConfig cfgBack;      // 20261006 ZJH 读回的
    QString strBackErr;       // 20261006 ZJH 读回的报错
    INFO("读回：", s(strBackErr));
    REQUIRE(AlignConfig::fromJson(res.config.toJson(), &cfgBack, &strBackErr));
    REQUIRE(cfgBack.vecWorkstations.size() == 1);
    CHECK(cfgBack.vecWorkstations.at(0).comm.eRegMode == BvRegMode::SingleWord);
}

TEST_CASE("PLAN-P1-3-3 BV 导入：协议号映射（65/62/34/64/36 与 EM 区）与通道 BV 口径；其余协议、ZF/ZR 区、发送延时、服务端套接字报不支持") {
    const QString strWs = QStringLiteral("WS0/WorkStationConfig.xml");           // 20261005 ZJH 工位配置
    // 20261005 ZJH ---- 能映射的 ----
    const struct {
        int nProto;            // 20261005 ZJH 协议号
        int nCommType;         // 20261005 ZJH 0 串口 / 1 网口
        int nArea;             // 20261005 ZJH RegDataTypeIndex
        const char* szTrans;   // 20261005 ZJH 期望传输
        const char* szProto;   // 20261005 ZJH 期望帧
        const char* szPrefix;  // 20261005 ZJH 期望区
    } aOk[] = {
        {65, 1, 0, "tcpClient", "pcLinkBv", "DM"},
        {65, 1, 1, "tcpClient", "pcLinkBv", "EM"},
        {62, 0, 0, "serial", "pcLinkBv", "DM"},
        {34, 1, 0, "tcpClient", "mc3e", "D"},
        {64, 1, 0, "tcpClient", "mc3e", "D"},
        {36, 1, 0, "udp", "mc3e", "D"},
    };
    for (const auto& c : aOk) {
        Fixture fx;                                                              // 20261005 ZJH 每例一份副本
        replaceAll(fx.p(strWs), QStringLiteral("<ProtocolType>65</ProtocolType>"), QStringLiteral("<ProtocolType>%1</ProtocolType>").arg(c.nProto));
        replaceAll(fx.p(strWs), QStringLiteral("<CommType>1</CommType>"), QStringLiteral("<CommType>%1</CommType>").arg(c.nCommType));
        replaceAll(fx.p(strWs), QStringLiteral("<RegDataTypeIndex>0</RegDataTypeIndex>"), QStringLiteral("<RegDataTypeIndex>%1</RegDataTypeIndex>").arg(c.nArea));
        BvImportResult res;
        QString strErr;
        INFO("协议 ", c.nProto, " 报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        const QJsonArray arr = res.comm.value(QStringLiteral("channels")).toArray();
        REQUIRE(arr.size() == 1);
        const QJsonObject ch = arr.at(0).toObject();
        CHECK(ch.value(QStringLiteral("transport")).toObject().value(QStringLiteral("type")).toString() == QString::fromLatin1(c.szTrans));
        CHECK(ch.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("type")).toString() == QString::fromLatin1(c.szProto));
        CHECK(ch.value(QStringLiteral("addrPrefix")).toString() == QString::fromLatin1(c.szPrefix));
        CHECK(ch.value(QStringLiteral("keepLinkOnTimeout")).toBool());           // 20261005 ZJH BV 口径三项
        CHECK(ch.value(QStringLiteral("reconnectIntervalMs")).toInt() == 1500);
        CHECK(ch.value(QStringLiteral("requestTimeoutMs")).toInt() == 800);
        if (c.nProto == 62) {                                                    // 20261005 ZJH 串口：COM 号 0 起 → COM3、偶校验、2 停止位、7 数据位、CRLF、开链路
            const QJsonObject tr = ch.value(QStringLiteral("transport")).toObject();
            CHECK(tr.value(QStringLiteral("port")).toString() == QStringLiteral("COM3"));
            CHECK(tr.value(QStringLiteral("baudRate")).toInt() == 38400);
            CHECK(tr.value(QStringLiteral("parity")).toString() == QStringLiteral("even"));
            CHECK(tr.value(QStringLiteral("stopBits")).toString() == QStringLiteral("2"));
            CHECK(tr.value(QStringLiteral("dataBits")).toInt() == 7);
            CHECK(ch.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("openLinkOnE1")).toBool());
            CHECK(ch.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("terminator")).toString() == QStringLiteral("CRLF"));
            REQUIRE(res.config.vecWorkstations.size() == 1);                     // 20261005 ZJH 取下标前确认长度
            CHECK(res.config.vecWorkstations.at(0).comm.nRegAddress == 500);     // 20261005 ZJH 基址取串口段
        } else if (c.nProto == 65) {                                             // 20261005 ZJH 网口上位链路不开链路
            CHECK_FALSE(ch.value(QStringLiteral("protocol")).toObject().value(QStringLiteral("openLinkOnE1")).toBool());
        }
        quartz::comm::CommConfig cc;                                             // 20261005 ZJH 04 通信要能接受
        QString strCommErr;
        INFO("CommConfig::fromJson：", s(strCommErr));
        CHECK(quartz::comm::CommConfig::fromJson(res.comm, &cc, &strCommErr));
    }
    // 20261005 ZJH ---- 报不支持的 ----
    const struct {
        const char* szFile;   // 20261005 ZJH 文件
        const char* szFrom;   // 20261005 ZJH 原文
        const char* szTo;     // 20261005 ZJH 新文
        const char* szCode;   // 20261005 ZJH 应点名的标识
    } aBad[] = {
        {"WS0/WorkStationConfig.xml", "<ProtocolType>65</ProtocolType>", "<ProtocolType>0</ProtocolType>", "ProtocolType"},
        {"WS0/WorkStationConfig.xml", "<RegDataTypeIndex>0</RegDataTypeIndex>", "<RegDataTypeIndex>2</RegDataTypeIndex>", "RegDataTypeIndex"},
        {"WS0/WorkStationConfig.xml", "<SocketType>1</SocketType>", "<SocketType>0</SocketType>", "SocketType"},
        {"WS0/WorkStationConfig.xml", "<CommType>1</CommType>", "<CommType>2</CommType>", "CommType"},
        {"Config.xml", "<CommDelay>0</CommDelay>", "<CommDelay>5</CommDelay>", "CommDelay"},
    };
    for (const auto& c : aBad) {
        Fixture fx;                                                              // 20261005 ZJH 每例一份副本
        replaceFirst(fx.p(QString::fromUtf8(c.szFile)), QString::fromUtf8(c.szFrom), QString::fromUtf8(c.szTo));
        BvImportResult res;
        QString strErr;
        INFO("用例：", std::string(c.szTo), " 报错：", s(strErr));
        CHECK_FALSE(runImport(fx.strRoot, &res, &strErr));                       // 20261005 ZJH 缺省拒绝
        CHECK(res.report.hasCode(BvImportItemKind::Unsupported, QString::fromUtf8(c.szCode)));
    }
    {
        Fixture fx;                                                              // 20261005 ZJH 34 的 ZR 区（R-008 样例没用到，不补映射）
        replaceAll(fx.p(strWs), QStringLiteral("<ProtocolType>65</ProtocolType>"), QStringLiteral("<ProtocolType>34</ProtocolType>"));
        replaceAll(fx.p(strWs), QStringLiteral("<RegDataTypeIndex>0</RegDataTypeIndex>"), QStringLiteral("<RegDataTypeIndex>1</RegDataTypeIndex>"));
        BvImportResult res;
        QString strErr;
        CHECK_FALSE(runImport(fx.strRoot, &res, &strErr));
        CHECK(res.report.hasCode(BvImportItemKind::Unsupported, QStringLiteral("RegDataTypeIndex")));
    }
}

namespace {

// 20261005 ZJH 夹具里再造一个 WS1（工位目录照抄、平台表加一行），WS1 基址 900（= WS0 的临时区，07-Q-03 的样例情形）
void addSecondWorkstation(const Fixture& fx) {
    copyTree(fx.p(QStringLiteral("WS0")), fx.p(QStringLiteral("WS1")));          // 20261005 ZJH 工位目录照抄
    replaceAll(fx.p(QStringLiteral("WS1/WorkStationConfig.xml")), QStringLiteral("<RegAddress>500</RegAddress>"),
               QStringLiteral("<RegAddress>900</RegAddress>"));                 // 20261005 ZJH WS1 基址 900
    const QString strTable = fx.p(QStringLiteral("UserCustomPlatformInfo.xml"));  // 20261005 ZJH 平台表加一行
    QString strText = readText(strTable);
    const qsizetype nBegin = strText.indexOf(QStringLiteral("<Platform0>"));
    const qsizetype nEnd = strText.indexOf(QStringLiteral("</Platform0>")) + QStringLiteral("</Platform0>").size();
    REQUIRE(nBegin >= 0);
    QString strRow1 = strText.mid(nBegin, nEnd - nBegin);
    strRow1.replace(QStringLiteral("Platform0>"), QStringLiteral("Platform1>")).replace(QStringLiteral("<PlatformIndex>0</PlatformIndex>"), QStringLiteral("<PlatformIndex>1</PlatformIndex>"));
    strText.insert(nEnd, QStringLiteral("\n") + strRow1);
    strText.replace(QStringLiteral("<PlatformNum>1</PlatformNum>"), QStringLiteral("<PlatformNum>2</PlatformNum>"));
    writeBytes(strTable, strText.toUtf8());
}

// 20261005 ZJH 报告里有没有 QZ-14 的寄存器区重叠告警
bool hasOverlapWarning(const BvImportReport& report) {
    for (const BvImportItem& item : report.items(BvImportItemKind::Warning)) {   // 20261005 ZJH 逐条告警
        if (item.strMessage.contains(QStringLiteral("QZ-14"))) {                 // 20261005 ZJH 命中
            return true;                                                         // 20261005 ZJH 有
        }
    }
    return false;   // 20261005 ZJH 没有
}

}  // namespace

TEST_CASE("S-CFG-11 / QZ-14 BV 导入：两个工位基址独立；缺省每工位一条通道（同 BV），可选同端点合并；寄存器区重叠按物理端点告警") {
    Fixture fx;                                                                  // 20261005 ZJH 夹具副本：再造一个 WS1
    addSecondWorkstation(fx);
    {
        BvImportResult res;                                                      // 20261005 ZJH 缺省：与 BV 一致，每个工位一条通道
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        REQUIRE(res.config.vecWorkstations.size() == 2);
        CHECK(res.config.vecWorkstations.at(0).comm.nRegAddress == 500);         // 20261005 ZJH 基址按工位独立（S-CFG-11）
        CHECK(res.config.vecWorkstations.at(1).comm.nRegAddress == 900);
        CHECK(res.config.vecWorkstations.at(1).strName == QStringLiteral("WS1"));
        CHECK(res.config.vecWorkstations.at(1).strDisplayName == QStringLiteral("工位2"));
        CHECK(res.config.vecWorkstations.at(1).nBvIndex == 1);
        CHECK(res.comm.value(QStringLiteral("channels")).toArray().size() == 2);  // 20261005 ZJH 每工位一条
        CHECK(res.config.vecWorkstations.at(0).comm.strChannel == QStringLiteral("bv_plc1"));
        CHECK(res.config.vecWorkstations.at(1).comm.strChannel == QStringLiteral("bv_plc2"));
        CHECK(hasOverlapWarning(res.report));                                    // 20261005 ZJH 通道不同、端点相同：重叠照样报（QZ-14、07-Q-03）
        CHECK_FALSE(hasItemAt(res.report, BvImportItemKind::Warning, QStringLiteral("bv_plc1")));   // 20261005 ZJH 没合并：没有合并提示
        REQUIRE(res.vecData.size() == 2);
    }
    {
        BvImportResult res;                                                      // 20261005 ZJH 选项合并：同端点一条通道（Quartz 形态）
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr, false, true));
        CHECK(res.comm.value(QStringLiteral("channels")).toArray().size() == 1);
        REQUIRE(res.config.vecWorkstations.size() == 2);
        CHECK(res.config.vecWorkstations.at(0).comm.strChannel == res.config.vecWorkstations.at(1).comm.strChannel);
        CHECK(hasItemAt(res.report, BvImportItemKind::Warning, QStringLiteral("bv_plc1")));   // 20261005 ZJH 提示与 BV 的形态差别
        CHECK(hasOverlapWarning(res.report));
    }
}

TEST_CASE("S-CFG-11 BV 导入：平台表 ShareCommEnable 同组的工位在 BV 里共用一条连接——缺省导入成一条通道；组内端点不一致报不支持") {
    Fixture fx;                                                                  // 20261005 ZJH 两个工位、同一共享组 0
    addSecondWorkstation(fx);
    const QString strTable = fx.p(QStringLiteral("UserCustomPlatformInfo.xml"));
    replaceAll(strTable, QStringLiteral("<ShareCommEnable>0</ShareCommEnable>"), QStringLiteral("<ShareCommEnable>1</ShareCommEnable>"));
    replaceAll(strTable, QStringLiteral("<ShareCommIndex>-1</ShareCommIndex>"), QStringLiteral("<ShareCommIndex>0</ShareCommIndex>"));
    {
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        CHECK(res.comm.value(QStringLiteral("channels")).toArray().size() == 1);  // 20261005 ZJH 共享组：一条
        REQUIRE(res.config.vecWorkstations.size() == 2);
        CHECK(res.config.vecWorkstations.at(0).comm.strChannel == res.config.vecWorkstations.at(1).comm.strChannel);
        CHECK(hasItemAt(res.report, BvImportItemKind::Imported, QStringLiteral("bv_plc1")));   // 20261005 ZJH 说明与 BV 一致（不是告警）
        CHECK(hasOverlapWarning(res.report));
    }
    replaceAll(fx.p(QStringLiteral("WS1/WorkStationConfig.xml")), QStringLiteral("<IPPort>8501</IPPort>"), QStringLiteral("<IPPort>8502</IPPort>"));   // 20261005 ZJH 组内端点不一致
    {
        BvImportResult res;
        QString strErr;
        CHECK_FALSE(runImport(fx.strRoot, &res, &strErr));
        INFO("报错：", s(strErr));
        CHECK(res.report.hasCode(BvImportItemKind::Unsupported, QStringLiteral("ShareCommEnable")));
    }
}

namespace {

// 20261005 ZJH 一棵目录的全部文件字节（相对路径 → 字节），比对「逐字节不变」用
QHash<QString, QByteArray> snapshotTree(const QString& strDir) {
    QHash<QString, QByteArray> map;                                              // 20261005 ZJH 结果
    QDirIterator it(strDir, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);   // 20261005 ZJH 递归
    while (it.hasNext()) {                                                       // 20261005 ZJH 逐个文件
        const QString strFile = it.next();                                       // 20261005 ZJH 路径
        map.insert(QDir(strDir).relativeFilePath(strFile), fileBytes(strFile));  // 20261005 ZJH 记字节
    }
    return map;   // 20261005 ZJH 返回
}

// 20261005 ZJH recipes 下 align/ 里某个保留名的路径
QString alignReserved(const QString& strRecipes, const char* szName) {
    return strRecipes + QStringLiteral("/align/") + QString::fromLatin1(szName);   // 20261005 ZJH 返回
}

// 20261005 ZJH 备份根下的批次目录（时间戳名）
QStringList backupBatches(const QString& strRecipes) {
    return QDir(alignReserved(strRecipes, kAlignImportBackupName)).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);   // 20261005 ZJH 返回
}

}  // namespace

TEST_CASE("S-RT-11 / PLAN-P1-3-4 BV 导入落盘：旁路写全再对换，AlignDataStore 读得回；被替换的旧整套留在备份；失败（含任一文件是更新版本）不覆盖现有数据") {
    Fixture fx;                                                                  // 20261005 ZJH 夹具副本
    BvImportResult res;
    QString strErr;
    REQUIRE(runImport(fx.strRoot, &res, &strErr));
    REQUIRE(res.config.vecWorkstations.size() == 1);
    QTemporaryDir recipes;                                                       // 20261005 ZJH 一次性 recipes 目录（不碰现场）
    REQUIRE(recipes.isValid());
    INFO("报错：", s(strErr));
    const QVector<BvExistingStore> vecNone = BvConfigImporter::existingStores(res, recipes.path());   // 20261005 ZJH 第一次：没有现有数据
    REQUIRE(vecNone.size() == 1);
    CHECK_FALSE(vecNone.at(0).bExists);
    BvCommitOutcome outcome;                                                     // 20261005 ZJH 落盘结果
    REQUIRE(BvConfigImporter::commit(res, recipes.path(), &strErr, &outcome));   // 20261005 ZJH 落盘
    CHECK(outcome.lstCreated == QStringList{QStringLiteral("WS0")});             // 20261005 ZJH 新建
    CHECK(outcome.lstReplaced.isEmpty());
    CHECK(outcome.strBackupDir.isEmpty());                                       // 20261005 ZJH 没有旧数据要备份
    const QString strWsDir = AlignDataStore::dirFor(recipes.path(), QStringLiteral("WS0"));   // 20261005 ZJH 工位数据目录
    {
        AlignDataStore store(strWsDir, res.config.vecWorkstations.at(0).storeShape());   // 20261005 ZJH 读回
        QStringList lstWarn;
        REQUIRE(store.load(&strErr, &lstWarn));
        CHECK(store.productCount() == 3);
        CHECK(store.currentIndex() == 1);
        REQUIRE(store.calib(0) != nullptr);
        REQUIRE(store.calib(0)->vecSlots.size() == 2);
        CHECK(store.calib(0)->vecSlots.at(0).info.h.arrH[0] == 0.0501);
        REQUIRE(res.vecData.size() == 1);
        CHECK(bytesOf(store.products()->toJson()) == bytesOf(res.vecData.at(0).products.toJson()));   // 20261005 ZJH 落盘恒等
    }
    CHECK_FALSE(QFileInfo::exists(alignReserved(recipes.path(), kAlignImportStagingName)));   // 20261005 ZJH 不留旁路
    CHECK_FALSE(QFileInfo::exists(alignReserved(recipes.path(), kAlignImportJournalName)));   // 20261005 ZJH 不留日志
    CHECK_FALSE(QFileInfo::exists(strWsDir + QStringLiteral(".old")));
    // 20261005 ZJH 第二次之前：界面能列出「将替换的现有数据」
    const QVector<BvExistingStore> vecExisting = BvConfigImporter::existingStores(res, recipes.path());
    REQUIRE(vecExisting.size() == 1);
    CHECK(vecExisting.at(0).bExists);
    CHECK_FALSE(vecExisting.at(0).bLink);
    CHECK(vecExisting.at(0).nProducts == 3);
    CHECK(vecExisting.at(0).nCalibFiles == 3);                                   // 20261005 ZJH 每品种一份标定文件
    CHECK(vecExisting.at(0).nNewestVersion == kAlignDataFormatVersion);
    // 20261005 ZJH 记下现有数据的全部字节，之后的失败都不能改动它
    QHash<QString, QByteArray> mapBefore = snapshotTree(strWsDir);
    REQUIRE(!mapBefore.isEmpty());
    BvImportResult resChanged = res;                                             // 20261005 ZJH 换一份内容（品种名不同）
    REQUIRE(resChanged.vecData.size() == 1);
    REQUIRE(resChanged.vecData.at(0).products.vecProducts.size() >= 1);
    resChanged.vecData[0].products.vecProducts[0].strName = QStringLiteral("改过的名字");   // i18n: skip
    {
        // 20261005 ZJH 旁路根里残留一个被打开的文件：清不掉旁路 → 不落盘（QFile 打开不带共享删除，Windows 上删不掉）
        const QString strBlocker = alignReserved(recipes.path(), kAlignImportStagingName) + QStringLiteral("/blocker.txt");
        writeBytes(strBlocker, QByteArray("busy"));
        QFile fBusy(strBlocker);
        REQUIRE(fBusy.open(QIODevice::ReadOnly));
        QString strCommitErr;
        CHECK_FALSE(BvConfigImporter::commit(resChanged, recipes.path(), &strCommitErr));
        INFO("报错：", s(strCommitErr));
        CHECK(strCommitErr.contains(QStringLiteral("未落盘")));                  // i18n: skip
        CHECK(snapshotTree(strWsDir) == mapBefore);
        fBusy.close();
        REQUIRE(alignRemoveTree(alignReserved(recipes.path(), kAlignImportStagingName), &strCommitErr));
    }
    {
        // 20261005 ZJH 只有一份标定文件是更新版本的程序存的（products.json 仍是本版本）：整套替换同样拒绝、点名到那个文件
        const QString strCalib = strWsDir + QStringLiteral("/calib/001.json");
        const QByteArray bytesOrig = fileBytes(strCalib);
        QJsonObject o = QJsonDocument::fromJson(bytesOrig).object();
        o.insert(QStringLiteral("version"), 99);
        writeBytes(strCalib, QJsonDocument(o).toJson());
        mapBefore.insert(QStringLiteral("calib/001.json"), fileBytes(strCalib));   // 20261005 ZJH 这是新的「现有」
        QString strCommitErr;
        CHECK_FALSE(BvConfigImporter::commit(resChanged, recipes.path(), &strCommitErr));
        INFO("报错：", s(strCommitErr));
        CHECK(strCommitErr.contains(QStringLiteral("99")));
        CHECK(strCommitErr.contains(QStringLiteral("001.json")));
        CHECK(snapshotTree(strWsDir) == mapBefore);
        CHECK_FALSE(AlignDataStore::writeAll(strWsDir, res.config.vecWorkstations.at(0).storeShape(), resChanged.vecData.at(0), &strCommitErr));   // 20261005 ZJH 整套写同口径
        CHECK(strCommitErr.contains(QStringLiteral("001.json")));
        CHECK(snapshotTree(strWsDir) == mapBefore);
        writeBytes(strCalib, bytesOrig);                                         // 20261005 ZJH 还原
        mapBefore.insert(QStringLiteral("calib/001.json"), bytesOrig);
    }
    {
        // 20261005 ZJH 品种表是更新版本存的：拒绝、不动
        const QString strProducts = strWsDir + QStringLiteral("/products.json");
        const QByteArray bytesOrig = fileBytes(strProducts);
        QJsonObject o = QJsonDocument::fromJson(bytesOrig).object();
        o.insert(QStringLiteral("version"), 99);
        writeBytes(strProducts, QJsonDocument(o).toJson());
        mapBefore.insert(QStringLiteral("products.json"), fileBytes(strProducts));
        QString strCommitErr;
        CHECK_FALSE(BvConfigImporter::commit(resChanged, recipes.path(), &strCommitErr));
        CHECK(strCommitErr.contains(QStringLiteral("99")));
        CHECK(snapshotTree(strWsDir) == mapBefore);
        writeBytes(strProducts, bytesOrig);                                      // 20261005 ZJH 还原
        mapBefore.insert(QStringLiteral("products.json"), bytesOrig);
    }
    {
        // 20261005 ZJH 正常再导一次：整套换成新的，旧整套原样留在备份里
        QString strCommitErr;
        BvCommitOutcome outcome2;
        REQUIRE(BvConfigImporter::commit(resChanged, recipes.path(), &strCommitErr, &outcome2));
        CHECK(outcome2.lstReplaced == QStringList{QStringLiteral("WS0")});
        CHECK(outcome2.lstCreated.isEmpty());
        REQUIRE_FALSE(outcome2.strBackupDir.isEmpty());
        CHECK(snapshotTree(outcome2.strBackupDir + QStringLiteral("/WS0")) == mapBefore);   // 20261005 ZJH 旧整套逐字节留着（误导入可以找回）
        AlignDataStore store(strWsDir, res.config.vecWorkstations.at(0).storeShape());
        REQUIRE(store.load(&strCommitErr));
        REQUIRE(store.products()->vecProducts.size() >= 1);
        CHECK(store.products()->vecProducts.at(0).strName == QStringLiteral("改过的名字"));   // i18n: skip
        CHECK_FALSE(QFileInfo::exists(alignReserved(recipes.path(), kAlignImportJournalName)));
        CHECK_FALSE(QFileInfo::exists(alignReserved(recipes.path(), kAlignImportStagingName)));
    }
    {
        // 20261005 ZJH 备份只留最近 kBvImportBackupKeep 份
        for (int i = 0; i < kBvImportBackupKeep + 2; ++i) {
            QString strCommitErr;
            INFO("第 ", i, " 次：", s(strCommitErr));
            REQUIRE(BvConfigImporter::commit(resChanged, recipes.path(), &strCommitErr));
        }
        CHECK(backupBatches(recipes.path()).size() == kBvImportBackupKeep);
    }
}

TEST_CASE("S-RT-11 BV 导入落盘：第二个工位改名失败（目录里有文件被打开）时整批回滚——第一个工位恢复原样，不留日志、旁路与空备份") {
    Fixture fx;                                                                  // 20261005 ZJH 两个工位
    addSecondWorkstation(fx);
    BvImportResult res;
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr));
    REQUIRE(res.config.vecWorkstations.size() == 2);
    QTemporaryDir recipes;
    REQUIRE(recipes.isValid());
    REQUIRE(BvConfigImporter::commit(res, recipes.path(), &strErr));             // 20261005 ZJH 先落一套「现有数据」
    const QString strWs0 = AlignDataStore::dirFor(recipes.path(), QStringLiteral("WS0"));
    const QString strWs1 = AlignDataStore::dirFor(recipes.path(), QStringLiteral("WS1"));
    const QHash<QString, QByteArray> map0 = snapshotTree(strWs0);                // 20261005 ZJH 两个工位的现有字节
    const QHash<QString, QByteArray> map1 = snapshotTree(strWs1);
    REQUIRE(!map0.isEmpty());
    REQUIRE(!map1.isEmpty());
    BvImportResult resChanged = res;                                             // 20261005 ZJH 新内容
    REQUIRE(resChanged.vecData.size() == 2);
    REQUIRE(resChanged.vecData.at(0).products.vecProducts.size() >= 1);
    resChanged.vecData[0].products.vecProducts[0].strName = QStringLiteral("新名字0");   // i18n: skip
    QFile fBusy(strWs1 + QStringLiteral("/products.json"));                      // 20261005 ZJH WS1 里有文件被打开：整个目录改不了名
    REQUIRE(fBusy.open(QIODevice::ReadOnly));
    QString strCommitErr;
    CHECK_FALSE(BvConfigImporter::commit(resChanged, recipes.path(), &strCommitErr));
    fBusy.close();
    INFO("报错：", s(strCommitErr));
    CHECK(strCommitErr.contains(QStringLiteral("已整批回滚")));                  // i18n: skip
    CHECK(snapshotTree(strWs0) == map0);                                         // 20261005 ZJH WS0 已换过又换回：逐字节原样
    CHECK(snapshotTree(strWs1) == map1);
    CHECK_FALSE(QFileInfo::exists(alignReserved(recipes.path(), kAlignImportJournalName)));   // 20261005 ZJH 日志删了
    CHECK_FALSE(QFileInfo::exists(alignReserved(recipes.path(), kAlignImportStagingName)));   // 20261005 ZJH 旁路清了
    CHECK(backupBatches(recipes.path()).isEmpty());                              // 20261005 ZJH 空备份批次删了
    AlignDataStore store0(strWs0, res.config.vecWorkstations.at(0).storeShape());   // 20261005 ZJH 照常加载
    REQUIRE(store0.load(&strCommitErr));
    REQUIRE(store0.products()->vecProducts.size() >= 1);
    CHECK(store0.products()->vecProducts.at(0).strName != QStringLiteral("新名字0"));   // i18n: skip
}

TEST_CASE("S-RT-11 BV 导入落盘：进程死在对换途中（日志在、WS0 已换新、WS1 旧整套在备份而正式目录不在）——load 拒绝加载，恢复后整批回滚到导入前") {
    Fixture fx;                                                                  // 20261005 ZJH 两个工位
    addSecondWorkstation(fx);
    BvImportResult res;
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr));
    REQUIRE(res.config.vecWorkstations.size() == 2);
    QTemporaryDir recipes;
    REQUIRE(recipes.isValid());
    REQUIRE(BvConfigImporter::commit(res, recipes.path(), &strErr));             // 20261005 ZJH 导入前的「现有数据」
    const QString strWs0 = AlignDataStore::dirFor(recipes.path(), QStringLiteral("WS0"));
    const QString strWs1 = AlignDataStore::dirFor(recipes.path(), QStringLiteral("WS1"));
    const QHash<QString, QByteArray> map0 = snapshotTree(strWs0);
    const QHash<QString, QByteArray> map1 = snapshotTree(strWs1);
    // 20261005 ZJH 造中断现场：WS0 旧整套进备份、正式目录是半套新数据；WS1 旧整套进备份、新整套还没就位
    const QString strStamp = QStringLiteral("20991231-235959-000");
    const QString strBackup = alignReserved(recipes.path(), kAlignImportBackupName) + QLatin1Char('/') + strStamp;
    REQUIRE(QDir().mkpath(strBackup));
    REQUIRE(QDir().rename(strWs0, strBackup + QStringLiteral("/WS0")));
    writeBytes(strWs0 + QStringLiteral("/products.json"), QByteArray("{ half new"));
    REQUIRE(QDir().rename(strWs1, strBackup + QStringLiteral("/WS1")));
    QJsonObject oJournal;                                                        // 20261005 ZJH 对换日志
    oJournal.insert(QStringLiteral("version"), 1);
    oJournal.insert(QStringLiteral("kind"), QString::fromLatin1(kAlignKindImportJournal));
    oJournal.insert(QStringLiteral("state"), QString::fromLatin1(kAlignJournalStateSwapping));
    oJournal.insert(QStringLiteral("stamp"), strStamp);
    oJournal.insert(QStringLiteral("entries"), QJsonArray{QJsonObject{{QStringLiteral("name"), QStringLiteral("WS0")}, {QStringLiteral("hadOld"), true}},
                                                          QJsonObject{{QStringLiteral("name"), QStringLiteral("WS1")}, {QStringLiteral("hadOld"), true}}});
    writeBytes(alignReserved(recipes.path(), kAlignImportJournalName), QJsonDocument(oJournal).toJson());
    {
        AlignDataStore store(strWs0, res.config.vecWorkstations.at(0).storeShape());   // 20261005 ZJH 日志在：拒绝加载（数据可能新旧混合）
        QString strLoadErr;
        CHECK_FALSE(store.load(&strLoadErr));
        INFO("报错：", s(strLoadErr));
        CHECK(strLoadErr.contains(QString::fromLatin1(kAlignImportJournalName)));
        CHECK_FALSE(store.ensureProductCount(3, &strLoadErr));                   // 20261005 ZJH 加载失败：拒写
    }
    QStringList lstWarn;                                                         // 20261005 ZJH 恢复
    QString strRecoverErr;
    REQUIRE(BvConfigImporter::recoverInterruptedCommit(recipes.path(), &lstWarn, &strRecoverErr));
    CHECK(lstWarn.size() == 1);
    CHECK(snapshotTree(strWs0) == map0);                                         // 20261005 ZJH 两个工位都回到导入前
    CHECK(snapshotTree(strWs1) == map1);
    CHECK_FALSE(QFileInfo::exists(alignReserved(recipes.path(), kAlignImportJournalName)));
    CHECK_FALSE(QFileInfo::exists(strBackup));                                   // 20261005 ZJH 空备份批次删了
    AlignDataStore store(strWs1, res.config.vecWorkstations.at(1).storeShape());
    CHECK(store.load(&strRecoverErr));                                           // 20261005 ZJH 照常加载
    // 20261005 ZJH 「已完成」状态的日志（commit 删日志失败时留下的）：数据完整，加载放行，恢复只删日志
    oJournal.insert(QStringLiteral("state"), QString::fromLatin1(kAlignJournalStateCommitted));
    writeBytes(alignReserved(recipes.path(), kAlignImportJournalName), QJsonDocument(oJournal).toJson());
    CHECK(store.load(&strRecoverErr));
    REQUIRE(BvConfigImporter::recoverInterruptedCommit(recipes.path(), &lstWarn, &strRecoverErr));
    CHECK_FALSE(QFileInfo::exists(alignReserved(recipes.path(), kAlignImportJournalName)));
    CHECK(snapshotTree(strWs0) == map0);
}

TEST_CASE("S-RT-11 BV 导入落盘：工位目录是联接点（mklink /J）时拒绝整套替换，链接目标里的文件一个不动") {
    Fixture fx;
    BvImportResult res;
    QString strErr;
    REQUIRE(runImport(fx.strRoot, &res, &strErr));
    QTemporaryDir recipes;
    REQUIRE(recipes.isValid());
    const QString strShared = recipes.path() + QStringLiteral("/shared_ws0");    // 20261005 ZJH 链接目标（模拟别处的共享数据）
    writeBytes(strShared + QStringLiteral("/other_machine_note.txt"), QByteArray("keep"));
    REQUIRE(QDir().mkpath(recipes.path() + QStringLiteral("/align")));
    const QString strLink = AlignDataStore::dirFor(recipes.path(), QStringLiteral("WS0"));   // 20261005 ZJH align/WS0 → shared_ws0
    const int nMk = QProcess::execute(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"),
                                                              QDir::toNativeSeparators(strLink), QDir::toNativeSeparators(strShared)});
    if (nMk != 0 || !QFileInfo(strLink).isJunction()) {                          // 20261005 ZJH 本机建不出联接点：这一条跳过
        MESSAGE("本机建不出联接点（mklink /J 失败），跳过");                       // i18n: skip
        return;
    }
    const QVector<BvExistingStore> vec = BvConfigImporter::existingStores(res, recipes.path());
    REQUIRE(vec.size() == 1);
    CHECK(vec.at(0).bLink);
    QString strCommitErr;
    CHECK_FALSE(BvConfigImporter::commit(res, recipes.path(), &strCommitErr));
    INFO("报错：", s(strCommitErr));
    CHECK(strCommitErr.contains(QStringLiteral("联接点")));                      // i18n: skip
    CHECK(QFileInfo(strLink).isJunction());                                      // 20261005 ZJH 链接还在
    CHECK(fileBytes(strShared + QStringLiteral("/other_machine_note.txt")) == QByteArray("keep"));   // 20261005 ZJH 目标里的文件没被删
    REQUIRE(res.config.vecWorkstations.size() == 1);
    REQUIRE(res.vecData.size() == 1);
    CHECK_FALSE(AlignDataStore::writeAll(strLink, res.config.vecWorkstations.at(0).storeShape(), res.vecData.at(0), &strCommitErr));   // 20261005 ZJH 整套写同样拒绝
    CHECK(fileBytes(strShared + QStringLiteral("/other_machine_note.txt")) == QByteArray("keep"));
    // 20261005 ZJH 删一棵含联接点的树：只删链接本身，不钻进去
    const QString strTree = recipes.path() + QStringLiteral("/tree");
    writeBytes(strTree + QStringLiteral("/a.txt"), QByteArray("a"));
    const int nMk2 = QProcess::execute(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"),
                                                               QDir::toNativeSeparators(strTree + QStringLiteral("/jct")), QDir::toNativeSeparators(strShared)});
    REQUIRE(nMk2 == 0);
    REQUIRE(alignRemoveTree(strTree, &strCommitErr));
    CHECK_FALSE(QFileInfo::exists(strTree));
    CHECK(fileBytes(strShared + QStringLiteral("/other_machine_note.txt")) == QByteArray("keep"));
    QDir().rmdir(strLink);                                                       // 20261005 ZJH 用例收尾：先删链接，免得 QTemporaryDir 析构钻进去
}

TEST_CASE("S-CFG-07 / C-10 BV 导入：CheckModeOnly 键在即真（值 0 也算），缺键为假并告警") {
    Fixture fx;                                                                  // 20261005 ZJH 夹具里 CheckModeOnly = 0
    replaceAll(fx.p(QStringLiteral("Config.xml")), QStringLiteral("<CheckModeOnly>0</CheckModeOnly>\n"), QString());
    BvImportResult res;
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr));
    CHECK_FALSE(res.config.system.bCheckModeOnly);                               // 20261005 ZJH 缺键：假
    CHECK(hasItemAt(res.report, BvImportItemKind::Warning, QStringLiteral("Config/CheckModeOnly")));
}

TEST_CASE("P2-5b S-CFG-19 UI-17 BV 导入：Config.xml 的 Change2um 读成系统级 change2um（μm 显示，非 0 即真）；缺键为假；读过的键不再留在 bvConfig 原文里") {
    {
        Fixture fx;                                                              // 20261007 ZJH 夹具没有 Change2um
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        CHECK_FALSE(res.config.system.bChange2um);                               // 20261007 ZJH 缺键：结构缺省 0
    }
    Fixture fx;                                                                  // 20261007 ZJH 加上 Change2um = 1
    replaceAll(fx.p(QStringLiteral("Config.xml")), QStringLiteral("<CheckModeOnly>0</CheckModeOnly>\n"),
               QStringLiteral("<CheckModeOnly>0</CheckModeOnly>\n<Change2um>1</Change2um>\n"));
    BvImportResult res;
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr));
    CHECK(res.config.system.bChange2um);                                         // 20261007 ZJH 读成有类型字段
    CHECK_FALSE(res.config.system.extra.value(QStringLiteral("bvConfig")).toObject().contains(QStringLiteral("Change2um")));   // 20261007 ZJH 不再留在原文里
}

TEST_CASE("S-CFG-16 BV 导入：品种与标定方案数量不等时告警、按品种号对齐、不补齐品种数") {
    Fixture fx;                                                                  // 20261005 ZJH 标定总表只留 1 个方案
    const QString strCalibs = fx.p(QStringLiteral("WS0/JobCalibs/JobCalibs.xml"));
    QString strText = readText(strCalibs);
    const qsizetype nBegin = strText.indexOf(QStringLiteral("<FaJobCalib2>"));
    const qsizetype nEnd = strText.indexOf(QStringLiteral("</FaJobCalib2>")) + QStringLiteral("</FaJobCalib2>").size();
    REQUIRE(nBegin >= 0);
    strText.remove(nBegin, nEnd - nBegin);
    strText.replace(QStringLiteral("<JobCalibNum>2</JobCalibNum>"), QStringLiteral("<JobCalibNum>1</JobCalibNum>"));
    strText.replace(QStringLiteral("<FaJobCalibNum>2</FaJobCalibNum>"), QStringLiteral("<FaJobCalibNum>1</FaJobCalibNum>"));
    strText.replace(QStringLiteral("<CurIndex>1</CurIndex>"), QStringLiteral("<CurIndex>0</CurIndex>"));
    writeBytes(strCalibs, strText.toUtf8());
    BvImportResult res;
    QString strErr;
    INFO("报错：", s(strErr));
    REQUIRE(runImport(fx.strRoot, &res, &strErr));
    REQUIRE(res.vecData.size() == 1);
    CHECK(res.vecData.at(0).products.vecProducts.size() == 2);                   // 20261005 ZJH 不补齐到 3
    REQUIRE(res.vecData.at(0).vecCalib.size() == 2);
    CHECK(res.vecData.at(0).vecCalib.at(0).isCalibrated());                      // 20261005 ZJH 001 有方案
    CHECK_FALSE(res.vecData.at(0).vecCalib.at(1).isCalibrated());                // 20261005 ZJH 002 没有：未标定
    CHECK(res.vecData.at(0).products.nCurrentIndex == 1);                        // 20261005 ZJH 当前号取品种的
    int nWarn = 0;                                                               // 20261005 ZJH S-CFG-16 相关告警
    for (const BvImportItem& item : res.report.items(BvImportItemKind::Warning)) {
        if (item.strMessage.contains(QStringLiteral("S-CFG-16")) || item.strMessage.contains(QStringLiteral("不补齐"))) {   // i18n: skip
            ++nWarn;
        }
    }
    CHECK(nWarn >= 2);                                                           // 20261005 ZJH 数量不等 + 当前号不同 / 不补齐
}

TEST_CASE("S-CFG-09 / 07 §4.5 BV 导入：平台表回退——没有 UserCustomPlatformInfo 用 DefaultPlatformInfo，都没有用内置 M2 表") {
    {
        Fixture fx;                                                              // 20261005 ZJH 删用户表
        REQUIRE(QFile::remove(fx.p(QStringLiteral("UserCustomPlatformInfo.xml"))));
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        REQUIRE(res.config.vecWorkstations.size() == 1);
        CHECK(res.config.vecWorkstations.at(0).eTargetMove == TargetMoveType::NoMove);   // 20261005 ZJH 默认表写的是 0
        CHECK(hasItemAt(res.report, BvImportItemKind::Defaulted, QStringLiteral("DefaultPlatformInfo.xml")));
    }
    {
        Fixture fx;                                                              // 20261005 ZJH 两份都删
        REQUIRE(QFile::remove(fx.p(QStringLiteral("UserCustomPlatformInfo.xml"))));
        REQUIRE(QFile::remove(fx.p(QStringLiteral("DefaultPlatformInfo.xml"))));
        BvImportResult res;
        QString strErr;
        INFO("报错：", s(strErr));
        REQUIRE(runImport(fx.strRoot, &res, &strErr));
        REQUIRE(res.config.vecWorkstations.size() == 1);
        CHECK(res.config.vecWorkstations.at(0).eTargetMove == TargetMoveType::MoveByPlatform);   // 20261005 ZJH M2 定制：目标随平台
        CHECK(res.report.count(BvImportItemKind::Defaulted) > 0);
    }
}

TEST_CASE("S-CFG-01 / 07 §10 BV 导入：真实 BV 样例整套导入（本机有 BV 样例目录才跑）" * doctest::skip(sampleMissing())) {
    {
        // 20261006 ZJH P2-3：WS0/001 开着虚拟对象 Mark——缺省（不放行）也能导入，偏移按原值进品种（07 §10：两个约 ±8 mm 的偏移）
        BvImportResult res;
        QString strErr;
        const bool bOkDefault = runImport(kSampleDir, &res, &strErr);
        INFO("报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
        REQUIRE(bOkDefault);
        CHECK(res.report.count(BvImportItemKind::Unsupported) == 0);
        REQUIRE(res.vecData.size() == 3);
        REQUIRE(res.vecData.at(0).products.vecProducts.size() >= 1);
        const AlignProduct& p0 = res.vecData.at(0).products.vecProducts.at(0);
        CHECK(p0.bVirtualObjectEnable);
        REQUIRE(p0.vecVirtualObjectOffset.size() >= 2);
        CHECK(p0.vecVirtualObjectOffset.at(0).dX == 8.473808);
        CHECK(p0.vecVirtualObjectOffset.at(0).dY == -8.310079);
        CHECK(p0.vecVirtualObjectOffset.at(1).dX == -8.201499);
        CHECK(p0.vecVirtualObjectOffset.at(1).dY == -8.317946);
        CHECK_FALSE(p0.extra.contains(QStringLiteral("bvUnsupported")));
    }
    BvImportResult res;                                                          // 20261005 ZJH 放行：照导、只标记
    QString strErr;
    const bool bOk = runImport(kSampleDir, &res, &strErr, true);
    INFO("报错：", s(strErr), "\n报告：\n", s(res.report.toText()));
    REQUIRE(bOk);
    REQUIRE(res.config.vecWorkstations.size() == 3);                             // 20261005 ZJH 3 个工位（07-R-01）
    REQUIRE(res.vecData.size() == 3);
    const int anBase[3] = {100, 200, 300};                                       // 20261005 ZJH 基址（07-R-19）
    const int anTemp[3] = {200, 1000, 1000};                                     // 20261005 ZJH 临时区
    const char* const aszName[3] = {"预对位", "折弯", "检测"};                   // 20261005 ZJH 显示名 // i18n: skip
    for (int i = 0; i < 3; ++i) {
        const AlignWorkstationConfig& ws = res.config.vecWorkstations.at(i);
        INFO("工位 ", i);
        CHECK(ws.strName == QStringLiteral("WS%1").arg(i));
        CHECK(ws.strDisplayName == QString::fromUtf8(aszName[i]));
        CHECK(ws.comm.nProtocol == 65);
        CHECK(ws.comm.nRegAddress == anBase[i]);
        CHECK(ws.comm.areas.nTempAddr == anTemp[i]);
        const BvUnitExp exp = ws.linkOptions(res.config.system).exp;             // 20261005 ZJH 生效倍率 3/3/3（07-R-06：UsePlatformComm=0 取系统值）
        CHECK(exp.nX == 3);
        CHECK(exp.nY == 3);
        CHECK(exp.nD == 3);
        CHECK(ws.options.moveLimit.dMaxX == 500.0);                              // 20261005 ZJH 现场改过的防撞上限
        CHECK(ws.eTargetMove == TargetMoveType::NoMove);                         // 20261005 ZJH 平台表 AlignerTargetMoveType=0：目标不随平台（§10.1）
        CHECK(ws.bShareCamSystem);                                               // 20261005 ZJH ShareCamSystem=1（§10.2）
        CHECK(ws.options.vRePickOffsetMax.dX == 10.0);                           // 20261005 ZJH 文件里写的 RePick 10 / 标定验证 2.0 / 扩展三项 1（07-R-20）
        CHECK(ws.options.calibCheckRange.dD == 2.0);
        CHECK(ws.options.bAlignExProduct);
        REQUIRE(res.vecData.at(i).products.vecProducts.size() == 10);            // 20261005 ZJH 每工位 10 个品种、10 个标定（07-R-01）
        REQUIRE(res.vecData.at(i).vecCalib.size() == 10);
    }
    CHECK(res.vecData.at(0).products.nCurrentIndex == 1);                        // 20261005 ZJH WS0 当前品种 002（07-R-24）
    CHECK(res.vecData.at(1).products.nCurrentIndex == 0);                        // 20261005 ZJH WS1 当前 001
    CHECK(res.config.vecWorkstations.at(0).options.bAlignAfterSearch);           // 20261005 ZJH WS0 拍完即对位
    CHECK(res.config.vecWorkstations.at(0).platform.sign.nD == 1);               // 20261005 ZJH PlatInfo.DCType=+1
    CHECK(res.config.vecWorkstations.at(0).midPlatform.sign.nD == -1);           // 20261005 ZJH PlatXYDInfo.DCType=−1（QF-03）
    CHECK(res.config.system.bCheckModeOnly);                                     // 20261005 ZJH CheckModeOnly=1
    CHECK(res.config.vecWorkstations.at(0).options.bAutoCopyCalibData);          // 20261005 ZJH WS0 AutoCopyCalibData=1（§10.2）
    CHECK_FALSE(res.config.vecWorkstations.at(1).options.bAutoCopyCalibData);
    CHECK(res.config.vecWorkstations.at(1).options.extra.value(QStringLiteral("FVALOnlineGrab")).toString() == QStringLiteral("1"));   // 20261005 ZJH WS1 FVALOnlineGrab=1 原样保留
    CHECK(res.report.hasCode(BvImportItemKind::Marked, QStringLiteral("FVALOnlineGrab"), QStringLiteral("WS1/")));   // 20261005 ZJH 记「P1 不执行」
    // 20261005 ZJH §10.2 品种：WS0/001 检查模式 1、距离阈值 200、虚拟对象偏移约 ±8 mm（20261006 ZJH P2-3 起读成有类型成员，不再原样留在 bvAlignParam）
    const AlignProduct& p00 = res.vecData.at(0).products.vecProducts.at(0);
    REQUIRE(p00.vecChecks.size() >= 1);
    CHECK(p00.vecChecks.at(0).nCheckMode == 1);
    CHECK(p00.vecChecks.at(0).dTargetDisThreshold == 200.0);
    CHECK(p00.vecChecks.at(0).dObjectDisThreshold == 200.0);
    REQUIRE(p00.vecVirtualObjectOffset.size() >= 2);
    CHECK(p00.vecVirtualObjectOffset.at(0).dX == 8.473808);
    CHECK(p00.vecVirtualObjectOffset.at(1).dX == -8.201499);
    CHECK_FALSE(p00.extra.value(QStringLiteral("bvAlignParam")).toObject().contains(QStringLiteral("VObjectOffset")));
    // 20261005 ZJH WS1/001：最多对位次数 10、精度 0.5、对象延时 200 + 200 ms
    const AlignProduct& p10 = res.vecData.at(1).products.vecProducts.at(0);
    CHECK(p10.precision.nMaxTimes == 10);
    CHECK(p10.precision.dX == 0.5);
    CHECK(p10.precision.dY == 0.5);
    CHECK(p10.precision.dD == 0.5);
    CHECK(p10.nObjectSearchDelayMs == 200);
    CHECK(p10.nObjectSearchDelay2Ms == 200);
    CHECK(p10.bObjectSearchDelay2Enable);
    // 20261005 ZJH 样例标定 WS0/JobCalibs/001 槽 0：H 与 02 章（AlignTestSupport 同一份数）逐位一致
    const AlignCalibRecord& rec = res.vecData.at(0).vecCalib.at(0);
    REQUIRE(rec.vecSlots.size() == 2);
    REQUIRE(rec.vecPositions.size() == 2);                                       // 20261005 ZJH 取下标前确认长度
    CHECK(rec.vecPositions.at(0).param.nRefineTimes == 0);                       // 20261005 ZJH 求精 0（§10.2）
    const CalibInfo& info = rec.vecSlots.at(0).info;
    CHECK(info.bValid);
    const Homography hSample = testsupport::sampleH();
    for (int j = 0; j < 9; ++j) {
        INFO("h", j);
        CHECK(info.h.arrH[static_cast<std::size_t>(j)] == hSample.arrH[static_cast<std::size_t>(j)]);
    }
    CHECK(info.vBenchPlatform.dX == testsupport::sampleBenchArchive().dX);
    CHECK(info.vBenchPlatform.dY == testsupport::sampleBenchArchive().dY);
    CHECK(rec.vecPositions.at(0).param.poseStep.dX == 5.0);                      // 20261005 ZJH 现场标定步长 5 / 5 / 8°、延时 1000 ms
    CHECK(rec.vecPositions.at(0).param.poseStep.dDeg == 8.0);
    CHECK(rec.vecPositions.at(0).param.nSearchDelayMs == 1000);
    Vec2 v;                                                                      // 20261005 ZJH 07-R-36 的三个投影
    REQUIRE(projectH(info.h, Vec2{0.0, 0.0}, &v));
    ALIGN_CHECK_NEAR(v.dX, -0.054568, 1e-6);
    ALIGN_CHECK_NEAR(v.dY, -0.040533, 1e-6);
    REQUIRE(projectH(info.h, Vec2{56.8, 0.0}, &v));
    ALIGN_CHECK_NEAR(v.dX, 5.015242, 1e-6);
    ALIGN_CHECK_NEAR(v.dY, -0.014193, 1e-6);
    REQUIRE(projectH(info.h, Vec2{0.0, 56.8}, &v));
    ALIGN_CHECK_NEAR(v.dX, -0.089835, 1e-6);
    ALIGN_CHECK_NEAR(v.dY, 5.042012, 1e-6);
    // 20261005 ZJH 三个工位同一 PLC 端点 127.0.0.1:40001、ShareCommEnable=0：缺省与 BV 一致，每个工位一条通道（BV 各开一条连接）
    const QJsonArray arrCh = res.comm.value(QStringLiteral("channels")).toArray();
    REQUIRE(arrCh.size() == 3);
    for (const QJsonValue& vCh : arrCh) {                                        // 20261005 ZJH 三条通道都连同一端口
        CHECK(vCh.toObject().value(QStringLiteral("transport")).toObject().value(QStringLiteral("port")).toInt() == 40001);
    }
    {
        BvImportResult resMerged;                                                // 20261005 ZJH 选项合并：一条通道
        QString strMergeErr;
        REQUIRE(runImport(kSampleDir, &resMerged, &strMergeErr, true, true));
        CHECK(resMerged.comm.value(QStringLiteral("channels")).toArray().size() == 1);
    }
    // 20261005 ZJH 标记与告警：跨工位 RWObj、折弯检测（P5）；WS0 的 T=200 落进 WS1 的基址块（07-Q-03）
    CHECK(res.report.hasCode(BvImportItemKind::Marked, QStringLiteral("EnableRWObj")));
    CHECK(res.report.hasCode(BvImportItemKind::Marked, QStringLiteral("BendInfo")));
    bool bOverlap = false;
    for (const BvImportItem& item : res.report.items(BvImportItemKind::Warning)) {
        if (item.strMessage.contains(QStringLiteral("QZ-14"))) {
            bOverlap = true;
        }
    }
    CHECK(bOverlap);
    // 20261005 ZJH 落盘到一次性 recipes，AlignDataStore 读得回
    QTemporaryDir recipes;
    REQUIRE(recipes.isValid());
    REQUIRE(BvConfigImporter::commit(res, recipes.path(), &strErr));
    for (const AlignWorkstationConfig& ws : res.config.vecWorkstations) {
        AlignDataStore store(AlignDataStore::dirFor(recipes.path(), ws.strName), ws.storeShape());
        INFO("工位 ", s(ws.strName), " 报错：", s(strErr));
        REQUIRE(store.load(&strErr));
        CHECK(store.productCount() == 10);
    }
}
