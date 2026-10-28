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
    return QJsonValue::fromVariant(a) == QJsonValue::fromVariant(b);
}

QString valueText(const QVariant& v) {
    if (!v.isValid() || v.isNull()) return QCoreApplication::translate("quartz::ui::RecipePush", "（未写，按缺省）");
    if (v.typeId() == QMetaType::Double || v.typeId() == QMetaType::Float) return QString::number(v.toDouble(), 'g', 6);
    return v.toString();
}
}   // namespace

PushPlan planPush(vision::RecipeDoc& doc, const QString& strRecipeName, const QString& strPath,
                  const QVector<PushItem>& vecItems, const vision::ToolRegistry& registry) {
    PushPlan plan;
    plan.strRecipeName = strRecipeName;
    plan.strPath = strPath;
    QSet<QString> setUnsetNoted;   // 「配方没设定过这个节点」一个节点只说一次
    for (const PushItem& item : vecItems) {
        const QString strKey = vision::RecipeDoc::paramKey(item.strStation, item.strNode);
        // 20261024 ZJH P2-a5（评审次要 2）：连线归方案、所有配方共用——写进配方文件也不用（合成取方案的，还会报「与方案不同」），点名跳过
        if (vision::connectionKeysFor(item.strType).contains(item.strKey)) {
            plan.lstSkipped << QCoreApplication::translate("quartz::ui::RecipePush", "%1/%2.%3：这是连线，属于方案、所有配方共用（存盘即对全部配方生效），不用推").arg(item.strStation, item.strNode, item.strLabel);
            continue;
        }
        auto it = doc.mapParams.find(strKey);
        if (it == doc.mapParams.end()) {
            // 20260926 ZJH 这份配方没设定过这个节点：合成时按规格缺省补并标 recipeUnset。给它凭空造一份只有一个键的参数，
            // 那个「尚未设定」的提示就没了，用户以为这份配方设过——不写，点名跳过
            if (!setUnsetNoted.contains(strKey)) {
                setUnsetNoted.insert(strKey);
                plan.lstSkipped << QCoreApplication::translate("quartz::ui::RecipePush", "%1/%2：这份配方没设定过这个节点（按缺省跑），整节点跳过").arg(item.strStation, item.strNode);
            }
            continue;
        }
        const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(item.strType);
        if (vecSpecs.isEmpty()) {
            plan.lstSkipped << QCoreApplication::translate("quartz::ui::RecipePush", "%1/%2.%3：算子「%4」未注册，无法按规格校验").arg(item.strStation, item.strNode, item.strLabel, item.strType);
            continue;
        }
        // 原值：配方里写了用写的；没写按规格缺省算（老的稀疏配方）——比出来才是「真的会变吗」
        abi::ParamSet psOldFull = it.value();
        {
            abi::ParamSet tmp = psOldFull;
            if (abi::ParamSet::validate(vecSpecs, tmp, nullptr)) psOldFull = tmp;
        }
        const QVariant varOld = psOldFull.value(item.strKey);
        // 新值：写进一份拷贝，整份按规格校验（钳位、枚举拒绝），与 Solution::setParam 同口径
        abi::ParamSet psNewFull = it.value();
        psNewFull.set(item.strKey, item.varValue);
        QString strErr;
        QStringList lstFixes;
        if (!abi::ParamSet::validate(vecSpecs, psNewFull, &strErr, &lstFixes)) {
            plan.lstSkipped << QCoreApplication::translate("quartz::ui::RecipePush", "%1/%2.%3：%4").arg(item.strStation, item.strNode, item.strLabel, strErr);
            continue;
        }
        const QVariant varNew = psNewFull.value(item.strKey);
        if (sameValue(varOld, varNew)) continue;   // 钳位后与原值一样：不算改动
        PushChange ch;
        ch.strStation = item.strStation;
        ch.strNode = item.strNode;
        ch.strKey = item.strKey;
        ch.strLabel = item.strLabel;
        ch.varOld = it.value().value(item.strKey);   // 记文件里原来写的（可能无效 = 没写）
        ch.varNew = varNew;
        if (!sameValue(varNew, item.varValue)) ch.strNote = QCoreApplication::translate("quartz::ui::RecipePush", "超出这个参数的范围，按规格写成 %1").arg(valueText(varNew));
        plan.vecChanges.push_back(ch);
        // 只写这一个键：文件保持原来的稀疏 / 全量，不因为推了一个阈值就把整份参数补齐
        it.value().set(item.strKey, varNew);
    }
    return plan;
}

QString pushPlanText(const QVector<PushPlan>& vecPlans) {
    QStringList lst;
    for (const PushPlan& plan : vecPlans) {
        lst << QCoreApplication::translate("quartz::ui::RecipePush", "「%1」：写 %2 项%3").arg(plan.strRecipeName).arg(plan.vecChanges.size())
                   .arg(plan.lstSkipped.isEmpty() ? QString() : QCoreApplication::translate("quartz::ui::RecipePush", "，跳过 %1 项").arg(plan.lstSkipped.size()));
        for (const PushChange& ch : plan.vecChanges) {
            QString strLine = QCoreApplication::translate("quartz::ui::RecipePush", "    %1/%2.%3：%4 → %5").arg(ch.strStation, ch.strNode, ch.strLabel, valueText(ch.varOld), valueText(ch.varNew));
            if (!ch.strNote.isEmpty()) strLine += QCoreApplication::translate("quartz::ui::RecipePush", "（%1）").arg(ch.strNote);
            lst << strLine;
        }
        for (const QString& s : plan.lstSkipped) lst << QCoreApplication::translate("quartz::ui::RecipePush", "    跳过：%1").arg(s);
        if (plan.vecChanges.isEmpty() && plan.lstSkipped.isEmpty()) lst << QCoreApplication::translate("quartz::ui::RecipePush", "    （值都一样，不用写）");
    }
    return lst.join(QLatin1Char('\n'));
}

QString pushTargetLabel(const QString& strName, const QString& strPath) {
    const QString strFile = QFileInfo(strPath).fileName();   // 只要文件名：目录都是同一个配方目录，写全路径太长
    if (strFile.isEmpty()) return strName;                    // 没有路径（不该发生）：退回只写名
    return strName.isEmpty() ? strFile : QCoreApplication::translate("quartz::ui::RecipePush", "%1（%2）").arg(strName, strFile);
}

QString backupPathFor(const QString& strPath, const QDateTime& now) {
    return strPath + QStringLiteral(".bak-") + now.toString(QStringLiteral("yyyyMMdd-HHmmss"));
}

bool writePush(const PushPlan& plan, const vision::RecipeDoc& doc, QString* pErr) {
    if (pErr) pErr->clear();
    if (plan.vecChanges.isEmpty()) return true;   // 没有改动：不备份、不存、不记
    // 20260926 ZJH 先备份原文件：推错了还能回去。备份名带到秒；同一秒再来一次就覆盖那份备份（同一秒内两次推，
    // 第一份备份与第二份内容之间只差刚写的那几个键，留最早那份更有用——所以先看在不在，在就不覆盖）
    const QString strBackup = backupPathFor(plan.strPath, QDateTime::currentDateTime());
    if (!QFile::exists(strBackup) && !QFile::copy(plan.strPath, strBackup)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::RecipePush", "备份 %1 失败，未写入").arg(plan.strPath);
        return false;
    }
    if (!doc.save(plan.strPath, pErr)) return false;   // QSaveFile 原子写：要么旧的完整、要么新的完整
    for (const PushChange& ch : plan.vecChanges) {
        foundation::Audit::record(QStringLiteral("配方「%1」参数 %2/%3.%4").arg(plan.strRecipeName, ch.strStation, ch.strNode, ch.strKey),
                                  ch.varOld.isValid() ? ch.varOld.toString() : QString(), ch.varNew.toString());
    }
    return true;
}

}
