#include "ScratchLinesParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260916 ZJH spec()/validateParams 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
const QVector<abi::ParamSpec>& ScratchLinesParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec shape = spec("shape", "区域形状", T::Field, "区域", P::Enum, QStringLiteral("rect1"));
        shape.lstEnumText = {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")};
        shape.lstEnumValue = {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")};
        v.push_back(shape);
        abi::ParamSpec r1 = spec("roiRect1", "矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 140.0}});
        r1.lstEnumText = {QStringLiteral("rect1")}; r1.strDependKey = QStringLiteral("shape"); r1.lstShowWhen = {QStringLiteral("rect1")}; v.push_back(r1);
        abi::ParamSpec r2 = spec("roiRect2", "旋转矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
        r2.lstEnumText = {QStringLiteral("rect2")}; r2.strDependKey = QStringLiteral("shape"); r2.lstShowWhen = {QStringLiteral("rect2")}; v.push_back(r2);
        abi::ParamSpec rc = spec("roiCircle", "圆区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 40.0}});
        rc.lstEnumText = {QStringLiteral("circle")}; rc.strDependKey = QStringLiteral("shape"); rc.lstShowWhen = {QStringLiteral("circle")}; v.push_back(rc);

        abi::ParamSpec ld = spec("lightDark", "线的极性", T::Field, "提取", P::Enum, QStringLiteral("dark"));
        ld.lstEnumValue = {QStringLiteral("dark"), QStringLiteral("light")};
        ld.lstEnumText = {QStringLiteral("暗线（比周围暗）"), QStringLiteral("亮线（比周围亮）")};
        ld.strTip = QStringLiteral("划痕在同轴光下多半是暗的，在低角度光下多半是亮的。选错一个字就一条都找不到");
        v.push_back(ld);
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Field, "提取", P::Double, 1.5);
        sg.varMin = 0.5; sg.varMax = 10.0; sg.nDecimals = 2;
        sg.strTip = QStringLiteral("书 10.2.3：要提的线宽 w（半径）时 σ ≥ w/√3——宽 4 px 的线 σ 至少 2.3。"
                                   "σ 小了粗线会被拆成两条边，σ 大了细线会糊没。线太宽时书建议先把图缩小");
        v.push_back(sg);
        abi::ParamSpec lo = spec("lowThresh", "低阈值", T::Field, "提取", P::Double, 3.0);
        lo.varMin = 0.0; lo.varMax = 255.0; lo.nDecimals = 1;
        lo.strTip = QStringLiteral("滞后阈值的低档：线段能延伸到多弱的地方。σ 越大二阶导越小，两个阈值都要跟着调低");
        v.push_back(lo);
        abi::ParamSpec hi = spec("highThresh", "高阈值", T::Field, "提取", P::Double, 8.0);
        hi.varMin = 0.0; hi.varMax = 255.0; hi.nDecimals = 1;
        hi.strTip = QStringLiteral("滞后阈值的高档：一条线至少要有一点比它强才算数。**必须 ≥ 低阈值**。"
                                   "书 16.2 用 calculate_lines_gauss_parameters 从线宽与对比度反推这两个数");
        v.push_back(hi);
        abi::ParamSpec ew = spec("extractWidth", "量线宽", T::Field, "提取", P::Bool, true);
        ew.strTip = QStringLiteral("开着才有每条线的宽度（maxWidth / widths）。关掉快一点，宽度字段留 NaN");
        v.push_back(ew);
        abi::ParamSpec lm = spec("lineModel", "线形模型", T::Expert, "提取", P::Enum, QStringLiteral("bar-shaped"));
        lm.lstEnumValue = {QStringLiteral("bar-shaped"), QStringLiteral("gaussian"), QStringLiteral("parabolic")};
        lm.lstEnumText = {QStringLiteral("条形（缺省）"), QStringLiteral("高斯形"), QStringLiteral("抛物线形")};
        lm.strTip = QStringLiteral("只在「量线宽」开着时起作用（书 10.2.3 的注意）。多数场景用条形；线很清晰锐利选抛物线，糊的选高斯");
        v.push_back(lm);
        abi::ParamSpec cj = spec("completeJunctions", "补接断点", T::Expert, "提取", P::Bool, true);
        cj.strTip = QStringLiteral("线在交叉处断开时尝试接上。划痕常常是断断续续的，缺省开");
        v.push_back(cj);
        abi::ParamSpec mnl = spec("minLength", "最短长度", T::Field, "筛选", P::Double, 20.0);
        mnl.varMin = 0.0; mnl.varMax = 1e9; mnl.nDecimals = 1; mnl.strSuffix = QStringLiteral("px");
        mnl.strTip = QStringLiteral("比这短的不算划痕——纹理本身的短脊线全靠它滤掉，这是本节点最要紧的一个数");
        v.push_back(mnl);
        abi::ParamSpec mxl = spec("maxLength", "最长长度", T::Expert, "筛选", P::Double, 1e9);
        mxl.varMin = 0.0; mxl.varMax = 1e9; mxl.nDecimals = 1; mxl.strSuffix = QStringLiteral("px");
        v.push_back(mxl);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec mo = spec("maxOverlay", "叠加上限", T::Expert, "显示", P::Int, 100);
        mo.varMin = 0; mo.varMax = 500; v.push_back(mo);
        // 20260929 ZJH 讲义精读 P2：lines_gauss 的单帧上限（set_operator_timeout，文档写明它支持取消式超时）。
        // 与形状匹配 / 灰度匹配同键同口径：0 = 自动（10 秒兜底）
        abi::ParamSpec tmo = spec("timeoutMs", "单帧提线上限", T::Hidden, "提线", P::Int, 0);
        tmo.varMin = 0; tmo.varMax = 60000; tmo.strSuffix = QStringLiteral("ms");
        tmo.strTip = QStringLiteral("毫秒；0 = 自动（10 秒兜底）。超时按「没扫完」判 NG，绝不无限期等待");
        v.push_back(tmo);

        auto judge = [](const char* szKey, const char* szLabel, const char* szUnit, const char* szTip) {
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, 1e9);
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 2; s.strSuffix = QString::fromUtf8(szUnit); s.strTip = QString::fromUtf8(szTip);
            return s;
        };
        v.push_back(judge("countMax", "条数上限", "条", "0 = 一条划痕都不许有"));
        v.push_back(judge("lengthMax", "最长划痕上限", "px", "「有没有哪一条特别长」。一百条短划痕与一条长划痕严重程度不同"));
        v.push_back(judge("totalLengthMax", "总长度上限", "px", "所有划痕长度之和"));
        v.push_back(judge("widthMax", "最宽划痕上限", "px", "各条平均线宽的最大值；「量线宽」关着时恒 NaN，挂了上限会判 NG——要判宽度就把它打开"));
        return v;
    }();
    return s_vecSpecs;
}

bool ScratchLinesParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "ScratchLines")) return false;
    // 跨键校验在写成员之前（拒绝 = 一个字都没改）
    const double dLow = c.value(QStringLiteral("lowThresh")).toDouble();
    const double dHigh = c.value(QStringLiteral("highThresh")).toDouble();
    if (dHigh < dLow) {
        if (pErr) *pErr = QCoreApplication::translate("ScratchLinesParams", "高阈值 %1 小于低阈值 %2：滞后阈值的高档不能比低档还低").arg(dHigh, 0, 'f', 1).arg(dLow, 0, 'f', 1);
        return false;
    }
    const double dMinLen = c.value(QStringLiteral("minLength")).toDouble();
    const double dMaxLen = c.value(QStringLiteral("maxLength")).toDouble();
    if (dMinLen > dMaxLen) {
        if (pErr) *pErr = QCoreApplication::translate("ScratchLinesParams", "最短长度 %1 大于最长长度 %2：这样筛不出任何线").arg(dMinLen, 0, 'f', 1).arg(dMaxLen, 0, 'f', 1);
        return false;
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_roi.strShape = c.value(QStringLiteral("shape")).toString();
    const QVariantMap r1 = c.value(QStringLiteral("roiRect1")).toMap();
    m_roi.dR1 = r1.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r1.value(QStringLiteral("c1")).toDouble();
    m_roi.dR2 = r1.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r1.value(QStringLiteral("c2")).toDouble();
    const QVariantMap r2 = c.value(QStringLiteral("roiRect2")).toMap();
    m_roi.dRow2 = r2.value(QStringLiteral("row")).toDouble(); m_roi.dCol2 = r2.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r2.value(QStringLiteral("phi")).toDouble();
    m_roi.dLen1 = r2.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r2.value(QStringLiteral("len2")).toDouble();
    const QVariantMap rc = c.value(QStringLiteral("roiCircle")).toMap();
    m_roi.dRowC = rc.value(QStringLiteral("row")).toDouble(); m_roi.dColC = rc.value(QStringLiteral("col")).toDouble();
    m_roi.dRadius = rc.value(QStringLiteral("radius")).toDouble();
    m_strLightDark = c.value(QStringLiteral("lightDark")).toString();
    m_dSigma = c.value(QStringLiteral("sigma")).toDouble();
    m_dLow = dLow; m_dHigh = dHigh;
    m_bExtractWidth = c.value(QStringLiteral("extractWidth")).toBool();
    m_strLineModel = c.value(QStringLiteral("lineModel")).toString();
    m_bCompleteJunctions = c.value(QStringLiteral("completeJunctions")).toBool();
    m_dMinLength = dMinLen; m_dMaxLength = dMaxLen;
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();
    m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();   // 20260929 ZJH 旧配方没有这个键时 validate 补缺省 0
    m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();
    m_dLengthMax = c.value(QStringLiteral("lengthMax")).toDouble();
    m_dTotalLengthMax = c.value(QStringLiteral("totalLengthMax")).toDouble();
    m_dWidthMax = c.value(QStringLiteral("widthMax")).toDouble();
    return true;
}

void ScratchLinesParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("shape"), m_roi.strShape);
    o.insert(QStringLiteral("roiRect1"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("roiRect2"), QJsonObject{{"row", m_roi.dRow2}, {"col", m_roi.dCol2}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    o.insert(QStringLiteral("roiCircle"), QJsonObject{{"row", m_roi.dRowC}, {"col", m_roi.dColC}, {"radius", m_roi.dRadius}});
    o.insert(QStringLiteral("lightDark"), m_strLightDark);
    o.insert(QStringLiteral("sigma"), m_dSigma);
    o.insert(QStringLiteral("lowThresh"), m_dLow);
    o.insert(QStringLiteral("highThresh"), m_dHigh);
    o.insert(QStringLiteral("extractWidth"), m_bExtractWidth);
    o.insert(QStringLiteral("lineModel"), m_strLineModel);
    o.insert(QStringLiteral("completeJunctions"), m_bCompleteJunctions);
    o.insert(QStringLiteral("minLength"), m_dMinLength);
    o.insert(QStringLiteral("maxLength"), m_dMaxLength);
    o.insert(QStringLiteral("maxOverlay"), m_nMaxOverlay);
    o.insert(QStringLiteral("timeoutMs"), m_nTimeoutMs);   // 20260929 ZJH
    o.insert(QStringLiteral("countMax"), m_dCountMax);
    o.insert(QStringLiteral("lengthMax"), m_dLengthMax);
    o.insert(QStringLiteral("totalLengthMax"), m_dTotalLengthMax);
    o.insert(QStringLiteral("widthMax"), m_dWidthMax);
}

void ScratchLinesParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
