// 20260928 ZJH ⑤a（一图多件铺路）：输出字段声明的守护——多值约定（架构 spec §5.3）全靠声明，漏标 / 标错编得过、跑得通，
// 只在拾取器、体检、将来逐实例展开时静默走错。这里遍历**全部算子插件**逐字段查。
//
// 为什么先断言插件全部加载成功：abi v3 之后没重建的旧插件会在注册之前被点名拒绝（不进注册表），
// 若不先查这一条，下面的逐字段检查会对「少了的那几个」静默空转（内核评审第 9 条）
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "FieldDesc.h"
#include "NodeRefCheck.h"   // isNumericList
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "NodeRefs.h"   // baseFollowerSpecs
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QMetaType>
#include <QRegularExpression>
#include <QSet>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {
// 20260928 ZJH 全部算子插件（每个测试进程只加载一次）
struct AllTools {
    ToolRegistry registry;
    QVector<PluginRecord> records;
    AllTools() {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
        records = host.records();
    }
};
AllTools& all() {
    static AllTools s_all;
    return s_all;
}
}   // namespace

TEST_CASE("⑤a 字段声明: 算子插件一个不少地加载成功（旧 ABI 的插件被拒时这里先红，下面的检查才不空转）") {
    for (const PluginRecord& r : all().records) CHECK_MESSAGE(r.bLoaded, (r.strName + QStringLiteral("：") + r.strReason).toStdString());
    // 20260928 ZJH 钉死个数：加了新算子就改这里（顺带想一想它的列表字段声明对不对）
    CHECK(all().registry.typeNames().size() == 48);   // 20261103 ZJH 位置修正（Fixture）整个删掉，49 → 48   // 20261021 ZJH scripts/new_tool.ps1 加了 ColorRecognize   // 20261021 ZJH scripts/new_tool.ps1 加了 DataHistory   // 20261021 ZJH scripts/new_tool.ps1 加了 FitPoints   // 20261005 ZJH scripts/new_tool.ps1 加了 BvRoughLocate   // 20260930 ZJH P8a：加了趋势边缘（TrendEdge；P7 深度学习三个、P5b 计算 Calc）
}

TEST_CASE("⑤a 字段声明: 列表必声明元素类型、标量不带元素类型与轴、多行标记与列表一致、保留字段是单值") {
    const QSet<QString> setReserved = {QLatin1String(kFieldOk), QLatin1String(kFieldBranch), QLatin1String(kFieldSkipped),
                                       QStringLiteral("sourceText")};   // 显示包、引擎、判定、{result} 都直接取 first()
    int nLists = 0;
    for (const QString& strType : all().registry.typeNames()) {
        for (const FieldDesc& fd : all().registry.outputFields(strType)) {
            const std::string strWho = (strType + QLatin1Char('.') + fd.strName).toStdString();
            const bool bList = fd.nType == QMetaType::QVariantList;
            CHECK_MESSAGE(bList == fd.bMultiRow, strWho);   // PLC 读 values 原先 nType=Double 又标多行：拾取器当数值交给判定
            if (bList) {
                ++nLists;
                CHECK_MESSAGE(fd.nElemType != 0, strWho);
                const bool bNestedOk = fd.nElemType != QMetaType::QVariantList || fd.strName == QLatin1String("bases");
                CHECK_MESSAGE(bNestedOk, strWho);   // 嵌套列表只给位姿
            } else {
                CHECK_MESSAGE(fd.nElemType == 0, strWho);
                CHECK_MESSAGE(fd.strAxis.isEmpty(), strWho);
            }
            if (setReserved.contains(fd.strName)) CHECK_MESSAGE(!bList, strWho);
        }
    }
    CHECK(nLists > 60);   // 36 个节点的检查项 / 叠加 + 各算子的逐个列表：少得离谱说明遍历没走到
}

TEST_CASE("⑤a 字段声明: instance 轴只在三个实例源上，三个都有；PLC 读有单值 value 与列表 values") {
    const QSet<QString> setSources = {QStringLiteral("ShapeMatch"), QStringLiteral("NccMatch"), QStringLiteral("DeformableMatch")};
    QSet<QString> setSeen;
    for (const QString& strType : all().registry.typeNames()) {
        for (const FieldDesc& fd : all().registry.outputFields(strType)) {
            if (fd.strAxis != QLatin1String("instance")) continue;
            CHECK_MESSAGE(setSources.contains(strType), (strType + QLatin1Char('.') + fd.strName).toStdString());
            setSeen.insert(strType);
        }
    }
    CHECK(setSeen == setSources);
    // 形变匹配的单应矩阵只属于第 0 个实例：载荷，不在实例轴上（按算子整体标会标错）
    for (const FieldDesc& fd : all().registry.outputFields(QStringLiteral("DeformableMatch"))) {
        if (fd.strName == QLatin1String("hom")) CHECK(fd.strAxis.isEmpty());
    }
    bool bValue = false, bValues = false;
    for (const FieldDesc& fd : all().registry.outputFields(QStringLiteral("PlcRead"))) {
        if (fd.strName == QLatin1String("value")) { bValue = true; CHECK(fd.nType == QMetaType::Double); }
        if (fd.strName == QLatin1String("values")) { bValues = true; CHECK(fd.nType == QMetaType::QVariantList); CHECK(fd.nElemType == QMetaType::Double); }
    }
    CHECK(bValue);
    CHECK(bValues);
}

TEST_CASE("⑤a 字段声明: 数值列表的判据（判定多值取法的拾取器按它收）——数值元素是，文本 / 结构 / 标量不是") {
    auto find = [](const QString& strType, const QString& strField) {
        for (const FieldDesc& fd : all().registry.outputFields(strType)) {
            if (fd.strName == strField) return fd;
        }
        FAIL_CHECK((strType + QLatin1Char('.') + strField).toStdString());
        return FieldDesc();
    };
    CHECK(isNumericList(find(QStringLiteral("ShapeMatch"), QStringLiteral("scores"))));
    CHECK(isNumericList(find(QStringLiteral("CaliperArray"), QStringLiteral("values"))));
    CHECK_FALSE(isNumericList(find(QStringLiteral("ShapeMatch"), QStringLiteral("templateNames"))));   // 文本列表
    CHECK_FALSE(isNumericList(find(QStringLiteral("ShapeMatch"), QLatin1String(kFieldItems))));      // 结构列表
    CHECK_FALSE(isNumericList(find(QStringLiteral("ShapeMatch"), QStringLiteral("score"))));          // 标量
    CHECK_FALSE(isNumericList(find(QStringLiteral("PlcRead"), QStringLiteral("value"))));
    CHECK(isNumericList(find(QStringLiteral("PlcRead"), QStringLiteral("values"))));
}

TEST_CASE("⑤a 跟随基准登记: 源码里读 ctx.hoBase 的算子都登记了，登记了的都真读（扫 src/06检测工具 对账）") {
    // 20260928 ZJH 基准是隐式通道：算子读不读它只写在 run() 里，没有任何声明可查——漏登记，「基准只量第一个」的提醒就对它静默
    const QString strTools = QDir(QString::fromUtf8(QUARTZ_REPO_RECIPES)).absoluteFilePath(QStringLiteral("../src/06检测工具"));
    REQUIRE(QDir(strTools).exists());
    const QRegularExpression reType(QStringLiteral("staticTypeName\\(\\)\\s*\\{\\s*return\\s+QStringLiteral\\(\"(\\w+)\"\\)"));
    QSet<QString> setReading;
    QDirIterator it(strTools, {QStringLiteral("*Tool.cpp")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString strCpp = it.next();
        QFile fCpp(strCpp);
        REQUIRE(fCpp.open(QIODevice::ReadOnly));
        if (!QString::fromUtf8(fCpp.readAll()).contains(QStringLiteral("ctx.hoBase"))) continue;
        QFile fH(strCpp.left(strCpp.size() - 4) + QStringLiteral(".h"));
        REQUIRE_MESSAGE(fH.open(QIODevice::ReadOnly), strCpp.toStdString());
        const QRegularExpressionMatch m = reType.match(QString::fromUtf8(fH.readAll()));
        REQUIRE_MESSAGE(m.hasMatch(), strCpp.toStdString());
        setReading.insert(m.captured(1));
    }
    CHECK(setReading.size() >= 20);   // 扫描真走到了（09-28 是 20 个）
    QSet<QString> setRegistered;
    for (const BaseFollowSpec& s : baseFollowerSpecs()) setRegistered.insert(s.strType);
    for (const QString& strType : setReading) CHECK_MESSAGE(setRegistered.contains(strType), (QStringLiteral("读 ctx.hoBase 却没登记：") + strType).toStdString());
    for (const QString& strType : setRegistered) CHECK_MESSAGE(setReading.contains(strType), (QStringLiteral("登记了却不读 ctx.hoBase：") + strType).toStdString());
}

TEST_CASE("20261101 发基准登记: 源码里发 base 的算子都登记成基准提供者，登记了的都真发（扫 src/06检测工具 对账）") {
    // 20261101 ZJH 引擎按 baseProducerSpecs 认「基准提供者」：提供者这一轮没发基准，跟随它的下游不量、按失败报真原因。
    // 漏登记退回老行为（下游拿单位阵照量），登记了却不发会把下游每一轮都挡下——两头都对一遍
    const QString strTools = QDir(QString::fromUtf8(QUARTZ_REPO_RECIPES)).absoluteFilePath(QStringLiteral("../src/06检测工具"));   // 20261101 ZJH 算子源码目录
    REQUIRE(QDir(strTools).exists());   // 20261101 ZJH 目录在
    const QRegularExpression reType(QStringLiteral("staticTypeName\\(\\)\\s*\\{\\s*return\\s+QStringLiteral\\(\"(\\w+)\"\\)"));   // 20261101 ZJH 头文件里的类型名
    const QRegularExpression reEmit(QStringLiteral("setFrameMat\\([^;]*kFieldBase"));   // 20261101 ZJH 往结果表发 base（节点级基准）
    QSet<QString> setEmitting;   // 20261101 ZJH 源码里真发 base 的类型
    QDirIterator it(strTools, {QStringLiteral("*Tool.cpp")}, QDir::Files, QDirIterator::Subdirectories);   // 20261101 ZJH 逐个算子实现
    while (it.hasNext()) {
        const QString strCpp = it.next();   // 20261101 ZJH 这一个 .cpp
        QFile fCpp(strCpp);
        REQUIRE(fCpp.open(QIODevice::ReadOnly));
        if (!reEmit.match(QString::fromUtf8(fCpp.readAll())).hasMatch()) continue;   // 20261101 ZJH 不发 base：跳过
        QFile fH(strCpp.left(strCpp.size() - 4) + QStringLiteral(".h"));   // 20261101 ZJH 同名头文件取类型名
        REQUIRE_MESSAGE(fH.open(QIODevice::ReadOnly), strCpp.toStdString());
        const QRegularExpressionMatch m = reType.match(QString::fromUtf8(fH.readAll()));
        REQUIRE_MESSAGE(m.hasMatch(), strCpp.toStdString());
        setEmitting.insert(m.captured(1));   // 20261101 ZJH 记下
    }
    CHECK(setEmitting.size() >= 4);   // 20261101 ZJH 扫描真走到了（11-01 是 6 个：三个匹配、粗定位、位置修正、找顶点；20261103 ZJH 位置修正删掉后 5 个，粗定位随删 BV 也要去掉，下限取 4）
    QSet<QString> setRegistered;      // 20261101 ZJH 登记了的类型
    for (const BaseFollowSpec& s : baseProducerSpecs()) setRegistered.insert(s.strType);
    for (const QString& strType : setEmitting) CHECK_MESSAGE(setRegistered.contains(strType), (QStringLiteral("发 base 却没登记成提供者：") + strType).toStdString());
    for (const QString& strType : setRegistered) CHECK_MESSAGE(setEmitting.contains(strType), (QStringLiteral("登记了却不发 base：") + strType).toStdString());
}

namespace {
// 20260930 ZJH P6g 前置修复：UTF-8 字节被当 Latin-1 转出来的乱码——一个 U+00C2..U+00F4 后面紧跟 U+0080..U+00BF
//（「°」成了「Â°」、「个」成了三个西欧字母）
bool looksMojibake(const QString& s) {
    for (int i = 0; i + 1 < s.size(); ++i) {
        const ushort a = s.at(i).unicode();
        const ushort b = s.at(i + 1).unicode();
        if (a >= 0xC2 && a <= 0xF4 && b >= 0x80 && b <= 0xBF) return true;
    }
    return false;
}
}   // namespace

TEST_CASE("P6g units: 字段单位与参数后缀里的非 ASCII 字按 UTF-8 转，不是乱码") {
    bool bSawDegree = false;   // 三个匹配的角度字段单位是「°」
    for (const QString& strType : all().registry.typeNames()) {
        const std::unique_ptr<ITool> pTool = all().registry.create(strType);
        REQUIRE(pTool != nullptr);
        for (const FieldDesc& f : pTool->outputFields()) {
            CHECK_MESSAGE(!looksMojibake(f.strUnit), (strType + QStringLiteral(".") + f.strName + QStringLiteral(" 单位：") + f.strUnit).toStdString());
            if (f.strUnit == QStringLiteral("°")) bSawDegree = true;
        }
        for (const ParamSpec& s : pTool->paramSpecs()) {
            CHECK_MESSAGE(!looksMojibake(s.strSuffix), (strType + QStringLiteral(".") + s.strKey + QStringLiteral(" 后缀：") + s.strSuffix).toStdString());
        }
    }
    CHECK(bSawDegree);
}
