// 20261015 ZJH Q13c-T4「配方参数和结果」页的显示模型（见头文件）
#include "ExposePageRows.h"
#include "I18n.h"                // trTool / trToolField：插件给的显示串按界面语言
#include "Solution.h"
#include "SolutionInterface.h"   // 收齐、核对、能开放成什么
#include "ToolRegistry.h"
#include "abi/FieldDesc.h"
#include "abi/ParamSpec.h"
#include "abi/ResultTable.h"   // 20261015 ZJH Q13c 变异 C16：试跑标量拼回结果表

#include <QCoreApplication>
#include <QMetaType>
#include <QSet>
#include <algorithm>

namespace quartz::ui {  // 20261015 ZJH 界面层命名空间

namespace {

// 20261015 ZJH 参数键 / 字段的显示名（界面语言；规格 / 自描述里没有 = 键名）
QString refLabel(const vision::ToolRegistry* pRegistry, const QString& strType, vision::ExposeKind eKind, const QString& strRef) {
    if (!pRegistry) return strRef;   // 20261015 ZJH 没有注册表：只能写键名
    if (eKind == vision::ExposeKind::Param) {   // 20261015 ZJH 参数：规格里的显示名
        for (const abi::ParamSpec& s : pRegistry->paramSpecs(strType)) {  // 20261015 ZJH 逐条规格找这个键
            if (s.strKey == strRef) return trTool(s.strLabel.isEmpty() ? s.strKey : s.strLabel);  // 20261015 ZJH 有显示名用显示名（翻成界面语言），没有用键名
        }
        return strRef;   // 20261015 ZJH 规格里没有（插件升级删了）：写键名
    }
    for (const abi::FieldDesc& f : pRegistry->outputFields(strType)) {   // 20261015 ZJH 结果：自描述里的显示名
        if (f.strName == strRef) return trToolField(f.strDisplay.isEmpty() ? f.strName : f.strDisplay);  // 20261015 ZJH 有显示名用显示名，没有用字段名
    }
    return strRef;   // 20261015 ZJH 自描述里没有：写字段名
}

// 20261015 ZJH 参数此刻的值文字（方案里写了用写的，没写取规格缺省；布尔「是 / 否」；浮点 6 位有效）
QString paramValueText(const vision::FlowNode& node, const QString& strKey, const vision::ToolRegistry* pRegistry) {
    QVariant v = node.params.value(strKey);   // 20261015 ZJH 方案里写的
    if (!node.params.contains(strKey) && pRegistry) {   // 20261015 ZJH 没写：取规格缺省（有效值口径）
        for (const abi::ParamSpec& s : pRegistry->paramSpecs(node.strType)) {  // 20261015 ZJH 逐条规格找这个键
            if (s.strKey == strKey) v = s.varDefault;  // 20261015 ZJH 找到就用它的缺省值
        }
    }
    if (!v.isValid()) return QString();   // 20261015 ZJH 没有值
    const int nType = v.metaType().id();   // 20261015 ZJH 值的类型
    if (nType == QMetaType::Bool) {   // 20261015 ZJH 布尔
        return v.toBool() ? QCoreApplication::translate("quartz::ui::ExposePageRows", "是") : QCoreApplication::translate("quartz::ui::ExposePageRows", "否");  // 20261015 ZJH 写「是 / 否」，比 true / false 好认
    }
    if (nType == QMetaType::Double || nType == QMetaType::Float) return QString::number(v.toDouble(), 'g', 6);   // 20261015 ZJH 浮点
    return v.toString();   // 20261015 ZJH 整数、文字、枚举值
}

// 20261015 ZJH 排序：类型（BOOL → INT → DINT → REAL → STRING，同 MERLIC 面板按类型分组）→ 位号 → 名字
bool rowLess(const ExposeRow& a, const ExposeRow& b) {
    if (a.eType != b.eType) return static_cast<int>(a.eType) < static_cast<int>(b.eType);   // 20261015 ZJH 先按类型
    if (a.nSlot != b.nSlot) return a.nSlot < b.nSlot;                                        // 20261015 ZJH 再按位号
    return a.strName < b.strName;                                                            // 20261015 ZJH 撞位号的按名字（核对会标红）
}

}  // namespace

// 20261015 ZJH 在一轮的值里按节点 + 引用找一项（没有返回空指针；指针指向 vecValues 里的元素）
const vision::ExposedValue* findExposedValue(const QVector<vision::ExposedValue>& vecValues, const QString& strNode, const QString& strRef) {
    for (const vision::ExposedValue& v : vecValues) {   // 20261015 ZJH 逐个比节点与引用
        if (v.strNode == strNode && v.strRef == strRef) return &v;   // 20261015 ZJH 找到
    }
    return nullptr;   // 20261015 ZJH 没有
}

// 20261015 ZJH Q13c 变异 C16：本地试跑的开放结果值（按草稿名抄、交回方案名）
QVector<vision::ExposedValue> localExposedValuesOf(const QVector<vision::ExposeItem>& vecLive, const QHash<QString, QVariantList>& mapScalars,
                                                   const std::function<QString(const QString&)>& fnDraftName) {  // 20261015 ZJH 续行：方案名 → 草稿名
    abi::ResultTable table;   // 20261015 ZJH 试跑的标量表拼回结果表（草稿名）
    for (auto it = mapScalars.cbegin(); it != mapScalars.cend(); ++it) {  // 20261015 ZJH 逐条试跑标量
        const qsizetype nDot = it.key().lastIndexOf(QLatin1Char('.'));   // 20261015 ZJH 节点名可以带点：按最后一个点切（同结果表的键）
        if (nDot <= 0) continue;  // 20261015 ZJH 没有点或点在开头：不是「节点.字段」，跳过
        table.setScalar(it.key().left(nDot), it.key().mid(nDot + 1), it.value());  // 20261015 ZJH 点前是节点名，点后是字段名
    }
    QVector<vision::ExposeItem> vecDraft = vecLive;   // 20261015 ZJH 抄值用的清单：节点名换成草稿名（试跑按草稿名记）
    for (vision::ExposeItem& item : vecDraft) item.strNode = fnDraftName ? fnDraftName(item.strNode) : item.strNode;   // 20261015 ZJH 没给换名函数 = 同名
    QVector<vision::ExposedValue> vecValues = vision::captureExposedValues(vecDraft, table);   // 20261015 ZJH 与工位线程同一个抄法
    for (qsizetype i = 0; i < vecValues.size() && i < vecLive.size(); ++i) vecValues[i].strNode = vecLive[i].strNode;   // 20261015 ZJH 节点名换回方案名（页面的行按方案名认）
    return vecValues;   // 20261015 ZJH 交回
}

// 20261015 ZJH 一个开放结果值的显示文字（无效为空）
QString exposedValueText(const vision::ExposedValue& v) {
    if (!v.value.isValid()) return QString();   // 20261015 ZJH 无效（没算、转不了）
    switch (v.eType) {   // 20261015 ZJH 按对外类型
        case vision::ExposeType::Bool:  // 20261015 ZJH 布尔：写「是 / 否」
            return v.value.toBool() ? QCoreApplication::translate("quartz::ui::ExposePageRows", "是") : QCoreApplication::translate("quartz::ui::ExposePageRows", "否");  // 20261015 ZJH 与参数值同一写法
        case vision::ExposeType::Real: return QString::number(v.value.toDouble(), 'g', 6);   // 20261015 ZJH 32 位浮点：6 位有效就够
        default: return v.value.toString();                                                 // 20261015 ZJH 整数、文字
    }
}

// 20261015 ZJH 一个开放结果值的标志说明：0 = 本轮没算；否则把转不了 / 多值 / 越界 / 截断逐条连起来
QString exposedValueNote(quint8 nFlags) {
    using namespace vision::exposeflag;  // 20261015 ZJH 下面直接写 kMulti 等标志名
    if (nFlags == 0) return QCoreApplication::translate("quartz::ui::ExposePageRows", "本轮没算");   // 20261015 ZJH 节点没跑到 / 分支没走 / 超时
    QStringList lst;   // 20261015 ZJH 逐条
    if ((nFlags & kNodeFailed) != 0) lst << QCoreApplication::translate("quartz::ui::ExposePageRows", "节点没跑成，值不可信");   // 20261015 ZJH Q13c 评审 A-Q3
    if ((nFlags & kEmpty) != 0) lst << QCoreApplication::translate("quartz::ui::ExposePageRows", "跑了，没有值");                // 20261015 ZJH Q13c 评审 A-M2
    if ((nFlags & kNotConvertible) != 0) lst << QCoreApplication::translate("quartz::ui::ExposePageRows", "转不成这个类型");  // 20261015 ZJH 转不了
    if ((nFlags & kMulti) != 0) lst << QCoreApplication::translate("quartz::ui::ExposePageRows", "多个值，取了第一个");  // 20261015 ZJH 多值
    if ((nFlags & kOutOfRange) != 0) lst << QCoreApplication::translate("quartz::ui::ExposePageRows", "超出范围，已钳到边上");  // 20261015 ZJH 越界
    if ((nFlags & kTruncated) != 0) lst << QCoreApplication::translate("quartz::ui::ExposePageRows", "文字超长，已截断");  // 20261015 ZJH 截断
    return lst.join(QCoreApplication::translate("quartz::ui::ExposePageRows", "；"));   // 20261015 ZJH 有效且没有别的标志 = 空
}

// 20261015 ZJH 出整页模型：全方案开放项逐项成行（带核对问题与值）、两表各自排序，再给本工位「添加」的候选
ExposePageModel buildExposePage(const vision::Solution& sol, const QString& strStation, const vision::ToolRegistry* pRegistry,
                                const QHash<QString, QVector<vision::ExposedValue>>& mapLast) {  // 20261015 ZJH 续行：各工位最近一轮的值
    ExposePageModel m;   // 20261015 ZJH 结果
    const QVector<vision::ExposeItem> vecAll = vision::collectExposes(sol);   // 20261015 ZJH 全方案的开放项（工位顺序）
    QHash<int, QStringList> mapWhy;   // 20261015 ZJH 下标 → 问题
    for (const vision::ExposeProblem& p : vision::checkExposes(sol, vecAll, pRegistry)) mapWhy[p.nIndex] << p.strWhy;  // 20261015 ZJH 核一遍，问题按项下标归拢（一项可能多条）
    QHash<QString, int> mapItemNo;   // 20261015 ZJH Q13c 评审 A-M5：「工位 | 节点」→ 已数到第几项（行里记节点内序号）
    for (int i = 0; i < vecAll.size(); ++i) {   // 20261015 ZJH 逐项出一行
        const vision::ExposeItem& it = vecAll[i];  // 20261015 ZJH 这一项
        ExposeRow r;  // 20261015 ZJH 这一行
        r.eKind = it.eKind;  // 20261015 ZJH 种类
        r.eType = it.eType;  // 20261015 ZJH 类型
        r.nSlot = it.nSlot;  // 20261015 ZJH 位号
        r.strName = it.strName;  // 20261015 ZJH 名字
        r.strStation = it.strStation;  // 20261015 ZJH 工位（方案名）
        r.strNode = it.strNode;  // 20261015 ZJH 节点（方案名）
        r.strRef = it.strRef;  // 20261015 ZJH 引用键
        const vision::StationDef* pDef = sol.station(it.strStation);                       // 20261015 ZJH 它的工位
        const vision::FlowNode* pNode = pDef ? pDef->flow.node(it.strNode) : nullptr;     // 20261015 ZJH 它的节点
        r.strRefText = QStringLiteral("%1 · %2 · %3").arg(it.strStation, it.strNode, pNode ? refLabel(pRegistry, pNode->strType, it.eKind, it.strRef) : it.strRef);   // i18n: skip（拼名字）
        r.strProblem = mapWhy.value(i).join(QCoreApplication::translate("quartz::ui::ExposePageRows", "；"));  // 20261015 ZJH 这一项的全部问题用「；」连成一句（没有 = 空）
        r.bEditable = it.strStation == strStation;   // 20261015 ZJH 只有编辑器开着的工位的能改
        r.nItem = mapItemNo[it.strStation + QLatin1Char('|') + it.strNode]++;   // 20261015 ZJH Q13c 评审 A-M5：节点内序号（collectExposes 按节点内顺序收）
        if (pRegistry && pNode) {   // 20261015 ZJH Q13c 评审 B-I2：能改成的类型（类型格的下拉）
            for (const vision::ExposeType e : vision::exposeTypesFor(it.eKind, pNode->strType, it.strRef, *pRegistry, nullptr)) r.lstTypes << vision::exposeTypeName(e);  // 20261015 ZJH 逐个可选类型转成写法收进下拉列表
        }
        if (it.eKind == vision::ExposeKind::Param) {   // 20261015 ZJH 参数：值 = 方案里此刻的
            if (pNode) r.strValue = paramValueText(*pNode, it.strRef, pRegistry);  // 20261015 ZJH 节点在才取值（不在的已被核对标红）
            m.vecParams.push_back(r);  // 20261015 ZJH 进参数表
        } else {   // 20261015 ZJH 结果：值 = 最近一轮的（按名字对）
            const auto itLast = mapLast.constFind(it.strStation);   // 20261015 ZJH 这个工位最近一轮的值
            if (itLast != mapLast.cend()) {   // 20261015 ZJH 有过记录
                const vision::ExposedValue* pV = findExposedValue(itLast.value(), it.strNode, it.strRef);   // 20261015 ZJH Q13c 评审 B-Q4：按节点 + 引用认（改名后照样对得上）
                r.strValue = pV ? exposedValueText(*pV) : QString();                  // 20261015 ZJH 值
                r.strNote = exposedValueNote(pV ? pV->nFlags : quint8(0));            // 20261015 ZJH Q13c 评审 A-M6：记录里没有它 = 本轮没算（与就地改值同口径）
            }
            m.vecResults.push_back(r);  // 20261015 ZJH 进结果表
        }
        if (!r.strProblem.isEmpty()) ++m.nProblems;   // 20261015 ZJH 数有问题的行
    }
    m.nUnreadable = vision::countUnreadableExposes(sol);   // 20261015 ZJH Q13c 评审 A-M1：读不了的项数
    std::stable_sort(m.vecParams.begin(), m.vecParams.end(), rowLess);  // 20261015 ZJH 稳定排序：类型 → 位号 → 名字，全等的保持收齐顺序
    std::stable_sort(m.vecResults.begin(), m.vecResults.end(), rowLess);  // 20261015 ZJH 结果表同样排
    // 20261015 ZJH 「添加」的候选：本工位（本机的）每个节点还能开放、还没开放的参数 / 结果（锁定的参数、引用槽、图像这类不列）
    const vision::StationDef* pCur = sol.station(strStation);
    if (!pRegistry || !pCur || pCur->strExecutor != QStringLiteral("local")) return m;   // 20261015 ZJH 没注册表 / 没开工位 / 远程工位：不给候选
    for (const vision::FlowNode& node : pCur->flow.nodes) {   // 20261015 ZJH 按节点顺序
        QSet<QString> setP;   // 20261015 ZJH 这个节点已开放的参数
        QSet<QString> setR;   // 20261015 ZJH 这个节点已开放的结果
        for (const vision::ExposeItem& it : vision::readNodeExposes(node)) (it.eKind == vision::ExposeKind::Param ? setP : setR).insert(it.strRef);  // 20261015 ZJH 已开放的按种类分进两个集合
        for (const abi::ParamSpec& s : pRegistry->paramSpecs(node.strType)) {   // 20261015 ZJH 参数在前
            if (setP.contains(s.strKey) || node.paramLocked(s.strKey)) continue;   // 20261015 ZJH 已开放 / 锁定
            if (vision::exposeTypesFor(vision::ExposeKind::Param, node.strType, s.strKey, *pRegistry, nullptr).isEmpty()) continue;   // 20261015 ZJH 不能开放
            m.vecCands.push_back(ExposeCand{vision::ExposeKind::Param, node.strName, s.strKey, trTool(s.strLabel.isEmpty() ? s.strKey : s.strLabel)});  // 20261015 ZJH 收一个参数候选（显示名按界面语言）
        }
        for (const abi::FieldDesc& f : pRegistry->outputFields(node.strType)) {   // 20261015 ZJH 结果在后
            if (setR.contains(f.strName)) continue;   // 20261015 ZJH 已开放
            if (vision::exposeTypesFor(vision::ExposeKind::Result, node.strType, f.strName, *pRegistry, nullptr).isEmpty()) continue;   // 20261015 ZJH 不能开放
            m.vecCands.push_back(ExposeCand{vision::ExposeKind::Result, node.strName, f.strName, trToolField(f.strDisplay.isEmpty() ? f.strName : f.strDisplay)});  // 20261015 ZJH 收一个结果候选
        }
    }
    return m;   // 20261015 ZJH 交回
}

}  // namespace quartz::ui
