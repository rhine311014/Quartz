// 20261011 ZJH Q2c-T2：模板制作页清单条目。分组与排序规则见 TemplateEntries.h
#include "TemplateEntries.h"

#include "AsmSlots.h"           // assembly::kRecordOwnerKey、recordStationName
#include "AssemblyDef.h"        // assembly::assemblyDefOf、AsmPosition、AsmRole、AsmSlot
#include "BvTemplateEdit.h"     // bvParseProducts、bvSlotConfigured、bvSlotLabel
#include "Solution.h"           // vision::Solution、StationDef、Flow
#include "Station.h"            // vision::isAssemblyStation
#include "TemplateList.h"       // parseTemplates（多模板逐份）
#include "ToolFlowGeometry.h"   // toolFlowLayout（工具流程顺序）
#include "ToolRegistry.h"       // 参数规格

#include <QCoreApplication>   // 界面文字翻译
#include <algorithm>          // std::min_element

namespace quartz::ui {

namespace {

// 20261011 ZJH 位置工位 / 记录工位（装配工位的零件）：不单独成组
bool ownedByAssembly(const vision::StationDef& st) {
    if (!st.extra.value(QStringLiteral("assemblyOwner")).toString().isEmpty()) return true;              // 20261011 ZJH 位置工位
    return !st.extra.value(QLatin1String(assembly::kRecordOwnerKey)).toString().isEmpty();              // 20261011 ZJH 记录工位
}

// 20261011 ZJH 列清单时的上下文（一次调用内共用）
struct EntryCtx {
    const vision::ToolRegistry& registry;   // 注册表
    int                         nSel;       // 按品种条目按哪个品种列（< 0 = 每个节点取自己最小的品种）
    bool                        bProdDim = false;   // 碰到过按品种的 BV 节点
    int                         nMinProduct = -1;   // 碰到过的最小品种下标（没有品种维度时 −1）
    int                         nMaxProduct = -1;   // 碰到过的最大品种下标（非装配方案起名「品种 k」用）
    QVector<TemplateEntry>      vecOut;     // 输出
};

// 20261011 ZJH 把一个节点要列的条目推进清单。strBase = 这一条的基础文字（检测工位 = 节点名；装配 = 位置说明）
void appendNode(EntryCtx& ctx, const vision::StationDef& st, const vision::FlowNode& node, const QString& strGroupKey, const QString& strGroup,
                const QString& strBase) {
    const QVector<abi::ParamSpec> specs = ctx.registry.paramSpecs(node.strType);   // 20261011 ZJH 规格
    const TrainKind eKind = trainKindOf(node.strType, specs);                     // 20261011 ZJH 训练方式
    if (eKind == TrainKind::None) return;                                         // 20261011 ZJH 不需要训练：不列
    TemplateEntry e;                                                              // 20261011 ZJH 公共字段
    e.eKind = eKind;  // 20261031 ZJH 训练方式
    e.strStation = st.strName;  // 20261031 ZJH 节点所在工位
    e.strNode = node.strName;   // 20261031 ZJH 节点名
    e.strToolType = node.strType;  // 20261031 ZJH 工具类型
    e.strGroupKey = strGroupKey;   // 20261031 ZJH 分组键（顶层工位名）
    e.strGroup = strGroup;         // 20261031 ZJH 分组标题
    // 20261011 ZJH 多模板的形状匹配：逐份一条（清单坏了 / 空 = 单份，按节点一条）
    if (node.strType == QLatin1String("ShapeMatch")) {
        const QVector<TemplateItem> vecTpl = parseTemplates(node.params.value(keyTemplates()).toString());  // 20261031 ZJH 解析节点里的多模板清单
        if (!vecTpl.isEmpty()) {  // 20261031 ZJH 清单里有几份就逐份列
            // 20261031 ZJH 逐份出一条
            for (int i = 0; i < vecTpl.size(); ++i) {
                TemplateEntry t = e;  // 20261031 ZJH 先抄公共字段
                t.nTemplate = i;      // 20261031 ZJH 第几份
                t.strTemplate = vecTpl.at(i).strName;  // 20261031 ZJH 那一份的名字
                t.strLabel = strBase + QStringLiteral(" · ") + vecTpl.at(i).strName;   // 20261011 ZJH 「形状匹配 · 模板2」
                ctx.vecOut.push_back(t);               // 20261031 ZJH 推进清单
            }
            return;  // 20261031 ZJH 多模板已逐份列完
        }
    }
    // 20261011 ZJH BV 粗定位按品种：在所选品种下列模板 0 与已配置的候补；这个品种没有模板占一条
    if (eKind == TrainKind::BvSlot) {
        BvProductSets sets;   // 20261011 ZJH 品种模板（坏了按不分品种列一条，右栏另报）
        QString strErr;       // 20261031 ZJH 解析失败的原因（这里不用，右栏另报）
        // 20261031 ZJH 品种表解析成功且不空，才按品种列
        if (bvParseProducts(node.params.value(bvKeyProducts()).toString(), &sets, &strErr) && !sets.isEmpty()) {
            ctx.bProdDim = true;                      // 20261031 ZJH 记下清单有品种维度
            const QList<int> lstKeys = sets.keys();   // 20261011 ZJH 这个节点有模板的品种（升序）
            const int nFirst = lstKeys.first();       // 20261031 ZJH 这个节点最小的品种
            const int nLast = lstKeys.last();         // 20261031 ZJH 这个节点最大的品种
            ctx.nMinProduct = ctx.nMinProduct < 0 ? nFirst : std::min(ctx.nMinProduct, nFirst);  // 20261031 ZJH 并进全清单碰到过的最小品种
            ctx.nMaxProduct = std::max(ctx.nMaxProduct, nLast);       // 20261031 ZJH 并进全清单碰到过的最大品种
            const int nProduct = ctx.nSel >= 0 ? ctx.nSel : nFirst;   // 20261011 ZJH 按哪个品种列
            if (!sets.contains(nProduct)) {  // 20261031 ZJH 所选品种下这个节点没有模板
                e.nProduct = nProduct;       // 20261031 ZJH 记下是哪个品种
                e.nSlot = 0;         // 20261031 ZJH 槽位记模板 0
                e.bMissing = true;   // 20261011 ZJH 这个品种没有模板：占一条，右栏提示新建
                e.strLabel = strBase + QCoreApplication::translate("quartz::ui::TemplateEntries", " · 本品种没有模板");  // 20261031 ZJH 显示文字注明本品种没有模板
                ctx.vecOut.push_back(e);     // 20261031 ZJH 推进清单
                return;                      // 20261031 ZJH 占位一条就够
            }
            for (int j = 0; j <= 4; ++j) {   // 20261011 ZJH 模板 0 + 候补 1..4（只列配置了的）
                const BvSlotRef r{nProduct, j};  // 20261031 ZJH 品种与槽位
                if (!bvSlotConfigured(sets, r)) continue;  // 20261031 ZJH 没配置的槽不列
                TemplateEntry t = e;                       // 20261031 ZJH 先抄公共字段
                t.nProduct = nProduct;                     // 20261031 ZJH 所选品种
                t.nSlot = j;  // 20261031 ZJH 第几槽（0 = 模板 0）
                t.strLabel = strBase + QStringLiteral(" · ") + bvSlotLabel(j);   // 20261011 ZJH 「… · 候补 1」
                ctx.vecOut.push_back(t);                   // 20261031 ZJH 推进清单
            }
            return;         // 20261031 ZJH 按品种已列完
        }
    }
    e.strLabel = strBase;   // 20261011 ZJH 单份：一条
    ctx.vecOut.push_back(e);  // 20261031 ZJH 推进清单
}

// 20261011 ZJH 用途的显示字
QString entryRoleText(assembly::AsmRole eRole) {
    // 20261012 ZJH Q9b-T3 三种用途（枚举 switch 不写 default：漏枚举值由 /w44062 报出来）
    switch (eRole) {
    case assembly::AsmRole::Target: return QCoreApplication::translate("quartz::ui::TemplateEntries", "目标");  // 20261031 ZJH 对位的目标
    case assembly::AsmRole::Object: return QCoreApplication::translate("quartz::ui::TemplateEntries", "对象");  // 20261031 ZJH 对位的对象
    case assembly::AsmRole::Calib: return QCoreApplication::translate("quartz::ui::TemplateEntries", "标定点");  // 20261031 ZJH 标定用的点
    case assembly::AsmRole::Part: return QCoreApplication::translate("quartz::ui::TemplateEntries", "料");   // 20261013 ZJH Q9c-T2
    case assembly::AsmRole::TargetRef: return QCoreApplication::translate("quartz::ui::TemplateEntries", "目标+对象");   // 20261026 ZJH P2-g1
    }
    return QString::number(static_cast<int>(eRole));   // 20261012 ZJH 越界整数
}

}   // namespace

// 20261031 ZJH 把一段文字净化成文件名片段：非法字符换下划线，结尾的点也换
QString templateFileSafe(const QString& strText) {
    QString s = strText;   // 20261011 ZJH 在副本上换
    // 20261031 ZJH 逐字检查
    for (QChar& c : s) {
        // 20261011 ZJH Windows 文件名不许的字符、空白、控制字符一律换下划线
        if (c == QLatin1Char('\\') || c == QLatin1Char('/') || c == QLatin1Char(':') || c == QLatin1Char('*') || c == QLatin1Char('?')
            || c == QLatin1Char('"') || c == QLatin1Char('<') || c == QLatin1Char('>') || c == QLatin1Char('|') || c.isSpace() || c.unicode() < 0x20) {
            c = QLatin1Char('_');  // 20261031 ZJH 换成下划线
        }
    }
    while (s.endsWith(QLatin1Char('.'))) s[s.size() - 1] = QLatin1Char('_');   // 20261011 ZJH 结尾的点 Windows 会静默吃掉
    return s.isEmpty() ? QStringLiteral("_") : s;   // 20261011 ZJH 空串给一个下划线
}

// 20261031 ZJH 条目的逻辑键：工位/节点，多模板加名字，按品种加品种与槽
QString TemplateEntry::key() const {
    QString s = strStation + QLatin1Char('/') + strNode;                          // 20261011 ZJH 工位/节点
    if (nTemplate >= 0) s += QLatin1Char('#') + strTemplate;                       // 20261011 ZJH 多模板那一份
    if (nProduct >= 0) s += QStringLiteral("@p%1c%2").arg(nProduct).arg(nSlot);    // 20261011 ZJH BV 按品种的那一槽
    return s;  // 20261031 ZJH 交回逻辑键
}

// 20261031 ZJH 条目的文件名片段：节点，多模板加名字，按品种加品种与槽，再净化
QString TemplateEntry::fileKey() const {
    QString s = strNode;                                                           // 20261011 ZJH 节点（版本清单已在工位目录下）
    if (nTemplate >= 0) s += QLatin1Char('#') + strTemplate;                       // 20261031 ZJH 多模板那一份
    if (nProduct >= 0) s += QStringLiteral("@p%1c%2").arg(nProduct).arg(nSlot);    // 20261031 ZJH BV 按品种的那一槽
    return templateFileSafe(s);                                                    // 20261011 ZJH 净化
}

// 20261031 ZJH 列模板制作页的清单：按方案里的顺序逐个顶层工位列（装配工位按位置与卡槽，检测工位按工具流程顺序），最后定品种下拉
TemplateEntryList templateEntries(const vision::Solution& sol, const vision::ToolRegistry& registry, int nProduct) {
    // 20261011 ZJH 品种表与产线当前品种取第一个装配工位的（方案里通常只有一个）
    QStringList lstAsmProducts;
    int nAsmCurrent = -1;  // 20261031 ZJH 产线当前品种（没有装配工位时为 -1）
    // 20261031 ZJH 找第一个装配工位
    for (const vision::StationDef& st : sol.stations) {
        assembly::AssemblyDef def;  // 20261031 ZJH 装配定义
        // 20261031 ZJH 是装配工位且定义读得出来
        if (vision::isAssemblyStation(st) && assembly::assemblyDefOf(st, &def, nullptr)) {
            lstAsmProducts = def.lstProducts;  // 20261031 ZJH 取它的品种表
            nAsmCurrent = def.nProduct;        // 20261031 ZJH 取它的当前品种
            break;
        }
    }
    EntryCtx ctx{registry, nProduct >= 0 ? nProduct : nAsmCurrent};  // 20261031 ZJH 上下文：没指定品种就跟产线当前品种
    // 20261031 ZJH 逐个顶层工位列条目
    for (const vision::StationDef& st : sol.stations) {
        if (ownedByAssembly(st)) continue;   // 20261011 ZJH 零件工位：随所属装配工位列
        assembly::AssemblyDef def;           // 20261031 ZJH 装配定义
        // 20261031 ZJH 装配工位：按拍照位置与卡槽列，整组归在它名下
        if (vision::isAssemblyStation(st) && assembly::assemblyDefOf(st, &def, nullptr)) {
            // 20261031 ZJH 分组标题「工位名 · 装配」
            const QString strGroup = QCoreApplication::translate("quartz::ui::TemplateEntries", "%1 · 装配").arg(st.strName);
            // 20261011 ZJH 拍照位置表顺序：每个位置工位里的 Mark
            for (const assembly::AsmPosition& pos : def.vecPositions) {
                const vision::StationDef* pPos = sol.station(pos.strStation);  // 20261031 ZJH 这个位置的位置工位
                const vision::FlowNode* pNode = pPos ? pPos->flow.node(pos.strMarkNode) : nullptr;  // 20261031 ZJH 位置工位里的 Mark 节点
                if (!pNode) continue;   // 20261011 ZJH 位置工位或 Mark 缺了（方案坏了）：不列
                // 20261012 ZJH Q9b-T3 标定点不配对、不写点号（仍列出来：它的 Mark 要训练）
                // 20261013 ZJH Q9c-T2 料的点号是料 Mark 的序号：写「Mark1 / Mark2」，不写「点」（与目标 / 对象的点号不相干）
                const QString strBase = pos.eRole == assembly::AsmRole::Calib
                                            ? QCoreApplication::translate("quartz::ui::TemplateEntries", "%1 · %2").arg(pos.strName, entryRoleText(pos.eRole))
                                        : pos.eRole == assembly::AsmRole::Part
                                            ? QCoreApplication::translate("quartz::ui::TemplateEntries", "%1 · %2 · Mark%3").arg(pos.strName, entryRoleText(pos.eRole)).arg(pos.nPoint)
                                            : QCoreApplication::translate("quartz::ui::TemplateEntries", "%1 · %2 · 点%3")
                                                  .arg(pos.strName, entryRoleText(pos.eRole))
                                                  .arg(pos.nPoint);
                appendNode(ctx, *pPos, *pNode, st.strName, strGroup, strBase);  // 20261031 ZJH 推这个位置的 Mark，分组键是装配工位名
            }
            // 20261011 ZJH 卡槽：挂在位置工位（影响回复）或记录工位（只记录）里要训练的节点
            for (const assembly::AsmSlot& s : def.vecSlots) {
                const assembly::AsmPosition* pPosDef = def.positionNamed(s.strPosition);  // 20261031 ZJH 卡槽所在的拍照位置
                if (!pPosDef) continue;  // 20261031 ZJH 位置没了（方案坏了）：不列
                // 20261031 ZJH 影响回复的卡槽挂在位置工位，只记录的挂在记录工位
                const QString strMount = s.eMode == assembly::AsmSlotMode::Affect ? pPosDef->strStation
                                                                                  : assembly::recordStationName(st.strName, s.strPosition);
                const vision::StationDef* pMount = sol.station(strMount);  // 20261031 ZJH 卡槽挂的那个工位
                const vision::FlowNode* pNode = pMount ? pMount->flow.node(s.strName) : nullptr;  // 20261031 ZJH 卡槽节点
                if (!pNode) continue;  // 20261031 ZJH 节点没了：不列
                // 20261031 ZJH 显示文字「卡槽 · 名字（阶段 n）」
                const QString strBase = QCoreApplication::translate("quartz::ui::TemplateEntries", "卡槽 · %1（阶段 %2）").arg(s.strName).arg(s.nStage);
                appendNode(ctx, *pMount, *pNode, st.strName, strGroup, strBase);                  // 20261031 ZJH 推这个卡槽，分组键是装配工位名
            }
            continue;
        }
        // 20261011 ZJH 检测工位：工具流程顺序（成环 / 空的退回节点表顺序）
        const ToolFlowLayout layout = toolFlowLayout(st.flow);
        QStringList lstOrder = layout.bValid ? layout.lstOrder : QStringList();  // 20261031 ZJH 工具流程顺序（布局算不出来时为空）
        if (lstOrder.isEmpty()) {  // 20261031 ZJH 顺序为空就退回节点表顺序
            for (const vision::FlowNode& n : st.flow.nodes) lstOrder << n.strName;  // 20261031 ZJH 按节点表顺序列名字
        }
        // 20261031 ZJH 按顺序逐个节点列
        for (const QString& strName : lstOrder) {
            const vision::FlowNode* pNode = st.flow.node(strName);                  // 20261031 ZJH 按名字找节点
            if (pNode) appendNode(ctx, st, *pNode, st.strName, st.strName, pNode->strName);  // 20261031 ZJH 找得到才推，分组就是本工位
        }
    }
    TemplateEntryList out;  // 20261031 ZJH 交回的清单
    out.vecEntries = ctx.vecOut;  // 20261031 ZJH 全部条目
    out.bHasProductDim = ctx.bProdDim;  // 20261031 ZJH 有没有按品种的模板
    if (ctx.bProdDim) {                 // 20261031 ZJH 有品种维度才定品种与下拉
        out.nProduct = ctx.nSel >= 0 ? ctx.nSel : ctx.nMinProduct;   // 20261011 ZJH 按哪个品种列的
        if (!lstAsmProducts.isEmpty()) {        // 20261031 ZJH 方案里有装配工位：用它的品种表
            out.lstProducts = lstAsmProducts;   // 20261011 ZJH 装配工位的品种表
        } else {  // 20261031 ZJH 没有装配工位
            // 20261011 ZJH 没有装配工位（BV 兼容工位里的按品种模板）：按下标起名「品种 k」
            for (int i = 0; i <= ctx.nMaxProduct; ++i) out.lstProducts << QCoreApplication::translate("quartz::ui::TemplateEntries", "品种 %1").arg(i + 1);
        }
    }
    return out;  // 20261031 ZJH 交回清单
}

}   // namespace quartz::ui
