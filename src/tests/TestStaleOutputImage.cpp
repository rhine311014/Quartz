// 20261029 ZJH 审核 P3b1（06检测工具 README 新增算子清单第 12 条「每轮开头先把自己声明的输出清成缺省」）：出图节点的输出图也是声明的输出，
// 缺省 = 不在表里。原先只有 22几何校正（P2d2）清了，其余出图节点在失败早退（没有输入图、配置错、HALCON 异常）时，
// 单跑沿用上一轮的结果表，表里还挂着上一轮的输出图——下游拿它当这一帧的图。这里按类型名逐个跑一遍失败早退，断言旧图都已不在表里；
// 另一条核名单齐全：注册表里声明了 image 输出的类型都在名单里、名单写的图键都是该类型真声明了的输出（防止将来新加出图节点漏掉）
#include <doctest/doctest.h>
#include "FieldDesc.h"       // 20261029 ZJH 输出字段声明（名单齐全那条用）
#include "ParamSet.h"        // 20261029 ZJH 缺省参数集
#include "PluginHost.h"      // 20261029 ZJH 从插件目录装算子
#include "ResultTable.h"     // 20261029 ZJH 结果表
#include "RunContext.h"      // 20261029 ZJH 运行上下文
#include "ToolRegistry.h"    // 20261029 ZJH 按类型名建算子
#include <QCoreApplication>  // 20261029 ZJH applicationDirPath 定位插件目录
#include <QStringList>       // 20261029 ZJH 图键表
#include <QVector>           // 20261029 ZJH 名单
#include <HalconCpp.h>       // 20261029 ZJH 造一张占位旧图
#include <memory>            // 20261029 ZJH unique_ptr
#include <string>            // 20261029 ZJH INFO / MESSAGE 里的类型名（不流式输出 const char*，doctest 会打成地址）

using namespace quartz::vision;  // 20261029 ZJH 注册表 / 插件宿主
using namespace quartz::abi;     // 20261029 ZJH 结果表、ParamSet、ITool

namespace {  // 20261029 ZJH 本文件私有
// 20261029 ZJH 一个出图节点：类型名 + 它声明的全部输出图字段
struct ImageTool {
    QString     strType;       // 20261029 ZJH 注册表类型名
    QStringList lstImageKeys;  // 20261029 ZJH 输出图字段名
};

// 20261029 ZJH 出图节点名单（grep 06检测工具 里 setImage(ctx.strNode 得到的全部十二个）
const QVector<ImageTool>& imageTools() {
    // 20261029 ZJH 只建一次的静态表
    static const QVector<ImageTool> s_vecTools = {
        {QStringLiteral("ImageSource"), {QStringLiteral("image")}},                     // 20261029 ZJH 01 图像源
        {QStringLiteral("Preprocess"), {QStringLiteral("image")}},                      // 20261029 ZJH 21 预处理
        {QStringLiteral("Rectify"), {QStringLiteral("image")}},                         // 20261029 ZJH 22 几何校正（P2d2 已修，一并守住）
        {QStringLiteral("SurfaceTexture"), {QStringLiteral("image")}},                  // 20261029 ZJH 31 表面纹理
        {QStringLiteral("Binarize"), {QStringLiteral("image")}},                        // 20261029 ZJH 35 二值化
        {QStringLiteral("ImageMath"), {QStringLiteral("image")}},                       // 20261029 ZJH 36 图像运算
        {QStringLiteral("ImageTransform"), {QStringLiteral("image")}},                  // 20261029 ZJH 37 图像变换
        {QStringLiteral("EdgeImage"), {QStringLiteral("image")}},                       // 20261029 ZJH 38 边缘图
        {QStringLiteral("ColorExtract"), {QStringLiteral("image"), QStringLiteral("imageR"), QStringLiteral("imageG"), QStringLiteral("imageB")}},   // 20261029 ZJH 39 颜色提取（拆通道时多三张）
        {QStringLiteral("PhotometricStereo"), {QStringLiteral("albedo"), QStringLiteral("height"), QStringLiteral("nrow"), QStringLiteral("ncol")}},   // 20261029 ZJH 40 光度立体
        {QStringLiteral("DepthOfFieldFusion"), {QStringLiteral("fused"), QStringLiteral("depth"), QStringLiteral("confidence")}},                     // 20261029 ZJH 41 景深融合
        {QStringLiteral("Deblur"), {QStringLiteral("image")}},                          // 20261029 ZJH 42 去模糊
    };
    return s_vecTools;  // 20261029 ZJH 交回静态表
}

// 20261029 ZJH 装全部算子插件
void loadPlugins(ToolRegistry& registry) {
    PluginHost host;                                                                                      // 20261029 ZJH 插件宿主
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261029 ZJH 装全部算子
}
}   // namespace

// 20261029 ZJH 失败早退不留旧图：表里先放上一轮的输出图（本节点每个图键各一张）与别的节点的一张图，不给输入图、不给帧——
// 每个出图节点都走「没有输入图 / 没有帧 / 缺第二张图」那条早退。断言：本节点的旧图全不在了，别的节点的图还在
TEST_CASE("P3b1 出图节点：失败早退的那一轮不留上一轮的输出图（单跑沿用旧表，逐个类型）") {
    ToolRegistry registry;                                                                   // 20261029 ZJH 注册表
    loadPlugins(registry);                                                                   // 20261029 ZJH 装插件
    HalconCpp::HImage hoStale;                                                               // 20261029 ZJH 冒充上一轮输出的占位图
    hoStale.GenImageConst("byte", 64, 48);                                                   // 20261029 ZJH 64×48 全 0
    const QString strNode = QStringLiteral("被测");                                          // 20261029 ZJH 被测节点名
    // 20261029 ZJH 逐个出图节点
    for (const ImageTool& t : imageTools()) {
        const std::string strType = t.strType.toStdString();                                 // 20261029 ZJH 类型名（std::string，INFO 打得出字）
        INFO("类型 " << strType);                                                            // 20261029 ZJH 失败时点名是哪个类型
        std::unique_ptr<ITool> pTool = registry.create(t.strType);                           // 20261029 ZJH 建实例
        REQUIRE(pTool);                                                                      // 20261029 ZJH 插件里必须有它
        QString strErr;                                                                      // 20261029 ZJH applyParams 拒绝原因
        ParamSet ps;                                                                         // 20261029 ZJH 全缺省参数
        // 20261029 ZJH 照宿主那样先按规格填缺省（光度立体 / 景深融合的缺省图键表只在规格里，空参数集过不了它们的跨键校验）
        REQUIRE_MESSAGE(ParamSet::validate(pTool->paramSpecs(), ps, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());              // 20261029 ZJH 全缺省参数必须被接受
        ResultTable table;                                                                   // 20261029 ZJH 冒充「上一轮留下的表」
        // 20261029 ZJH 本节点每个输出图键放一张旧图
        for (const QString& strKey : t.lstImageKeys) table.setImage(strNode, strKey, hoStale);
        table.setImage(QStringLiteral("别的"), QStringLiteral("image"), hoStale);            // 20261029 ZJH 别的节点的图（不许被连带删掉）
        RunContext rc;                                                                       // 20261029 ZJH 运行上下文：没有帧
        rc.pTable = &table;                                                                  // 20261029 ZJH 接上表
        ToolContext ctx(rc);                                                                 // 20261029 ZJH 算子上下文
        ctx.strNode = strNode;                                                               // 20261029 ZJH 与上一轮同一个节点名
        const ToolStatus st = pTool->run(ctx);                                               // 20261029 ZJH 跑一次（应走失败早退）
        const std::string strWhy = ctx.strError.toStdString();                               // 20261029 ZJH 早退原因
        MESSAGE("P3b1 " << strType << "：状态 " << static_cast<int>(st) << "，原因 " << strWhy);   // 20261029 ZJH 记录走的是哪条路
        CHECK(st != ToolStatus::Ok);                                                         // 20261029 ZJH 前提：确实是失败路径
        // 20261029 ZJH 关键判据：本节点每张旧输出图都已不在表里（修前全在，下游拿它当这一帧的图）
        for (const QString& strKey : t.lstImageKeys) {
            const std::string strImgKey = ResultTable::keyOf(strNode, strKey).toStdString();  // 20261029 ZJH 图键（std::string）
            CHECK_FALSE_MESSAGE(table.hasImage(ResultTable::keyOf(strNode, strKey)), "旧图还在：" << strImgKey);
        }
        CHECK(table.hasImage(QStringLiteral("别的.image")));                                 // 20261029 ZJH 只清自己的
        CHECK_FALSE(table.scalar(ResultTable::keyOf(strNode, QStringLiteral("ok"))).value(0).toBool());   // 20261029 ZJH 失败轮不通过
    }
}

// 20261029 ZJH 名单齐全：① 注册表里声明了 image 输出字段的类型都在名单里；② 名单写的每个图键都是该类型真声明了的输出字段
TEST_CASE("P3b1 出图节点名单齐全：声明了 image 输出的类型都在名单里，名单的图键都是真声明的输出") {
    ToolRegistry registry;                                                                   // 20261029 ZJH 注册表
    loadPlugins(registry);                                                                   // 20261029 ZJH 装插件
    QStringList lstListed;                                                                   // 20261029 ZJH 名单里的类型
    // 20261029 ZJH 收名单类型、并核 ②
    for (const ImageTool& t : imageTools()) {
        lstListed << t.strType;                                                              // 20261029 ZJH 记下类型
        const std::string strType = t.strType.toStdString();                                 // 20261029 ZJH 类型名（std::string）
        INFO("类型 " << strType);                                                            // 20261029 ZJH 失败时点名
        std::unique_ptr<ITool> pTool = registry.create(t.strType);                           // 20261029 ZJH 建实例
        REQUIRE(pTool);                                                                      // 20261029 ZJH 必须有
        QStringList lstFields;                                                               // 20261029 ZJH 它声明的输出字段名
        for (const FieldDesc& fd : pTool->outputFields()) lstFields << fd.strName;           // 20261029 ZJH 收字段名
        // 20261029 ZJH 名单里的每个图键都得是声明了的输出
        for (const QString& strKey : t.lstImageKeys) {
            const std::string strKeyStd = strKey.toStdString();                              // 20261029 ZJH 图键（std::string）
            CHECK_MESSAGE(lstFields.contains(strKey), "名单写了没声明的图键：" << strKeyStd);
        }
    }
    // 20261029 ZJH 核 ①：逐个注册类型
    for (const QString& strType : registry.typeNames()) {
        std::unique_ptr<ITool> pTool = registry.create(strType);                             // 20261029 ZJH 建实例
        if (!pTool) continue;                                                                // 20261029 ZJH 建不出来的不归本用例管
        bool bHasImage = false;                                                              // 20261029 ZJH 声明了 image 输出？
        for (const FieldDesc& fd : pTool->outputFields()) bHasImage = bHasImage || fd.strName == QLatin1String("image");   // 20261029 ZJH 扫一遍
        const std::string strTypeStd = strType.toStdString();                                // 20261029 ZJH 类型名（std::string）
        // 20261029 ZJH 声明了 image 输出就必须在名单里（否则失败早退清旧图这条没人照）
        if (bHasImage) CHECK_MESSAGE(lstListed.contains(strType), "出图节点不在名单里：" << strTypeStd);
    }
}
