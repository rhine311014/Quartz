// 20261026 ZJH P2-t1：模板页建模参数行表。规则的出处见 TemplateParamRows.h；「0 = 自动」怎么解抄自 ShapeMatchTool::train / selectContours /
// selectByMagnitude 与 ShapeMatchParams 的提示，读回键见 ShapeMatchTool::writeModelJsonTmp
#include "TemplateParamRows.h"

#include <QCoreApplication>   // 依据文案翻译
#include <algorithm>
#include <cmath>

namespace quartz::ui {

namespace {

// 20261026 ZJH 一个「0 = 自动」键的读回规则
struct AutoRule {
    const char* szKey;       // 参数键
    const char* szJson;      // 训练摘要里记实际值的键（空 = 没记）
    double      dFallback;   // 没有读回、规格缺省又是 0 时取消勾写的保底值
};

// 20261026 ZJH 形状匹配的「0 = 自动」键（ShapeMatchParams 提示里写着「0 = 自动 / auto」的那些）
const QVector<AutoRule>& shapeAutoRules() {
    // 20261031 ZJH 规则表：键名、训练摘要里的读回键、取消勾时的保底值，函数内静态只建一次
    static const QVector<AutoRule> s_rules{
        {"numLevels", "numLevels", 4.0},                     // 20261026 ZJH 按模型区短边推出的层数（层数兜底后的实际值）
        {"contrast", "contrastHigh", 20.0},                  // 20261026 ZJH 高阈
        {"contrastLow", "contrastLow", 10.0},                // 20261026 ZJH 低阈
        {"minContrast", "minContrast", 5.0},                 // 20261026 ZJH 最小对比度
        {"templateSmooth", "smoothApplied", 3.0},            // 20261026 ZJH 平滑尺寸（纹理模板时逐级试出来的）
        {"minSize", "minSizeApplied", 5.0},                  // 20261026 ZJH 最小段长
        {"clutterContrast", "", 20.0},                       // 20261026 ZJH 负区域对比度：HALCON 自动、读不回
        {"minContourLen", "minContourLenApplied", 64.0},     // 20261026 ZJH 最短轮廓长度（从轮廓建模）
        {"minContourMag", "minContourMagApplied", 500.0},    // 20261026 ZJH 幅值和下限（从轮廓建模；自动是每点门槛、手填是整条的和，取消勾写保底 500 = 华睿缺省）
    };
    return s_rules;   // 20261026 ZJH 交回静态表
}

// 20261026 ZJH 某工具某键的规则（没有交回空指针）
const AutoRule* autoRuleOf(const QString& strToolType, const QString& strKey) {
    if (strToolType != QLatin1String("ShapeMatch")) return nullptr;   // 20261102 ZJH 别的工具的键没有「0 = 自动」（灰度 / 形变按普通值）
    for (const AutoRule& r : shapeAutoRules()) {           // 20261031 ZJH 逐条找这个键
        if (strKey == QLatin1String(r.szKey)) return &r;   // 20261026 ZJH 找到
    }
    return nullptr;   // 20261026 ZJH 不是自动键
}

// 20261026 ZJH 自动值的依据（每个键一句；写在 translate 里才抽得出来）
QString basisOf(const QString& strKey) {
    // 20261031 ZJH 层数的依据
    if (strKey == QLatin1String("numLevels")) return QCoreApplication::translate("quartz::ui::TemplateParamRows", "按模型区短边推出（3–6 层，层数太少顶层点太多时按 6 层兜底）");
    // 20261031 ZJH 对比度高阈的依据
    if (strKey == QLatin1String("contrast")) return QCoreApplication::translate("quartz::ui::TemplateParamRows", "HALCON 按训练域估的高阈");
    // 20261031 ZJH 对比度低阈的依据
    if (strKey == QLatin1String("contrastLow")) return QCoreApplication::translate("quartz::ui::TemplateParamRows", "对比度也自动时 HALCON 估；否则同高阈");
    // 20261031 ZJH 最小对比度的依据
    if (strKey == QLatin1String("minContrast")) return QCoreApplication::translate("quartz::ui::TemplateParamRows", "HALCON 按参考图噪声估");
    // 20261031 ZJH 平滑尺寸的依据
    if (strKey == QLatin1String("templateSmooth")) return QCoreApplication::translate("quartz::ui::TemplateParamRows", "纹理模板时逐级 3→9 试，干净的件不平滑");
    // 20261031 ZJH 最小段长的依据
    if (strKey == QLatin1String("minSize")) return QCoreApplication::translate("quartz::ui::TemplateParamRows", "HALCON 自动（纹理模板时 = 周长 / 80）");
    // 20261031 ZJH 负区域对比度的依据
    if (strKey == QLatin1String("clutterContrast")) return QCoreApplication::translate("quartz::ui::TemplateParamRows", "HALCON 自动（训练后读不回）");
    // 20261031 ZJH 最短轮廓长度的依据
    if (strKey == QLatin1String("minContourLen")) return QCoreApplication::translate("quartz::ui::TemplateParamRows", "模型区周长 / 20（至少 5）");
    // 20261031 ZJH 幅值和下限的依据
    if (strKey == QLatin1String("minContourMag")) return QCoreApplication::translate("quartz::ui::TemplateParamRows", "每点平均幅值 ≥ 1.5 × 轮廓低阈（与长度无关）");
    return QString();   // 20261026 ZJH 别的键没有依据
}

// 20261026 ZJH 数按规格的位数写成字（整数键不带小数）
QString numText(const abi::ParamSpec& s, double d) {
    if (s.type == abi::ParamType::Int) return QString::number(qRound64(d));   // 20261026 ZJH 整数
    QString str = QString::number(d, 'f', std::max(0, std::min(s.nDecimals, 3)));   // 20261026 ZJH 小数（最多三位）
    if (str.contains(QLatin1Char('.'))) {   // 20261026 ZJH 去掉尾零（120.00 → 120、1.50 → 1.5）
        while (str.endsWith(QLatin1Char('0'))) str.chop(1);                   // 20261031 ZJH 去掉末尾的 0
        if (str.endsWith(QLatin1Char('.'))) str.chop(1);                      // 20261031 ZJH 小数全去光了就把小数点也去掉
    }
    return str;   // 20261026 ZJH 交回
}

// 20261026 ZJH 评审 I2：这一行此刻起不起作用——依赖键的有效值（草稿 > 线上 > 规格缺省）在取值集里；负区域两项要有负区域文件
bool rowEffective(const QString& strToolType, const abi::ParamSpec& s, const QVector<abi::ParamSpec>& specs, const QVariantMap& online,
                  const QVariantMap& drafted) {
    if (!s.strDependKey.isEmpty() && !s.lstShowWhen.isEmpty()) {  // 20261031 ZJH 这个键依赖另一个键的取值才显示
        QVariant varDep = drafted.contains(s.strDependKey) ? drafted.value(s.strDependKey) : online.value(s.strDependKey);   // 20261026 ZJH 依赖键的值
        if (!varDep.isValid()) {   // 20261026 ZJH 线上也没有：规格缺省
            for (const abi::ParamSpec& d : specs) {               // 20261031 ZJH 线上也没有：从规格表里找依赖键的缺省值
                if (d.strKey == s.strDependKey) varDep = d.varDefault;  // 20261031 ZJH 找到依赖键就取它的规格缺省
            }
        }
        bool bHit = false;   // 20261026 ZJH 在取值集里
        for (const QVariant& v : s.lstShowWhen) bHit = bHit || v.toString() == varDep.toString();  // 20261031 ZJH 任一取值与依赖键的值相同就算命中
        if (!bHit) return false;   // 20261026 ZJH 这个模式下不起作用
    }
    // 20261031 ZJH 形状匹配的负区域对比度与负区域上限两项
    if (strToolType == QLatin1String("ShapeMatch") && (s.strKey == QLatin1String("clutterContrast") || s.strKey == QLatin1String("maxClutter")))
        return !online.value(QStringLiteral("clutterFile")).toString().isEmpty();   // 20261026 ZJH 负区域两项：有负区域文件才起作用
    return true;   // 20261026 ZJH 起作用
}

// 20261026 ZJH 把要写的值钳进规格上下界、按类型给（整数键给 int）
QVariant clampToSpec(const abi::ParamSpec& s, double d) {
    if (s.varMin.isValid()) d = std::max(d, s.varMin.toDouble());   // 20261026 ZJH 下界
    if (s.varMax.isValid()) d = std::min(d, s.varMax.toDouble());   // 20261026 ZJH 上界
    if (s.type == abi::ParamType::Int) return QVariant(static_cast<int>(qRound64(d)));   // 20261026 ZJH 整数键
    return QVariant(d);   // 20261026 ZJH 小数键
}

}   // namespace

// 20261031 ZJH 建模参数行表：按要列的键逐个出行，带值、是否草稿、自动档与读回的自动值
QVector<TplParamRow> templateParamRows(const QString& strToolType, const QVector<abi::ParamSpec>& specs, const QStringList& lstKeys,
                                       const QVariantMap& online, const QVariantMap& drafted, const QJsonObject& modelJson) {
    QVector<TplParamRow> rows;   // 20261026 ZJH 交回的行
    for (const QString& strKey : lstKeys) {     // 20261031 ZJH 按调用方给的键序逐个出行
        const auto itSpec = std::find_if(specs.cbegin(), specs.cend(), [&strKey](const abi::ParamSpec& s) { return s.strKey == strKey; });  // 20261031 ZJH 在规格表里找这个键
        if (itSpec == specs.cend()) continue;   // 20261026 ZJH 规格里没有：不列（插件少了这个键）
        if (!rowEffective(strToolType, *itSpec, specs, online, drafted)) continue;   // 20261026 ZJH 评审 I2：此刻不起作用的不列（不摆看得见却不生效的钮）
        TplParamRow row;                        // 20261031 ZJH 这一行
        row.strKey = strKey;                    // 20261031 ZJH 参数键
        row.spec = *itSpec;                     // 20261031 ZJH 抄一份规格（下面可能补名字）
        if (row.spec.strLabel.isEmpty()) row.spec.strLabel = strKey;                  // 20261026 ZJH 评审 M7：没名字用键名
        row.bDrafted = drafted.contains(strKey);                                      // 20261026 ZJH 草稿里改过
        row.varValue = row.bDrafted ? drafted.value(strKey) : online.value(strKey);   // 20261026 ZJH 草稿优先
        if (!row.varValue.isValid()) row.varValue = itSpec->varDefault;               // 20261026 ZJH 线上没有：规格缺省
        row.bAdvanced = itSpec->tier != abi::ParamTier::Field;                     // 20261026 ZJH 专家 / 隐藏档折叠
        const AutoRule* pRule = autoRuleOf(strToolType, strKey);                   // 20261031 ZJH 这个键的「0 = 自动」规则
        if (!pRule) {   // 20261026 ZJH 不是自动键：只有值
            rows.push_back(row);  // 20261031 ZJH 只带值出行
            continue;
        }
        row.bAutoCapable = true;  // 20261031 ZJH 这一行可勾自动
        row.bAuto = std::abs(row.varValue.toDouble()) < 1e-12;   // 20261026 ZJH 0 = 自动
        row.strBasis = basisOf(strKey);  // 20261031 ZJH 自动值的依据一句话
        // 20261026 ZJH 评审 S1：训练摘要记的是这份模型实际用的值，不分当时手填还是自动——线上是自动（0）时它才是「自动成了多少」
        const QVariant varOnline = online.contains(strKey) ? online.value(strKey) : itSpec->varDefault;   // 20261026 ZJH 线上值
        const bool bOnlineAuto = std::abs(varOnline.toDouble()) < 1e-12;   // 20261026 ZJH 线上是自动
        const QString strJson = QLatin1String(pRule->szJson);   // 20261026 ZJH 摘要里的键
        const bool bRead = bOnlineAuto && !strJson.isEmpty() && modelJson.contains(strJson);   // 20261026 ZJH 读得回自动值
        const double dRead = bRead ? modelJson.value(strJson).toDouble() : 0.0;  // 20261026 ZJH 自动成了多少
        const double dDef = itSpec->varDefault.toDouble();                       // 20261026 ZJH 规格缺省
        const double dFloor = std::abs(dDef) > 1e-12 ? dDef : pRule->dFallback;  // 20261026 ZJH 没有可钉的值时写的（缺省是 0 = 自动就用保底值）
        if (strKey == QLatin1String("minContourMag")) {  // 20261031 ZJH 幅值和下限单独处理：自动与手填单位不同
            // 20261026 ZJH 幅值和：自动档是「每点门槛」，填非 0 是「整条的和」——两种单位，换不过去（评审 I3：每点 × 长度只对恰好那么长的一条等价）。
            // 读回的每点门槛只给人看；取消勾写线上手填值、线上自动时写保底（依据里说清单位不同）
            if (bRead && modelJson.value(QStringLiteral("minContourMagAuto")).toBool())
                row.strAutoValue = QCoreApplication::translate("quartz::ui::TemplateParamRows", "每点 ≥ %1").arg(numText(row.spec, dRead));
            row.varManual = clampToSpec(row.spec, bOnlineAuto ? pRule->dFallback : varOnline.toDouble());  // 20261031 ZJH 取消勾时写的值：线上自动用保底，否则线上手填值
            rows.push_back(row);  // 20261031 ZJH 出行
            continue;
        }
        if (bRead) row.strAutoValue = numText(row.spec, dRead);   // 20261026 ZJH 读回的自动值
        if (!bOnlineAuto) {  // 20261031 ZJH 线上是手填
            row.varManual = clampToSpec(row.spec, varOnline.toDouble());   // 20261026 ZJH 线上手填：取消勾回到它（草稿随之清掉）
        } else if (bRead && std::abs(dRead) > 1e-12) {      // 20261031 ZJH 线上是自动且读回了非 0 的值
            row.varManual = clampToSpec(row.spec, dRead);   // 20261026 ZJH 线上自动：钉住这次自动成的值
        } else {  // 20261031 ZJH 线上是自动但读不回或读回 0
            row.varManual = clampToSpec(row.spec, dFloor);  // 20261026 ZJH 评审 I1：读不回 / 读回 0（干净件不平滑）——写 0 等于没取消，用保底
        }
        rows.push_back(row);  // 20261031 ZJH 出行
    }
    return rows;   // 20261026 ZJH 交回
}

// 20261031 ZJH 勾上或取消「自动」时该写进参数的值
QVariant autoToggleValue(const TplParamRow& row, bool bAuto) {
    if (bAuto) return row.spec.type == abi::ParamType::Int ? QVariant(0) : QVariant(0.0);   // 20261026 ZJH 勾上：写 0（同类型，方案文件口径不变）
    return row.varManual;   // 20261026 ZJH 取消勾：写读回值 / 缺省
}

namespace {
// 20261031 ZJH 场景一句话的主体（见 templateSceneText）
QString templateSceneBase(const QVariantMap& model, const QJsonObject& modelJson) {
    // 20261103 ZJH 用户 11-03：模板提取 = 自动——按训练摘要说这次实际走了哪条（碎点多改从轮廓 / 图干净照常规）
    if (model.value(QStringLiteral("modelSource")).toString() == QLatin1String("auto")) {
        // 20261103 ZJH 碎点多，改用了从轮廓
        if (modelJson.value(QStringLiteral("modelSourceApplied")).toString() == QLatin1String("contour"))
            return QCoreApplication::translate("quartz::ui::TemplateParamRows", "自动：碎点多，改用从轮廓（按长度 / 幅值筛边）");
        // 20261103 ZJH 图干净：照从图像（可能还走了纹理模板）
        if (modelJson.value(QStringLiteral("textureMode")).toBool())
            return QCoreApplication::translate("quartz::ui::TemplateParamRows", "自动：纹理模板（自动平滑、只留轮廓）");
        return QCoreApplication::translate("quartz::ui::TemplateParamRows", "自动：图干净，常规");   // 20261103 ZJH 其余都算常规
    }
    // 20261031 ZJH 从轮廓建模
    if (model.value(QStringLiteral("modelSource")).toString() == QLatin1String("contour"))
        return QCoreApplication::translate("quartz::ui::TemplateParamRows", "从轮廓（按长度 / 幅值筛边）");
    // 20261031 ZJH 训练摘要说用了纹理模板
    if (modelJson.value(QStringLiteral("textureMode")).toBool())
        return QCoreApplication::translate("quartz::ui::TemplateParamRows", "纹理模板（自动平滑、只留轮廓）");
    return QCoreApplication::translate("quartz::ui::TemplateParamRows", "常规");  // 20261031 ZJH 其余都算常规
}
}   // namespace

// 20261031 ZJH 场景一句话：从轮廓、纹理模板或常规，没训练过为空
// 20261105 ZJH P6-3：负区域贴着轮廓被自动让开过（训练摘要 clutterTrimPx）——后面带一句，免得以为涂的负区域原样生效
QString templateSceneText(const QVariantMap& model, const QJsonObject& modelJson) {
    if (modelJson.isEmpty()) return QString();   // 20261026 ZJH 没训练过：不说
    QString strText = templateSceneBase(model, modelJson);   // 20261105 ZJH 主体
    const int nTrim = modelJson.value(QStringLiteral("clutterTrimPx")).toInt();   // 20261105 ZJH 让开的宽度
    if (nTrim > 0) {
        strText += modelJson.value(QStringLiteral("clutterDropped")).toBool()
                       ? QCoreApplication::translate("quartz::ui::TemplateParamRows", "；负区域整块贴着轮廓，没用上（画到轮廓外 %1 px 以外才起作用）").arg(nTrim)
                       : QCoreApplication::translate("quartz::ui::TemplateParamRows", "；负区域贴着轮廓的部分已让开 %1 px").arg(nTrim);
    }
    return strText;
}

}   // namespace quartz::ui
