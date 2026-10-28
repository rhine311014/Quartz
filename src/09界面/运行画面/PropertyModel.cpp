#include "PropertyModel.h"
#include "FieldPicker.h"   // 20260925 ZJH B2：pickerFormatOf
#include <algorithm>   // 20260922 ZJH fallbackTip 里 std::max 钳小数位

#include "ImageBinding.h"   // 20260918 ZJH P1「连线即数据」：「输入图键」的下拉候选要问"谁出图"
#include "ToolCatalog.h"    // 20260918 ZJH P1：下拉里带上算子的中文名（「预处理（预处理）」读着比裸键名清楚）
#include "ViewGeometry.h"
#include "PermGuard.h"      // 20260925 ZJH A2：提交那一刻再核一次身份（第二道闸）
#include "I18n.h"           // 20260930 ZJH P6g：trTool（插件给的显示串按界面语言译）
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20260922 ZJH **提示的兜底**（用户 09-22：「鼠标挪到对应的参数旁边停留要有提示」）。
// 光把 tooltip 接到控件上还不够：很多参数的 strTip 压根是空的——`dbl()`/`integer()` 这些
// helper 的提示是**最后一个可选实参**，没传就是空串。形状匹配里「最低分数」「起始角」「角度范围」
// 三个**现场档**（用户最常停的那几行）都是七参调用，一个字的提示都没有。只接管线的话，
// 用户停上去仍旧什么都不出，看起来跟没修一样。
// 于是：没写提示的，就用**规格里本来就有的东西**现拼一句——键名、取值范围、缺省值。
// 这不是编造信息：这四样都是 ParamSpec 已声明的事实，只是以前没人拿去显示。
// 真提示照旧优先，这里只兜底空的那一批。写成一个纯函数，两处表（编辑器右栏 / 节点设置）共用
QString fallbackTip(const PropertyRow& row) {
    QStringList lstPart;                                        // 各段先收集，最后用 " · " 串起来
    lstPart << QCoreApplication::translate("quartz::ui::PropertyModel", "键名 %1").arg(row.strKey);       // 键名永远给：查方案 JSON、对文档都靠它
    switch (row.type) {
    case abi::ParamType::Int:
    case abi::ParamType::Double: {
        // 数值型：范围最有用——用户填不进去的时候，第一个想知道的就是上下界
        const bool bInt = (row.type == abi::ParamType::Int);     // 整数不带小数位，按 nDecimals 格式化会显得啰嗦
        auto fmt = [&](const QVariant& v) {
            return bInt ? QString::number(v.toInt())
                        : QString::number(v.toDouble(), 'f', std::max(0, row.nDecimals));
        };
        if (row.varMin.isValid() && row.varMax.isValid())        // 两端都声明了才说"范围"，只有一端时说不清楚
            lstPart << QCoreApplication::translate("quartz::ui::PropertyModel", "范围 %1 ~ %2%3").arg(fmt(row.varMin), fmt(row.varMax), row.strSuffix);
        if (row.varDefault.isValid())
            lstPart << QCoreApplication::translate("quartz::ui::PropertyModel", "缺省 %1%2").arg(fmt(row.varDefault), row.strSuffix);
        if (row.bOddOnly) lstPart << QCoreApplication::translate("quartz::ui::PropertyModel", "只能取奇数");   // 核宽这类参数偶数会被悄悄改掉，必须说
        break;
    }
    case abi::ParamType::Enum:
        // 枚举：把可选项列出来。下拉本身已经能看见，但悬停时不用展开就知道有哪几档
        if (!row.lstEnumText.isEmpty()) lstPart << QCoreApplication::translate("quartz::ui::PropertyModel", "可选 %1").arg(row.lstEnumText.join(QStringLiteral(" / ")));
        break;
    case abi::ParamType::Bool:
        if (row.varDefault.isValid())
            lstPart << QCoreApplication::translate("quartz::ui::PropertyModel", "缺省 %1").arg(row.varDefault.toBool() ? QCoreApplication::translate("quartz::ui::PropertyModel", "是") : QCoreApplication::translate("quartz::ui::PropertyModel", "否"));
        break;
    default:
        break;   // Text/File/Folder/Button/Roi：范围与缺省都没有意义，只给键名
    }
    return lstPart.join(QStringLiteral(" · "));
}

QString paramTooltip(const PropertyRow& row) {
    const QString strFacts = fallbackTip(row);   // 键名 · 范围 · 缺省——规格里本来就有的事实
    if (row.strTip.isEmpty()) return strFacts;   // 作者没写说明：只有事实
    return row.strTip + QLatin1Char('\n') + strFacts;   // 说明在前（为什么调、往哪调），事实另起一行
}

QStringList splitMultiKeys(const QString& strValue, const QStringList& lstCandidates, QStringList* pLstRest) {
    // 20260923 ZJH 拆法必须与算子侧**一字不差**（EdofParams.cpp 的 splitList 与光度立体那份同款）：
    // 逗号切分、逐项 trim、丢空项。差一点点，用户在选择器里看到的就不是算子实际拿到的那几个键——
    // 这种不一致查起来极痛苦，因为两边各自看都"对"
    QStringList lstSel;
    for (const QString& strOne : strValue.split(QLatin1Char(','))) {
        const QString strTrim = strOne.trimmed();
        // 去重：同一个键列两遍对两个算子都没有意义（景深融合会多出一层假的对焦面，
        // 光度立体会让方程组多一条重复行），而且用户几乎一定是手滑
        if (!strTrim.isEmpty() && !lstSel.contains(strTrim)) lstSel << strTrim;
    }
    if (pLstRest) {
        pLstRest->clear();
        // 候选里还没被选中的，**按流程顺序**给——它们在选择器里排在已选项之后
        for (const QString& strCand : lstCandidates)
            if (!lstSel.contains(strCand)) *pLstRest << strCand;
    }
    // 注意这里**不做**「把候选里没有的键剔掉」：指向已删节点的键也要留着让用户自己看见并处置，
    // 悄悄抹掉等于替用户改了参数（单键那一档在 PropertyModel::reload 里是同一个取向）
    return lstSel;
}


bool sameAsRowValue(const PropertyRow& row, const QVariant& value) {
    const QVariant& varCur = row.varValue;
    if (!varCur.isValid()) return false;   // 20260904 ZJH 这一行还没有值：谈不上"没变"，照常提交
    switch (row.type) {
    case abi::ParamType::Bool:   return value.toBool() == varCur.toBool();
    case abi::ParamType::Int:    return value.toLongLong() == varCur.toLongLong();
    // 20260904 ZJH Double 用精确相等：两边都是 QDoubleSpinBox 这一次与上一次产出的同一个 double，中间没有
    // 累加运算，不存在需要容差的浮点误差。存量值精度高于规格 nDecimals 时（spin box 按 decimals() 取整）
    // 两边确实不等、仍会提交一次——那是终审 I5 记的潜伏项，出货五个算子的缺省值精度都不超过各自 nDecimals；
    // 不为一个当前不可达的场景引入"看着相等就算相等"的模糊判据
    case abi::ParamType::Double: return value.toDouble() == varCur.toDouble();
    case abi::ParamType::Text:
    // 20260918 ZJH P2：File / Folder 的值就是路径字符串，比较规则与 Text 相同
    case abi::ParamType::File:
    case abi::ParamType::Folder: return value.toString() == varCur.toString();
    case abi::ParamType::Enum:   return value == varCur;   // 枚举值原样存原样比，不做数值归一化
    case abi::ParamType::Roi:    return value.toMap() == varCur.toMap();
    case abi::ParamType::Button: return false;             // Button 从不提交值，走不到这里
    }
    return false;   // 20260904 ZJH switch 已覆盖全部枚举值；兜底选"不相等"= 照常提交，宁可多提交也不吞掉真编辑
}

void PropertyModel::setNode(const vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strStation, const QString& strNode) {
    m_strStation = strStation;
    m_strNode = strNode;
    reload(solution, registry);
}

void PropertyModel::reload(const vision::Solution& solution, const vision::ToolRegistry& registry) {
    m_vecRows.clear();
    const vision::StationDef* pStation = solution.station(m_strStation);
    if (!pStation) return;
    const vision::FlowNode* pNode = pStation->flow.node(m_strNode);
    if (!pNode) return;
    // 20260904 ZJH 值取「节点里存的」，缺键退回规格的缺省：方案文件只写改过的键是允许的（未知键保留、缺键用缺省）
    for (const abi::ParamSpec& spec : registry.paramSpecs(pNode->strType)) {
        PropertyRow row;
        // 20260930 ZJH P6g：插件给的显示串在这里按界面语言译（键、枚举值、ROI 形状这些数据不动；ROI 形状在 roiShapeOf 里读规格原文）
        row.strKey = spec.strKey; row.strLabel = trTool(spec.strLabel); row.strGroup = trTool(spec.strGroup); row.strTip = trTool(spec.strTip);
        row.strSuffix = trTool(spec.strSuffix);
        row.tier = spec.tier; row.type = spec.type;
        // 20260925 ZJH B2：文本参数里哪些是节点引用（查 NodeRefs 那张表），面板据此给「选…」
        if (spec.type == abi::ParamType::Text) row.nRefFormat = pickerFormatOf(pNode->strType, spec.strKey);
        row.varMin = spec.varMin; row.varMax = spec.varMax; row.varDefault = spec.varDefault;
        row.nDecimals = spec.nDecimals; row.lstEnumValue = spec.lstEnumValue;
        for (const QString& strText : spec.lstEnumText) row.lstEnumText << trTool(strText);   // 20260930 ZJH P6g：枚举文字上屏译（值不动）
        row.strDependKey = spec.strDependKey; row.lstShowWhen = spec.lstShowWhen; row.bOddOnly = spec.bOddOnly;
        row.varValue = pNode->params.contains(spec.strKey) ? pNode->params.value(spec.strKey) : spec.varDefault;
        if (spec.type == abi::ParamType::Roi) row.strRoiShape = roiShapeOf(spec);
        row.strFileFilter = trTool(spec.strFileFilter);   // 20260918 ZJH P2：File 类型的文件框过滤器；20260930 ZJH P6g：描述词按界面语言（通配与 ;; 译文里原样）
        row.bMultiKey = spec.bMultiKey;           // 20260923 ZJH 本键装一串值：这一行要渲染成「文本框 + 选择…」
        // 20260918 ZJH P1「连线即数据」（用户 09-18 对照 XXVision）：「输入图键」改成**下拉框**，候选是这个工位里
        // 所有出图的节点。它此前是专家档的一个裸文本框，用户要改就得手敲「预处理.image」这种字符串，
        // 打错一个字的表现是运行期报"没有输入图"——而正常情况下连线已经替他绑好了，这个下拉只是给"我就想读别的那张"
        // 留的出口，所以一并提到现场档。
        // 候选只在这里现算、不进算子规格：出图的是哪些节点取决于**这条流程**，而 ParamSpec 是算子的静态声明，
        // 把流程相关的东西塞进去会让同一个算子在不同工位有不同的规格，主从两端的参数签名当场对不上
        // 20260918 ZJH P2：图像源的「图片路径」按本节点的 source 在选文件/选目录之间切换。
        // 为什么在这里现改而不写进 ParamSpec：同一个键的类型不能随另一个参数的取值变——ParamSpec 是算子的
        // **静态**声明，主从两端靠它算参数签名，让它随节点取值漂移，两台一模一样的机器会握不上手
        if (spec.strKey == QLatin1String("imageFile") && spec.type == abi::ParamType::File
            && pNode->params.value(QStringLiteral("source")).toString() == QLatin1String("folder")) {
            row.type = abi::ParamType::Folder;
        }
        // 20260918 ZJH P3：图像运算有**第二张**输入图（imageFromB），走的是同一套下拉。
        // 不做成"键名以 imageFrom 开头就算"——那种前缀匹配会把将来某个叫 imageFromCalib 的参数
        // 也误当成图键。要加就在这里明写一个，一眼看得清共有几个
        if (spec.strKey == QLatin1String("imageFrom") || spec.strKey == QLatin1String("imageFromB")) {
            row.tier = abi::ParamTier::Field;
            // 20260923 ZJH **多键的不改成下拉**（景深融合、光度立体）：单选下拉一次只放得下一个键，
            // 于是这两个算子在界面上根本配不出合法状态——连一次线就把多键缺省抹成单键，
            // 而单键过不了算子自己的层数校验，整个工位起不来（用户 09-23 实撞，退出码 4）。
            // 它们保持 Text，由 PropertyPanel 渲染成「文本框 + 选择…」，顺序在选择器里定。
            // 候选照样在这里现算（理由同下），只是交给选择器而不是下拉用
            if (!spec.bMultiKey) row.type = abi::ParamType::Enum;
            row.lstEnumText.clear();
            row.lstEnumValue.clear();
            for (const vision::FlowNode& other : pStation->flow.nodes) {
                if (other.strName == m_strNode) continue;                       // 不能读自己的输出（那还没算出来）
                if (!nodeEmitsImage(registry, other.strType)) continue;
                const QString strKey = other.strName + QStringLiteral(".image");
                row.lstEnumText << QCoreApplication::translate("quartz::ui::PropertyModel", "%1（%2）").arg(other.strName, ToolCatalog::info(other.strType).strDisplay);
                row.lstEnumValue << strKey;
            }
            // 20260918 ZJH 图像 B 的缺省是**空串**（必须由用户指定，猜一个只会静默算错），所以这一档
            // 要在候选最前面留一个"未指定"：没有它，下拉一打开就默认选中第一个节点，
            // 用户还没做选择就被替他决定了
            if (spec.strKey == QLatin1String("imageFromB")) {
                row.lstEnumText.prepend(QCoreApplication::translate("quartz::ui::PropertyModel", "（未指定）"));
                row.lstEnumValue.prepend(QString());
            }
            // 20260918 ZJH 当前值不在候选里（指向已删的节点、或手工填过一个别的键）也要列出来并选中——
            // 否则下拉会显示成空白，用户以为"没设"，一点别的就把原来那个值悄悄改掉了
            // 20260923 ZJH 多键这一档要跳过：当前值是一整串逗号分隔的键，整串塞进候选会变成
            // 一个叫「焦1.image,焦2.image,焦3.image（当前值，已不在流程里）」的怪条目。
            // 多键的同款处理在 splitMultiKeys 里按键逐个做
            const QString strCur = spec.bMultiKey ? QString() : row.varValue.toString();
            if (!strCur.isEmpty() && !row.lstEnumValue.contains(strCur)) {
                row.lstEnumText << QCoreApplication::translate("quartz::ui::PropertyModel", "%1（当前值，已不在流程里）").arg(strCur);
                row.lstEnumValue << strCur;
            }
        }
        // 20261011 ZJH Q2d-T8：「触发工位」的目标工位是下拉——候选是本方案里别的工位（不含自己），同输入图键的道理在这里现算、不进规格。
        // 首项「（未指定）」= 空（刚插进来的就是空的）；当前值不在方案里也列出来并选中（看得见它指着谁，不被悄悄改掉）。
        // 合不合法（软触发、本机、不成环）提交时由方案检查拦，被拦就回显原因
        if (pNode->strType == QLatin1String("TriggerStation") && spec.strKey == QLatin1String("target")) {   // i18n: skip（类型名）
            row.type = abi::ParamType::Enum;
            row.tier = abi::ParamTier::Field;
            row.lstEnumText.clear();
            row.lstEnumValue.clear();
            row.lstEnumText << QCoreApplication::translate("quartz::ui::PropertyModel", "（未指定）");
            row.lstEnumValue << QString();
            for (const vision::StationDef& other : solution.stations) {
                if (other.strName == m_strStation) continue;   // 20261011 ZJH 不能触发自己
                row.lstEnumText << other.strName;
                row.lstEnumValue << other.strName;
            }
            const QString strCur = row.varValue.toString().trimmed();   // 20261011 ZJH 当前值
            if (!strCur.isEmpty() && !row.lstEnumValue.contains(strCur)) {
                row.lstEnumText << QCoreApplication::translate("quartz::ui::PropertyModel", "%1（当前值，已不在方案里）").arg(strCur);
                row.lstEnumValue << strCur;
            }
        }
        m_vecRows.push_back(row);
    }
}

QVariant PropertyModel::value(const QString& strKey) const {
    for (const PropertyRow& r : m_vecRows) if (r.strKey == strKey) return r.varValue;
    return QVariant();
}

bool PropertyModel::isVisible(const PropertyRow& row) const {
    // 20261021 ZJH Q16a 评审 A-A12 / B-M3：沿依赖链往上走——控制它的那一行自己被藏了（例：卡尺单边模式下「取对」藏了，
    //   取对的值还是缺省「最宽」），它也藏；原先只看一层，节距两个参数在单边模式下照样露着。限深 8 防规格写成环
    const PropertyRow* pRow = &row;   // 20261021 ZJH 当前核到的那一行
    for (int nDepth = 0; nDepth < 8; ++nDepth) {
        if (pRow->strDependKey.isEmpty()) return true;
        const PropertyRow* pDepend = nullptr;   // 20261021 ZJH 依赖键那一行
        for (const PropertyRow& r : m_vecRows) if (r.strKey == pRow->strDependKey) { pDepend = &r; break; }
        if (!pDepend) return true;   // 20260904 ZJH 依赖键不在本节点：显示，别把参数藏没了
        if (pRow->lstShowWhen.isEmpty()) return true;
        bool bMatch = false;   // 20261021 ZJH 依赖键的当前值在不在 lstShowWhen 里
        for (const QVariant& v : pRow->lstShowWhen) if (v == pDepend->varValue) { bMatch = true; break; }
        if (!bMatch) return false;
        pRow = pDepend;   // 20261021 ZJH 这一层满足：再看依赖键那一行自己显不显示
    }
    return true;
}

bool PropertyModel::commit(vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strKey, const QVariant& value, QString* pErr, QStringList* pCorrections) {
    if (pCorrections) pCorrections->clear();
    // 20260925 ZJH A2 第二道闸：**提交那一刻再核一次身份**。第一道是「身份不够就退出调机态」
    //（RunWindow::enforceModeForRole），这一道挡住所有第一道没想到的路——属性面板有好几份
    //（编辑器右栏、节点设置窗口），将来还会有别的入口，只在这一处核就全覆盖了。
    // 为什么放模型不放面板：模型不是 QWidget，这条能在测试进程里真跑（「操作员提交被拒、值不变」）。
    // 不弹登录框：这里可能在嵌套事件循环里（编辑器失焦触发的提交），弹框容易出事；说一句让用户自己去登
    if (!PermGuard::instance().can(Capability::EditParams)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::PropertyModel", "当前身份不能改参数，请重新登录工程师账号");
        return false;
    }
    // 20260904 ZJH 唯一通路（设计 §6.2）：校验、修正、置脏、通知工位全在 Solution::setParam 里，界面不自己算
    if (!solution.setParam(m_strStation, m_strNode, strKey, value, registry, pErr, pCorrections)) return false;
    // 20260904 ZJH 回读方案里落下的值而不是把入参写回去：钳制/偶数加一之后的值以方案为准，编辑器要显示真正生效的那个
    if (const vision::StationDef* pStation = solution.station(m_strStation)) {
        if (const vision::FlowNode* pNode = pStation->flow.node(m_strNode)) {
            for (PropertyRow& r : m_vecRows) if (r.strKey == strKey && pNode->params.contains(strKey)) r.varValue = pNode->params.value(strKey);
        }
    }
    return true;
}

}
