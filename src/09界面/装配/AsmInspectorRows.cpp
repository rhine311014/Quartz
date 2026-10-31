// 20261011 ZJH Q2a-T8 检查器的显示文字（见头文件）
#include "AsmInspectorRows.h"
#include "AsmToolsPick.h"      // 20261013 ZJH Q9c-T6 asmPickSlotText：槽的朝向说法（与拾取求解同一句）
#include "AsmTrunk.h"          // trunk::k…：主干节点名

#include <QCoreApplication>    // translate：自由函数的翻译入口
#include <QDateTime>           // 胶囊时刻
#include <QSet>
#include <algorithm>           // std::sort

namespace quartz::ui {

namespace {

// 20261011 ZJH 一个值的文字（嵌套列表递归）
QString oneValueText(const QVariant& v) {
    // 20261031 ZJH 按值的类型挑写法
    switch (v.typeId()) {
    case QMetaType::Double:  // 20261031 ZJH 双精度：与单精度同一种写法（落到下一个分支）
    case QMetaType::Float: return QString::number(v.toDouble(), 'f', 4);   // 20261011 ZJH 浮点四位小数（精度门槛 0.005，四位看得出够不够）
    case QMetaType::Bool:                                                  // 20261011 ZJH 布尔
        return v.toBool() ? QCoreApplication::translate("AsmInspectorRows", "是") : QCoreApplication::translate("AsmInspectorRows", "否");  // 20261031 ZJH 布尔写成「是 / 否」
    case QMetaType::QVariantList: return asmValueText(v.toList());        // 20261011 ZJH 嵌套
    default: break;                                                        // 20261011 ZJH 整数、字符串等：落到下面
    }
    return v.toString();   // 20261011 ZJH 原样
}

}  // namespace

// 20261031 ZJH 值列表的文字：逐个转换、逗号分隔，空列表写占位符
QString asmValueText(const QVariantList& lst) {
    if (lst.isEmpty()) return QStringLiteral("—");   // i18n: skip（占位符）
    QStringList parts;   // 20261011 ZJH 逐个
    for (const QVariant& v : lst) parts << oneValueText(v);  // 20261031 ZJH 每个值各转一段
    return parts.join(QStringLiteral(", "));   // 20261011 ZJH 逗号分隔
}

// 20261031 ZJH 字段表的行：键升序，lstChanged 里的键标出来
QVector<AsmFieldRow> asmFieldRows(const assembly::AsmFields& f, const QStringList& lstChanged) {
    QVector<AsmFieldRow> vec;   // 20261011 ZJH 结果（QMap 的键天然升序）
    for (auto it = f.cbegin(); it != f.cend(); ++it) vec.push_back(AsmFieldRow{it.key(), asmValueText(it.value()), lstChanged.contains(it.key())});  // 20261031 ZJH 逐个字段出一行，在差异键里就标出来
    return vec;                 // 20261031 ZJH 交回
}

// 20261031 ZJH 参数表的行：上次用的值，现在改过的写「旧 → 新」并标出来
QVector<AsmFieldRow> asmParamRows(const abi::ParamSet& used, const abi::ParamSet& now) {
    QSet<QString> setKeys;   // 20261011 ZJH 两边的键
    for (const QString& k : used.keys()) setKeys.insert(k);  // 20261031 ZJH 收上次用的键
    for (const QString& k : now.keys()) setKeys.insert(k);   // 20261031 ZJH 收现在镜像里的键（多出来的也列）
    QStringList lstKeys(setKeys.cbegin(), setKeys.cend());   // 20261011 ZJH 升序
    std::sort(lstKeys.begin(), lstKeys.end());               // 20261031 ZJH 按键升序排
    QVector<AsmFieldRow> vec;   // 20261011 ZJH 结果
    // 20261031 ZJH 逐键出一行
    for (const QString& k : lstKeys) {
        const bool bUsed = used.contains(k), bNow = now.contains(k);   // 20261011 ZJH 两边有没有
        const QString strUsed = bUsed ? oneValueText(used.value(k)) : QCoreApplication::translate("AsmInspectorRows", "（没有）");  // 20261031 ZJH 上次没有这个键就写「没有」
        // 20261031 ZJH 现在有、且上次没有或值不同：算改过
        if (bNow && (!bUsed || used.value(k) != now.value(k))) {
            vec.push_back(AsmFieldRow{k, QStringLiteral("%1 → %2").arg(strUsed, oneValueText(now.value(k))), true});   // i18n: skip（旧 → 新）
        } else {  // 20261031 ZJH 现在没有或值相同
            vec.push_back(AsmFieldRow{k, strUsed, false});   // 20261011 ZJH 没改过（镜像里没有这个键 = 用的就是缺省）
        }
    }
    return vec;  // 20261031 ZJH 交回
}

// 20261031 ZJH 输入字段的显示名：查对照表，查不到交回空
QString asmInputLabel(const QString& strKey) {
    // 20261021 ZJH 对照表：键是 AsmReplay / AsmToolsPick 里写胶囊输入的那些（数据，不译）；显示名走翻译
    static const QHash<QString, const char*> s_map = {
        {QStringLiteral("point"), QT_TRANSLATE_NOOP("AsmInspectorRows", "点号")},  // 20261031 ZJH 键 = 胶囊输入的字段名，值 = 待翻译的显示名
        {QStringLiteral("position"), QT_TRANSLATE_NOOP("AsmInspectorRows", "拍照位置")},
        {QStringLiteral("camera"), QT_TRANSLATE_NOOP("AsmInspectorRows", "相机")},
        {QStringLiteral("points"), QT_TRANSLATE_NOOP("AsmInspectorRows", "走位点数")},
        {QStringLiteral("refines"), QT_TRANSLATE_NOOP("AsmInspectorRows", "求精次数")},
        {QStringLiteral("baseX"), QT_TRANSLATE_NOOP("AsmInspectorRows", "走位基准轴位 X")},
        {QStringLiteral("baseY"), QT_TRANSLATE_NOOP("AsmInspectorRows", "走位基准轴位 Y")},
        {QStringLiteral("baseD"), QT_TRANSLATE_NOOP("AsmInspectorRows", "走位基准轴位 D")},
        {QStringLiteral("camBaseX"), QT_TRANSLATE_NOOP("AsmInspectorRows", "相机标定基准位 X")},
        {QStringLiteral("camBaseY"), QT_TRANSLATE_NOOP("AsmInspectorRows", "相机标定基准位 Y")},
        {QStringLiteral("camBaseD"), QT_TRANSLATE_NOOP("AsmInspectorRows", "相机标定基准位 D")},
        {QStringLiteral("resolution"), QT_TRANSLATE_NOOP("AsmInspectorRows", "分辨率")},
        {QStringLiteral("phi"), QT_TRANSLATE_NOOP("AsmInspectorRows", "图像到平台夹角")},
        {QStringLiteral("maxResidual"), QT_TRANSLATE_NOOP("AsmInspectorRows", "最大残差")},
        {QStringLiteral("benchX"), QT_TRANSLATE_NOOP("AsmInspectorRows", "基准点平台坐标 X")},
        {QStringLiteral("benchY"), QT_TRANSLATE_NOOP("AsmInspectorRows", "基准点平台坐标 Y")},
        {QStringLiteral("evalOk"), QT_TRANSLATE_NOOP("AsmInspectorRows", "评价合格")},
        {QStringLiteral("mirror"), QT_TRANSLATE_NOOP("AsmInspectorRows", "镜像")},
        {QStringLiteral("fit"), QT_TRANSLATE_NOOP("AsmInspectorRows", "拟合口径")},
        {QStringLiteral("calibOk"), QT_TRANSLATE_NOOP("AsmInspectorRows", "标定可用")},
        {QStringLiteral("tarPosition"), QT_TRANSLATE_NOOP("AsmInspectorRows", "目标位置")},
        {QStringLiteral("tarU"), QT_TRANSLATE_NOOP("AsmInspectorRows", "目标像素 u")},
        {QStringLiteral("tarV"), QT_TRANSLATE_NOOP("AsmInspectorRows", "目标像素 v")},
        {QStringLiteral("tarAngle"), QT_TRANSLATE_NOOP("AsmInspectorRows", "目标角度")},
        {QStringLiteral("objPosition"), QT_TRANSLATE_NOOP("AsmInspectorRows", "对象位置")},
        {QStringLiteral("objU"), QT_TRANSLATE_NOOP("AsmInspectorRows", "对象像素 u")},
        {QStringLiteral("objV"), QT_TRANSLATE_NOOP("AsmInspectorRows", "对象像素 v")},
        {QStringLiteral("objAngle"), QT_TRANSLATE_NOOP("AsmInspectorRows", "对象角度")},
        {QStringLiteral("objAxisX"), QT_TRANSLATE_NOOP("AsmInspectorRows", "对象拍照轴位 X")},
        {QStringLiteral("objAxisY"), QT_TRANSLATE_NOOP("AsmInspectorRows", "对象拍照轴位 Y")},
        {QStringLiteral("objAxisD"), QT_TRANSLATE_NOOP("AsmInspectorRows", "对象拍照轴位 D")},
        {QStringLiteral("objX"), QT_TRANSLATE_NOOP("AsmInspectorRows", "对象 X")},
        {QStringLiteral("objY"), QT_TRANSLATE_NOOP("AsmInspectorRows", "对象 Y")},
        {QStringLiteral("objD"), QT_TRANSLATE_NOOP("AsmInspectorRows", "对象角度 D")},
        {QStringLiteral("tarX"), QT_TRANSLATE_NOOP("AsmInspectorRows", "目标 X")},
        {QStringLiteral("tarY"), QT_TRANSLATE_NOOP("AsmInspectorRows", "目标 Y")},
        {QStringLiteral("tarD"), QT_TRANSLATE_NOOP("AsmInspectorRows", "目标角度 D")},
        {QStringLiteral("a0X"), QT_TRANSLATE_NOOP("AsmInspectorRows", "输出基准轴位 X")},
        {QStringLiteral("a0Y"), QT_TRANSLATE_NOOP("AsmInspectorRows", "输出基准轴位 Y")},
        {QStringLiteral("a0D"), QT_TRANSLATE_NOOP("AsmInspectorRows", "输出基准轴位 D")},
        {QStringLiteral("rawX"), QT_TRANSLATE_NOOP("AsmInspectorRows", "产品位姿 X")},
        {QStringLiteral("rawY"), QT_TRANSLATE_NOOP("AsmInspectorRows", "产品位姿 Y")},
        {QStringLiteral("rawD"), QT_TRANSLATE_NOOP("AsmInspectorRows", "产品位姿 D")},
        {QStringLiteral("platX"), QT_TRANSLATE_NOOP("AsmInspectorRows", "平台位姿 X")},
        {QStringLiteral("platY"), QT_TRANSLATE_NOOP("AsmInspectorRows", "平台位姿 Y")},
        {QStringLiteral("platD"), QT_TRANSLATE_NOOP("AsmInspectorRows", "平台位姿 D")},
        {QStringLiteral("branch"), QT_TRANSLATE_NOOP("AsmInspectorRows", "求解分支")},
        {QStringLiteral("n"), QT_TRANSLATE_NOOP("AsmInspectorRows", "参与点数")},
        {QStringLiteral("originX"), QT_TRANSLATE_NOOP("AsmInspectorRows", "料坐标系原点 X")},
        {QStringLiteral("originY"), QT_TRANSLATE_NOOP("AsmInspectorRows", "料坐标系原点 Y")},
        {QStringLiteral("originDeg"), QT_TRANSLATE_NOOP("AsmInspectorRows", "料坐标系角度")},
        {QStringLiteral("span"), QT_TRANSLATE_NOOP("AsmInspectorRows", "Mark 间距")},
        {QStringLiteral("shotX"), QT_TRANSLATE_NOOP("AsmInspectorRows", "拍照轴位 X")},
        {QStringLiteral("shotY"), QT_TRANSLATE_NOOP("AsmInspectorRows", "拍照轴位 Y")},
        {QStringLiteral("shotD"), QT_TRANSLATE_NOOP("AsmInspectorRows", "拍照轴位 D")},
        {QStringLiteral("slot"), QT_TRANSLATE_NOOP("AsmInspectorRows", "槽")},
    };
    const auto it = s_map.constFind(strKey);   // 20261021 ZJH 查表
    return it == s_map.cend() ? QString() : QCoreApplication::translate("AsmInspectorRows", it.value());  // 20261031 ZJH 查到就交回译文，查不到交回空
}

// 20261031 ZJH 给一张表的行贴显示名，枚举值换成文字
void asmLabelRows(QVector<AsmFieldRow>* pRows, const QHash<QString, QString>& mapLabels,
                  const QHash<QString, QHash<QString, QString>>& mapEnumTexts, bool bInputs) {
    if (!pRows) return;  // 20261031 ZJH 没给行：什么也不做
    // 20261031 ZJH 逐行贴
    for (AsmFieldRow& r : *pRows) {
        r.strLabel = mapLabels.value(r.strKey);                         // 20261021 ZJH 注册表的显示名
        if (r.strLabel.isEmpty() && bInputs) r.strLabel = asmInputLabel(r.strKey);   // 20261021 ZJH 输入：对照表
        const auto itE = mapEnumTexts.constFind(r.strKey);              // 20261021 ZJH 枚举：值换成文字
        if (itE == mapEnumTexts.cend()) continue;                       // 20261031 ZJH 不是枚举键：值原样
        QStringList lstParts = r.strValue.split(QStringLiteral(" → "));   // i18n: skip（「旧 → 新」的分隔）
        for (QString& strPart : lstParts) strPart = itE->value(strPart, strPart);   // 20261021 ZJH 认得的换、不认得的原样
        r.strValue = lstParts.join(QStringLiteral(" → "));                 // i18n: skip
    }
}

// 20261031 ZJH 实现说明：主干每个工步一句，不认识的节点给通用说明
QString asmNodeDescription(const QString& strNode) {
    using namespace assembly;  // 20261031 ZJH 下面直接写主干节点名常量
    // 20261011 ZJH 门：一个说法
    if (strNode.startsWith(QStringLiteral("门·"))) {   // i18n: skip（节点名前缀是数据）
        return QCoreApplication::translate("AsmInspectorRows", "门：本轮动作是标题里那几个时放行这一段（条件节点，参数随主干生成、锁定）");  // 20261031 ZJH 门的说法
    }
    // 20261031 ZJH 头节点
    if (strNode == trunk::kAction) {
        // 20261013 ZJH Q9c 评审 B-M6：带上拾取的两个动作
        return QCoreApplication::translate("AsmInspectorRows", "头节点：本轮做哪个动作（拍目标 / 拍对象 / 计算 / 复检 / 全流程 / 标定 / 拾取示教 / 拾取），由触发中枢临时下发，各段的门按它放行");
    }
    // 20261031 ZJH 拍目标 / 拍对象
    if (strNode == trunk::kCapTarget || strNode == trunk::kCapObject) {
        return QCoreApplication::translate("AsmInspectorRows", "拍同一用途的全部拍照位置：一次请求，每台相机触发一次，各位置工位并行定位；像素、角度、拍照轴位进引擎变量");  // 20261031 ZJH 拍照段的说法
    }
    // 20261031 ZJH 像素换平台坐标
    if (strNode == trunk::kPixelToWorld) {
        return QCoreApplication::translate("AsmInspectorRows", "用各拍照位置的标定（按相机 × 用途取）把目标 / 对象 Mark 的像素换成平台坐标；目标做轴修正（目标不随平台），基准轴位取对象拍照轴位");  // 20261031 ZJH 坐标换算的说法
    }
    // 20261031 ZJH 补偿
    if (strNode == trunk::kCompensate) {
        // 20261012 ZJH Q7 评审 B-I2：补上第⑥步（开着 EWMA 时目标整体扣 B）
        return QCoreApplication::translate("AsmInspectorRows", "按补偿组 + 基础补偿给对象点（与可选的目标点）加补偿量：2–5 点照 BV，1 点与 6–8 点同口径；方向开关先取反后对调。"
                                                               "开着「EWMA 偏置」时最后把目标整体扣掉 B（绕目标质心转 −B_θ、再平移 −B_xy），对象落在「理想 − B」");
    }
    // 20261031 ZJH 对位求解
    if (strNode == trunk::kAlignSolve) {
        return QCoreApplication::translate("AsmInspectorRows", "按点数求产品偏差与平台偏差：1 点用单点 + 角度，2–5 点照 BV，6–8 点用刚体最小二乘（也可以强制刚体）");  // 20261031 ZJH 求解的说法
    }
    // 20261031 ZJH 判定
    if (strNode == trunk::kJudge) {
        return QCoreApplication::translate("AsmInspectorRows", "把偏差换成输出版的 P、C：C 超出工位定义的超限判 NG、不下发；P、C 都在精度内算到位（闭环据此收尾）");     // 20261031 ZJH 判定的说法
    }
    // 20261031 ZJH 运动输出
    if (strNode == trunk::kMotionOut) {
        return QCoreApplication::translate("AsmInspectorRows", "算出要下发的目标轴位 A、运动量 O 与增量（直线驱动时 D 轴单位是 mm），写回引擎变量供 PLC 与界面取");   // 20261031 ZJH 运动输出的说法
    }
    // 20261031 ZJH 闭环对位（复合节点）
    if (strNode == trunk::kLoop) {
        return QCoreApplication::translate("AsmInspectorRows", "复合节点：拍对象 → 计算 → 下发 → 等到位，循环到精度内或次数用完；每轮的子步进工步追踪");            // 20261031 ZJH 闭环的说法
    }
    // 20261031 ZJH 复检
    if (strNode == trunk::kRecheck) {
        // 20261012 ZJH Q7 评审 B-I2：说清复检在不扣 B 的理想位置上算、贴合之后的这一次进滤波
        return QCoreApplication::translate("AsmInspectorRows", "拍对象、算一次：在不扣 EWMA 偏置的理想位置上算（人工补偿照加，只剔 B），产品偏差即残差，与容差比判 OK / NG；"
                                                               "开着 EWMA 时，贴合之后、对应着一次成功对位的复检进滤波、更新 B（进没进、为什么见本工步的「EWMA 偏置」子步）");
    }
    // 20261031 ZJH 标定走位（复合节点）
    if (strNode == trunk::kCalibWalk) {
        return QCoreApplication::translate("AsmInspectorRows", "复合节点：每台相机取点号最小的对象位置，平台走九点 + 正反转 + 回基准共 12 步，每步一次并行拍；开求精时逐台相机再走");  // 20261031 ZJH 走位的说法
    }
    // 20261031 ZJH 标定求解
    if (strNode == trunk::kCalibSolve) {
        return QCoreApplication::translate("AsmInspectorRows", "逐台相机九点拟合 H、求旋转中心 B、φ（H 的旋转角）、求精、评价与逐点残差（评价只提示，不拦）");               // 20261031 ZJH 标定求解的说法
    }
    // 20261031 ZJH 标定存盘
    if (strNode == trunk::kCalibSave) {
        return QCoreApplication::translate("AsmInspectorRows", "把解写进「相机/对象」；目标沿用对象时照抄「相机/目标」并作废这些相机上的目标 Mark；落盘、记审计");             // 20261031 ZJH 存盘的说法
    }
    // 20261013 ZJH Q9c-T6 拾取段（动作 7 拾取示教 / 8 拾取）
    if (strNode == trunk::kCapPart) {
        return QCoreApplication::translate("AsmInspectorRows", "拍全部料位置（料在世界里固定、不随平台）：一次请求，每台相机触发一次；料 Mark 的像素、角度进引擎变量（按 Mark 序号）");  // 20261031 ZJH 拍料的说法
    }
    // 20261031 ZJH 拾取求解
    if (strNode == trunk::kPickSolve) {
        // 20261031 ZJH 拾取求解的说法：建料坐标系、示教与拾取怎么算
        return QCoreApplication::translate("AsmInspectorRows", "用料位置的标定把料 Mark 换成以旋转中心为原点的平台坐标，建料坐标系（一个 Mark 取它的角度，两个取连线）；"
                                                               "示教（动作 7）把料坐标系与抓取位姿记进朝向所在的槽，拾取（动作 8）按示教时的相对关系算新的抓取位姿——只算不走，"
                                                               "机械手 / PLC 拿去自己走、抓、抬；没示教的槽回 NG（不回落 0 槽）");
    }
    return QCoreApplication::translate("AsmInspectorRows", "这个节点不是主干工步：参数在面板上沿的页签改，结果在「全部结果」页看");  // 20261031 ZJH 不认识的节点：通用说明
}

// 20261031 ZJH 最近改动：从审计行里挑这个工位 / 节点的参数改动，最新在前
QStringList asmAuditRows(const QStringList& lstLines, const QString& strStation, const QString& strNode, int nMax) {
    const QString strWhole = QStringLiteral("参数 %1/%2").arg(strStation, strNode);   // i18n: skip（审计里的写法）：整批
    const QString strKeyed = strWhole + QLatin1Char('.');                              // 20261011 ZJH 单键：「参数 工位/节点.键」
    // 20261012 ZJH Q7 评审 B-M6：补偿节点页同时管补偿量与 EWMA 偏置——这两类审计也收（「EWMA 偏置 工位/品种」「补偿量 工位/品种/行.轴」）
    const bool bComp = strNode == assembly::trunk::kCompensate;                                 // 20261012 ZJH 补偿节点
    const QString strEwma = QStringLiteral("EWMA 偏置 %1/").arg(strStation);                   // i18n: skip（审计里的写法）
    const QString strOffset = QStringLiteral("补偿量 %1/").arg(strStation);                     // i18n: skip（审计里的写法）
    QStringList lst;   // 20261011 ZJH 结果（最新在前）
    // 20261031 ZJH 从最后一行往前扫，凑够 nMax 条就停
    for (auto it = lstLines.crbegin(); it != lstLines.crend() && lst.size() < nMax; ++it) {
        const QString& s = *it;   // 20261011 ZJH 一行
        if (!s.contains(QStringLiteral("[audit]"))) continue;              // 20261011 ZJH 不是审计行
        const qsizetype n1 = s.indexOf(QStringLiteral(" | "));             // 20261011 ZJH 人 | 改了什么 | 旧 -> 新
        const qsizetype n2 = n1 < 0 ? -1 : s.indexOf(QStringLiteral(" | "), n1 + 3);  // 20261031 ZJH 第二个分隔符（第一个找不到就不找）
        if (n1 < 0 || n2 < 0) continue;  // 20261031 ZJH 不是「人 | 改了什么 | 旧 -> 新」三段：跳过
        const QString strWhat = s.mid(n1 + 3, n2 - n1 - 3);               // 20261011 ZJH 改了什么
        QString strKey;                                                    // 20261011 ZJH 键
        // 20261031 ZJH 整批改了这个节点的参数
        if (strWhat == strWhole) {
            strKey = QCoreApplication::translate("AsmInspectorRows", "（整批）");  // 20261031 ZJH 键写「整批」
        } else if (strWhat.startsWith(strKeyed)) {  // 20261031 ZJH 单键改动
            strKey = strWhat.mid(strKeyed.size());  // 20261031 ZJH 键 = 点号后面那一截
        } else if (bComp && strWhat.startsWith(strEwma)) {                     // 20261031 ZJH 补偿节点页：EWMA 偏置的改动也收
            strKey = QCoreApplication::translate("AsmInspectorRows", "EWMA 偏置（%1）").arg(strWhat.mid(strEwma.size()));   // 20261012 ZJH 括号里是品种
        } else if (bComp && strWhat.startsWith(strOffset)) {  // 20261031 ZJH 补偿节点页：补偿量的改动也收
            strKey = QCoreApplication::translate("AsmInspectorRows", "补偿量（%1）").arg(strWhat.mid(strOffset.size()));   // 20261012 ZJH 品种/行.轴
        } else {        // 20261031 ZJH 都不是
            continue;   // 20261011 ZJH 别的工位 / 节点（「补偿组」不会被「补偿」吃进来：要求紧跟「.」或整个相等）
        }
        const QString strHead = s.left(n1);                                // 20261011 ZJH 「时刻 [级别] [audit] [线程] 人」
        const QString strUser = strHead.mid(strHead.lastIndexOf(QStringLiteral("] ")) + 2);  // 20261031 ZJH 人 = 最后一个「] 」之后的那一截
        const QString strTime = s.mid(5, 14);                              // 20261011 ZJH 「MM-dd HH:mm:ss」
        QString strChange = s.mid(n2 + 3);                                 // 20261011 ZJH 「旧 -> 新」
        strChange.replace(QStringLiteral(" -> "), QStringLiteral(" → "));                 // 20261031 ZJH 箭头换成好看的写法
        lst << QStringLiteral("%1 %2  %3：%4").arg(strTime, strUser, strKey, strChange);   // i18n: skip（拼接）
    }
    return lst;  // 20261031 ZJH 交回（最新在前）
}

// 20261031 ZJH 附加内容：判定节点列超限值，拍照节点逐位置一行，其余没有
QStringList asmExtraLines(const QString& strNode, const assembly::AsmCapsule& cap, const assembly::AssemblyDef& def) {
    QStringList lst;   // 20261011 ZJH 结果
    // 20261031 ZJH 判定节点
    if (strNode == assembly::trunk::kJudge) {
        const align::AxisMoveLimit& l = def.limits;   // 20261011 ZJH 超限（工位定义）
        // 20261031 ZJH 超限值：工位定义里的平台偏差上下限
        lst << QCoreApplication::translate("AsmInspectorRows", "超限（平台偏差 C，带符号）：X %1 ~ %2 mm，Y %3 ~ %4 mm，D %5 ~ %6°")
                   .arg(l.dMinX, 0, 'f', 4).arg(l.dMaxX, 0, 'f', 4).arg(l.dMinY, 0, 'f', 4).arg(l.dMaxY, 0, 'f', 4).arg(l.dMinD, 0, 'f', 4).arg(l.dMaxD, 0, 'f', 4);
        return lst;  // 20261031 ZJH 判定节点只有这一行
    }
    if (strNode == assembly::trunk::kCapTarget || strNode == assembly::trunk::kCapObject || strNode == assembly::trunk::kCapPart) {   // 20261013 ZJH Q9c-T6 拍料同样逐位置
        const QVariantList lstPos = cap.outputs.value(QStringLiteral("position"));   // 20261011 ZJH 逐位置
        const QVariantList lstX = cap.outputs.value(QStringLiteral("x"));            // 20261031 ZJH 各位置的像素 X
        const QVariantList lstY = cap.outputs.value(QStringLiteral("y"));            // 20261031 ZJH 各位置的像素 Y
        const QVariantList lstFound = cap.outputs.value(QStringLiteral("found"));    // 20261031 ZJH 各位置找没找到
        // 20261031 ZJH 逐位置一行
        for (int i = 0; i < lstPos.size(); ++i) {
            // 20261031 ZJH 没找到
            if (!lstFound.value(i).toBool()) {
                lst << QCoreApplication::translate("AsmInspectorRows", "%1  没找到").arg(lstPos.at(i).toString());  // 20261031 ZJH 只写位置名与没找到
            } else {  // 20261031 ZJH 找到了
                // 20261031 ZJH 位置名、像素坐标（两位小数）、找到
                lst << QCoreApplication::translate("AsmInspectorRows", "%1  (%2, %3)  找到")
                           .arg(lstPos.at(i).toString(), QString::number(lstX.value(i).toDouble(), 'f', 2), QString::number(lstY.value(i).toDouble(), 'f', 2));
            }
        }
        return lst;  // 20261031 ZJH 拍照节点到此为止
    }
    return lst;   // 20261011 ZJH 其余节点没有附加内容
}

// 20261031 ZJH 拾取求解页的示教槽表：分槽列全部槽，不分槽列槽 0 与另外示教过的
QVector<AsmPickSlotRow> asmPickSlotRows(const assembly::AsmPickVars& pick, bool bSlots) {
    QVector<AsmPickSlotRow> vec;   // 20261013 ZJH 结果
    QVector<int> vecSlotNo;        // 20261013 ZJH 要列的槽：分槽 4 槽；不分槽槽 0 + 另外示教过的
    // 20261031 ZJH 挑出要列的槽
    for (int k = 0; k < assembly::kAsmPickSlots; ++k) {
        if (bSlots || k == 0 || pick.vecSlots.value(k).bValid) vecSlotNo << k;  // 20261031 ZJH 分槽全列，不分槽只要槽 0 与示教过的
    }
    // 20261031 ZJH 每个要列的槽出一行
    for (int k : vecSlotNo) {
        AsmPickSlotRow r;  // 20261031 ZJH 这一行
        r.nSlot = k;       // 20261031 ZJH 槽号
        // 20261013 ZJH 槽名：分槽时带朝向（与拾取求解的槽说法同一份：asmPickSlotText）；不分槽时别的槽写明用不到
        if (bSlots) r.strSlot = assembly::asmPickSlotText(k, true);
        else if (k == 0) r.strSlot = QCoreApplication::translate("AsmInspectorRows", "槽 %1").arg(k);  // 20261031 ZJH 不分槽时的槽 0
        else r.strSlot = QCoreApplication::translate("AsmInspectorRows", "%1（不分槽时用不到）").arg(assembly::asmPickSlotText(k, true));  // 20261031 ZJH 不分槽时另外示教过的槽：写明用不到
        const assembly::AsmPickTeach t = pick.vecSlots.value(k);   // 20261013 ZJH 这一槽（文件里少了的槽按没示教）
        r.bTaught = t.bValid;  // 20261031 ZJH 示教过没有（界面按它判「清这一槽」）
        if (!t.bValid) {   // 20261013 ZJH 没示教：三格都是「—」
            r.strTime = r.strGrip = r.strFrame = QStringLiteral("—");   // i18n: skip（占位符）
            vec.push_back(r);  // 20261031 ZJH 没示教也列出来
            continue;
        }
        r.strTime = t.nTsMs > 0 ? QDateTime::fromMSecsSinceEpoch(t.nTsMs).toString(QStringLiteral("MM-dd HH:mm:ss")) : QStringLiteral("—");   // i18n: skip（时刻格式 / 占位符）
        r.strGrip = QStringLiteral("(%1, %2, %3°)")   // i18n: skip（数字与符号）
                        .arg(QString::number(t.axisGrip.dX, 'f', 4), QString::number(t.axisGrip.dY, 'f', 4), QString::number(t.axisGrip.dD, 'f', 4));
        r.strFrame = QStringLiteral("(%1, %2) %3°")   // i18n: skip（数字与符号）
                         .arg(QString::number(t.frame.vOrigin.dX, 'f', 4), QString::number(t.frame.vOrigin.dY, 'f', 4), QString::number(t.frame.dDeg, 'f', 3));
        if (t.frame.nMarks >= 2) r.strFrame += QCoreApplication::translate("AsmInspectorRows", " · 间距 %1 mm").arg(t.frame.dSpanMm, 0, 'f', 4);   // 20261013 ZJH 两个 Mark：间距（拾取时核它）
        vec.push_back(r);  // 20261031 ZJH 示教过的这一行
    }
    return vec;   // 20261013 ZJH 交回
}

// 20261031 ZJH 胶囊抬头：第几轮、时刻、OK / NG，NG 时接原因
QString asmCapsuleHead(const assembly::AsmCapsule& cap, ResultTone* pTone) {
    const QString strTime = QDateTime::fromMSecsSinceEpoch(cap.nTsMs).toString(QStringLiteral("HH:mm:ss"));   // i18n: skip（时刻格式）
    QString str = QCoreApplication::translate("AsmInspectorRows", "第 %1 轮 · %2 · %3").arg(cap.nRunSeq).arg(strTime, cap.bOk ? QStringLiteral("OK") : QStringLiteral("NG"));  // 20261031 ZJH 第几轮 · 时刻 · 结论
    if (!cap.bOk && !cap.strErr.isEmpty()) str += QStringLiteral(" · ") + cap.strErr;   // i18n: skip（拼接原因）
    if (pTone) *pTone = cap.bOk ? ResultTone::Ok : ResultTone::Ng;                      // 20261031 ZJH 交回语气：OK 或 NG
    return str;  // 20261031 ZJH 交回抬头
}

}  // namespace quartz::ui
