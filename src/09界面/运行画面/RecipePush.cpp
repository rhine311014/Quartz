#include "RecipePush.h"

#include "Audit.h"   // 20260926 ZJH 逐键审计：谁在什么时候把哪份配方的什么从 A 改成了 B
#include "NodeRefs.h"   // 20261024 ZJH P2-a5：连线键（连线归方案，不推）

#include <QFile>
#include <QFileInfo>   // 20260926 ZJH R14：pushTargetLabel 取文件名
#include <QJsonValue>
#include <QSet>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260926 ZJH 两个参数值算不算同一个：经 JSON 归一（5 与 5.0 相同、字典按键排序），与配方对比同一口径
bool sameValue(const QVariant& a, const QVariant& b) {
    return QJsonValue::fromVariant(a) == QJsonValue::fromVariant(b);  // 20261031 ZJH 两边都转成 JSON 值再比，消掉整数与小数、字典键序的差别
}

// 20261031 ZJH 参数值给人看的文字：无值写「未写」，小数保留 6 位有效数字
QString valueText(const QVariant& v) {
    if (!v.isValid() || v.isNull()) return QCoreApplication::translate("quartz::ui::RecipePush", "（未写，按缺省）");  // 20261031 ZJH 无效或空值：配方里没写这个键
    if (v.typeId() == QMetaType::Double || v.typeId() == QMetaType::Float) return QString::number(v.toDouble(), 'g', 6);  // 20261031 ZJH 浮点数按 6 位有效数字显示，免得一长串尾数
    return v.toString();  // 20261031 ZJH 其余类型直接转文字
}
}   // namespace

// 20261031 ZJH 规划一份目标配方：逐项套到 doc 上，记下会改什么、跳过什么
PushPlan planPush(vision::RecipeDoc& doc, const QString& strRecipeName, const QString& strPath,
                  const QVector<PushItem>& vecItems, const vision::ToolRegistry& registry) {
    PushPlan plan;                 // 20261031 ZJH 这份配方的写入计划
    plan.strRecipeName = strRecipeName;  // 20261031 ZJH 记下目标配方名，预览与审计用
    plan.strPath = strPath;        // 20261031 ZJH 记下目标文件路径，写盘用
    QSet<QString> setUnsetNoted;   // 「配方没设定过这个节点」一个节点只说一次
    // 20261031 ZJH 逐个勾选的参数项
    for (const PushItem& item : vecItems) {
        const QString strKey = vision::RecipeDoc::paramKey(item.strStation, item.strNode);  // 20261031 ZJH 配方参数表的键：工位加节点
        // 20261024 ZJH P2-a5（评审次要 2）：连线归方案、所有配方共用——写进配方文件也不用（合成取方案的，还会报「与方案不同」），点名跳过
        // 20261031 ZJH 连线键不推：连线属于方案，不存进配方
        if (vision::connectionKeysFor(item.strType).contains(item.strKey)) {
            // 20261031 ZJH 点名跳过，说明连线归方案
            plan.lstSkipped << QCoreApplication::translate("quartz::ui::RecipePush", "%1/%2.%3：这是连线，属于方案、所有配方共用（存盘即对全部配方生效），不用推").arg(item.strStation, item.strNode, item.strLabel);
            continue;
        }
        auto it = doc.mapParams.find(strKey);  // 20261031 ZJH 在目标配方里找这个节点的参数
        // 20261031 ZJH 目标配方没设过这个节点
        if (it == doc.mapParams.end()) {
            // 20260926 ZJH 这份配方没设定过这个节点：合成时按规格缺省补并标 recipeUnset。给它凭空造一份只有一个键的参数，
            // 那个「尚未设定」的提示就没了，用户以为这份配方设过——不写，点名跳过
            if (!setUnsetNoted.contains(strKey)) {  // 20261031 ZJH 同一节点只记一次跳过原因
                setUnsetNoted.insert(strKey);       // 20261031 ZJH 记下已说过
                // 20261031 ZJH 点名整节点跳过
                plan.lstSkipped << QCoreApplication::translate("quartz::ui::RecipePush", "%1/%2：这份配方没设定过这个节点（按缺省跑），整节点跳过").arg(item.strStation, item.strNode);
            }
            continue;
        }
        const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(item.strType);  // 20261031 ZJH 取该算子的参数规格，校验与钳位都靠它
        // 20261031 ZJH 算子没注册：拿不到规格，没法校验
        if (vecSpecs.isEmpty()) {
            // 20261031 ZJH 点名跳过，说明算子未注册
            plan.lstSkipped << QCoreApplication::translate("quartz::ui::RecipePush", "%1/%2.%3：算子「%4」未注册，无法按规格校验").arg(item.strStation, item.strNode, item.strLabel, item.strType);
            continue;
        }
        // 原值：配方里写了用写的；没写按规格缺省算（老的稀疏配方）——比出来才是「真的会变吗」
        abi::ParamSet psOldFull = it.value();  // 20261031 ZJH 先拿文件里原样的参数
        {
            abi::ParamSet tmp = psOldFull;     // 20261031 ZJH 补齐用的临时副本，校验失败不污染原值
            if (abi::ParamSet::validate(vecSpecs, tmp, nullptr)) psOldFull = tmp;  // 20261031 ZJH 按规格补齐缺键，成功才采用补齐后的
        }
        const QVariant varOld = psOldFull.value(item.strKey);                      // 20261031 ZJH 原值：补齐后这个键的值
        // 新值：写进一份拷贝，整份按规格校验（钳位、枚举拒绝），与 Solution::setParam 同口径
        abi::ParamSet psNewFull = it.value();  // 20261031 ZJH 新值副本，从文件里原样的参数出发
        psNewFull.set(item.strKey, item.varValue);  // 20261031 ZJH 把要推的值写进副本
        QString strErr;                        // 20261031 ZJH 校验失败的原因
        QStringList lstFixes;                  // 20261031 ZJH 校验时做的修正（钳位等）
        // 20261031 ZJH 整份按规格校验，不合法就跳过这一项
        if (!abi::ParamSet::validate(vecSpecs, psNewFull, &strErr, &lstFixes)) {
            // 20261031 ZJH 点名跳过并带上拒绝原因
            plan.lstSkipped << QCoreApplication::translate("quartz::ui::RecipePush", "%1/%2.%3：%4").arg(item.strStation, item.strNode, item.strLabel, strErr);
            continue;
        }
        const QVariant varNew = psNewFull.value(item.strKey);  // 20261031 ZJH 新值：校验钳位后这个键的值
        if (sameValue(varOld, varNew)) continue;   // 钳位后与原值一样：不算改动
        PushChange ch;  // 20261031 ZJH 一处真会写的改动
        ch.strStation = item.strStation;           // 20261031 ZJH 改动所在工位
        ch.strNode = item.strNode;                 // 20261031 ZJH 改动所在节点
        ch.strKey = item.strKey;                   // 20261031 ZJH 改动的参数键
        ch.strLabel = item.strLabel;                 // 20261031 ZJH 参数中文名，预览与审计显示用
        ch.varOld = it.value().value(item.strKey);   // 记文件里原来写的（可能无效 = 没写）
        ch.varNew = varNew;                        // 20261031 ZJH 记钳位后的新值
        // 20261031 ZJH 新值与要推的值不同 = 被钳过，写一句说明
        if (!sameValue(varNew, item.varValue)) ch.strNote = QCoreApplication::translate("quartz::ui::RecipePush", "超出这个参数的范围，按规格写成 %1").arg(valueText(varNew));
        plan.vecChanges.push_back(ch);             // 20261031 ZJH 记进计划
        // 只写这一个键：文件保持原来的稀疏 / 全量，不因为推了一个阈值就把整份参数补齐
        it.value().set(item.strKey, varNew);
    }
    return plan;  // 20261031 ZJH 交回这份配方的写入计划
}

// 20261031 ZJH 把所有计划拼成给人看的预览文字
QString pushPlanText(const QVector<PushPlan>& vecPlans) {
    QStringList lst;  // 20261031 ZJH 一行一条
    // 20261031 ZJH 逐份配方
    for (const PushPlan& plan : vecPlans) {
        // 20261031 ZJH 每份一行总述：写几项，有跳过时补「跳过几项」
        lst << QCoreApplication::translate("quartz::ui::RecipePush", "「%1」：写 %2 项%3").arg(plan.strRecipeName).arg(plan.vecChanges.size())
                   .arg(plan.lstSkipped.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::RecipePush", "，跳过 %1 项").arg(plan.lstSkipped.size()));
        // 20261031 ZJH 逐处改动列一行 old → new
        for (const PushChange& ch : plan.vecChanges) {
            // 20261031 ZJH 一行：位置、中文名、原值、新值
            QString strLine = QCoreApplication::translate("quartz::ui::RecipePush", "    %1/%2.%3：%4 → %5").arg(ch.strStation, ch.strNode, ch.strLabel, valueText(ch.varOld), valueText(ch.varNew));
            if (!ch.strNote.isEmpty()) strLine += QCoreApplication::translate("quartz::ui::RecipePush", "（%1）").arg(ch.strNote);  // 20261031 ZJH 被钳过时补上说明
            lst << strLine;  // 20261031 ZJH 收进预览
        }
        // 20261031 ZJH 逐条列出跳过的与原因
        for (const QString& s : plan.lstSkipped) lst << QCoreApplication::translate("quartz::ui::RecipePush", "    跳过：%1").arg(s);
        // 20261031 ZJH 既没改动也没跳过：说一句值都一样
        if (plan.vecChanges.isEmpty() && plan.lstSkipped.isEmpty()) lst << QCoreApplication::translate("quartz::ui::RecipePush", "    （值都一样，不用写）");
    }
    return lst.join(QLatin1Char('\n'));  // 20261031 ZJH 按行拼成一段
}

// 20261031 ZJH 目标配方的称呼：名加文件名，分得清同名的两份
QString pushTargetLabel(const QString& strName, const QString& strPath) {
    const QString strFile = QFileInfo(strPath).fileName();   // 只要文件名：目录都是同一个配方目录，写全路径太长
    if (strFile.isEmpty()) return strName;                    // 没有路径（不该发生）：退回只写名
    // 20261031 ZJH 没名字只写文件名，有名字写「名（文件名）」
    return strName.isEmpty() ? strFile : QCoreApplication::translate("quartz::ui::RecipePush", "%1（%2）").arg(strName, strFile);
}

// 20261031 ZJH 备份文件名：原路径后接 .bak- 与到秒的时间
QString backupPathFor(const QString& strPath, const QDateTime& now) {
    return strPath + QStringLiteral(".bak-") + now.toString(QStringLiteral("yyyyMMdd-HHmmss"));  // 20261031 ZJH 时间格式与用户目录里已有的备份同一风格
}

// 20261031 ZJH 把一份计划落盘：先备份原文件，再原子存，成功后逐键记审计
bool writePush(const PushPlan& plan, const vision::RecipeDoc& doc, QString* pErr) {
    if (pErr) pErr->clear();                      // 20261031 ZJH 先清空错误输出
    if (plan.vecChanges.isEmpty()) return true;   // 没有改动：不备份、不存、不记
    // 20260926 ZJH 先备份原文件：推错了还能回去。备份名带到秒；同一秒再来一次就覆盖那份备份（同一秒内两次推，
    // 第一份备份与第二份内容之间只差刚写的那几个键，留最早那份更有用——所以先看在不在，在就不覆盖）
    const QString strBackup = backupPathFor(plan.strPath, QDateTime::currentDateTime());
    // 20261031 ZJH 备份不存在才拷，拷失败就不写
    if (!QFile::exists(strBackup) && !QFile::copy(plan.strPath, strBackup)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::RecipePush", "备份 %1 失败，未写入").arg(plan.strPath);  // 20261031 ZJH 说明哪个文件备份失败
        return false;  // 20261031 ZJH 备份失败：不写入，返回假
    }
    if (!doc.save(plan.strPath, pErr)) return false;   // QSaveFile 原子写：要么旧的完整、要么新的完整
    // 20261031 ZJH 逐处改动记一条审计
    for (const PushChange& ch : plan.vecChanges) {
        // 20261031 ZJH 审计内容：哪份配方的哪个键，原值到新值
        foundation::Audit::record(QStringLiteral("配方「%1」参数 %2/%3.%4").arg(plan.strRecipeName, ch.strStation, ch.strNode, ch.strKey),
                                  ch.varOld.isValid() ? ch.varOld.toString() : QString(), ch.varNew.toString());
    }
    return true;  // 20261031 ZJH 写盘与审计都做完
}

}
