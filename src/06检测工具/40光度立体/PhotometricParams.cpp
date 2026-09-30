// 20260923 ZJH 光度立体：见 PhotometricParams.h 头注
#include "PhotometricParams.h"
#include <QCoreApplication>   // 20260930 ZJH P6h：报错在产生处译
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QtGlobal>

namespace quartz::tools {
namespace {

// 20260923 ZJH 把逗号分隔的一串拆开并逐项去空白。空项一律丢掉——
// 用户很容易打出 "甲.image, 乙.image," 这种带尾逗号的串，那个空项不该变成一个"名字是空串的图键"
QStringList splitList(const QString& strCsv) {
    QStringList lstOut;
    for (const QString& strOne : strCsv.split(QLatin1Char(','))) {
        const QString strTrim = strOne.trimmed();
        if (!strTrim.isEmpty()) lstOut << strTrim;
    }
    return lstOut;
}

// 20260923 ZJH 逗号分隔的角度串 → 数值表。**任何一项不是数字就整体失败**，
// 不做"能解析几个算几个"——那会让 "45,4o,45" 这种打字错默默变成 3 个光源里只有 2 个有效，
// 而光度立体对光向数量与顺序极敏感（少一个方向可能就让方程组奇异）
bool parseAngles(const QString& strCsv, QVector<double>* pOut, QString* pErr, const char* szWhat) {
    pOut->clear();
    for (const QString& strOne : splitList(strCsv)) {
        bool bOk = false;
        const double d = strOne.toDouble(&bOk);
        if (!bOk) {
            if (pErr) *pErr = QCoreApplication::translate("PhotometricParams", "%1 里的「%2」不是一个角度数值")
                                  .arg(QCoreApplication::translate("PhotometricParams", szWhat), strOne);   // 20260930 ZJH P6h：名字在调用处登记
            return false;
        }
        pOut->push_back(d);
    }
    return true;
}

}   // namespace

const QVector<abi::ParamSpec>& PhotometricParams::specs() {
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;
        QVector<abi::ParamSpec> v;

        // ---- 现场 / 输入 ----
        abi::ParamSpec imgs = spec("imageFrom", "输入图键（逗号分隔）", T::Field, "输入", P::Text,
                                   QStringLiteral("光1.image,光2.image,光3.image,光4.image"));
        imgs.strTip = QStringLiteral(
            "按光源顺序列出每张图的键，用逗号隔开，顺序必须与下面的天顶角/方位角一一对应。"
            "至少 3 张；推荐 4~6 张。每个键形如「节点名.image」");
        // 20260923 ZJH **声明本键装的是一串键**：属性面板据此不再把它渲染成单选下拉，
        // 画布连线也据此不再一把覆盖成单键（用户 09-23 就是这么把方案配成了起不来的状态）。
        // 顺序有语义（光源顺序），所以最终裁定权留在属性面板的选择器里，不交给连线顺序
        imgs.bMultiKey = true;
        v.push_back(imgs);

        // ---- 现场 / 光源 ----
        abi::ParamSpec slants = spec("slants", "天顶角（逗号分隔，度）", T::Field, "光源", P::Text,
                                     QStringLiteral("45,45,45,45"));
        slants.strTip = QStringLiteral(
            "每个光源与相机光轴的夹角。官方经验值 30~60 度：太小则明暗差异不足、太大则阴影过重。"
            "个数必须与输入图一致");
        v.push_back(slants);
        abi::ParamSpec tilts = spec("tilts", "方位角（逗号分隔，度）", T::Field, "光源", P::Text,
                                    QStringLiteral("0,90,180,270"));
        tilts.strTip = QStringLiteral(
            "光在物平面内的方位：0 度 = 光从右边来，90 度 = 从上，180 度 = 从左，270 度 = 从下。"
            "四向环形光就是 0/90/180/270。**不能让所有光向落在同一个平面内**，否则方程组无解、算子会报错");
        v.push_back(tilts);

        // 20260923 ZJH 免标定档：不知道光向时也能出法线与反照率（HALCON uncalibrated_photometric_stereo）。
        // 代价写在提示里——现场摆不出准确角度时它是唯一可用的一档，但结果只能看相对形貌
        abi::ParamSpec uncal = spec("uncalibrated", "不用光向（免标定）", T::Expert, "光源", P::Bool, false);
        uncal.strTip = QStringLiteral(
            "打开后忽略上面两组角度，直接从图像本身估光向。现场摆不出准确角度时用它；"
            "代价是高度与法线只有**相对**意义、不能当量测用，而且对高光与阴影更敏感");
        v.push_back(uncal);

        // ---- 专家 / 输出 ----
        abi::ParamSpec rt = spec("resultType", "产出哪些结果", T::Expert, "输出", P::Enum, QStringLiteral("all"));
        rt.lstEnumText  = {QStringLiteral("全部"), QStringLiteral("只要反照率（最常用）"),
                           QStringLiteral("只要高度场"), QStringLiteral("只要梯度/法线")};
        rt.lstEnumValue = {QStringLiteral("all"), QStringLiteral("albedo"),
                           QStringLiteral("height_field"), QStringLiteral("gradient")};
        rt.strTip = QStringLiteral(
            "**反照率**就是「把高低差造成的明暗抹平之后」的那张图——检测印刷/污渍/缺料时把下游的输入图键指到它。"
            "高度场看形貌（压痕、凸点）。只要一样时选对应档，能省掉另外两样的计算");
        v.push_back(rt);

        abi::ParamSpec rm = spec("reconMethod", "高度重建方法", T::Expert, "输出", P::Enum, QStringLiteral("poisson"));
        // 20260923 ZJH **取值表是实测出来的，不是照着印象写的**。第一版我写了 frankot_chellappa，
        // 探针一跑当场 HALCON error #1303——文档 List of values 里根本没有这一项。
        // 合法的只有这三个：poisson / fft_cyclic / rft_cyclic
        rm.lstEnumText  = {QStringLiteral("泊松（缺省，最稳）"), QStringLiteral("FFT 循环（快）"),
                           QStringLiteral("RFT 循环（更快）")};
        rm.lstEnumValue = {QStringLiteral("poisson"), QStringLiteral("fft_cyclic"),
                           QStringLiteral("rft_cyclic")};
        rm.strTip = QStringLiteral("只在需要高度场时才起作用。泊松最稳；两个循环法更快，"
                                   "但对边界处的高度会有环绕假设造成的偏差。只看反照率时这一项无所谓");
        rm.strDependKey = QStringLiteral("resultType");
        rm.lstShowWhen  = {QStringLiteral("all"), QStringLiteral("height_field")};
        v.push_back(rm);

        return v;
    }();
    return s_vecSpecs;
}

bool PhotometricParams::fromSet(const abi::ParamSet& c, QString* pErr) {
    m_strImageFrom   = c.value(QStringLiteral("imageFrom")).toString();
    m_strSlants      = c.value(QStringLiteral("slants")).toString();
    m_strTilts       = c.value(QStringLiteral("tilts")).toString();
    // 20260923 ZJH **枚举/文本键要带缺省兜底**。按 ITool 的契约，宿主（Solution::setParam → ParamSet::validate）
    // 会先把缺的键填成 specs() 的缺省再交过来，所以正常路径上取不到空串。
    // 但直接构造 ParamSet 调 applyParams 的路径（用例、脚本、将来某个批处理入口）没有那一步，
    // 空串会一路传进 HALCON 变成「Wrong value of control parameter」——
    // 那句报错完全指不到"你漏填了哪个键"。这里兜一下，代价为零
    m_strResultType  = c.value(QStringLiteral("resultType"), QStringLiteral("all")).toString();
    if (m_strResultType.isEmpty()) m_strResultType = QStringLiteral("all");
    m_strReconMethod = c.value(QStringLiteral("reconMethod"), QStringLiteral("poisson")).toString();
    if (m_strReconMethod.isEmpty()) m_strReconMethod = QStringLiteral("poisson");
    m_bUncalibrated  = c.value(QStringLiteral("uncalibrated")).toBool();

    m_lstImageKeys = splitList(m_strImageFrom);
    // 20260923 ZJH **跨键校验放在这里**，不是放在 varMin/varMax——后者只管单个键的范围，
    // 而"图数与角度数要相等"这件事跨三个键，ParamSet::validate 管不到（它只钳单键范围）
    if (m_lstImageKeys.size() < 3) {
        if (pErr) *pErr = QCoreApplication::translate("PhotometricParams", "光度立体至少要 3 张不同光向的图，现在只列了 %1 个图键")
                              .arg(m_lstImageKeys.size());
        return false;
    }
    if (!parseAngles(m_strSlants, &m_vecSlants, pErr, QT_TRANSLATE_NOOP("PhotometricParams", "天顶角"))) return false;
    if (!parseAngles(m_strTilts, &m_vecTilts, pErr, QT_TRANSLATE_NOOP("PhotometricParams", "方位角"))) return false;
    // 20260923 ZJH 免标定档不看角度，所以个数不匹配也放行——否则用户刚打开这个开关就被一句
    // "角度个数对不上"拦住，而那两个框此刻根本不该管他
    if (!m_bUncalibrated) {
        if (m_vecSlants.size() != m_lstImageKeys.size() || m_vecTilts.size() != m_lstImageKeys.size()) {
            if (pErr) *pErr = QCoreApplication::translate("PhotometricParams", "图键 %1 个、天顶角 %2 个、方位角 %3 个——三者必须一样多，"
                                             "而且顺序一一对应")
                                  .arg(m_lstImageKeys.size()).arg(m_vecSlants.size()).arg(m_vecTilts.size());
            return false;
        }
    }
    return true;
}

void PhotometricParams::toJson(QJsonObject& o) const {
    // 20260923 ZJH **specs() 里声明的每个键都要在这里写一遍**。
    // 漏一个的表现极隐蔽：界面上改得动、当场也生效，一存盘再打开就退回缺省
    // （09-22 给拟合直线加 outputProfile 时就漏过一次）。TestPhotometric 有一条
    // 遍历 paramSpecs() 的往返用例钉住这件事，不靠人记得
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("slants"), m_strSlants);
    o.insert(QStringLiteral("tilts"), m_strTilts);
    o.insert(QStringLiteral("uncalibrated"), m_bUncalibrated);
    o.insert(QStringLiteral("resultType"), m_strResultType);
    o.insert(QStringLiteral("reconMethod"), m_strReconMethod);
}

void PhotometricParams::fromJson(const QJsonObject& o) {
    QString strErr;
    fromSet(abi::ParamSet::fromJson(o), &strErr);
}

}   // namespace quartz::tools
