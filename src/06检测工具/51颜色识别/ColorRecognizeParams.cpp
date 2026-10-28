// 20261021 ZJH Q16c-P1（设计 R1）：颜色识别的参数声明与读写
#include "ColorRecognizeParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams / spec 的唯一出处
#include <QCoreApplication>   // 20261021 ZJH 报错文字的翻译
#include <QRegularExpression>   // 20261021 ZJH 期望颜色按中英文逗号切

namespace quartz::tools {

const QVector<abi::ParamSpec>& ColorRecognizeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier;
        using P = abi::ParamType;
        QVector<abi::ParamSpec> v;
        // 20261021 ZJH 识别框：轴对齐矩形，跟随基准（同读码框）；按格数等分
        abi::ParamSpec roi = spec("roi", "识别区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};
        v.push_back(roi);
        abi::ParamSpec cells = spec("cells", "格数", T::Field, "区域", P::Int, 1);
        cells.varMin = 1;
        cells.varMax = 64;
        cells.strTip = QStringLiteral("把识别区域等分成几格、每格判一种颜色（线序、色环）；1 = 整块一种颜色");
        v.push_back(cells);
        abi::ParamSpec axis = spec("cellAxis", "分格方向", T::Field, "区域", P::Enum, QStringLiteral("cols"));
        axis.lstEnumValue = {QStringLiteral("cols"), QStringLiteral("rows")};
        axis.lstEnumText = {QStringLiteral("横排（沿列向分格）"), QStringLiteral("竖排（沿行向分格）")};
        v.push_back(axis);
        // 20261021 ZJH 教颜色（取舍 C-a）：界面「取样」单击一块颜色，按这个名字写进 classes
        abi::ParamSpec tn = spec("teachName", "取样教的颜色名", T::Field, "颜色", P::Text, QStringLiteral("颜色1"));
        tn.strTip = QStringLiteral("开「取样」后单击一块颜色，就按这个名字教成一类（同名替换；Ctrl 单击把这块也并进同名类）");
        v.push_back(tn);
        abi::ParamSpec cls = spec("classes", "已教的颜色", T::Expert, "颜色", P::Text, QString());
        cls.strTip = QStringLiteral("JSON 数组，每项 {name, mu:[u, v], cov:[uu, uv, vv], n}（YUV 的 U / V 统计）；一般由「取样」写，删一类就删掉那一项");
        v.push_back(cls);
        abi::ParamSpec ms = spec("minScore", "像素分数下限", T::Field, "识别", P::Double, 0.01);
        ms.varMin = 0.0;
        ms.varMax = 1.0;
        ms.nDecimals = 3;
        ms.strTip = QStringLiteral("像素对某类的分数 exp(−½ 马氏距离²) 不到它就不归这一类（0.01 ≈ 离中心 3 个标准差）");
        v.push_back(ms);
        abi::ParamSpec mr = spec("minRatio", "归类占比下限", T::Field, "识别", P::Double, 0.5);
        mr.varMin = 0.0;
        mr.varMax = 1.0;
        mr.strTip = QStringLiteral("一格里归到最多的那一类的像素占比不到它，这一格记 unknown（同 MERLIC Minimum Ratio of Classified Pixels）");
        v.push_back(mr);
        abi::ParamSpec na = spec("noiseAug", "噪声扩展", T::Expert, "识别", P::Double, 0.0);
        na.varMin = 0.0;
        na.varMax = 100.0;
        na.nDecimals = 1;
        na.strTip = QStringLiteral("识别时给每类加这么大的颜色抖动（U / V 灰度级）：颜色批次间有偏差时调大；改了当场生效，不用重教");
        v.push_back(na);
        v.push_back(spec("showName", "图上写颜色名", T::Field, "显示", P::Bool, true));
        abi::ParamSpec ex = spec("expect", "期望颜色", T::Judge, "判定", P::Text, QString());
        ex.strTip = QStringLiteral("逗号分隔、一格一个，* 表示这一格不管（例：红,黑,*,白）；空 = 只要求每格都认出颜色（没有 unknown）");
        v.push_back(ex);
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        return v;
    }();
    return s_vecSpecs;
}

bool ColorRecognizeParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 20260903 ZJH 校验会钳制与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "ColorRecognize", pCorrections)) return false;
    // 20261021 ZJH 颜色类：格式不对整份拒（写进去也识别不了，不如当场说）
    const QString strClasses = c.value(QStringLiteral("classes")).toString();
    bool bBad = false;
    const QVector<abi::ColorClass> vecClasses = abi::parseColorClasses(strClasses, &bBad);
    if (bBad) {
        if (pErr) *pErr = QCoreApplication::translate("ColorRecognizeParams", "已教的颜色（classes）格式不对：要 JSON 数组，每项 {name, mu:[u, v], cov:[uu, uv, vv]}");
        return false;
    }
    const QVariantMap r = c.value(QStringLiteral("roi")).toMap();   // 20261021 ZJH 识别框
    ColorRect1 roi;
    roi.dR1 = r.value(QStringLiteral("r1")).toDouble();
    roi.dC1 = r.value(QStringLiteral("c1")).toDouble();
    roi.dR2 = r.value(QStringLiteral("r2")).toDouble();
    roi.dC2 = r.value(QStringLiteral("c2")).toDouble();
    if (!(roi.dR2 > roi.dR1) || !(roi.dC2 > roi.dC1)) {   // 20261021 ZJH 框要有面积
        if (pErr) *pErr = QCoreApplication::translate("ColorRecognizeParams", "识别区域要有面积（r1 < r2、c1 < c2）");
        return false;
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString().trimmed();
    m_roi = roi;
    m_nCells = c.value(QStringLiteral("cells")).toInt();
    m_bAlongRows = c.value(QStringLiteral("cellAxis")).toString() == QStringLiteral("rows");
    m_strTeachName = c.value(QStringLiteral("teachName")).toString().trimmed();
    m_strClasses = strClasses;
    m_vecClasses = vecClasses;
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();
    m_dMinRatio = c.value(QStringLiteral("minRatio")).toDouble();
    m_dNoiseAug = c.value(QStringLiteral("noiseAug")).toDouble();
    m_bShowName = c.value(QStringLiteral("showName")).toBool();
    m_strExpect = c.value(QStringLiteral("expect")).toString();
    m_lstExpect.clear();
    if (!m_strExpect.trimmed().isEmpty()) {   // 20261021 ZJH 逗号分隔（中英文逗号都认），去空白
        for (QString s : m_strExpect.split(QRegularExpression(QStringLiteral("[,，]")))) m_lstExpect << s.trimmed();
    }
    return true;
}

void ColorRecognizeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("roi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("cells"), m_nCells);
    o.insert(QStringLiteral("cellAxis"), m_bAlongRows ? QStringLiteral("rows") : QStringLiteral("cols"));
    o.insert(QStringLiteral("teachName"), m_strTeachName);
    o.insert(QStringLiteral("classes"), m_strClasses);
    o.insert(QStringLiteral("minScore"), m_dMinScore);
    o.insert(QStringLiteral("minRatio"), m_dMinRatio);
    o.insert(QStringLiteral("noiseAug"), m_dNoiseAug);
    o.insert(QStringLiteral("showName"), m_bShowName);
    o.insert(QStringLiteral("expect"), m_strExpect);
}

// 20261021 ZJH 读盘走同一条校验（缺键填缺省、越界钳到边）
void ColorRecognizeParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);
}

}
