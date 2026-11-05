#include "ScratchLinesParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260916 ZJH spec()/validateParams 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
// 20261031 ZJH 参数规格表：属性表按它渲染，校验按它钳位、填缺省
const QVector<abi::ParamSpec>& ScratchLinesParams::specs() {
    // 20261031 ZJH 静态局部表，首次调用时建一次
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 两个枚举的短别名
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 规格列表
        // 20261031 ZJH 区域形状，缺省矩形
        abi::ParamSpec shape = spec("shape", "区域形状", T::Field, "区域", P::Enum, QStringLiteral("rect1"));
        // 20261031 ZJH 三档的显示文字
        shape.lstEnumText = {QStringLiteral("矩形"), QStringLiteral("旋转矩形"), QStringLiteral("圆")};
        // 20261031 ZJH 三档的存盘值
        shape.lstEnumValue = {QStringLiteral("rect1"), QStringLiteral("rect2"), QStringLiteral("circle")};
        v.push_back(shape);  // 20261031 ZJH 登记区域形状
        // 20261031 ZJH 矩形区域，缺省左上 (60, 60) 右下 (140, 140)
        abi::ParamSpec r1 = spec("roiRect1", "矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 60.0}, {"c1", 60.0}, {"r2", 140.0}, {"c2", 140.0}});
        // 20261031 ZJH 形状 rect1，只在选矩形时显示，并登记
        r1.lstEnumText = {QStringLiteral("rect1")}; r1.strDependKey = QStringLiteral("shape"); r1.lstShowWhen = {QStringLiteral("rect1")}; v.push_back(r1);
        // 20261031 ZJH 旋转矩形区域，缺省中心 (100, 100)、两个半长 40
        abi::ParamSpec r2 = spec("roiRect2", "旋转矩形区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"phi", 0.0}, {"len1", 40.0}, {"len2", 40.0}});
        // 20261031 ZJH 形状 rect2，只在选旋转矩形时显示，并登记
        r2.lstEnumText = {QStringLiteral("rect2")}; r2.strDependKey = QStringLiteral("shape"); r2.lstShowWhen = {QStringLiteral("rect2")}; v.push_back(r2);
        // 20261031 ZJH 圆区域，缺省中心 (100, 100)、半径 40
        abi::ParamSpec rc = spec("roiCircle", "圆区域", T::Field, "区域", P::Roi, QVariantMap{{"row", 100.0}, {"col", 100.0}, {"radius", 40.0}});
        // 20261031 ZJH 形状 circle，只在选圆时显示，并登记
        rc.lstEnumText = {QStringLiteral("circle")}; rc.strDependKey = QStringLiteral("shape"); rc.lstShowWhen = {QStringLiteral("circle")}; v.push_back(rc);

        // 20261031 ZJH 线的极性，缺省暗线
        abi::ParamSpec ld = spec("lightDark", "线的极性", T::Field, "提取", P::Enum, QStringLiteral("dark"));
        ld.lstEnumValue = {QStringLiteral("dark"), QStringLiteral("light")};  // 20261031 ZJH 两档的存盘值
        ld.lstEnumText = {QStringLiteral("暗线（比周围暗）"), QStringLiteral("亮线（比周围亮）")};  // 20261031 ZJH 两档的显示文字
        // 20261031 ZJH 提示：极性选错就一条都找不到
        ld.strTip = QStringLiteral("划痕在同轴光下多半是暗的，在低角度光下多半是亮的。选错一个字就一条都找不到");
        v.push_back(ld);  // 20261031 ZJH 登记线的极性
        abi::ParamSpec sg = spec("sigma", "平滑 σ", T::Field, "提取", P::Double, 1.5);  // 20261031 ZJH 平滑 σ，缺省 1.5
        sg.varMin = 0.5; sg.varMax = 10.0; sg.nDecimals = 2;                        // 20261031 ZJH 0.5 到 10，两位小数
        // 20261031 ZJH 提示：σ 与线宽的关系
        sg.strTip = QStringLiteral("书 10.2.3：要提的线宽 w（半径）时 σ ≥ w/√3——宽 4 px 的线 σ 至少 2.3。"
                                   "σ 小了粗线会被拆成两条边，σ 大了细线会糊没。线太宽时书建议先把图缩小");
        v.push_back(sg);  // 20261031 ZJH 登记平滑 σ
        abi::ParamSpec lo = spec("lowThresh", "低阈值", T::Field, "提取", P::Double, 3.0);  // 20261031 ZJH 低阈值，缺省 3
        lo.varMin = 0.0; lo.varMax = 255.0; lo.nDecimals = 1;  // 20261031 ZJH 0 到 255，一位小数
        // 20261031 ZJH 提示：滞后阈值的低档，σ 越大越要调低
        lo.strTip = QStringLiteral("滞后阈值的低档：线段能延伸到多弱的地方。σ 越大二阶导越小，两个阈值都要跟着调低");
        v.push_back(lo);  // 20261031 ZJH 登记低阈值
        abi::ParamSpec hi = spec("highThresh", "高阈值", T::Field, "提取", P::Double, 8.0);  // 20261031 ZJH 高阈值，缺省 8
        hi.varMin = 0.0; hi.varMax = 255.0; hi.nDecimals = 1;  // 20261031 ZJH 0 到 255，一位小数
        // 20261031 ZJH 提示：必须不小于低阈值
        hi.strTip = QStringLiteral("滞后阈值的高档：一条线至少要有一点比它强才算数。**必须 ≥ 低阈值**。"
                                   "书 16.2 用 calculate_lines_gauss_parameters 从线宽与对比度反推这两个数");
        v.push_back(hi);  // 20261031 ZJH 登记高阈值
        abi::ParamSpec ew = spec("extractWidth", "量线宽", T::Field, "提取", P::Bool, true);  // 20261031 ZJH 量线宽，缺省开
        // 20261031 ZJH 提示：关掉时宽度字段留 NaN
        ew.strTip = QStringLiteral("开着才有每条线的宽度（maxWidth / widths）。关掉快一点，宽度字段留 NaN");
        v.push_back(ew);  // 20261031 ZJH 登记量线宽
        // 20261031 ZJH 线形模型（专家档），缺省条形
        abi::ParamSpec lm = spec("lineModel", "线形模型", T::Expert, "提取", P::Enum, QStringLiteral("bar-shaped"));
        // 20261031 ZJH 三档的存盘值
        lm.lstEnumValue = {QStringLiteral("bar-shaped"), QStringLiteral("gaussian"), QStringLiteral("parabolic")};
        // 20261031 ZJH 三档的显示文字
        lm.lstEnumText = {QStringLiteral("条形（缺省）"), QStringLiteral("高斯形"), QStringLiteral("抛物线形")};
        // 20261031 ZJH 提示：只在量线宽时起作用
        lm.strTip = QStringLiteral("只在「量线宽」开着时起作用（书 10.2.3 的注意）。多数场景用条形；线很清晰锐利选抛物线，糊的选高斯");
        v.push_back(lm);  // 20261031 ZJH 登记线形模型
        abi::ParamSpec cj = spec("completeJunctions", "补接断点", T::Expert, "提取", P::Bool, true);  // 20261031 ZJH 补接断点（专家档），缺省开
        cj.strTip = QStringLiteral("线在交叉处断开时尝试接上。划痕常常是断断续续的，缺省开");  // 20261031 ZJH 悬停提示：交叉处断开时尝试接上
        v.push_back(cj);  // 20261031 ZJH 登记补接断点
        abi::ParamSpec mnl = spec("minLength", "最短长度", T::Field, "筛选", P::Double, 20.0);        // 20261031 ZJH 最短长度，缺省 20 px
        mnl.varMin = 0.0; mnl.varMax = 1e9; mnl.nDecimals = 1; mnl.strSuffix = QStringLiteral("px");  // 20261031 ZJH 0 到 1e9 px，一位小数
        // 20261031 ZJH 提示：纹理自身的短脊线全靠它滤掉
        mnl.strTip = QStringLiteral("比这短的不算划痕——纹理本身的短脊线全靠它滤掉，这是本节点最要紧的一个数");
        v.push_back(mnl);  // 20261031 ZJH 登记最短长度
        abi::ParamSpec mxl = spec("maxLength", "最长长度", T::Expert, "筛选", P::Double, 1e9);              // 20261031 ZJH 最长长度（专家档），缺省不限
        mxl.varMin = 0.0; mxl.varMax = 1e9; mxl.nDecimals = 1; mxl.strSuffix = QStringLiteral("px");  // 20261031 ZJH 0 到 1e9 px，一位小数
        v.push_back(mxl);  // 20261031 ZJH 登记最长长度
        // 20261031 ZJH 输入图键（专家档），缺省接图像源
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec mo = spec("maxOverlay", "叠加上限", T::Expert, "显示", P::Int, 100);                 // 20261031 ZJH 叠加上限（专家档），缺省 100
        mo.varMin = 0; mo.varMax = 500; v.push_back(mo);  // 20261031 ZJH 0 到 500 并登记
        // 20260929 ZJH 讲义精读 P2：lines_gauss 的单帧上限（set_operator_timeout，文档写明它支持取消式超时）。
        // 与形状匹配 / 灰度匹配同键同口径：0 = 自动（10 秒兜底）
        abi::ParamSpec tmo = spec("timeoutMs", "单帧提线上限", T::Hidden, "提线", P::Int, 0);
        tmo.varMin = 0; tmo.varMax = 60000; tmo.strSuffix = QStringLiteral("ms");  // 20261031 ZJH 0 到 60000 ms
        // 20261031 ZJH 提示：超时按没扫完判 NG
        tmo.strTip = QStringLiteral("毫秒；0 = 自动（10 秒兜底）。超时按「没扫完」判 NG，绝不无限期等待");
        v.push_back(tmo);  // 20261031 ZJH 登记单帧提线上限

        // 20261031 ZJH 判定规格的构造糖：只判上限，缺省 1e9 即没设
        auto judge = [](const char* szKey, const char* szLabel, const char* szUnit, const char* szTip) {
            // 20261031 ZJH 判定档、判定组、双精度
            abi::ParamSpec s = spec(szKey, szLabel, abi::ParamTier::Judge, "判定", abi::ParamType::Double, 1e9);
            // 20261031 ZJH 量程取哨兵，两位小数，单位与提示按 UTF-8 转
            s.varMin = -1e9; s.varMax = 1e9; s.nDecimals = 2; s.strSuffix = QString::fromUtf8(szUnit); s.strTip = QString::fromUtf8(szTip);
            return s;  // 20261031 ZJH 返回这条判定规格
        };
        v.push_back(judge("countMax", "条数上限", "条", "0 = 一条划痕都不许有"));  // 20261031 ZJH 条数上限
        // 20261031 ZJH 最长划痕上限
        v.push_back(judge("lengthMax", "最长划痕上限", "px", "「有没有哪一条特别长」。一百条短划痕与一条长划痕严重程度不同"));
        v.push_back(judge("totalLengthMax", "总长度上限", "px", "所有划痕长度之和"));  // 20261031 ZJH 总长度上限
        // 20261031 ZJH 最宽划痕上限
        v.push_back(judge("widthMax", "最宽划痕上限", "px", "各条平均线宽的最大值；「量线宽」关着时恒 NaN，挂了上限会判 NG——要判宽度就把它打开"));
        return v;  // 20261031 ZJH 交出整张表
    }();
    return s_vecSpecs;  // 20261031 ZJH 返回静态表
}

// 20261031 ZJH 把值集校验后写进成员，被拒时成员一个不动
bool ScratchLinesParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;  // 20261031 ZJH 拷一份，校验会钳位、填缺省
    if (!validateParams(specs(), c, pErr, "ScratchLines")) return false;  // 20261031 ZJH 单键校验（越界钳位并落日志），被拒就原样返回
    // 跨键校验在写成员之前（拒绝 = 一个字都没改）
    const double dLow = c.value(QStringLiteral("lowThresh")).toDouble();
    const double dHigh = c.value(QStringLiteral("highThresh")).toDouble();  // 20261031 ZJH 高阈值
    if (dHigh < dLow) {  // 20261031 ZJH 高档低于低档
        // 20261031 ZJH 报出两个阈值
        if (pErr) *pErr = QCoreApplication::translate("ScratchLinesParams", "高阈值 %1 小于低阈值 %2：滞后阈值的高档不能比低档还低").arg(dHigh, 0, 'f', 1).arg(dLow, 0, 'f', 1);
        return false;    // 20261031 ZJH 拒绝，成员不动
    }
    const double dMinLen = c.value(QStringLiteral("minLength")).toDouble();  // 20261031 ZJH 最短长度
    const double dMaxLen = c.value(QStringLiteral("maxLength")).toDouble();  // 20261031 ZJH 最长长度
    if (dMinLen > dMaxLen) {  // 20261031 ZJH 最短大于最长：什么都筛不出
        // 20261031 ZJH 报出两个长度
        if (pErr) *pErr = QCoreApplication::translate("ScratchLinesParams", "最短长度 %1 大于最长长度 %2：这样筛不出任何线").arg(dMinLen, 0, 'f', 1).arg(dMaxLen, 0, 'f', 1);
        return false;         // 20261031 ZJH 拒绝，成员不动
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键
    m_roi.strShape = c.value(QStringLiteral("shape")).toString();      // 20261031 ZJH 区域形状
    const QVariantMap r1 = c.value(QStringLiteral("roiRect1")).toMap();  // 20261031 ZJH 矩形区域：左上、右下两角共四个坐标
    // 20261031 ZJH 左上角
    m_roi.dR1 = r1.value(QStringLiteral("r1")).toDouble(); m_roi.dC1 = r1.value(QStringLiteral("c1")).toDouble();
    // 20261031 ZJH 右下角
    m_roi.dR2 = r1.value(QStringLiteral("r2")).toDouble(); m_roi.dC2 = r1.value(QStringLiteral("c2")).toDouble();
    const QVariantMap r2 = c.value(QStringLiteral("roiRect2")).toMap();  // 20261031 ZJH 旋转矩形区域
    // 20261031 ZJH 中心
    m_roi.dRow2 = r2.value(QStringLiteral("row")).toDouble(); m_roi.dCol2 = r2.value(QStringLiteral("col")).toDouble();
    m_roi.dPhi = r2.value(QStringLiteral("phi")).toDouble();             // 20261031 ZJH 方向角（弧度）
    // 20261031 ZJH 两个半长
    m_roi.dLen1 = r2.value(QStringLiteral("len1")).toDouble(); m_roi.dLen2 = r2.value(QStringLiteral("len2")).toDouble();
    const QVariantMap rc = c.value(QStringLiteral("roiCircle")).toMap();  // 20261031 ZJH 圆区域（三组区域都读）
    // 20261031 ZJH 圆心
    m_roi.dRowC = rc.value(QStringLiteral("row")).toDouble(); m_roi.dColC = rc.value(QStringLiteral("col")).toDouble();
    m_roi.dRadius = rc.value(QStringLiteral("radius")).toDouble();        // 20261031 ZJH 半径
    m_strLightDark = c.value(QStringLiteral("lightDark")).toString();     // 20261031 ZJH 线的极性
    m_dSigma = c.value(QStringLiteral("sigma")).toDouble();               // 20261031 ZJH 平滑 σ
    m_dLow = dLow; m_dHigh = dHigh;  // 20261031 ZJH 两个阈值（上面已取出）
    m_bExtractWidth = c.value(QStringLiteral("extractWidth")).toBool();   // 20261031 ZJH 量线宽
    m_strLineModel = c.value(QStringLiteral("lineModel")).toString();     // 20261031 ZJH 线形模型
    m_bCompleteJunctions = c.value(QStringLiteral("completeJunctions")).toBool();  // 20261031 ZJH 补接断点
    m_dMinLength = dMinLen; m_dMaxLength = dMaxLen;                // 20261031 ZJH 两个长度（上面已取出）
    m_nMaxOverlay = c.value(QStringLiteral("maxOverlay")).toInt();                 // 20261031 ZJH 叠加上限
    m_nTimeoutMs = c.value(QStringLiteral("timeoutMs")).toInt();   // 20260929 ZJH 旧配方没有这个键时 validate 补缺省 0
    m_dCountMax = c.value(QStringLiteral("countMax")).toDouble();  // 20261031 ZJH 条数上限
    m_dLengthMax = c.value(QStringLiteral("lengthMax")).toDouble();                // 20261031 ZJH 最长划痕上限
    m_dTotalLengthMax = c.value(QStringLiteral("totalLengthMax")).toDouble();      // 20261031 ZJH 总长度上限
    m_dWidthMax = c.value(QStringLiteral("widthMax")).toDouble();                  // 20261031 ZJH 最宽划痕上限
    return true;  // 20261031 ZJH 全部写入
}

// 20261031 ZJH 把当前参数写回配方 JSON，三组区域都存
void ScratchLinesParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    o.insert(QStringLiteral("shape"), m_roi.strShape);      // 20261031 ZJH 区域形状
    // 20261031 ZJH 矩形区域
    o.insert(QStringLiteral("roiRect1"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    // 20261031 ZJH 旋转矩形区域
    o.insert(QStringLiteral("roiRect2"), QJsonObject{{"row", m_roi.dRow2}, {"col", m_roi.dCol2}, {"phi", m_roi.dPhi}, {"len1", m_roi.dLen1}, {"len2", m_roi.dLen2}});
    // 20261031 ZJH 圆区域
    o.insert(QStringLiteral("roiCircle"), QJsonObject{{"row", m_roi.dRowC}, {"col", m_roi.dColC}, {"radius", m_roi.dRadius}});
    o.insert(QStringLiteral("lightDark"), m_strLightDark);  // 20261031 ZJH 线的极性
    o.insert(QStringLiteral("sigma"), m_dSigma);            // 20261031 ZJH 平滑 σ
    o.insert(QStringLiteral("lowThresh"), m_dLow);          // 20261031 ZJH 低阈值
    o.insert(QStringLiteral("highThresh"), m_dHigh);        // 20261031 ZJH 高阈值
    o.insert(QStringLiteral("extractWidth"), m_bExtractWidth);  // 20261031 ZJH 量线宽
    o.insert(QStringLiteral("lineModel"), m_strLineModel);      // 20261031 ZJH 线形模型
    o.insert(QStringLiteral("completeJunctions"), m_bCompleteJunctions);  // 20261031 ZJH 补接断点
    o.insert(QStringLiteral("minLength"), m_dMinLength);                  // 20261031 ZJH 最短长度
    o.insert(QStringLiteral("maxLength"), m_dMaxLength);                  // 20261031 ZJH 最长长度
    o.insert(QStringLiteral("maxOverlay"), m_nMaxOverlay);                // 20261031 ZJH 叠加上限
    o.insert(QStringLiteral("timeoutMs"), m_nTimeoutMs);   // 20260929 ZJH
    o.insert(QStringLiteral("countMax"), m_dCountMax);     // 20261031 ZJH 条数上限
    o.insert(QStringLiteral("lengthMax"), m_dLengthMax);   // 20261031 ZJH 最长划痕上限
    o.insert(QStringLiteral("totalLengthMax"), m_dTotalLengthMax);  // 20261031 ZJH 总长度上限
    o.insert(QStringLiteral("widthMax"), m_dWidthMax);              // 20261031 ZJH 最宽划痕上限
}

// 20261031 ZJH 读盘：转成值集走 fromSet，被拒时成员保持原值，原因不外报
void ScratchLinesParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
