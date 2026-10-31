// 20261021 ZJH Q16c-P1（设计 R1）：颜色识别的参数声明与读写
#include "ColorRecognizeParams.h"
#include "ToolHelpers.h"   // 20260914 ZJH validateParams / spec 的唯一出处
#include <QCoreApplication>   // 20261021 ZJH 报错文字的翻译
#include <QRegularExpression>   // 20261021 ZJH 期望颜色按中英文逗号切

namespace quartz::tools {

// 20261031 ZJH 颜色识别的参数规格：区域、颜色、识别、显示、判定、输入
const QVector<abi::ParamSpec>& ColorRecognizeParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {  // 20261031 ZJH 首次调用时建一次，之后共用
        using T = abi::ParamTier;  // 20261031 ZJH 层级简写
        using P = abi::ParamType;  // 20261031 ZJH 类型简写
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个追加的规格
        // 20261021 ZJH 识别框：轴对齐矩形，跟随基准（同读码框）；按格数等分
        abi::ParamSpec roi = spec("roi", "识别区域", T::Field, "区域", P::Roi, QVariantMap{{"r1", 0.0}, {"c1", 0.0}, {"r2", 100.0}, {"c2", 100.0}});
        roi.lstEnumText = {QStringLiteral("rect1")};  // 20261031 ZJH 框的形式：轴对齐矩形
        v.push_back(roi);  // 20261031 ZJH 识别区域入表
        abi::ParamSpec cells = spec("cells", "格数", T::Field, "区域", P::Int, 1);  // 20261031 ZJH 格数：现场档，缺省 1
        cells.varMin = 1;  // 20261031 ZJH 至少 1 格
        cells.varMax = 64;  // 20261031 ZJH 至多 64 格
        // 20261031 ZJH 提示：等分几格、每格判一种颜色
        cells.strTip = QStringLiteral("把识别区域等分成几格、每格判一种颜色（线序、色环）；1 = 整块一种颜色");
        v.push_back(cells);  // 20261031 ZJH 格数入表
        // 20261031 ZJH 分格方向：现场档，缺省横排
        abi::ParamSpec axis = spec("cellAxis", "分格方向", T::Field, "区域", P::Enum, QStringLiteral("cols"));
        axis.lstEnumValue = {QStringLiteral("cols"), QStringLiteral("rows")};  // 20261031 ZJH 存盘值 cols / rows
        // 20261031 ZJH 下拉显示：横排、竖排
        axis.lstEnumText = {QStringLiteral("横排（沿列向分格）"), QStringLiteral("竖排（沿行向分格）")};
        v.push_back(axis);  // 20261031 ZJH 分格方向入表
        // 20261021 ZJH 教颜色（取舍 C-a）：界面「取样」单击一块颜色，按这个名字写进 classes
        abi::ParamSpec tn = spec("teachName", "取样教的颜色名", T::Field, "颜色", P::Text, QStringLiteral("颜色1"));
        // 20261031 ZJH 提示：开取样后单击一块颜色，按这个名字教成一类
        tn.strTip = QStringLiteral("开「取样」后单击一块颜色，就按这个名字教成一类（同名替换；Ctrl 单击把这块也并进同名类）");
        v.push_back(tn);  // 20261031 ZJH 颜色名入表
        abi::ParamSpec cls = spec("classes", "已教的颜色", T::Expert, "颜色", P::Text, QString());  // 20261031 ZJH 已教的颜色：专家档文本，缺省空
        // 20261031 ZJH 提示：JSON 数组，每项一个颜色类的 U / V 统计，一般由取样写
        cls.strTip = QStringLiteral("JSON 数组，每项 {name, mu:[u, v], cov:[uu, uv, vv], n}（YUV 的 U / V 统计）；一般由「取样」写，删一类就删掉那一项");
        v.push_back(cls);  // 20261031 ZJH 颜色类入表
        abi::ParamSpec ms = spec("minScore", "像素分数下限", T::Field, "识别", P::Double, 0.01);     // 20261031 ZJH 像素分数下限：现场档，缺省 0.01
        ms.varMin = 0.0;   // 20261031 ZJH 从 0 起
        ms.varMax = 1.0;   // 20261031 ZJH 到 1 为止
        ms.nDecimals = 3;  // 20261031 ZJH 三位小数
        // 20261031 ZJH 提示：分数不到它就不归这一类
        ms.strTip = QStringLiteral("像素对某类的分数 exp(−½ 马氏距离²) 不到它就不归这一类（0.01 ≈ 离中心 3 个标准差）");
        v.push_back(ms);   // 20261031 ZJH 像素分数下限入表
        abi::ParamSpec mr = spec("minRatio", "归类占比下限", T::Field, "识别", P::Double, 0.5);  // 20261031 ZJH 归类占比下限：现场档，缺省 0.5
        mr.varMin = 0.0;   // 20261031 ZJH 从 0 起
        mr.varMax = 1.0;   // 20261031 ZJH 到 1 为止
        // 20261031 ZJH 提示：占比不到它这一格记 unknown
        mr.strTip = QStringLiteral("一格里归到最多的那一类的像素占比不到它，这一格记 unknown（同 MERLIC Minimum Ratio of Classified Pixels）");
        v.push_back(mr);   // 20261031 ZJH 归类占比下限入表
        abi::ParamSpec na = spec("noiseAug", "噪声扩展", T::Expert, "识别", P::Double, 0.0);  // 20261031 ZJH 噪声扩展：专家档，缺省 0
        na.varMin = 0.0;   // 20261031 ZJH 从 0 起
        na.varMax = 100.0;  // 20261031 ZJH 至多 100
        na.nDecimals = 1;   // 20261031 ZJH 一位小数
        // 20261031 ZJH 提示：颜色批次有偏差时调大，改了当场生效
        na.strTip = QStringLiteral("识别时给每类加这么大的颜色抖动（U / V 灰度级）：颜色批次间有偏差时调大；改了当场生效，不用重教");
        v.push_back(na);    // 20261031 ZJH 噪声扩展入表
        // 20261031 ZJH 图上写颜色名：现场档开关，缺省写
        v.push_back(spec("showName", "图上写颜色名", T::Field, "显示", P::Bool, true));
        abi::ParamSpec ex = spec("expect", "期望颜色", T::Judge, "判定", P::Text, QString());  // 20261031 ZJH 期望颜色：判定档文本，缺省空
        // 20261031 ZJH 提示：逗号分隔、一格一个，星号表示这格不管
        ex.strTip = QStringLiteral("逗号分隔、一格一个，* 表示这一格不管（例：红,黑,*,白）；空 = 只要求每格都认出颜色（没有 unknown）");
        v.push_back(ex);  // 20261031 ZJH 期望颜色入表
        // 20261031 ZJH 输入图键：专家档，缺省接图像源的图
        v.push_back(spec("imageFrom", "输入图键", T::Expert, "输入", P::Text, QStringLiteral("图像源.image")));
        return v;         // 20261031 ZJH 交给静态变量保存
    }();
    return s_vecSpecs;    // 20261031 ZJH 返回全进程共用的规格表
}

// 20261031 ZJH 校验参数集并装进成员：单键钳位，再查颜色类格式与识别框面积，任何一条不过就返回假、成员不动
bool ColorRecognizeParams::fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    abi::ParamSet c = params;   // 20260903 ZJH 校验会钳制与填缺省，在副本上做
    if (!validateParams(specs(), c, pErr, "ColorRecognize", pCorrections)) return false;  // 20261031 ZJH 校验不过（如枚举不认）就不动成员
    // 20261021 ZJH 颜色类：格式不对整份拒（写进去也识别不了，不如当场说）
    const QString strClasses = c.value(QStringLiteral("classes")).toString();
    bool bBad = false;  // 20261031 ZJH 有没有格式不对的项
    // 20261031 ZJH 解析颜色类，格式不对的项记进标志
    const QVector<abi::ColorClass> vecClasses = abi::parseColorClasses(strClasses, &bBad);
    // 20261031 ZJH 有格式不对的项：整份拒
    if (bBad) {
        // 20261031 ZJH 报颜色类格式不对，并说明要的格式
        if (pErr) *pErr = QCoreApplication::translate("ColorRecognizeParams", "已教的颜色（classes）格式不对：要 JSON 数组，每项 {name, mu:[u, v], cov:[uu, uv, vv]}");
        return false;  // 20261031 ZJH 拒绝
    }
    const QVariantMap r = c.value(QStringLiteral("roi")).toMap();   // 20261021 ZJH 识别框
    ColorRect1 roi;    // 20261031 ZJH 新的识别框
    roi.dR1 = r.value(QStringLiteral("r1")).toDouble();             // 20261031 ZJH 左上行
    roi.dC1 = r.value(QStringLiteral("c1")).toDouble();             // 20261031 ZJH 左上列
    roi.dR2 = r.value(QStringLiteral("r2")).toDouble();             // 20261031 ZJH 右下行
    roi.dC2 = r.value(QStringLiteral("c2")).toDouble();   // 20261031 ZJH 右下列
    if (!(roi.dR2 > roi.dR1) || !(roi.dC2 > roi.dC1)) {   // 20261021 ZJH 框要有面积
        // 20261031 ZJH 报识别区域没有面积
        if (pErr) *pErr = QCoreApplication::translate("ColorRecognizeParams", "识别区域要有面积（r1 < r2、c1 < c2）");
        return false;  // 20261031 ZJH 拒绝
    }
    m_strImageFrom = c.value(QStringLiteral("imageFrom")).toString().trimmed();  // 20261031 ZJH 输入图键，去首尾空白
    m_roi = roi;       // 20261031 ZJH 识别框
    m_nCells = c.value(QStringLiteral("cells")).toInt();  // 20261031 ZJH 格数
    m_bAlongRows = c.value(QStringLiteral("cellAxis")).toString() == QStringLiteral("rows");  // 20261031 ZJH 选 rows 就是竖排
    m_strTeachName = c.value(QStringLiteral("teachName")).toString().trimmed();               // 20261031 ZJH 教颜色的名字，去首尾空白
    m_strClasses = strClasses;  // 20261031 ZJH 颜色类原文
    m_vecClasses = vecClasses;  // 20261031 ZJH 解析好的颜色类
    m_dMinScore = c.value(QStringLiteral("minScore")).toDouble();  // 20261031 ZJH 像素分数下限
    m_dMinRatio = c.value(QStringLiteral("minRatio")).toDouble();  // 20261031 ZJH 归类占比下限
    m_dNoiseAug = c.value(QStringLiteral("noiseAug")).toDouble();  // 20261031 ZJH 噪声扩展
    m_bShowName = c.value(QStringLiteral("showName")).toBool();    // 20261031 ZJH 图上写颜色名
    m_strExpect = c.value(QStringLiteral("expect")).toString();    // 20261031 ZJH 期望颜色原文
    m_lstExpect.clear();                      // 20261031 ZJH 期望列表先清空
    if (!m_strExpect.trimmed().isEmpty()) {   // 20261021 ZJH 逗号分隔（中英文逗号都认），去空白
        // 20261031 ZJH 按中英文逗号切开，每段去空白入列表
        for (QString s : m_strExpect.split(QRegularExpression(QStringLiteral("[,，]")))) m_lstExpect << s.trimmed();
    }
    return true;  // 20261031 ZJH 装载成功
}

// 20261031 ZJH 参数写成 JSON，键与规格表一致
void ColorRecognizeParams::toJson(QJsonObject& o) const {
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);  // 20261031 ZJH 输入图键
    // 20261031 ZJH 识别框写成两个角的行列
    o.insert(QStringLiteral("roi"), QJsonObject{{"r1", m_roi.dR1}, {"c1", m_roi.dC1}, {"r2", m_roi.dR2}, {"c2", m_roi.dC2}});
    o.insert(QStringLiteral("cells"), m_nCells);            // 20261031 ZJH 格数
    // 20261031 ZJH 分格方向存成 rows / cols
    o.insert(QStringLiteral("cellAxis"), m_bAlongRows ? QStringLiteral("rows") : QStringLiteral("cols"));
    o.insert(QStringLiteral("teachName"), m_strTeachName);  // 20261031 ZJH 教颜色的名字
    o.insert(QStringLiteral("classes"), m_strClasses);      // 20261031 ZJH 颜色类原文照写
    o.insert(QStringLiteral("minScore"), m_dMinScore);      // 20261031 ZJH 像素分数下限
    o.insert(QStringLiteral("minRatio"), m_dMinRatio);      // 20261031 ZJH 归类占比下限
    o.insert(QStringLiteral("noiseAug"), m_dNoiseAug);      // 20261031 ZJH 噪声扩展
    o.insert(QStringLiteral("showName"), m_bShowName);      // 20261031 ZJH 图上写颜色名
    o.insert(QStringLiteral("expect"), m_strExpect);        // 20261031 ZJH 期望颜色原文
}

// 20261021 ZJH 读盘走同一条校验（缺键填缺省、越界钳到边）
void ColorRecognizeParams::fromJson(const QJsonObject& o) {
    QString strErr;  // 20261031 ZJH 收校验原因，读盘这里不往外报
    fromSet(abi::ParamSet::fromJson(o), &strErr);  // 20261031 ZJH 缺键填缺省、越界钳位
}

}
