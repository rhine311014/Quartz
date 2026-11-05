// 20260923 ZJH 景深融合：见 EdofParams.h 头注
#include "EdofParams.h"
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：spec() 的唯一出处
#include <QtGlobal>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::tools {
namespace {

// 20260923 ZJH 与光度立体那边同一个拆法（各自一份：两个插件是独立 DLL，不共享私有工具函数）。
// 空项一律丢掉——用户很容易打出带尾逗号的串，那个空项不该变成一个"名字是空串的图键"
QStringList splitList(const QString& strCsv) {
    QStringList lstOut;  // 20261031 ZJH 拆好的非空项
    for (const QString& strOne : strCsv.split(QLatin1Char(','))) {  // 20261031 ZJH 按逗号逐项拆
        const QString strTrim = strOne.trimmed();                   // 20261031 ZJH 去掉首尾空白
        if (!strTrim.isEmpty()) lstOut << strTrim;                  // 20261031 ZJH 空项丢掉，其余收下
    }
    return lstOut;  // 20261031 ZJH 交回拆好的表
}

}   // namespace

// 20261031 ZJH 本算子的参数规格表：界面按它渲染属性表，宿主按它校验与补缺省
const QVector<abi::ParamSpec>& EdofParams::specs() {
    // 20261031 ZJH 函数内静态量：第一次调用时由下面的 lambda 建好，之后一直共用这一份
    static const QVector<abi::ParamSpec> s_vecSpecs = [] {
        using T = abi::ParamTier; using P = abi::ParamType;  // 20261031 ZJH 简写：T 是参数档位，P 是参数类型
        QVector<abi::ParamSpec> v;  // 20261031 ZJH 逐个参数往里追加的规格表

        // ---- 现场 / 输入 ----
        abi::ParamSpec imgs = spec("imageFrom", "输入图键（逗号分隔）", T::Field, "输入", P::Text,
                                   QStringLiteral("焦1.image,焦2.image,焦3.image"));
        // 20261031 ZJH 提示：按对焦顺序单调排列，至少 2 张、不超过 255 层
        imgs.strTip = QStringLiteral(
            "按对焦距离顺序列出每张图的键，用逗号隔开。**必须单调排列**（从近到远或从远到近）——"
            "深度图的值就是层号，乱序会让深度图失去意义。至少 2 张；层数不要超过 255");
        // 20260923 ZJH **声明本键装的是一串键**：属性面板据此不再把它渲染成单选下拉，
        // 画布连线也据此不再一把覆盖成单键（用户 09-23 就是这么把方案配成了起不来的状态）。
        // 顺序有语义（对焦顺序），所以最终裁定权留在属性面板的选择器里，不交给连线顺序
        imgs.bMultiKey = true;
        v.push_back(imgs);  // 20261031 ZJH 输入图键登记进规格表

        // ---- 现场 / 清晰度 ----
        abi::ParamSpec filter = spec("filter", "清晰度判据", T::Field, "清晰度", P::Enum, QStringLiteral("bandpass"));
        // 20261031 ZJH 下拉框显示名，与取值一一对应
        filter.lstEnumText  = {QStringLiteral("带通（抗噪，推荐）"), QStringLiteral("高通（更灵敏）")};
        filter.lstEnumValue = {QStringLiteral("bandpass"), QStringLiteral("highpass")};  // 20261031 ZJH 取值：bandpass / highpass
        // 20261031 ZJH 提示：带通抗噪，高通灵敏但怕噪点
        filter.strTip = QStringLiteral(
            "靠什么判断「这一层清不清晰」。带通对噪声更稳；高通更灵敏但噪声大时容易把噪点当成清晰细节");
        v.push_back(filter);  // 20261031 ZJH 清晰度判据登记进规格表

        // 20261031 ZJH 判据窗口（专家档），缺省 7
        abi::ParamSpec mask = spec("filterMask", "判据窗口", T::Expert, "清晰度", P::Int, 7);
        mask.varMin = 3; mask.varMax = 51;  // 20261031 ZJH 3..51 像素
        mask.bOddOnly = true;   // 20260923 ZJH HALCON 的均值掩膜要奇数，偶数会被悄悄改掉
        // 20261031 ZJH 提示：细纹理用小窗口，平坦稀疏用大窗口
        mask.strTip = QStringLiteral(
            "判清晰度时看多大一片邻域。纹理细密的表面用小窗口（5~7）；大面积平坦、只有稀疏特征时放大到 11~15");
        v.push_back(mask);      // 20261031 ZJH 判据窗口登记进规格表

        // 20261031 ZJH 取哪一层（专家档），缺省局部最清晰
        abi::ParamSpec sel = spec("selection", "取哪一层", T::Expert, "清晰度", P::Enum, QStringLiteral("local"));
        sel.lstEnumText  = {QStringLiteral("局部最清晰"), QStringLiteral("下一个极大值")};  // 20261031 ZJH 下拉框显示名，与取值一一对应
        sel.lstEnumValue = {QStringLiteral("local"), QStringLiteral("next_maximum")};  // 20261031 ZJH 取值：local / next_maximum
        // 20261031 ZJH 提示：透明件、反光件选下一个极大值
        sel.strTip = QStringLiteral(
            "「局部最清晰」是常规做法。「下一个极大值」用于透明件/反光件——最清晰的那一层可能是玻璃表面的反光，"
            "真正要看的结构在下一个峰上");
        v.push_back(sel);  // 20261031 ZJH 取哪一层登记进规格表

        // ---- 专家 / 输出 ----
        abi::ParamSpec fused = spec("outputFused", "输出合成清晰图", T::Expert, "输出", P::Bool, true);
        // 20261031 ZJH 提示：合成清晰图就是拿去检测的那一张
        fused.strTip = QStringLiteral(
            "逐像素挑出最清晰那一层拼成的图——**这就是要拿去检测的那一张**。"
            "关掉可以省一次 select_grayvalues_from_channels，但那样本节点就只剩深度图了");
        v.push_back(fused);  // 20261031 ZJH 输出开关登记进规格表

        return v;            // 20261031 ZJH 建好的规格表交给静态量
    }();
    return s_vecSpecs;       // 20261031 ZJH 每次都返回同一份静态规格表
}

// 20261031 ZJH 把参数值集写进成员：枚举缺键兜底，拆图键，再核层数在 2..255 之间（这里不调「validateParams」）
bool EdofParams::fromSet(const abi::ParamSet& c, QString* pErr) {
    m_strImageFrom  = c.value(QStringLiteral("imageFrom")).toString();  // 20261031 ZJH 输入图键原串
    // 20260923 ZJH 缺省兜底，理由与光度立体那边逐字相同：空串传进 HALCON 会变成
    // 「Wrong value of control parameter 1」，那句话指不到"你漏填了 filter 这个键"
    m_strFilter     = c.value(QStringLiteral("filter"), QStringLiteral("bandpass")).toString();
    if (m_strFilter.isEmpty()) m_strFilter = QStringLiteral("bandpass");  // 20261031 ZJH 空串也回落到带通
    m_nFilterMask   = c.value(QStringLiteral("filterMask"), 7).toInt();   // 20261031 ZJH 判据窗口，缺键用 7
    if (m_nFilterMask < 3) m_nFilterMask = 7;   // 0/负数（键缺失时 toInt 给 0）一律回缺省
    // 20261031 ZJH 取哪一层，缺键用局部最清晰
    m_strSelection  = c.value(QStringLiteral("selection"), QStringLiteral("local")).toString();
    if (m_strSelection.isEmpty()) m_strSelection = QStringLiteral("local");  // 20261031 ZJH 空串也回落到局部最清晰
    m_bOutputFused  = c.value(QStringLiteral("outputFused")).toBool();       // 20261031 ZJH 输出合成清晰图开关

    m_lstImageKeys = splitList(m_strImageFrom);  // 20261031 ZJH 拆出图键表
    // 20260923 ZJH 跨键校验放这里（ParamSet::validate 只钳单键范围，管不到"列了几个键"）
    if (m_lstImageKeys.size() < 2) {
        // 20261031 ZJH 说清现在只列了几个图键
        if (pErr) *pErr = QCoreApplication::translate("EdofParams", "景深融合至少要 2 个对焦层，现在只列了 %1 个图键")
                              .arg(m_lstImageKeys.size());
        return false;  // 20261031 ZJH 拒绝
    }
    // 20260923 ZJH 层数上限：深度图是 byte，像素值就是层号，**超过 255 会被截断**（文档明写）。
    // 在这里拦住比让用户拿到一张悄悄截断的深度图好——后者看起来完全正常
    if (m_lstImageKeys.size() > 255) {
        // 20261031 ZJH 说清上限的来由与现在列了几个
        if (pErr) *pErr = QCoreApplication::translate("EdofParams", "对焦层最多 255 个（深度图是 byte，像素值就是层号，再多会被截断），"
                                         "现在列了 %1 个").arg(m_lstImageKeys.size());
        return false;  // 20261031 ZJH 拒绝
    }
    return true;       // 20261031 ZJH 通过
}

// 20261031 ZJH 把全部参数写进 JSON（存盘用），键名与规格表一致
void EdofParams::toJson(QJsonObject& o) const {
    // 20260923 ZJH **specs() 里声明的每个键都要在这里写一遍**。漏一个的表现极隐蔽：
    // 界面上改得动、当场也生效，一存盘再打开就退回缺省（09-22 给拟合直线加 outputProfile 时漏过一次）。
    // TestEdof 有一条遍历 paramSpecs() 的往返用例钉住这件事，不靠人记得
    o.insert(QStringLiteral("imageFrom"), m_strImageFrom);
    o.insert(QStringLiteral("filter"), m_strFilter);  // 20261031 ZJH 清晰度判据
    o.insert(QStringLiteral("filterMask"), m_nFilterMask);  // 20261031 ZJH 判据窗口
    o.insert(QStringLiteral("selection"), m_strSelection);  // 20261031 ZJH 取哪一层
    o.insert(QStringLiteral("outputFused"), m_bOutputFused);  // 20261031 ZJH 输出合成清晰图开关
}

// 20261031 ZJH 从 JSON 读回参数：转成值集走同一套解析与校验
void EdofParams::fromJson(const QJsonObject& o) {
    QString strErr;  // 20261031 ZJH 失败原因（读回时丢弃不报）
    fromSet(abi::ParamSet::fromJson(o), &strErr);  // 20261031 ZJH 转成值集后解析
}

}   // namespace quartz::tools
