#include "RecipeDiff.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的参数名 / 枚举文字按界面语言上屏）

#include "PathExpand.h"   // 20260925 ZJH abi::resolveRecipePath：资产相对路径挂在方案目录下，与算子读文件同一口径
#include "RecipeDoc.h"    // 20260925 ZJH flowNameOf：两边的流程身份
#include "TemplateBundle.h"   // 20260926 ZJH B7 后半：templateParamGroups——跟着模板走的参数组不推
#include "NodeRefs.h"         // 20260926 ZJH D1-R3：planParamTransplant 认节点引用键
#include <QHash>

#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QStringList>

#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {

const QString kAssetPrefix = QStringLiteral("assets/");   // 20260925 ZJH 全项目存资产路径的约定前缀（RecipeManager 另存为也按它认）

// 20260925 ZJH 字符串像不像一段 JSON（多模板 templates 就是一串 JSON 数组）。只认首字符，解析失败照普通字符串处理
bool looksLikeJson(const QString& s) {
    return s.startsWith(QLatin1Char('[')) || s.startsWith(QLatin1Char('{'));
}

// 20260925 ZJH 归一化成「可比较」的 JSON 值：资产路径换成内容标识、嵌着的 JSON 串展开后递归、数统一成 JSON 数
QJsonValue canon(const QJsonValue& v, const AssetIdFn& fnId) {
    if (v.isString()) {
        const QString s = v.toString();
        if (s.startsWith(kAssetPrefix)) {
            // 资产：按内容比。文件不在就只能按文件名比（两边都不在、名字一样，不算差异）
            const QString strId = fnId ? fnId(s) : QString();
            return strId.isEmpty() ? QJsonValue(QStringLiteral("missing:") + QFileInfo(s).fileName())
                                   : QJsonValue(QStringLiteral("file:") + strId);
        }
        if (looksLikeJson(s)) {
            QJsonParseError err;
            const QJsonDocument jd = QJsonDocument::fromJson(s.toUtf8(), &err);
            if (err.error == QJsonParseError::NoError) {
                return canon(jd.isArray() ? QJsonValue(jd.array()) : QJsonValue(jd.object()), fnId);
            }
        }
        return v;   // 普通字符串：逐字比
    }
    if (v.isArray()) {
        QJsonArray arr;
        for (const QJsonValue& e : v.toArray()) arr.append(canon(e, fnId));
        return arr;
    }
    if (v.isObject()) {
        QJsonObject o;   // QJsonObject 的键天然有序：{b,a} 与 {a,b} 比出来相同
        const QJsonObject src = v.toObject();
        for (auto it = src.begin(); it != src.end(); ++it) o.insert(it.key(), canon(it.value(), fnId));
        return o;
    }
    return v;   // 数 / 布尔 / 空：fromVariant 已经把 int 5 与 double 5.0 统一成同一个 JSON 数
}

// 20260925 ZJH 一个参数值的可比较串（外面包一层数组，标量也能交给 QJsonDocument 序列化）
QString canonText(const QVariant& var, const AssetIdFn& fnId) {
    QJsonArray wrap;
    wrap.append(canon(QJsonValue::fromVariant(var), fnId));
    return QString::fromUtf8(QJsonDocument(wrap).toJson(QJsonDocument::Compact));
}

// 20260925 ZJH 数值显示：6 位有效数字够人看；两边显示一样却不相等时，调用处会换成全精度
QString numberText(double d) {
    return QString::number(d, 'g', 6);
}

// 20260925 ZJH 给人看的文字。路径只显示文件名（前缀随配方变，看了也没用），ROI 写成「键=值」，
// 模板清单写「N 项」，枚举显示中文，布尔显示开 / 关
QString displayText(const QVariant& var, const abi::ParamSpec& spec, const AssetIdFn& fnId) {
    if (!var.isValid() || var.isNull()) return QStringLiteral("—");
    if (spec.type == abi::ParamType::Enum) {
        const qsizetype nIdx = spec.lstEnumValue.indexOf(var);
        if (nIdx >= 0 && nIdx < spec.lstEnumText.size()) return trTool(spec.lstEnumText.at(nIdx));   // 20260930 ZJH P6g：上屏译（两边同一函数，比较照样一致）
    }
    if (spec.type == abi::ParamType::Bool) return var.toBool() ? QCoreApplication::translate("quartz::ui::RecipeDiff", "开") : QCoreApplication::translate("quartz::ui::RecipeDiff", "关");
    if (var.typeId() == QMetaType::QVariantMap) {
        QStringList lst;
        const QVariantMap map = var.toMap();
        for (auto it = map.cbegin(); it != map.cend(); ++it) {
            bool bNum = false;
            const double d = it.value().toDouble(&bNum);
            lst << QStringLiteral("%1=%2").arg(it.key(), bNum ? numberText(d) : it.value().toString());
        }
        return lst.join(QLatin1Char(' '));
    }
    if (var.typeId() == QMetaType::Double || var.typeId() == QMetaType::Float) return numberText(var.toDouble());
    const QString s = var.toString();
    if (s.startsWith(kAssetPrefix)) {
        const bool bThere = fnId && !fnId(s).isEmpty();
        return QFileInfo(s).fileName() + (bThere ? QString() : QCoreApplication::translate("quartz::ui::RecipeDiff", "（文件不在）"));
    }
    if (looksLikeJson(s)) {
        const QJsonDocument jd = QJsonDocument::fromJson(s.toUtf8());
        if (jd.isArray()) return QCoreApplication::translate("quartz::ui::RecipeDiff", "清单 %1 项").arg(jd.array().size());
        if (jd.isObject()) return QCoreApplication::translate("quartz::ui::RecipeDiff", "{…} %1 个键").arg(jd.object().size());
    }
    return s;
}

// 20260925 ZJH 档位排序：判定档最该先看（不同尺寸的公差本来就不同，签核看的就是它），隐藏档（路径与管道）垫底
int tierRank(abi::ParamTier tier) {
    switch (tier) {
    case abi::ParamTier::Judge:  return 0;
    case abi::ParamTier::Field:  return 1;
    case abi::ParamTier::Expert: return 2;
    default:                     return 3;   // Hidden（Display 不进对比，见调用处）
    }
}

// 20260925 ZJH 按规格补齐缺键。补不齐（枚举值不在表内之类）就退回原值——不比原先更差（同 ParamSnapshots 的口径）
abi::ParamSet normalized(const abi::ParamSet& params, const QVector<abi::ParamSpec>& vecSpecs) {
    abi::ParamSet out = params;
    if (!vecSpecs.isEmpty() && abi::ParamSet::validate(vecSpecs, out, nullptr)) return out;
    return params;
}

// 20260926 ZJH B7 后半：这个规格的键能不能推到别的配方（理由见 RecipeDiffRow::bPushable）
bool pushableSpec(const abi::ParamSpec& spec) {
    switch (spec.type) {
    case abi::ParamType::File: case abi::ParamType::Folder: case abi::ParamType::Roi: case abi::ParamType::Button:
        return false;
    default: break;
    }
    if (spec.strKey == QLatin1String("templates")) return false;   // 多模板清单：里面嵌着参考图 / 掩模路径
    return !templateParamGroups().contains(spec.strGroup);
}

bool nodeUnset(const vision::FlowNode& n) {
    return n.extra.value(QStringLiteral("recipeUnset")).toBool();   // 合成时由 composeSolution 打的标记
}

// 20260925 ZJH P3 复查 R8：两个值显示成一样却不相等时，说清楚差在哪。
//   · 字典（ROI）：只写不同的那几个键，全精度——原先对字典 toDouble 两边都是「0」
//   · 资产路径：同名文件内容不同（重训过）
//   · JSON 清单（多模板）：把资产统一成同一个占位再比——还不同，差在启用 / ROI 这类字段，写「清单内容不同」；
//     一样了，才是只有文件内容不同——原先一律写「文件内容不同」，把人引去查参考图
//   · 其余（数）：全精度
void explainHiddenDiff(const QVariant& va, const QVariant& vb, QString* pA, QString* pB) {
    if (va.typeId() == QMetaType::QVariantMap && vb.typeId() == QMetaType::QVariantMap) {
        const QVariantMap ma = va.toMap(), mb = vb.toMap();
        QStringList lstKeys = ma.keys();
        for (const QString& k : mb.keys()) if (!lstKeys.contains(k)) lstKeys << k;
        QStringList lstA, lstB;
        for (const QString& k : lstKeys) {
            if (QJsonValue::fromVariant(ma.value(k)) == QJsonValue::fromVariant(mb.value(k))) continue;   // 这个键一样，不写
            auto full = [](const QVariant& v) {
                bool bNum = false;
                const double d = v.toDouble(&bNum);
                return bNum ? QString::number(d, 'g', 17) : (v.isValid() ? v.toString() : QStringLiteral("—"));
            };
            lstA << QStringLiteral("%1=%2").arg(k, full(ma.value(k)));
            lstB << QStringLiteral("%1=%2").arg(k, full(mb.value(k)));
        }
        *pA = lstA.join(QLatin1Char(' '));
        *pB = lstB.join(QLatin1Char(' '));
        return;
    }
    const QString s = va.toString();
    if (s.startsWith(kAssetPrefix)) {
        *pA += QCoreApplication::translate("quartz::ui::RecipeDiff", "（文件内容不同）");
        *pB += QCoreApplication::translate("quartz::ui::RecipeDiff", "（文件内容不同）");
        return;
    }
    if (looksLikeJson(s)) {
        const AssetIdFn fnSame = [](const QString&) { return QStringLiteral("x"); };   // 所有资产看成同一个
        const bool bOnlyFiles = canonText(va, fnSame) == canonText(vb, fnSame);
        const QString strNote = bOnlyFiles ? QCoreApplication::translate("quartz::ui::RecipeDiff", "（文件内容不同）") : QCoreApplication::translate("quartz::ui::RecipeDiff", "（清单内容不同）");
        *pA += strNote;
        *pB += strNote;
        return;
    }
    *pA = QString::number(va.toDouble(), 'g', 17);
    *pB = QString::number(vb.toDouble(), 'g', 17);
}

}   // namespace

bool paramPushable(const abi::ParamSpec& spec) {
    return pushableSpec(spec);   // 20260926 ZJH D1-A2：对外只露这一个名字，规则仍只有匿名空间里那一份
}

namespace {

// 20260927 ZJH D1-R4：引用值按格式归一，只抹掉**不改变读谁**的写法差异——空白、PLC 分配表的键顺序与缩进。
// 分隔项的先后不动（多键输入图的顺序就是通道顺序）；模板文字原样（常量文字本身就是发出去的内容）；
// 分配表解析不了就按原串比（坏 JSON 两边原样相同才算相同）
QString canonRefValue(vision::NodeRefFormat format, const QString& strValue) {
    // 按分隔符拆开、逐项去空白再拼回
    const auto fnTrimList = [&strValue](QChar chSep) {
        QStringList lst = strValue.split(chSep);
        for (QString& s : lst) s = s.trimmed();   // 「a.image, b.image」与「a.image,b.image」读的是同两张图
        return lst.join(chSep);
    };
    switch (format) {
    case vision::NodeRefFormat::FieldRefList:
        return fnTrimList(QLatin1Char(','));   // 输入图键：逗号分隔
    case vision::NodeRefFormat::NameList:
        return fnTrimList(QLatin1Char(';'));   // 判定参与节点：分号分隔
    case vision::NodeRefFormat::BareName:
    case vision::NodeRefFormat::FieldRef:
        return strValue.trimmed();   // 单个名 / 单个「名.字段」（或填的数字）
    case vision::NodeRefFormat::JsonRowsKey:
    case vision::NodeRefFormat::JsonRowsExpr: {   // 20260929 ZJH P5c：计算节点规则同口径——键顺序与缩进不算不同，表达式文字照比
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);
        if (err.error != QJsonParseError::NoError) return strValue;   // 解析不了：原串
        return QString::fromUtf8(doc.toJson(QJsonDocument::Compact));   // QJsonObject 键有序，紧凑重排后键顺序与空白都一致
    }
    case vision::NodeRefFormat::Template:
        return strValue;   // 模板文字就是发出去的内容，差一个空格也是真不同
    }
    return strValue;   // 新加的格式没在上面登记：按原串比（只会多拒，不会漏拒）
}

}   // namespace

ParamTransplant planParamTransplant(const QString& strType, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& clip,
                                    const abi::ParamSet& targetEffective) {
    // 20260926 ZJH D1-R3：这个算子类型有哪些键装着节点引用（类型为空的登记 = 所有类型都有，比如输入图键）
    // 20260927 ZJH D1-R4：连同格式一起记，比较前按格式归一
    QHash<QString, vision::NodeRefFormat> mapRefKeys;
    for (const vision::NodeRefSlot& slot : vision::nodeRefSlots()) {
        if (slot.strType.isEmpty() || slot.strType == strType) mapRefKeys.insert(slot.strKey, slot.format);
    }
    ParamTransplant plan;
    for (const abi::ParamSpec& spec : vecSpecs) {
        const QString strName = spec.strLabel.isEmpty() ? spec.strKey : trTool(spec.strLabel);   // 提示里说参数名（20260930 ZJH P6g：按界面语言）
        const auto itRef = mapRefKeys.constFind(spec.strKey);
        if (itRef != mapRefKeys.cend()) {
            // 引用不写；与目标不同就记下（调用方整次不粘）。两边都是草稿名空间。
            // 20260927 ZJH D1-R4：两边**都按规格缺省补齐**再比，且不因剪贴里没有这个键就跳过——稀疏配方里没写的引用按缺省在跑
            // （随仓库发的示例配方里吃图节点都没写 imageFrom），原先剪贴缺键就不比（漏拒：按原图调的阈值粘到读预处理图的节点上），
            // 目标缺键就当空串（误拒：两个都读图像源的节点被说成上游不同）
            const QString strClip = clip.contains(spec.strKey) ? clip.value(spec.strKey).toString() : spec.varDefault.toString();
            const QString strTarget = targetEffective.contains(spec.strKey) ? targetEffective.value(spec.strKey).toString()
                                                                           : spec.varDefault.toString();
            // 20260927 ZJH D1-R4：按格式归一后比——PLC 分配表改名又改回会被紧凑重排，字面不同、读的还是同一批节点
            if (canonRefValue(itRef.value(), strClip) != canonRefValue(itRef.value(), strTarget)) plan.lstRefMismatch << strName;
            continue;
        }
        if (!clip.contains(spec.strKey)) continue;   // 剪贴内容里没有：不碰
        if (!pushableSpec(spec)) { plan.lstFileLike << strName; continue; }
        plan.params.set(spec.strKey, clip.value(spec.strKey));
    }
    return plan;
}

QString assetFileId(const QString& strAssetPath) {
    QFile file(abi::resolveRecipePath(strAssetPath));
    if (!file.open(QIODevice::ReadOnly)) return QString();   // 文件不在 / 读不了
    QCryptographicHash hash(QCryptographicHash::Sha1);
    if (!hash.addData(&file)) return QString();
    return QString::fromLatin1(hash.result().toHex().left(16));   // 16 位十六进制足够区分，也短得能进日志
}

RecipeDiffResult diffSolutions(const vision::Solution& a, const vision::Solution& b,
                               const vision::ToolRegistry& registry, const AssetIdFn& fnAssetId) {
    RecipeDiffResult res;
    res.strFlowA = vision::flowNameOf(a);
    res.strFlowB = vision::flowNameOf(b);
    QVector<RecipeDiffRow> vecRows;
    int nOrder = 0;                      // 出现顺序：同档内保持「工位 → 流程里的节点 → 规格里的键」
    QVector<int> vecOrder;
    auto push = [&](RecipeDiffRow row) {
        vecRows.push_back(std::move(row));
        vecOrder.push_back(nOrder++);
    };
    auto nodeRow = [&](const QString& strStation, const QString& strNode, RecipeDiffKind kind,
                       const QString& strLabel, const QString& strA, const QString& strB) {
        RecipeDiffRow row;
        row.strStation = strStation;
        row.strNode = strNode;
        row.strLabel = strLabel;
        row.nTierRank = -1;   // 整节点的差异排最前：拓扑不同，下面逐键的比较才有前提
        row.strA = strA;
        row.strB = strB;
        row.kind = kind;
        push(row);
    };

    // 20260925 ZJH 工位按 A 的顺序，再补 B 独有的；节点同理
    QStringList lstStations;
    for (const vision::StationDef& st : a.stations) lstStations << st.strName;
    for (const vision::StationDef& st : b.stations) if (!lstStations.contains(st.strName)) lstStations << st.strName;

    for (const QString& strStation : lstStations) {
        const vision::StationDef* pA = a.station(strStation);
        const vision::StationDef* pB = b.station(strStation);
        const bool bSlaveA = pA && pA->strExecutor.startsWith(QStringLiteral("slave:"));   // 20260926 ZJH B7 后半：从机工位缺省不勾
        QStringList lstNodes;
        if (pA) for (const vision::FlowNode& n : pA->flow.nodes) lstNodes << n.strName;
        if (pB) for (const vision::FlowNode& n : pB->flow.nodes) if (!lstNodes.contains(n.strName)) lstNodes << n.strName;

        for (const QString& strNode : lstNodes) {
            const vision::FlowNode* pNa = pA ? pA->flow.node(strNode) : nullptr;
            const vision::FlowNode* pNb = pB ? pB->flow.node(strNode) : nullptr;
            if (!pNa || !pNb) {
                // 只有一边有这个节点：整节点一行，不逐键展开（另一边没有可比的东西）
                nodeRow(strStation, strNode, pNa ? RecipeDiffKind::NodeOnlyA : RecipeDiffKind::NodeOnlyB,
                        QCoreApplication::translate("quartz::ui::RecipeDiff", "节点只在一边的流程里"),
                        pNa ? pNa->strType : QStringLiteral("—"), pNb ? pNb->strType : QStringLiteral("—"));
                continue;
            }
            if (pNa->strType != pNb->strType) {
                // 同名换了算子：两套参数规格不同，逐键比没有意义
                nodeRow(strStation, strNode, RecipeDiffKind::NodeTypeDiffers, QCoreApplication::translate("quartz::ui::RecipeDiff", "算子类型不同"), pNa->strType, pNb->strType);
                continue;
            }
            if (pNa->bEnabled != pNb->bEnabled) {
                // 启用 / 停用是流程对节点的处置，不是参数；老格式整份方案里各自一份，会不同
                RecipeDiffRow row;
                row.strStation = strStation;
                row.strNode = strNode;
                row.strKey = QStringLiteral("(enabled)");
                row.strLabel = QCoreApplication::translate("quartz::ui::RecipeDiff", "节点启用");
                row.nTierRank = -1;
                row.strA = pNa->bEnabled ? QCoreApplication::translate("quartz::ui::RecipeDiff", "启用") : QCoreApplication::translate("quartz::ui::RecipeDiff", "停用");
                row.strB = pNb->bEnabled ? QCoreApplication::translate("quartz::ui::RecipeDiff", "启用") : QCoreApplication::translate("quartz::ui::RecipeDiff", "停用");
                row.kind = RecipeDiffKind::Changed;
                push(row);
            }
            const bool bUnsetA = nodeUnset(*pNa), bUnsetB = nodeUnset(*pNb);
            if (bUnsetA && bUnsetB) continue;   // 两边都是缺省补的：没有谁设过，没什么可比
            if (bUnsetA || bUnsetB) {
                // 一边没设过：那边的值是规格缺省，不是谁设的——整节点一行，不逐键报「改值」
                nodeRow(strStation, strNode, bUnsetA ? RecipeDiffKind::NodeUnsetA : RecipeDiffKind::NodeUnsetB,
                        QCoreApplication::translate("quartz::ui::RecipeDiff", "这份配方没设定过这个节点（按缺省跑）"),
                        bUnsetA ? QCoreApplication::translate("quartz::ui::RecipeDiff", "未设定") : QCoreApplication::translate("quartz::ui::RecipeDiff", "已设定"),
                        bUnsetB ? QCoreApplication::translate("quartz::ui::RecipeDiff", "未设定") : QCoreApplication::translate("quartz::ui::RecipeDiff", "已设定"));
                continue;
            }
            const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNa->strType);
            const abi::ParamSet pa = normalized(pNa->params, vecSpecs);
            const abi::ParamSet pb = normalized(pNb->params, vecSpecs);
            for (const abi::ParamSpec& spec : vecSpecs) {
                // 按钮不是值；显示档是算子写回来给人看的，不是配方设的
                if (spec.type == abi::ParamType::Button || spec.tier == abi::ParamTier::Display) continue;
                const QVariant va = pa.value(spec.strKey), vb = pb.value(spec.strKey);
                RecipeDiffRow row;
                row.strStation = strStation;
                row.strNode = strNode;
                row.strKey = spec.strKey;
                row.strLabel = spec.strLabel.isEmpty() ? spec.strKey : trTool(spec.strLabel);   // 20260930 ZJH P6g：上屏译（写回按键）
                row.nTierRank = tierRank(spec.tier);
                // 20260926 ZJH B7 后半：推的口径（值 = A 的原值，按 A 那个节点的算子类型校验）
                row.varA = va;
                row.strType = pNa->strType;
                // 20261024 ZJH P2-a5：连线归方案、所有配方共用——不推（存盘即对全部配方生效；planPush 那边也拦）
                row.bPushable = pushableSpec(spec) && !vision::connectionKeysFor(pNa->strType).contains(spec.strKey);
                row.bPushDefault = row.bPushable && spec.tier != abi::ParamTier::Judge && !bSlaveA;
                row.strA = displayText(va, spec, fnAssetId);
                row.strB = displayText(vb, spec, fnAssetId);
                const bool bSame = canonText(va, fnAssetId) == canonText(vb, fnAssetId);
                row.kind = bSame ? RecipeDiffKind::Same : RecipeDiffKind::Changed;
                if (!bSame && row.strA == row.strB) {
                    // 不同却显示得一样：说清楚差在哪，不留一行「看着一样的差异」（P3 复查 R8 按类型分开）
                    explainHiddenDiff(va, vb, &row.strA, &row.strB);
                }
                push(row);
            }
        }
    }

    // 20260925 ZJH 排序：档位优先，同档保持出现顺序（稳定排序按下标）
    QVector<int> vecIdx(vecRows.size());
    for (int i = 0; i < vecIdx.size(); ++i) vecIdx[i] = i;
    std::stable_sort(vecIdx.begin(), vecIdx.end(), [&](int l, int r) {
        if (vecRows[l].nTierRank != vecRows[r].nTierRank) return vecRows[l].nTierRank < vecRows[r].nTierRank;
        return vecOrder[l] < vecOrder[r];
    });
    for (int i : vecIdx) {
        const RecipeDiffRow& row = vecRows[i];
        if (row.kind != RecipeDiffKind::Same) {
            ++res.nDiff;
            if (row.nTierRank == 0) ++res.nDiffJudge;
        }
        res.rows.push_back(row);
    }
    return res;
}

}
