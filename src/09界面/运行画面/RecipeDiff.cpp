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
    return s.startsWith(QLatin1Char('[')) || s.startsWith(QLatin1Char('{'));  // 20261031 ZJH 以方括号或花括号开头就当作 JSON
}

// 20260925 ZJH 归一化成「可比较」的 JSON 值：资产路径换成内容标识、嵌着的 JSON 串展开后递归、数统一成 JSON 数
QJsonValue canon(const QJsonValue& v, const AssetIdFn& fnId) {
    if (v.isString()) {  // 20261031 ZJH 字符串：可能是资产路径或嵌着的 JSON
        const QString s = v.toString();  // 20261031 ZJH 取出字符串
        if (s.startsWith(kAssetPrefix)) {  // 20261031 ZJH 资产路径：换成内容标识
            // 资产：按内容比。文件不在就只能按文件名比（两边都不在、名字一样，不算差异）
            const QString strId = fnId ? fnId(s) : QString();
            // 20261031 ZJH 有标识按内容比，没有就按文件名比
            return strId.isEmpty() ? QJsonValue(QStringLiteral("missing:") + QFileInfo(s).fileName())
                                   : QJsonValue(QStringLiteral("file:") + strId);
        }
        if (looksLikeJson(s)) {  // 20261031 ZJH 嵌着的 JSON 串：展开后递归归一
            QJsonParseError err;  // 20261031 ZJH 解析错误信息
            const QJsonDocument jd = QJsonDocument::fromJson(s.toUtf8(), &err);  // 20261031 ZJH 尝试按 JSON 解析
            if (err.error == QJsonParseError::NoError) {  // 20261031 ZJH 解析成功
                // 20261031 ZJH 按数组或对象展开后递归归一
                return canon(jd.isArray() ? QJsonValue(jd.array()) : QJsonValue(jd.object()), fnId);
            }
        }
        return v;   // 普通字符串：逐字比
    }
    if (v.isArray()) {  // 20261031 ZJH 数组：逐元素归一
        QJsonArray arr;  // 20261031 ZJH 归一后的数组
        for (const QJsonValue& e : v.toArray()) arr.append(canon(e, fnId));  // 20261031 ZJH 逐元素递归归一
        return arr;      // 20261031 ZJH 交回归一后的数组
    }
    if (v.isObject()) {  // 20261031 ZJH 对象：逐键归一
        QJsonObject o;   // QJsonObject 的键天然有序：{b,a} 与 {a,b} 比出来相同
        const QJsonObject src = v.toObject();  // 20261031 ZJH 原对象
        for (auto it = src.begin(); it != src.end(); ++it) o.insert(it.key(), canon(it.value(), fnId));  // 20261031 ZJH 逐键递归归一后放进新对象，键序由对象自动排好
        return o;        // 20261031 ZJH 交回归一后的对象
    }
    return v;   // 数 / 布尔 / 空：fromVariant 已经把 int 5 与 double 5.0 统一成同一个 JSON 数
}

// 20260925 ZJH 一个参数值的可比较串（外面包一层数组，标量也能交给 QJsonDocument 序列化）
QString canonText(const QVariant& var, const AssetIdFn& fnId) {
    QJsonArray wrap;  // 20261031 ZJH 外包数组，标量也能序列化
    wrap.append(canon(QJsonValue::fromVariant(var), fnId));  // 20261031 ZJH 先转 JSON 值再归一
    return QString::fromUtf8(QJsonDocument(wrap).toJson(QJsonDocument::Compact));  // 20261031 ZJH 紧凑序列化成一串，便于直接比
}

// 20260925 ZJH 数值显示：6 位有效数字够人看；两边显示一样却不相等时，调用处会换成全精度
QString numberText(double d) {
    return QString::number(d, 'g', 6);  // 20261031 ZJH 6 位有效数字
}

// 20260925 ZJH 给人看的文字。路径只显示文件名（前缀随配方变，看了也没用），ROI 写成「键=值」，
// 模板清单写「N 项」，枚举显示中文，布尔显示开 / 关
QString displayText(const QVariant& var, const abi::ParamSpec& spec, const AssetIdFn& fnId) {
    if (!var.isValid() || var.isNull()) return QStringLiteral("—");  // 20261031 ZJH 无值：显示一道横线
    if (spec.type == abi::ParamType::Enum) {  // 20261031 ZJH 枚举：换成中文选项
        const qsizetype nIdx = spec.lstEnumValue.indexOf(var);       // 20261031 ZJH 找值在枚举值表里的位置
        if (nIdx >= 0 && nIdx < spec.lstEnumText.size()) return trTool(spec.lstEnumText.at(nIdx));   // 20260930 ZJH P6g：上屏译（两边同一函数，比较照样一致）
    }
    if (spec.type == abi::ParamType::Bool) return var.toBool() ? QCoreApplication::translate("quartz::ui::RecipeDiff", "开") : QCoreApplication::translate("quartz::ui::RecipeDiff", "关");  // 20261031 ZJH 布尔：显示开或关
    if (var.typeId() == QMetaType::QVariantMap) {  // 20261031 ZJH 字典（ROI）：写成「键=值」一串
        QStringList lst;  // 20261031 ZJH 一项一个「键=值」
        const QVariantMap map = var.toMap();       // 20261031 ZJH 取出字典
        for (auto it = map.cbegin(); it != map.cend(); ++it) {  // 20261031 ZJH 逐键
            bool bNum = false;                     // 20261031 ZJH 是否是数
            const double d = it.value().toDouble(&bNum);        // 20261031 ZJH 试着按数读
            lst << QStringLiteral("%1=%2").arg(it.key(), bNum ? numberText(d) : it.value().toString());  // 20261031 ZJH 数按 6 位有效数字，否则原样
        }
        return lst.join(QLatin1Char(' '));                      // 20261031 ZJH 空格拼成一串
    }
    if (var.typeId() == QMetaType::Double || var.typeId() == QMetaType::Float) return numberText(var.toDouble());  // 20261031 ZJH 浮点数：6 位有效数字
    const QString s = var.toString();  // 20261031 ZJH 其余按字符串处理
    if (s.startsWith(kAssetPrefix)) {  // 20261031 ZJH 资产路径：只显示文件名
        const bool bThere = fnId && !fnId(s).isEmpty();  // 20261031 ZJH 文件在不在
        return QFileInfo(s).fileName() + (bThere ? QString() : QCoreApplication::translate("quartz::ui::RecipeDiff", "（文件不在）"));  // 20261031 ZJH 文件不在时补一句
    }
    if (looksLikeJson(s)) {  // 20261031 ZJH 嵌着的 JSON：只说规模
        const QJsonDocument jd = QJsonDocument::fromJson(s.toUtf8());  // 20261031 ZJH 按 JSON 解析
        if (jd.isArray()) return QCoreApplication::translate("quartz::ui::RecipeDiff", "清单 %1 项").arg(jd.array().size());  // 20261031 ZJH 数组：说有几项
        if (jd.isObject()) return QCoreApplication::translate("quartz::ui::RecipeDiff", "{…} %1 个键").arg(jd.object().size());  // 20261031 ZJH 对象：说有几个键
    }
    return s;  // 20261031 ZJH 普通字符串原样显示
}

// 20260925 ZJH 档位排序：判定档最该先看（不同尺寸的公差本来就不同，签核看的就是它），隐藏档（路径与管道）垫底
int tierRank(abi::ParamTier tier) {
    switch (tier) {  // 20261031 ZJH 按档位映射排序值
    case abi::ParamTier::Judge:  return 0;   // 20261031 ZJH 判定档最先
    case abi::ParamTier::Field:  return 1;   // 20261031 ZJH 现场档其次
    case abi::ParamTier::Expert: return 2;   // 20261031 ZJH 专家档再次
    default:                     return 3;   // Hidden（Display 不进对比，见调用处）
    }
}

// 20260925 ZJH 按规格补齐缺键。补不齐（枚举值不在表内之类）就退回原值——不比原先更差（20261111 ZJH S5：原来写的「同 ParamSnapshots 的口径」，ParamSnapshots 已随节点设置窗口删除）
abi::ParamSet normalized(const abi::ParamSet& params, const QVector<abi::ParamSpec>& vecSpecs) {
    abi::ParamSet out = params;  // 20261031 ZJH 拷一份去补齐，失败不影响原值
    if (!vecSpecs.isEmpty() && abi::ParamSet::validate(vecSpecs, out, nullptr)) return out;  // 20261031 ZJH 有规格且补齐成功：交回补齐后的
    return params;               // 20261031 ZJH 补不齐：交回原值
}

// 20260926 ZJH B7 后半：这个规格的键能不能推到别的配方（理由见 RecipeDiffRow::bPushable）
bool pushableSpec(const abi::ParamSpec& spec) {
    switch (spec.type) {  // 20261031 ZJH 按参数类型先筛
    case abi::ParamType::File: case abi::ParamType::Folder: case abi::ParamType::Roi: case abi::ParamType::Button:  // 20261031 ZJH 文件、目录、区域、按钮这几种
        return false;     // 20261031 ZJH 一律不推
    default: break;       // 20261031 ZJH 其余类型往下看
    }
    if (spec.strKey == QLatin1String("templates")) return false;   // 多模板清单：里面嵌着参考图 / 掩模路径
    return !templateParamGroups().contains(spec.strGroup);         // 20261031 ZJH 跟着模板走的参数组也不推
}

// 20261031 ZJH 这个节点在配方里有没有设定过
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
    // 20261031 ZJH 两边都是字典：逐键比，只列不同的键
    if (va.typeId() == QMetaType::QVariantMap && vb.typeId() == QMetaType::QVariantMap) {
        const QVariantMap ma = va.toMap(), mb = vb.toMap();  // 20261031 ZJH 两边的字典
        QStringList lstKeys = ma.keys();                     // 20261031 ZJH 键的并集，先放 A 的
        for (const QString& k : mb.keys()) if (!lstKeys.contains(k)) lstKeys << k;                        // 20261031 ZJH 补上只在 B 里的键
        QStringList lstA, lstB;  // 20261031 ZJH 两边各自的差异文字
        // 20261031 ZJH 逐个键
        for (const QString& k : lstKeys) {
            if (QJsonValue::fromVariant(ma.value(k)) == QJsonValue::fromVariant(mb.value(k))) continue;   // 这个键一样，不写
            // 20261031 ZJH 全精度显示一个值：数用 17 位，非数原样，无值写横线
            auto full = [](const QVariant& v) {
                bool bNum = false;  // 20261031 ZJH 是否是数
                const double d = v.toDouble(&bNum);  // 20261031 ZJH 试着按数读
                return bNum ? QString::number(d, 'g', 17) : (v.isValid() ? v.toString() : QStringLiteral("—"));  // 20261031 ZJH 数用全精度，否则原样或横线
            };
            lstA << QStringLiteral("%1=%2").arg(k, full(ma.value(k)));  // 20261031 ZJH A 侧记这个键
            lstB << QStringLiteral("%1=%2").arg(k, full(mb.value(k)));  // 20261031 ZJH B 侧记这个键
        }
        *pA = lstA.join(QLatin1Char(' '));  // 20261031 ZJH A 侧只写不同的键
        *pB = lstB.join(QLatin1Char(' '));  // 20261031 ZJH B 侧只写不同的键
        return;  // 20261031 ZJH 字典已说清，返回
    }
    const QString s = va.toString();        // 20261031 ZJH 其余按字符串看
    if (s.startsWith(kAssetPrefix)) {       // 20261031 ZJH 资产路径：同名文件内容不同
        *pA += QCoreApplication::translate("quartz::ui::RecipeDiff", "（文件内容不同）");  // 20261031 ZJH A 侧补说明
        *pB += QCoreApplication::translate("quartz::ui::RecipeDiff", "（文件内容不同）");  // 20261031 ZJH B 侧补说明
        return;  // 20261031 ZJH 已说清，返回
    }
    if (looksLikeJson(s)) {  // 20261031 ZJH JSON 清单：看差在文件还是差在字段
        const AssetIdFn fnSame = [](const QString&) { return QStringLiteral("x"); };   // 所有资产看成同一个
        const bool bOnlyFiles = canonText(va, fnSame) == canonText(vb, fnSame);        // 20261031 ZJH 资产抹平后相同 = 只差文件内容
        // 20261031 ZJH 按上一条选「文件内容不同」或「清单内容不同」
        const QString strNote = bOnlyFiles ? QCoreApplication::translate("quartz::ui::RecipeDiff", "（文件内容不同）") : QCoreApplication::translate("quartz::ui::RecipeDiff", "（清单内容不同）");
        *pA += strNote;  // 20261031 ZJH A 侧补说明
        *pB += strNote;  // 20261031 ZJH B 侧补说明
        return;          // 20261031 ZJH 已说清，返回
    }
    *pA = QString::number(va.toDouble(), 'g', 17);  // 20261031 ZJH 其余当数：A 侧改成全精度
    *pB = QString::number(vb.toDouble(), 'g', 17);  // 20261031 ZJH B 侧改成全精度
}

}   // namespace

// 20261031 ZJH 对外判断这个规格的键能不能原样搬到另一节点或配方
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
        // 20261031 ZJH 按分隔符拆开
        QStringList lst = strValue.split(chSep);
        for (QString& s : lst) s = s.trimmed();   // 「a.image, b.image」与「a.image,b.image」读的是同两张图
        return lst.join(chSep);                   // 20261031 ZJH 去空白后按原分隔符拼回
    };
    switch (format) {  // 20261031 ZJH 按引用格式选归一办法
    case vision::NodeRefFormat::FieldRefList:  // 20261031 ZJH 输入图键清单
        return fnTrimList(QLatin1Char(','));   // 输入图键：逗号分隔
    case vision::NodeRefFormat::NameList:      // 20261031 ZJH 节点名清单
        return fnTrimList(QLatin1Char(';'));   // 判定参与节点：分号分隔
    case vision::NodeRefFormat::BareName:      // 20261031 ZJH 单个节点名
    case vision::NodeRefFormat::FieldRef:      // 20261031 ZJH 单个「名.字段」
        return strValue.trimmed();   // 单个名 / 单个「名.字段」（或填的数字）
    case vision::NodeRefFormat::JsonRowsKey:      // 20261031 ZJH PLC 分配表
    case vision::NodeRefFormat::JsonRowsExpr: {   // 20260929 ZJH P5c：计算节点规则同口径——键顺序与缩进不算不同，表达式文字照比
        QJsonParseError err;                      // 20261031 ZJH 解析错误信息
        const QJsonDocument doc = QJsonDocument::fromJson(strValue.toUtf8(), &err);  // 20261031 ZJH 按 JSON 解析
        if (err.error != QJsonParseError::NoError) return strValue;   // 解析不了：原串
        return QString::fromUtf8(doc.toJson(QJsonDocument::Compact));   // QJsonObject 键有序，紧凑重排后键顺序与空白都一致
    }
    case vision::NodeRefFormat::Template:  // 20261031 ZJH 模板文字
        return strValue;   // 模板文字就是发出去的内容，差一个空格也是真不同
    }
    return strValue;   // 新加的格式没在上面登记：按原串比（只会多拒，不会漏拒）
}

}   // namespace

// 20261031 ZJH 算出剪贴内容里哪些键能直写进已应用的目标节点，哪些被挡下
ParamTransplant planParamTransplant(const QString& strType, const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& clip,
                                    const abi::ParamSet& targetEffective) {
    // 20260926 ZJH D1-R3：这个算子类型有哪些键装着节点引用（类型为空的登记 = 所有类型都有，比如输入图键）
    // 20260927 ZJH D1-R4：连同格式一起记，比较前按格式归一
    QHash<QString, vision::NodeRefFormat> mapRefKeys;
    // 20261031 ZJH 收集适用于这个算子类型的引用槽
    for (const vision::NodeRefSlot& slot : vision::nodeRefSlots()) {
        if (slot.strType.isEmpty() || slot.strType == strType) mapRefKeys.insert(slot.strKey, slot.format);  // 20261031 ZJH 不限类型或类型对得上：记下键与格式
    }
    ParamTransplant plan;  // 20261031 ZJH 搬移计划
    // 20261031 ZJH 逐个规格键
    for (const abi::ParamSpec& spec : vecSpecs) {
        const QString strName = spec.strLabel.isEmpty() ? spec.strKey : trTool(spec.strLabel);   // 提示里说参数名（20260930 ZJH P6g：按界面语言）
        const auto itRef = mapRefKeys.constFind(spec.strKey);  // 20261031 ZJH 这个键是不是节点引用
        if (itRef != mapRefKeys.cend()) {                      // 20261031 ZJH 是引用：只比不写
            // 引用不写；与目标不同就记下（调用方整次不粘）。两边都是草稿名空间。
            // 20260927 ZJH D1-R4：两边**都按规格缺省补齐**再比，且不因剪贴里没有这个键就跳过——稀疏配方里没写的引用按缺省在跑
            // （随仓库发的示例配方里吃图节点都没写 imageFrom），原先剪贴缺键就不比（漏拒：按原图调的阈值粘到读预处理图的节点上），
            // 目标缺键就当空串（误拒：两个都读图像源的节点被说成上游不同）
            const QString strClip = clip.contains(spec.strKey) ? clip.value(spec.strKey).toString() : spec.varDefault.toString();
            // 20261031 ZJH 目标侧的引用值，没写就按规格缺省
            const QString strTarget = targetEffective.contains(spec.strKey) ? targetEffective.value(spec.strKey).toString()
                                                                           : spec.varDefault.toString();
            // 20260927 ZJH D1-R4：按格式归一后比——PLC 分配表改名又改回会被紧凑重排，字面不同、读的还是同一批节点
            if (canonRefValue(itRef.value(), strClip) != canonRefValue(itRef.value(), strTarget)) plan.lstRefMismatch << strName;
            continue;
        }
        if (!clip.contains(spec.strKey)) continue;   // 剪贴内容里没有：不碰
        if (!pushableSpec(spec)) { plan.lstFileLike << strName; continue; }  // 20261031 ZJH 不能搬的类型：记名挡下
        plan.params.set(spec.strKey, clip.value(spec.strKey));               // 20261031 ZJH 能搬：照剪贴值写进计划
    }
    return plan;  // 20261031 ZJH 交回搬移计划
}

// 20261031 ZJH 资产文件的内容标识：文件 SHA-1 的十六进制前 16 个字符，文件不在返回空串
QString assetFileId(const QString& strAssetPath) {
    QFile file(abi::resolveRecipePath(strAssetPath));        // 20261031 ZJH 相对路径挂到方案目录下再打开
    if (!file.open(QIODevice::ReadOnly)) return QString();   // 文件不在 / 读不了
    QCryptographicHash hash(QCryptographicHash::Sha1);       // 20261031 ZJH SHA-1 摘要
    if (!hash.addData(&file)) return QString();                   // 20261031 ZJH 读文件出错：当作没有
    return QString::fromLatin1(hash.result().toHex().left(16));   // 16 位十六进制足够区分，也短得能进日志
}

// 20261031 ZJH 对比两份方案的参数，逐工位、逐节点、逐键出行，最后按档位排序
RecipeDiffResult diffSolutions(const vision::Solution& a, const vision::Solution& b,
                               const vision::ToolRegistry& registry, const AssetIdFn& fnAssetId) {
    RecipeDiffResult res;  // 20261031 ZJH 对比结果
    res.strFlowA = vision::flowNameOf(a);  // 20261031 ZJH A 的流程身份
    res.strFlowB = vision::flowNameOf(b);  // 20261031 ZJH B 的流程身份
    QVector<RecipeDiffRow> vecRows;      // 20261031 ZJH 未排序的行
    int nOrder = 0;                      // 出现顺序：同档内保持「工位 → 流程里的节点 → 规格里的键」
    QVector<int> vecOrder;               // 20261031 ZJH 与行同下标的出现顺序号
    // 20261031 ZJH 收一行并记下出现顺序
    auto push = [&](RecipeDiffRow row) {
        vecRows.push_back(std::move(row));  // 20261031 ZJH 收进行表
        vecOrder.push_back(nOrder++);       // 20261031 ZJH 记出现顺序
    };
    // 20261031 ZJH 造一条整节点的行
    auto nodeRow = [&](const QString& strStation, const QString& strNode, RecipeDiffKind kind,
                       const QString& strLabel, const QString& strA, const QString& strB) {
        RecipeDiffRow row;  // 20261031 ZJH 整节点的一行
        row.strStation = strStation;  // 20261031 ZJH 工位
        row.strNode = strNode;        // 20261031 ZJH 节点
        row.strLabel = strLabel;      // 20261031 ZJH 说明文字
        row.nTierRank = -1;   // 整节点的差异排最前：拓扑不同，下面逐键的比较才有前提
        row.strA = strA;      // 20261031 ZJH A 侧显示
        row.strB = strB;      // 20261031 ZJH B 侧显示
        row.kind = kind;      // 20261031 ZJH 这一行的性质
        push(row);            // 20261031 ZJH 收进行表
    };

    // 20260925 ZJH 工位按 A 的顺序，再补 B 独有的；节点同理
    QStringList lstStations;
    for (const vision::StationDef& st : a.stations) lstStations << st.strName;  // 20261031 ZJH 先按 A 的顺序列工位
    for (const vision::StationDef& st : b.stations) if (!lstStations.contains(st.strName)) lstStations << st.strName;  // 20261031 ZJH 再补只在 B 里的工位

    // 20261031 ZJH 逐个工位
    for (const QString& strStation : lstStations) {
        const vision::StationDef* pA = a.station(strStation);  // 20261031 ZJH A 里的这个工位，可能为空
        const vision::StationDef* pB = b.station(strStation);  // 20261031 ZJH B 里的这个工位，可能为空
        const bool bSlaveA = pA && pA->strExecutor.startsWith(QStringLiteral("slave:"));   // 20260926 ZJH B7 后半：从机工位缺省不勾
        QStringList lstNodes;  // 20261031 ZJH 这个工位的节点名并集
        if (pA) for (const vision::FlowNode& n : pA->flow.nodes) lstNodes << n.strName;    // 20261031 ZJH 先按 A 的流程顺序列节点
        if (pB) for (const vision::FlowNode& n : pB->flow.nodes) if (!lstNodes.contains(n.strName)) lstNodes << n.strName;  // 20261031 ZJH 再补只在 B 里的节点

        // 20261031 ZJH 逐个节点
        for (const QString& strNode : lstNodes) {
            const vision::FlowNode* pNa = pA ? pA->flow.node(strNode) : nullptr;  // 20261031 ZJH A 里的这个节点，可能为空
            const vision::FlowNode* pNb = pB ? pB->flow.node(strNode) : nullptr;  // 20261031 ZJH B 里的这个节点，可能为空
            if (!pNa || !pNb) {  // 20261031 ZJH 只有一边有
                // 只有一边有这个节点：整节点一行，不逐键展开（另一边没有可比的东西）
                nodeRow(strStation, strNode, pNa ? RecipeDiffKind::NodeOnlyA : RecipeDiffKind::NodeOnlyB,
                        QCoreApplication::translate("quartz::ui::RecipeDiff", "节点只在一边的流程里"),
                        pNa ? pNa->strType : QStringLiteral("—"), pNb ? pNb->strType : QStringLiteral("—"));
                continue;
            }
            if (pNa->strType != pNb->strType) {  // 20261031 ZJH 同名但算子类型不同
                // 同名换了算子：两套参数规格不同，逐键比没有意义
                nodeRow(strStation, strNode, RecipeDiffKind::NodeTypeDiffers, QCoreApplication::translate("quartz::ui::RecipeDiff", "算子类型不同"), pNa->strType, pNb->strType);
                continue;
            }
            if (pNa->bEnabled != pNb->bEnabled) {  // 20261031 ZJH 启用状态不同
                // 启用 / 停用是流程对节点的处置，不是参数；老格式整份方案里各自一份，会不同
                RecipeDiffRow row;
                row.strStation = strStation;       // 20261031 ZJH 工位
                row.strNode = strNode;             // 20261031 ZJH 节点
                row.strKey = QStringLiteral("(enabled)");  // 20261031 ZJH 启用不是参数，用占位键
                row.strLabel = QCoreApplication::translate("quartz::ui::RecipeDiff", "节点启用");  // 20261031 ZJH 中文名
                row.nTierRank = -1;                        // 20261031 ZJH 归进整节点一档
                row.strA = pNa->bEnabled ? QCoreApplication::translate("quartz::ui::RecipeDiff", "启用") : QCoreApplication::translate("quartz::ui::RecipeDiff", "停用");  // 20261031 ZJH A 侧启用或停用
                row.strB = pNb->bEnabled ? QCoreApplication::translate("quartz::ui::RecipeDiff", "启用") : QCoreApplication::translate("quartz::ui::RecipeDiff", "停用");  // 20261031 ZJH B 侧启用或停用
                row.kind = RecipeDiffKind::Changed;        // 20261031 ZJH 算作改值
                push(row);                      // 20261031 ZJH 收进行表
            }
            const bool bUnsetA = nodeUnset(*pNa), bUnsetB = nodeUnset(*pNb);  // 20261031 ZJH 两边是否是缺省补的
            if (bUnsetA && bUnsetB) continue;   // 两边都是缺省补的：没有谁设过，没什么可比
            if (bUnsetA || bUnsetB) {           // 20261031 ZJH 只有一边没设过
                // 一边没设过：那边的值是规格缺省，不是谁设的——整节点一行，不逐键报「改值」
                nodeRow(strStation, strNode, bUnsetA ? RecipeDiffKind::NodeUnsetA : RecipeDiffKind::NodeUnsetB,
                        QCoreApplication::translate("quartz::ui::RecipeDiff", "这份配方没设定过这个节点（按缺省跑）"),
                        bUnsetA ? QCoreApplication::translate("quartz::ui::RecipeDiff", "未设定") : QCoreApplication::translate("quartz::ui::RecipeDiff", "已设定"),
                        bUnsetB ? QCoreApplication::translate("quartz::ui::RecipeDiff", "未设定") : QCoreApplication::translate("quartz::ui::RecipeDiff", "已设定"));
                continue;
            }
            const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNa->strType);  // 20261031 ZJH 按 A 的算子类型取参数规格
            const abi::ParamSet pa = normalized(pNa->params, vecSpecs);                  // 20261031 ZJH A 侧按规格补齐缺键
            const abi::ParamSet pb = normalized(pNb->params, vecSpecs);                  // 20261031 ZJH B 侧按规格补齐缺键
            // 20261031 ZJH 逐个规格键比较
            for (const abi::ParamSpec& spec : vecSpecs) {
                // 按钮不是值；显示档是算子写回来给人看的，不是配方设的
                if (spec.type == abi::ParamType::Button || spec.tier == abi::ParamTier::Display) continue;
                const QVariant va = pa.value(spec.strKey), vb = pb.value(spec.strKey);  // 20261031 ZJH 两边的值
                RecipeDiffRow row;  // 20261031 ZJH 这一键的一行
                row.strStation = strStation;  // 20261031 ZJH 工位
                row.strNode = strNode;        // 20261031 ZJH 节点
                row.strKey = spec.strKey;     // 20261031 ZJH 参数键
                row.strLabel = spec.strLabel.isEmpty() ? spec.strKey : trTool(spec.strLabel);   // 20260930 ZJH P6g：上屏译（写回按键）
                row.nTierRank = tierRank(spec.tier);  // 20261031 ZJH 按档位排序
                // 20260926 ZJH B7 后半：推的口径（值 = A 的原值，按 A 那个节点的算子类型校验）
                row.varA = va;
                row.strType = pNa->strType;           // 20261031 ZJH 推的时候按这个算子类型校验
                // 20261024 ZJH P2-a5：连线归方案、所有配方共用——不推（存盘即对全部配方生效；planPush 那边也拦）
                row.bPushable = pushableSpec(spec) && !vision::connectionKeysFor(pNa->strType).contains(spec.strKey);
                row.bPushDefault = row.bPushable && spec.tier != abi::ParamTier::Judge && !bSlaveA;  // 20261031 ZJH 能推且不是判定档、不是从机工位才缺省勾
                row.strA = displayText(va, spec, fnAssetId);  // 20261031 ZJH A 侧给人看的文字
                row.strB = displayText(vb, spec, fnAssetId);  // 20261031 ZJH B 侧给人看的文字
                const bool bSame = canonText(va, fnAssetId) == canonText(vb, fnAssetId);             // 20261031 ZJH 按归一后的值比，不按显示文字比
                row.kind = bSame ? RecipeDiffKind::Same : RecipeDiffKind::Changed;                   // 20261031 ZJH 定这一行的性质
                if (!bSame && row.strA == row.strB) {         // 20261031 ZJH 值不同但显示文字一样
                    // 不同却显示得一样：说清楚差在哪，不留一行「看着一样的差异」（P3 复查 R8 按类型分开）
                    explainHiddenDiff(va, vb, &row.strA, &row.strB);
                }
                push(row);  // 20261031 ZJH 收进行表
            }
        }
    }

    // 20260925 ZJH 排序：档位优先，同档保持出现顺序（稳定排序按下标）
    QVector<int> vecIdx(vecRows.size());
    for (int i = 0; i < vecIdx.size(); ++i) vecIdx[i] = i;  // 20261031 ZJH 下标表从 0 起顺排
    // 20261031 ZJH 稳定排序下标：先按档位，同档按出现顺序
    std::stable_sort(vecIdx.begin(), vecIdx.end(), [&](int l, int r) {
        if (vecRows[l].nTierRank != vecRows[r].nTierRank) return vecRows[l].nTierRank < vecRows[r].nTierRank;  // 20261031 ZJH 档位不同按档位
        return vecOrder[l] < vecOrder[r];                   // 20261031 ZJH 同档按出现顺序
    });
    // 20261031 ZJH 按排好的下标收行并统计
    for (int i : vecIdx) {
        const RecipeDiffRow& row = vecRows[i];              // 20261031 ZJH 这一行
        if (row.kind != RecipeDiffKind::Same) {             // 20261031 ZJH 不是相同行：计入差异
            ++res.nDiff;  // 20261031 ZJH 这一行计入差异总数
            if (row.nTierRank == 0) ++res.nDiffJudge;       // 20261031 ZJH 判定档的差异另计
        }
        res.rows.push_back(row);  // 20261031 ZJH 收进结果
    }
    return res;                   // 20261031 ZJH 交回对比结果
}

}
