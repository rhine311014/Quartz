// 20261011 ZJH Q3-T2 模板状态（见头文件）
#include "TemplateStatus.h"

#include "RecipeDoc.h"          // vision::assetPrefixOf（版本库按资产前缀分目录）
#include "Solution.h"
#include "TemplateAccess.h"     // readEntryModel / isModelTrained
#include "TemplateEntries.h"    // templateEntries（清单列法同模板制作页）
#include "TemplateVersions.h"   // TemplateVersionStore / onlineVersion
#include "ToolRegistry.h"

#include <QCoreApplication>   // 界面文字翻译（lupdate 只认直接写在 translate 里的字面量）
#include <QDateTime>
#include <QJsonObject>
#include <QStringList>

namespace quartz::ui {

namespace {

// 20261011 ZJH 最近一次回测一句：「回测通过 · 10-11 16:40 · 摘要」「回测未过 · 时刻 · 原因」「回测已停止 · 时刻」。
// 停止不算没过（同模板制作页 Q2c 评审 F23）；没过时优先说原因（判据写的），没有原因再用摘要
QString backtestText(const QJsonObject& last, bool* pFailed) {
    *pFailed = false;                       // 20261011 ZJH 缺省：没有没过的回测
    if (last.isEmpty()) return QString();   // 20261011 ZJH 没回测过：空串
    QStringList lstParts;                   // 20261011 ZJH 用「 · 」连起来的几段
    if (last.value(QStringLiteral("stopped")).toBool()) {   // 20261011 ZJH 人点了停止：不算没过
        lstParts << QCoreApplication::translate("quartz::ui::TemplateStatus", "回测已停止");
    } else if (last.value(QStringLiteral("pass")).toBool()) {   // 20261011 ZJH 通过（线上就是这一版）
        lstParts << QCoreApplication::translate("quartz::ui::TemplateStatus", "回测通过");
    } else {   // 20261011 ZJH 没过：线上仍是旧版本
        *pFailed = true;
        lstParts << QCoreApplication::translate("quartz::ui::TemplateStatus", "回测未过");
    }
    const double dT = last.value(QStringLiteral("t")).toDouble();   // 20261011 ZJH 回测结束时刻（毫秒；控制器写的）
    if (dT > 0) lstParts << QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(dT)).toString(QStringLiteral("MM-dd HH:mm"));
    const QString strReason = last.value(QStringLiteral("reason")).toString();    // 20261011 ZJH 没生效的原因（只在没过时写）
    const QString strSummary = last.value(QStringLiteral("summary")).toString();  // 20261011 ZJH 判据摘要
    const QString strDetail = (*pFailed && !strReason.isEmpty()) ? strReason : strSummary;
    if (!strDetail.isEmpty()) lstParts << strDetail;
    return lstParts.join(QStringLiteral(" · "));   // 20261011 ZJH 一句话
}

}   // namespace

QVector<TemplateStatusRow> templateStatusRows(const vision::Solution& sol, const vision::ToolRegistry& registry, const QString& strRecipesDir, int nProduct) {
    QVector<TemplateStatusRow> vecRows;   // 20261011 ZJH 交回的行（顺序同清单）
    const TemplateEntryList lst = templateEntries(sol, registry, nProduct);   // 20261011 ZJH 清单与模板制作页同一种列法
    const vision::TemplateVersionStore store(strRecipesDir, vision::assetPrefixOf(sol));
    for (const TemplateEntry& e : lst.vecEntries) {   // 20261011 ZJH 逐条：版本、最近回测、要不要人看
        TemplateStatusRow r;
        r.strStation = e.strStation;
        r.strNode = e.strNode;
        r.strGroupKey = e.strGroupKey;
        r.strGroup = e.strGroup;
        r.strLabel = e.strLabel;
        if (e.eKind == TrainKind::Counter) {   // 20261011 ZJH 训练集：没有版本
            r.strVersion = QCoreApplication::translate("quartz::ui::TemplateStatus", "训练集");
        } else if (e.eKind == TrainKind::Package) {   // 20261011 ZJH 交付包：外部训练，没有版本
            r.strVersion = QCoreApplication::translate("quartz::ui::TemplateStatus", "交付包");
        } else if (e.bMissing) {   // 20261011 ZJH 按品种的节点在这个品种下没有模板：这个品种一上线就找不到
            r.strVersion = QCoreApplication::translate("quartz::ui::TemplateStatus", "没有模板");
            r.bProblem = true;
        } else {   // 20261011 ZJH 模板类 / BV 槽：读版本库，与当前建模键比出线上版本
            const QVariantMap model = readEntryModel(sol, registry, e);   // 20261011 ZJH 方案此刻的建模键
            QVector<vision::TemplateVersion> vecVersions;
            QJsonObject last;
            QString strErr;
            const bool bLoaded = store.load(e.strStation, e.fileKey(), &vecVersions, &last, &strErr);   // 20261011 ZJH 坏文件交回假（不当空表）
            if (bLoaded) r.strBacktest = backtestText(last, &r.bBacktestFailed);   // 20261011 ZJH 没训练的也说：最近那次重训为什么没生效
            if (!isModelTrained(model, strRecipesDir)) {   // 20261011 ZJH 没训练：产线找不到东西，最要紧
                r.strVersion = QCoreApplication::translate("quartz::ui::TemplateStatus", "未训练");
                r.bProblem = true;
            } else if (!bLoaded) {   // 20261011 ZJH 版本库读不出：写明，不当「未登记」（那会让人以为没事）
                r.strVersion = QCoreApplication::translate("quartz::ui::TemplateStatus", "版本库读不出：%1").arg(strErr);
                r.bProblem = true;
            } else {   // 20261011 ZJH 线上版本：与当前建模键相同的最新一版；没有 = 训练过但没登记（启用版本前的那份）
                r.nOnline = vision::onlineVersion(vecVersions, model);
                r.strVersion = r.nOnline > 0 ? QStringLiteral("v%1").arg(r.nOnline) : QCoreApplication::translate("quartz::ui::TemplateStatus", "未登记");
            }
        }
        vecRows.push_back(r);
    }
    return vecRows;   // 20261011 ZJH 全方案的模板状态行
}

QString TemplateFailTracker::keyOf(const QString& strStation, const QString& strNode) {
    return strStation + QLatin1Char('/') + strNode;   // 20261011 ZJH 同模板条目逻辑键的前半（工位/节点）
}

void TemplateFailTracker::setWatched(const QSet<QString>& setKeys) {
    m_setWatched = setKeys;   // 20261011 ZJH 新的关注集
    for (auto it = m_mapStreak.begin(); it != m_mapStreak.end();) {   // 20261011 ZJH 不再关注的计数丢掉（节点删了 / 换了方案）
        if (m_setWatched.contains(it.key())) {
            ++it;
        } else {
            it = m_mapStreak.erase(it);
        }
    }
}

bool TemplateFailTracker::onNodes(const QString& strStation, const QVector<vision::NodeBrief>& vecNodes) {
    bool bChanged = false;   // 20261011 ZJH Q3-T5 关注节点的计数有没有变
    for (const vision::NodeBrief& b : vecNodes) {   // 20261011 ZJH 一件记录里的每个节点
        const QString strKey = keyOf(strStation, b.strNode);
        if (!m_setWatched.contains(strKey)) continue;   // 20261011 ZJH 不是模板节点：判定 / 测量的 NG 不数
        if (b.status == abi::ToolStatus::Skipped || b.status == abi::ToolStatus::Aborted) continue;   // 20261011 ZJH 跳过 / 被停止：不算失败也不算成功
        if (b.bOk) {
            bChanged = m_mapStreak.remove(strKey) || bChanged;   // 20261011 ZJH 找到了：清零（Qt 6 的 remove 交回删没删；原来就是 0 不算变）
        } else {
            m_mapStreak[strKey] += 1;     // 20261011 ZJH 没找到（或出错）：连续件数 +1
            bChanged = true;
        }
    }
    return bChanged;   // 20261011 ZJH 交回
}

int TemplateFailTracker::streak(const QString& strStation, const QString& strNode) const {
    return m_mapStreak.value(keyOf(strStation, strNode), 0);   // 20261011 ZJH 没记过 = 0
}

void TemplateFailTracker::clear() {
    m_mapStreak.clear();   // 20261011 ZJH 换型：全清（关注集由调用方随新方案重设）
}

}  // namespace quartz::ui
