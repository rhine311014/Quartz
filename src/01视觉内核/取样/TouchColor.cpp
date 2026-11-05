// 20261021 ZJH Q16c-P2 取样：教颜色（设计 docs/superpowers/specs/2026-10-21-quartz-q16c-color-image-design.md §2，取舍 C-a）。
// 光标处取一个小圆，彩图转 YUV 后统计 U / V 的均值与协方差，按工具的 teachName 写进 classes（同名替换）；Ctrl 单击并进同名类（放宽）。
// 颜色模型的数学与 JSON 口径与颜色识别插件共用 abi/ColorClasses.h，一致性由合同用例（TestColorRecognize 末尾）钉住
#include "TouchInternal.h"
#include "ColorClasses.h"     // 20261021 ZJH abi 下的颜色模型（插件也用这一份）
#include <QCoreApplication>   // QCoreApplication::translate
#include <QPointF>
#include <algorithm>
#include <cmath>
#include <vector>

namespace quartz::vision::touch::detail {

namespace {

constexpr double kColorRadiusFactor = 3.0;   // 20261021 ZJH 取样圆半径 = 3 × 拾取半径
constexpr double kColorRadiusMin = 4.0;      // 20261021 ZJH 夹到 4–30 px：太小样本不够，太大容易跨到别的颜色
constexpr double kColorRadiusMax = 30.0;     // 20261031 ZJH 取样圆半径上限
constexpr double kMaxSpread = 12.0;          // 20261021 ZJH 圆里 U / V 的较大标准差超过它 = 混了几种颜色（均匀色块只有几个灰度级）
const QString kKeyClasses = QStringLiteral("classes");     // 20261021 ZJH 颜色类（照插件 ColorRecognizeParams）
const QString kKeyTeachName = QStringLiteral("teachName");  // 20261021 ZJH 教的颜色名

// 20261021 ZJH 圆的预览折线（36 段闭合）
abi::OverlayItem circleOutline(double dRow, double dCol, double dRadius) {
    abi::OverlayItem it;   // 20261021 ZJH 折线图元
    it.kind = abi::OverlayKind::Polyline;  // 20261031 ZJH 图元种类：折线
    for (int i = 0; i <= 36; ++i) {        // 20261031 ZJH 0 到 36 共 37 个点，首尾重合成闭合圆
        const double a = 2.0 * 3.14159265358979323846 * i / 36.0;  // 20261031 ZJH 第 i 个点的角度（弧度）
        it.pts.push_back(QPointF(dCol + dRadius * std::cos(a), dRow + dRadius * std::sin(a)));  // 20261031 ZJH 按列、行顺序放点（x 是列、y 是行）
    }
    return it;  // 20261031 ZJH 返回圆的折线
}

// 20261021 ZJH 同名类替换（没有就追加），交回新的清单 JSON
QString replaceClass(const QString& strJson, const abi::ColorClass& c, bool* pReplaced = nullptr) {
    QVector<abi::ColorClass> vec = abi::parseColorClasses(strJson);   // 20261021 ZJH 现有的（格式坏的项丢掉）
    bool bFound = false;                // 20261031 ZJH 有没有同名的类
    for (abi::ColorClass& e : vec) {    // 20261031 ZJH 逐个找同名类
        if (e.strName == c.strName) {   // 20261021 ZJH 同名：替换
            e = c;                      // 20261031 ZJH 用新统计整个替换
            bFound = true;              // 20261031 ZJH 记下找到了
        }
    }
    if (!bFound) vec.push_back(c);   // 20261021 ZJH 新名：追加
    if (pReplaced) *pReplaced = bFound;   // 20261021 ZJH Q16c 评审 B-18：摘要要分新增 / 替换
    return abi::serializeColorClasses(vec);  // 20261031 ZJH 序列化成新的清单 JSON
}

}   // namespace

// 20261031 ZJH 光标处取一个小圆教颜色：统计 U、V 的均值与协方差，写进同名类
TouchProposal proposeColor(const HalconCpp::HImage& img, double dRow, double dCol, const TouchOptions& opt) {
    if (img.CountChannels().L() < 3) {   // 20261021 ZJH 颜色要三通道（图像源别开转灰度）
        // 20261031 ZJH 返回失败：灰度图教不了颜色
        return failedProposal(TouchTool::ColorClass, QCoreApplication::translate("TouchSample", "教颜色要彩色图（三通道）：图像源别开「转灰度」"));
    }
    // 20261021 ZJH Q16c 评审 A-1：只认 8 位（色度的 128 平移、亮度下限、散度门槛都按 8 位定，与颜色识别插件同一口径）
    const QString strType = QString::fromUtf8(img.GetImageType().S().Text());
    if (strType != QLatin1String("byte")) {  // 20261031 ZJH 不是 8 位就拒绝
        // 20261031 ZJH 返回失败，写明当前像素类型
        return failedProposal(TouchTool::ColorClass, QCoreApplication::translate("TouchSample", "教颜色要 8 位彩图（这张是 %1）：上游先用预处理第⑥段转 8 位").arg(strType));
    }
    const QString strName = opt.mapCur.value(kKeyTeachName).toString().trimmed();   // 20261021 ZJH 教成哪个名字
    // 20261031 ZJH 没填颜色名就教不了
    if (strName.isEmpty()) return failedProposal(TouchTool::ColorClass, QCoreApplication::translate("TouchSample", "先在属性里填「取样教的颜色名」"));
    // 20261021 ZJH Q16c 评审 A-13：期望按逗号切、* 是通配、unknown 是认不出——颜色名撞上它们，判定永远对不上
    // 20261031 ZJH 名字含逗号、是通配符或 unknown 都会让判定对不上
    if (strName.contains(QLatin1Char(',')) || strName.contains(QChar(0xFF0C)) || strName == QStringLiteral("*")
        || strName.compare(QStringLiteral("unknown"), Qt::CaseInsensitive) == 0) {
        // 20261031 ZJH 返回失败，提示改名
        return failedProposal(TouchTool::ColorClass, QCoreApplication::translate("TouchSample", "颜色名不能含逗号，也不能是 * 或 unknown：改一下「取样教的颜色名」"));
    }
    const double dRadius = std::clamp(kColorRadiusFactor * opt.dPickRadiusPx, kColorRadiusMin, kColorRadiusMax);   // 20261021 ZJH 取样圆半径
    HalconCpp::HRegion hoDisc;   // 20261021 ZJH 取样圆（夹到图内）
    hoDisc.GenCircle(dRow, dCol, dRadius);           // 20261031 ZJH 以光标为圆心生成取样圆
    hoDisc = hoDisc.Intersection(img.GetDomain());   // 20261021 ZJH 夹到图的 domain 里（Q16c 评审 A-9：domain 外的像素没算过）
    HalconCpp::HTuple htRows, htCols;                // 20261031 ZJH 圆内各点的行、列
    hoDisc.GetRegionPoints(&htRows, &htCols);        // 20261031 ZJH 取出圆内全部像素坐标
    // 20261031 ZJH 圆内像素太少：光标基本在图外
    if (htRows.Length() < 9) return failedProposal(TouchTool::ColorClass, QCoreApplication::translate("TouchSample", "光标在图外"));
    // 20261021 ZJH 只在圆的外接块上转 YUV（不整幅转）
    Hlong nR1 = 0, nC1 = 0, nR2 = 0, nC2 = 0;
    hoDisc.SmallestRectangle1(&nR1, &nC1, &nR2, &nC2);  // 20261031 ZJH 取样圆的外接矩形
    const HalconCpp::HImage hoPatch = img.CropRectangle1(nR1, nC1, nR2, nC2);   // 20261021 ZJH 小块（坐标原点 nR1 / nC1）
    HalconCpp::HImage hoG, hoB;  // 20261031 ZJH G、B 两个通道
    const HalconCpp::HImage hoR = hoPatch.Decompose3(&hoG, &hoB);                  // 20261031 ZJH 拆成 R、G、B 三通道
    HalconCpp::HImage hoU, hoV;  // 20261031 ZJH U、V 两个色度通道
    const HalconCpp::HImage hoY = hoR.TransFromRgb(hoG, hoB, &hoU, &hoV, "yuv");   // 20261021 ZJH 同插件：亮度归一化的 U / V（取舍 C-h）
    const HalconCpp::HTuple htPr = htRows - HalconCpp::HTuple(nR1);   // 20261021 ZJH 圆内点换到小块坐标（元组整体减）
    const HalconCpp::HTuple htPc = htCols - HalconCpp::HTuple(nC1);   // 20261031 ZJH 列坐标同样换到小块坐标
    const HalconCpp::HTuple htY = hoY.GetGrayval(htPr, htPc);   // 20261021 ZJH 亮度
    const HalconCpp::HTuple htU = hoU.GetGrayval(htPr, htPc);   // 20261031 ZJH U 通道取值
    const HalconCpp::HTuple htV = hoV.GetGrayval(htPr, htPc);   // 20261031 ZJH V 通道取值
    std::vector<double> vecU(static_cast<std::size_t>(htU.Length())), vecV(static_cast<std::size_t>(htV.Length()));  // 20261031 ZJH 每个像素的色度 U、V
    for (Hlong i = 0; i < htU.Length(); ++i) {   // 20261021 ZJH 与插件同一口径（abi::chromaOf）
        // 20261031 ZJH 按亮度归一化算出这个像素的色度
        abi::chromaOf(htY[i].D(), htU[i].D(), htV[i].D(), &vecU[static_cast<std::size_t>(i)], &vecV[static_cast<std::size_t>(i)]);
    }
    const abi::ColorClass c = abi::colorStatsOf(strName, vecU.data(), vecV.data(), static_cast<int>(vecU.size()));  // 20261031 ZJH 按色度样本统计均值与协方差，成为这一类
    const double dSpread = abi::colorSpread(c);   // 20261021 ZJH 散不散
    // 20261021 ZJH Q16c 评审 A-12 / B-15：归一化把暗像素的 U / V 放大 128 / Y 倍（噪声一起放大），门槛按圆里的平均亮度同比放宽——
    //   暗红、深蓝、棕色线这类暗色才教得进去
    double dYSum = 0.0;
    for (Hlong i = 0; i < htY.Length(); ++i) dYSum += htY[i].D();  // 20261031 ZJH 累加圆内亮度
    const double dMeanY = htY.Length() > 0 ? dYSum / static_cast<double>(htY.Length()) : abi::kChromaYRef;   // 20261021 ZJH 平均亮度
    // 20261031 ZJH 散度门槛：亮度越暗放得越宽，亮度有下限防除零
    const double dMaxSpread = kMaxSpread * std::max(1.0, abi::kChromaYRef / std::max(dMeanY, abi::kChromaYFloor));
    if (dSpread > dMaxSpread) {  // 20261031 ZJH 散度超门槛：混了几种颜色
        // 20261031 ZJH 返回失败，带上散度值
        return failedProposal(TouchTool::ColorClass, QCoreApplication::translate("TouchSample", "这里颜色不均（散度 %1，像混了几种颜色）：停在一块颜色均匀的地方").arg(dSpread, 0, 'f', 1));
    }
    TouchProposal p;   // 20261021 ZJH 建议：只写 classes（不写框，取舍 C-a）
    p.bOk = true;      // 20261031 ZJH 建议有效
    p.eTool = TouchTool::ColorClass;  // 20261031 ZJH 是教颜色的建议
    bool bReplaced = false;   // 20261021 ZJH 同名替换还是新增
    // 20261031 ZJH 同名替换或追加后的清单写进建议参数
    p.params.insert(kKeyClasses, replaceClass(opt.mapCur.value(kKeyClasses).toString(), c, &bReplaced));
    p.vecPreview.push_back(circleOutline(dRow, dCol, dRadius));   // 20261021 ZJH 预览：取样圆
    // 20261031 ZJH 摘要：新增或替换、色度均值与散度
    p.strSummary = (bReplaced ? QCoreApplication::translate("TouchSample", "替换「%1」 · U %2 V %3 · 散度 %4")
                              : QCoreApplication::translate("TouchSample", "新增「%1」 · U %2 V %3 · 散度 %4"))
                       .arg(strName)
                       .arg(c.dMuU, 0, 'f', 0)
                       .arg(c.dMuV, 0, 'f', 0)
                       .arg(dSpread, 0, 'f', 1);
    return p;  // 20261031 ZJH 返回建议
}

// 20261031 ZJH Ctrl 单击放宽：新取的样本并进当前参数里的同名类
TouchProposal widenColor(const TouchProposal& p, const QVariantMap& curParams) {
    if (!p.bOk || p.eTool != TouchTool::ColorClass) return p;   // 20261021 ZJH 不是教颜色的建议：原样
    const QString strName = curParams.value(kKeyTeachName).toString().trimmed();   // 20261021 ZJH 同名类
    // 20261021 ZJH 建议里这一类就是新取的样本；当前参数里同名的那一类是已有的——两份合并（放宽，同斑点的 Q16-R2 口径）
    abi::ColorClass cNew, cOld;
    for (const abi::ColorClass& e : abi::parseColorClasses(p.params.value(kKeyClasses).toString())) {  // 20261031 ZJH 在建议里找这一类
        if (e.strName == strName) cNew = e;  // 20261031 ZJH 同名即新取的样本
    }
    for (const abi::ColorClass& e : abi::parseColorClasses(curParams.value(kKeyClasses).toString())) {  // 20261031 ZJH 在当前参数里找这一类
        if (e.strName == strName) cOld = e;  // 20261031 ZJH 同名即已有的类
    }
    if (cNew.dCount <= 0.0) return p;   // 20261021 ZJH Q16c 评审 A-14：建议里没有这个名字的类（教之后改了名）：原样，免得追加一个空名类
    TouchProposal q = p;   // 20261021 ZJH 放宽后的建议
    const abi::ColorClass cMerged = abi::mergeColorStats(cOld, cNew);   // 20261021 ZJH 没有同名的：就是新的那份
    // 20261031 ZJH 合并后的类替换进当前清单，写进建议参数
    q.params.insert(kKeyClasses, replaceClass(curParams.value(kKeyClasses).toString(), cMerged));
    // 20261031 ZJH 摘要：合并后的色度均值、散度与样本数
    q.strSummary = QCoreApplication::translate("TouchSample", "并进「%1」：U %2 V %3 · 散度 %4 · 样本 %5")
                       .arg(strName)
                       .arg(cMerged.dMuU, 0, 'f', 0)
                       .arg(cMerged.dMuV, 0, 'f', 0)
                       .arg(abi::colorSpread(cMerged), 0, 'f', 1)
                       .arg(cMerged.dCount, 0, 'f', 0);
    return q;  // 20261031 ZJH 返回放宽后的建议
}

// 20261031 ZJH 预检：已教的颜色清单要解析得了
bool validateColor(const QVariantMap& merged, QString* pWhy) {
    bool bBad = false;   // 20261021 ZJH 颜色类 JSON 有没有坏项（同插件 fromSet 的拒收口径）
    abi::parseColorClasses(merged.value(kKeyClasses).toString(), &bBad);  // 20261031 ZJH 解析一遍，只看有没有坏项
    if (bBad) {          // 20261031 ZJH 有坏项就不通过
        if (pWhy) *pWhy = QCoreApplication::translate("TouchSample", "已教的颜色格式不对");  // 20261031 ZJH 写明原因
        return false;    // 20261031 ZJH 返回不通过
    }
    return true;         // 20261031 ZJH 返回通过
}

}   // namespace quartz::vision::touch::detail
