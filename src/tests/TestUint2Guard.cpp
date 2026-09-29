// 20260929 ZJH 16 位图守护（用户 09-28 任务卡「16 位图」）：HALCON 不少算子只收 8 位——entropy_gray、find_data_code_2d、
// cooc_feature_image 只收 byte，emphasize 不收 real……12 / 16 位相机或例图（HALCON 的 smd_capacitors 就是 16 位）直接进去，
// 会漏出 HALCON 的原话「wrong gray value type」、整节点 Failed，现场看不懂。
// 这里把注册表里每一个吃图的算子各跑两遍——8 位图一遍、同一张图的 16 位版一遍——判据：**16 位不能比 8 位更糟**。
// 8 位不 Failed 而 16 位 Failed，就是这个算子没管 16 位（要么照常处理、要么 BadInput 说清不收）。
// 只跑缺省参数覆盖不到「换了模式才走到的那条路」（表面纹理的 laws / 顶帽模式把 16 位图直接交给只收 byte 的 cooc），
// 所以每个枚举参数的每个非缺省选项、每个开关的反值也各跑一遍（一次只改一个，其余缺省）。
// 两遍都 Failed 的是那组参数本身跑不起来（与位深无关），只计数不判失败
#include <doctest/doctest.h>
#include "Flow.h"
#include "FlowEngine.h"
#include "Frame.h"
#include "HalconEngine.h"
#include "ParamSpec.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "RunContext.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QStringList>
#include <QTemporaryDir>
#include <HalconCpp.h>
#include <memory>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

// 20260929 ZJH 一张有内容的测试图：底 40、一个亮方块 200、一个亮圆 160（边、斑点、灰度差都有，匹配 / 卡尺 / 二值化都有东西可找）。
// 16 位版就是同一张图乘 16（0..3200，12 位相机的典型量程），内容与 8 位版逐像素对应
HalconCpp::HImage contentImage(bool bSixteen) {
    HalconCpp::HImage img;
    img.GenImageConst(bSixteen ? "uint2" : "byte", 320, 240);
    const double dScale = bSixteen ? 16.0 : 1.0;
    img = img.ScaleImage(1.0, 40.0 * dScale);
    HalconCpp::HRegion sq;
    sq.GenRectangle1(60.0, 60.0, 140.0, 160.0);
    img = img.PaintRegion(sq, 200.0 * dScale, "fill");
    HalconCpp::HRegion circ;
    circ.GenCircle(150.0, 240.0, 40.0);
    return img.PaintRegion(circ, 160.0 * dScale, "fill");
}

// 20260929 ZJH 一组参数：空键 = 全缺省；否则只把这一个键改成这个值
struct Variant {
    QString  strKey;
    QVariant value;
};

// 20260929 ZJH 跑一遍「图像源（读盘上那张图）→ 被测」，返回被测节点的状态与原因；装不起来（这组参数过不了）返回假
bool runOnce(const ToolRegistry& registry, const QString& strType, const QString& strImageKeys, const Variant& var,
             const QString& strImageFile, ToolStatus* pStatus, QString* pErr) {
    Flow f;
    FlowNode src;
    src.strName = QStringLiteral("源");
    src.strType = QStringLiteral("ImageSource");
    src.params.set(QStringLiteral("source"), QStringLiteral("file"));
    src.params.set(QStringLiteral("imageFile"), strImageFile);
    FlowNode dut;
    dut.strName = QStringLiteral("被测");
    dut.strType = strType;
    dut.params.set(QStringLiteral("imageFrom"), strImageKeys);
    if (!var.strKey.isEmpty()) dut.params.set(var.strKey, var.value);
    f.nodes = {src, dut};
    FlowEdge e;
    e.strFrom = QStringLiteral("源");
    e.strTo = QStringLiteral("被测");
    f.edges = {e};
    FlowInstance inst;
    QString strErr;
    if (!FlowEngine::instantiate(f, registry, inst, &strErr)) {
        if (pErr) *pErr = strErr;
        return false;
    }
    ResultTable table;
    RunContext rc;
    rc.pTable = &table;
    rc.frame = std::make_shared<Frame>();   // 文件来源：帧只当节拍
    rc.strStation = QStringLiteral("工位1");
    const RunReport rep = FlowEngine::run(inst, rc);
    for (const NodeReport& nr : rep.nodes) {
        if (nr.strName != QStringLiteral("被测")) continue;
        *pStatus = nr.status;
        if (pErr) *pErr = nr.strErr;
        return true;
    }
    *pStatus = ToolStatus::Skipped;   // 没进报告（理论不会）
    return true;
}

}   // namespace

TEST_CASE("16 位图守护：每个吃图的算子（缺省 + 逐个枚举选项 / 开关反值），16 位图不能比 8 位图更糟（不许漏出 HALCON 原话 Failed）") {
    REQUIRE(HalconEngine::init(nullptr));
    ToolRegistry registry;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString str8 = QDir(tmp.path()).filePath(QStringLiteral("eight.png"));
    const QString str16 = QDir(tmp.path()).filePath(QStringLiteral("sixteen.png"));
    contentImage(false).WriteImage("png", 0, str8.toStdString().c_str());
    contentImage(true).WriteImage("png", 0, str16.toStdString().c_str());   // PNG 收 uint2：读回来仍是 16 位
    int nTools = 0;           // 扫到的吃图算子个数
    int nRuns = 0;            // 真跑了两遍的参数组数
    int nSkipped = 0;         // 装不起来的参数组数（这组参数本身过不了校验）
    int nBothFail = 0;        // 两遍都 Failed 的参数组数（与位深无关）
    QStringList lstWorse;     // 16 位比 8 位糟的：判失败
    for (const QString& strType : registry.typeNames()) {
        if (strType == QStringLiteral("ImageSource")) continue;   // 源本身
        const QVector<ParamSpec> specs = registry.paramSpecs(strType);
        const ParamSpec* pImage = nullptr;   // 输入图键的规格
        for (const ParamSpec& spec : specs) {
            if (spec.strKey == QStringLiteral("imageFrom")) pImage = &spec;
        }
        if (!pImage) continue;   // 不吃图的（PLC 读写、判定、发送……）与本守护无关
        ++nTools;
        // 多键（景深融合按对焦顺序、光度立体按光源顺序）给四份同一张图：够它们的个数下限，位深检查照样走得到
        const QString strKeys = pImage->bMultiKey ? QStringLiteral("源.image,源.image,源.image,源.image") : QStringLiteral("源.image");
        QVector<Variant> vecVariants = {Variant{}};   // 全缺省打头
        for (const ParamSpec& spec : specs) {
            if (spec.strKey == QStringLiteral("imageFrom")) continue;
            if (spec.type == ParamType::Enum) {
                for (const QVariant& v : spec.lstEnumValue) {
                    if (v != spec.varDefault) vecVariants.push_back(Variant{spec.strKey, v});
                }
            } else if (spec.type == ParamType::Bool) {
                vecVariants.push_back(Variant{spec.strKey, !spec.varDefault.toBool()});
            }
        }
        for (const Variant& var : vecVariants) {
            ToolStatus st8 = ToolStatus::Ok, st16 = ToolStatus::Ok;
            QString strErr8, strErr16;
            if (!runOnce(registry, strType, strKeys, var, str8, &st8, &strErr8)
                || !runOnce(registry, strType, strKeys, var, str16, &st16, &strErr16)) {
                ++nSkipped;
                continue;
            }
            ++nRuns;
            const QString strWhat = var.strKey.isEmpty() ? strType : QStringLiteral("%1 [%2=%3]").arg(strType, var.strKey, var.value.toString());
            if (st16 == ToolStatus::Failed && st8 != ToolStatus::Failed) lstWorse << QStringLiteral("%1：%2").arg(strWhat, strErr16);
            else if (st16 == ToolStatus::Failed) ++nBothFail;
        }
    }
    MESSAGE("吃图算子 " << nTools << " 个，跑了 " << nRuns << " 组参数，装不起来 " << nSkipped << " 组，两遍都 Failed " << nBothFail << " 组");
    INFO("16 位比 8 位糟：\n" << lstWorse.join(QStringLiteral("\n")).toStdString());
    CHECK(lstWorse.isEmpty());
    CHECK(nTools >= 10);   // 真扫到了（插件没装上时一个都跑不了，别让空扫描假绿）
}
