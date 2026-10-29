#pragma once
// 20260930 ZJH P7b–P7d（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md 裁定 P7-b / P7-d / P7-g）：
// 三个深度学习节点（分类 / 异常检测 / 分割）共用的参数与运行骨架。header-only、全部 inline（同 ToolHelpers.h：各插件 DLL 各内联一份，不进导出表）；
// 交付包、预处理、模型缓存、裁剪在 DlPackage.h（源文件编进各 DL 插件与用例）。
#include "DlPackage.h"
#include "ToolContext.h"
#include "ToolHelpers.h"
#include "ToolStatus.h"
#include <QCoreApplication>
#include <QJsonObject>
#include <QVariantMap>

namespace quartz::tools::dl {

// 20260930 ZJH 标准件坐标里的轴对齐检测框（placeRect1Roi 只认 dR1 dC1 dR2 dC2 四个成员）
struct DlRect1 {
    double dR1 = 0.0, dC1 = 0.0, dR2 = 479.0, dC2 = 639.0;   // 缺省罩住 640×480
};

// 20260930 ZJH 共用参数：输入图、交付包目录、推理设备、检测区域（全图 / 矩形）
struct DlCommonParams {
    QString  strImageFrom = QStringLiteral("图像源.image");   // 输入图键
    QString  strModelDir;                                    // 交付包目录（相对路径按配方目录解）
    DlDevice device = DlDevice::Auto;                        // 推理设备
    bool     bWhole = true;                                  // 检测区域 = 全图
    DlRect1  roi;                                            // 矩形检测框（标准件坐标，含两端）
    QString  strPrevModelDir;                                // 20261029 ZJH 上一版交付包目录（只给界面的部署 / 退回用，推理不读）

    // 20260930 ZJH 共用的五个参数规格：交付包、设备（模型组）；检测区域、检测框（区域组）；输入图键（专家档）
    static void appendSpecs(QVector<abi::ParamSpec>& v) {
        using T = abi::ParamTier; using P = abi::ParamType;
        abi::ParamSpec dir = spec("modelDir", "模型交付包", T::Field, "模型", P::Folder, QString());
        dir.strTip = QStringLiteral("姊妹项目 QuartzDeepLearningTool 导出的**交付包目录**（里面有 manifest.json 与 model.hdl）。"
                                    "预处理、类别名、异常阈值全在包里，节点上不重复填；换模型 = 换目录。相对路径按配方目录解");
        v.push_back(dir);
        abi::ParamSpec dev = spec("device", "推理设备", T::Field, "模型", P::Enum, QStringLiteral("auto"));
        dev.lstEnumValue = {QStringLiteral("auto"), QStringLiteral("cpu"), QStringLiteral("gpu")};
        dev.lstEnumText = {QStringLiteral("自动"), QStringLiteral("CPU"), QStringLiteral("GPU")};
        dev.strTip = QStringLiteral("自动：有 GPU 用 GPU，没有退 CPU（节拍可能慢一个量级，看节点耗时）。"
                                    "TensorRT 优化过的包（精度 fp16 / int8）只能用 GPU");
        v.push_back(dev);
        abi::ParamSpec region = spec("region", "检测区域", T::Field, "区域", P::Enum, QStringLiteral("whole"));
        region.lstEnumValue = {QStringLiteral("whole"), QStringLiteral("rect")};
        region.lstEnumText = {QStringLiteral("全图"), QStringLiteral("矩形")};
        region.strTip = QStringLiteral("全图：整张图拉伸到模型输入尺寸（姊妹项目训练时就是整图）。"
                                       "矩形：只把框里送进模型——框画在标准件坐标里，跟着基准连旋转一起摆正后裁；训练图是整图时这里就该用全图");
        v.push_back(region);
        abi::ParamSpec roi = spec("roi", "检测框", T::Field, "区域", P::Roi,
                                  QVariantMap{{QStringLiteral("r1"), 0.0}, {QStringLiteral("c1"), 0.0}, {QStringLiteral("r2"), 479.0}, {QStringLiteral("c2"), 639.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};
        roi.strDependKey = QStringLiteral("region");
        roi.lstShowWhen = {QStringLiteral("rect")};
        v.push_back(roi);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        // 20261027 ZJH A4（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md 裁定 A4-5）：部署新模型时记下上一版，「退回上一版」两者互换。
        // 只给界面的部署 / 退回用，推理不读它
        // 20261029 ZJH 全仓审核 A5「违反模块规定」第 2 条（README 新增算子清单第 8 条）：原先「不进 read」、toJson 也不写——
        // 走 ITool::save / load 的存盘一存再打开就退回空。现在 read / toJson 都带上（推理照旧不读它）
        abi::ParamSpec prev = spec("prevModelDir", "上一版模型", T::Expert, "模型", P::Folder, QString());
        prev.strTip = QStringLiteral("部署新模型时自动记下的上一版交付包目录；「样本」页的「退回上一版」把它与「模型交付包」互换。手改没有必要");
        v.push_back(prev);
    }
    // 20260930 ZJH 从已校验（钳位、填缺省）过的值集读
    void read(const abi::ParamSet& c) {
        strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
        strModelDir = c.value(QStringLiteral("modelDir")).toString();
        const QString strDev = c.value(QStringLiteral("device")).toString();
        device = strDev == QLatin1String("cpu") ? DlDevice::Cpu : strDev == QLatin1String("gpu") ? DlDevice::Gpu : DlDevice::Auto;
        bWhole = c.value(QStringLiteral("region")).toString() != QLatin1String("rect");
        const QVariantMap m = c.value(QStringLiteral("roi")).toMap();
        roi.dR1 = m.value(QStringLiteral("r1")).toDouble(); roi.dC1 = m.value(QStringLiteral("c1")).toDouble();
        roi.dR2 = m.value(QStringLiteral("r2")).toDouble(); roi.dC2 = m.value(QStringLiteral("c2")).toDouble();
        strPrevModelDir = c.value(QStringLiteral("prevModelDir")).toString();   // 20261029 ZJH 上一版模型（规格第 8 条三处之 fromSet）
    }
    void toJson(QJsonObject& o) const {
        o.insert(QStringLiteral("imageFrom"), strImageFrom);
        o.insert(QStringLiteral("modelDir"), strModelDir);
        o.insert(QStringLiteral("device"), device == DlDevice::Cpu ? QStringLiteral("cpu") : device == DlDevice::Gpu ? QStringLiteral("gpu") : QStringLiteral("auto"));
        o.insert(QStringLiteral("region"), bWhole ? QStringLiteral("whole") : QStringLiteral("rect"));
        o.insert(QStringLiteral("roi"), QJsonObject{{QStringLiteral("r1"), roi.dR1}, {QStringLiteral("c1"), roi.dC1},
                                                    {QStringLiteral("r2"), roi.dR2}, {QStringLiteral("c2"), roi.dC2}});
        o.insert(QStringLiteral("prevModelDir"), strPrevModelDir);   // 20261029 ZJH 上一版模型（规格第 8 条三处之 toJson）
    }
};

// 20260930 ZJH 一次推理交给节点去判的东西
struct DlRunOut {
    bool   bOutside = false;                  // 框的中心被基准推出图外：没推理，业务 NG（与其它算子的出图预检同口径）
    DlCrop crop;                              // 送进模型的图与回原图的矩阵
    HalconCpp::HTuple hvResult;               // 结果字典（bOutside 时为空）
    QVector<abi::OverlayItem> ovRegion;       // 检测框叠加（矩形模式；全图时为空）
    QPointF ptAnchor{10.0, 10.0};             // 文字叠加的锚点（x = 列，y = 行）：框的第一个角 / 图的左上角
};

// 20260930 ZJH 骨架：取图 → 准备会话（清单 / 种类 / 模型：失败 = 配置错误）→ 出图预检 → 裁剪 → 查停止与截止 → 推理。
// hoBase 由节点显式传（就是 ctx.hoBase）：读不读基准写在节点源码里看得见（跟随基准登记在 NodeRefs.cpp，TestFieldDecl 扫源码对账）；只有矩形模式用它。
// 返回 Ok 时 *pOut 可用；其余状态 ctx.strError 已写好。推理本身不能中途放弃（裁定 P7-a），所以开跑前查一次停止与截止
inline abi::ToolStatus dlRun(abi::ToolContext& ctx, const DlCommonParams& p, const HalconCpp::HHomMat2D& hoBase, DlKind kind, DlSession& session, DlRunOut* pOut) {
    abi::ResultTable& table = ctx.table();
    if (!table.hasImage(p.strImageFrom)) {   // 接线错：上游没这张图
        ctx.strError = QCoreApplication::translate("DlNode", "没有输入图：%1").arg(p.strImageFrom);
        return abi::ToolStatus::BadInput;
    }
    if (!session.prepare(p.strModelDir, kind, p.device, &ctx.strError)) return abi::ToolStatus::ConfigError;   // 包 / 种类 / 设备不对：配置问题
    try {
        const HalconCpp::HImage img = table.image(p.strImageFrom);
        if (p.bWhole) {
            if (!wholeImage(img, &pOut->crop, &ctx.strError)) return abi::ToolStatus::Failed;
        } else {
            // 框跟着基准走：先画出它在当前图上的位置（叠加与出图预检用），再按基准摆正裁
            const PlacedRect placed = placeRect1Roi(p.roi, hoBase);
            const abi::OverlayItem ovRect = rectOverlay(placed.dRow, placed.dCol, placed.dPhi, placed.dLen1, placed.dLen2);
            pOut->ovRegion.push_back(ovRect);
            if (!ovRect.pts.isEmpty()) pOut->ptAnchor = ovRect.pts.first();
            if (centerOutsideImage(placed.dRow, placed.dCol, static_cast<double>(img.Width()), static_cast<double>(img.Height()))) {
                pOut->bOutside = true;   // 零件缺失 / 来料偏位：业务 NG，不推理
                return abi::ToolStatus::Ok;
            }
            if (!cropRect1(img, p.roi.dR1, p.roi.dC1, p.roi.dR2, p.roi.dC2, hoBase, &pOut->crop, &ctx.strError)) return abi::ToolStatus::Failed;
        }
    } catch (const HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
    if (ctx.stopRequested()) { ctx.strError = QStringLiteral("stop requested"); return abi::ToolStatus::Aborted; }   // 协作停止：本轮被停，不是 NG
    if (ctx.deadlinePassed()) { ctx.strError = QStringLiteral("deadline passed"); return abi::ToolStatus::Timeout; }   // 节拍已过：不再开跑一次推理
    if (!session.infer(pOut->crop.hoImage, &pOut->hvResult, &ctx.strError)) return abi::ToolStatus::Failed;
    return abi::ToolStatus::Ok;
}

// 20260930 ZJH 框被推出图外时检查项上的说明（没推理，值是 NaN）
inline QString outsideNote() { return QCoreApplication::translate("DlNode", "检测框的中心被推出图外，没推理"); }

// 20260930 ZJH 区域（原图坐标）→ 轮廓叠加：每个连通域一条折线，最多 nMax 个（点多时抽稀）。会抛 HException（调用方在 try 里）
inline void appendRegionOverlays(const HalconCpp::HObject& hoRegion, abi::OverlayColor color, int nMax, QVector<abi::OverlayItem>* pOv) {
    const HalconCpp::HRegion hoEach = HalconCpp::HRegion(hoRegion).Connection();
    const Hlong nAll = hoEach.CountObj();
    for (Hlong i = 1; i <= nAll && i <= nMax; ++i) {
        HalconCpp::HTuple htRow, htCol;
        hoEach.SelectObj(i).GetRegionContour(&htRow, &htCol);
        if (htRow.Length() < 2) continue;   // 单点区域画不成线
        abi::OverlayItem it;
        it.kind = abi::OverlayKind::Polyline;
        it.color = color;
        fillContourPoints(htRow, htCol, &it.pts);
        pOv->push_back(it);
    }
}

}   // namespace quartz::tools::dl
