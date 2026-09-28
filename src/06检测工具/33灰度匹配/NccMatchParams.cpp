#include "NccMatchParams.h"
#include <QVariantMap>
#include "ToolHelpers.h"   // 20260916 ZJH spec()/validateParams 的唯一出处
namespace quartz::tools {
const QVector<abi::ParamSpec>& NccMatchParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        abi::ParamSpec roi = spec("modelRoi", "模型区域", T::Field, "模型", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};
        roi.strTip = QStringLiteral("参考图上框出模板。**NCC 用的是框内每一个像素**（不是边缘），框里的背景也算模板的一部分——"
                                    "框要贴着零件画，背景会变的地方别框进来");
        v.push_back(roi);
        abi::ParamSpec ri = spec("refImage", "参考图", T::Field, "模型", P::File, QString());
        ri.strFileFilter = QStringLiteral("图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)");   // 20260918 ZJH P2：属性表给「浏览…」
        ri.strTip = QStringLiteral("训练用的参考图路径（相对路径按配方目录解）。给了它就能训；留空则只从「模型文件」装载");
        v.push_back(ri);
        abi::ParamSpec mf = spec("modelFile", "模型文件", T::Field, "模型", P::File, QString());
        mf.strFileFilter = QStringLiteral("模型文件 (*.ncm);;所有文件 (*)");   // 20260918 ZJH P2：属性表给「浏览…」
        mf.strTip = QStringLiteral("训练完落盘的路径（如 模板.ncm）。**留空就只在内存里**——换配方或重启就没了，正式配方一定要填");
        v.push_back(mf);
        abi::ParamSpec tr = spec("trainRequest", "训练计数", T::Expert, "模型", P::Int, 0);
        tr.varMin = 0; tr.varMax = 1000000000;
        tr.strTip = QStringLiteral("递增一次 = 用参考图重训一次。界面的「训练」按钮改的就是它（与形状匹配、差分比对同一套机制）");
        v.push_back(tr);
        abi::ParamSpec nl = spec("numLevels", "金字塔层数", T::Expert, "建模", P::Int, 0);
        nl.varMin = 0; nl.varMax = 10;
        nl.strTip = QStringLiteral("0 = auto。书 11.2：层数越多顶层越小、越快，但太小的模板到顶层就认不出来了");
        v.push_back(nl);
        abi::ParamSpec as = spec("angleStart", "起始角", T::Field, "建模", P::Double, -30.0);
        as.varMin = -180.0; as.varMax = 180.0; as.nDecimals = 1; as.strSuffix = QStringLiteral("°");
        as.strTip = QStringLiteral("NCC 不抗大旋转（书表 11.1）：角度范围给得越窄越快也越准。件几乎不转就给 ±5°");
        v.push_back(as);
        abi::ParamSpec ae = spec("angleExtent", "角度范围", T::Field, "建模", P::Double, 60.0);
        ae.varMin = 0.0; ae.varMax = 360.0; ae.nDecimals = 1; ae.strSuffix = QStringLiteral("°"); v.push_back(ae);
        abi::ParamSpec ast = spec("angleStep", "角度步长", T::Expert, "建模", P::Double, 0.0);
        ast.varMin = 0.0; ast.varMax = 45.0; ast.nDecimals = 2; ast.strSuffix = QStringLiteral("°");
        ast.strTip = QStringLiteral("0 = auto（按模板尺寸自动定）"); v.push_back(ast);
        abi::ParamSpec me = spec("metric", "极性", T::Expert, "建模", P::Enum, QStringLiteral("use_polarity"));
        me.lstEnumValue = {QStringLiteral("use_polarity"), QStringLiteral("ignore_global_polarity")};
        me.lstEnumText = {QStringLiteral("用极性"), QStringLiteral("忽略整体极性")};
        me.strTip = QStringLiteral("忽略整体极性 = 整个模板亮暗反过来也能匹配（背光/正光切换的场景），代价是分数分辨力略降");
        v.push_back(me);
        abi::ParamSpec ms = spec("minScore", "最低分数", T::Field, "查找", P::Double, 0.5);
        ms.varMin = 0.0; ms.varMax = 1.0; ms.nDecimals = 2;
        ms.strTip = QStringLiteral("低于它的候选直接不报。NCC 的分数就是归一化相关系数：1 = 逐像素一样，0 = 不相关");
        v.push_back(ms);
        abi::ParamSpec nm = spec("numMatches", "查找个数", T::Field, "查找", P::Int, 1);
        nm.varMin = 0; nm.varMax = 1000; nm.strTip = QStringLiteral("0 = 找全部。找多个时：行 / 列 / 分数这些单值字段只是分数最高的那个，全部的在「全部…」字段里；"
                                                                  "下游跟着本节点位置量的节点也只量这一个——要每个都量，打开专家参数里的「逐个检测」。料盘应有 N 个时，「个数下限」也填 N"); v.push_back(nm);
        // 20260928 ZJH ⑤b 逐个检测：引擎读这个键决定下游逐个跑，算子自己不用它；专家档（Ruling ⑤b-u）
        abi::ParamSpec pi = spec("perInstance", "逐个检测", T::Expert, "查找", P::Bool, false);
        pi.strTip = QStringLiteral("对找到的每一个，把跟着本节点位置量的下游（卡尺、找圆……）各跑一遍，每个用自己的位置，结果按个排（#1、#2…）。打开后：判定读逐个结果的规则要选「多值取法」；PLC 写 / 发送结果不能直接读逐个的字段（改读判定）；节拍约乘以个数；编号按分数排，同一位置每件可能换号"); v.push_back(pi);
        // 20260928 ZJH ⑤b P5b 固定穴位（R9 / R11）：三个都藏着，由节点设置窗口的「穴位」页写（示教、增删、容差、核对）
        abi::ParamSpec cav = spec("cavities", "穴位", T::Hidden, "穴位", P::Text, QString());
        cav.strTip = QStringLiteral("示教的穴位（参考系坐标）。有穴位 = 固定穴位模式：找到的个按穴归位，结果按穴排、空穴留位，另判有料穴数与穴位外；"
                                    "穴位跟着输入基准走（有上游基准就跟）"); v.push_back(cav);
        abi::ParamSpec ct = spec("cavityTol", "穴位容差", T::Hidden, "穴位", P::Double, 0.0);
        ct.varMin = 0.0; ct.varMax = 100000.0; ct.nDecimals = 1; ct.strSuffix = QStringLiteral("px");
        ct.strTip = QStringLiteral("件中心离穴位多远以内算归这一穴（参考系像素）。0 = 自动：相邻穴最小间距的一半；大于半间距时按半间距算"); v.push_back(ct);
        v.push_back(spec("cavityFp", "穴位示教指纹", T::Hidden, "穴位", P::Text, QString()));
        abi::ParamSpec mo = spec("maxOverlap", "最大重叠", T::Expert, "查找", P::Double, 0.5);
        mo.varMin = 0.0; mo.varMax = 1.0; mo.nDecimals = 2; v.push_back(mo);
        abi::ParamSpec sp = spec("subpixel", "亚像素", T::Expert, "查找", P::Enum, QStringLiteral("true"));
        sp.lstEnumValue = {QStringLiteral("false"), QStringLiteral("true")};
        sp.lstEnumText = {QStringLiteral("关"), QStringLiteral("开")};
        v.push_back(sp);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        abi::ParamSpec smin = spec("scoreMin", "分数下限", T::Judge, "判定", P::Double, 0.7);
        smin.varMin = 0.0; smin.varMax = 1.0; smin.nDecimals = 2; v.push_back(smin);
        abi::ParamSpec cmin = spec("countMin", "个数下限", T::Judge, "判定", P::Int, 1);
        cmin.varMin = 0; cmin.varMax = 1000; cmin.strTip = QStringLiteral("0 = 找不到也不判 NG"); v.push_back(cmin);
        return v;
    }();
    return s_vecSpecs;
}

bool NccMatchParams::fromSet(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet c = params;
    if (!validateParams(specs(), c, pErr, "NccMatch")) return false;
    const QVariantMap roi = c.value(QStringLiteral("modelRoi")).toMap();
    const double dR1 = roi.value(QStringLiteral("r1")).toDouble(), dC1 = roi.value(QStringLiteral("c1")).toDouble();
    const double dR2 = roi.value(QStringLiteral("r2")).toDouble(), dC2 = roi.value(QStringLiteral("c2")).toDouble();
    // 跨键：模板至少 8×8 才建得起金字塔
    if (dR2 - dR1 < 8.0 || dC2 - dC1 < 8.0) {
        if (pErr) *pErr = QStringLiteral("模型区域太小（%1×%2）：至少 8×8 才建得起金字塔").arg(dC2 - dC1, 0, 'f', 0).arg(dR2 - dR1, 0, 'f', 0);
        return false;
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString();
    m_strRefImage = c.value(QStringLiteral("refImage")).toString();
    m_strModelFile = c.value(QStringLiteral("modelFile")).toString();
    m_nTrainRequest = c.value(QStringLiteral("trainRequest")).toInt();
    m_roi.dR1 = dR1; m_roi.dC1 = dC1; m_roi.dR2 = dR2; m_roi.dC2 = dC2;
    m_nNumLevels = c.value(QStringLiteral("numLevels")).toInt();
    m_dAngleStart = c.value(QStringLiteral("angleStart")).toDouble();
    m_dAngleExtent = c.value(QStringLiteral("angleExtent")).toDouble();
    m_dAngleStep = c.value(QStringLiteral("angleStep")).toDouble();
    m_strMetric = c.value(QStringLiteral("metric")).toString();
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_nNumMatches = c.value(QStringLiteral("numMatches")).toInt();
    m_bPerInstance = c.value(QStringLiteral("perInstance")).toBool();   // 20260928 ZJH ⑤b：引擎读，算子只保存
    m_strCavities = c.value(QStringLiteral("cavities")).toString();     // 20260928 ZJH ⑤b P5b：固定穴位
    m_dCavityTol = c.value(QStringLiteral("cavityTol")).toDouble();
    m_strCavityFp = c.value(QStringLiteral("cavityFp")).toString();
    m_dMaxOverlap = c.value(QStringLiteral("maxOverlap")).toDouble();
    m_strSubpixel = c.value(QStringLiteral("subpixel")).toString();
    m_dScoreMin = c.value(QStringLiteral("scoreMin")).toDouble();
    m_nCountMin = c.value(QStringLiteral("countMin")).toInt();
    return true;
}

void NccMatchParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("refImage"), m_strRefImage);
    o.insert(QStringLiteral("modelFile"), m_strModelFile);
    o.insert(QStringLiteral("trainRequest"), m_nTrainRequest);
    o.insert(QStringLiteral("modelRoi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("numLevels"), m_nNumLevels);
    o.insert(QStringLiteral("angleStart"), m_dAngleStart);
    o.insert(QStringLiteral("angleExtent"), m_dAngleExtent);
    o.insert(QStringLiteral("angleStep"), m_dAngleStep);
    o.insert(QStringLiteral("metric"), m_strMetric);
    o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("numMatches"), m_nNumMatches);
    o.insert(QStringLiteral("perInstance"), m_bPerInstance);   // 20260928 ZJH ⑤b
    o.insert(QStringLiteral("cavities"), m_strCavities);       // 20260928 ZJH ⑤b P5b
    o.insert(QStringLiteral("cavityTol"), m_dCavityTol);
    o.insert(QStringLiteral("cavityFp"), m_strCavityFp);
    o.insert(QStringLiteral("maxOverlap"), m_dMaxOverlap);
    o.insert(QStringLiteral("subpixel"), m_strSubpixel);
    o.insert(QStringLiteral("scoreMin"), m_dScoreMin);
    o.insert(QStringLiteral("countMin"), m_nCountMin);
}

void NccMatchParams::fromJson(const QJsonObject& o) { QString strErr; fromSet(abi::ParamSet::fromJson(o), &strErr); }

}   // namespace quartz::tools
