#include "RunSummary.h"
#include "CheckItem.h"   // 20260928 ZJH ⑤b P5a：instanceTagText
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260925 ZJH 总耗时的写法与卡片第二行、清单耗时列同一个格式（一位小数 ms）
QString msText(qint64 nUs) { return QStringLiteral("%1 ms").arg(nUs / 1000.0, 0, 'f', 1); }

// 20260928 ZJH ⑤b P4（R14）：单跑时括号里那句。只跑了第 k 个 →「（只跑了 #k）」；目标逐个跑了（在逐个检测区里）→「（区内上游按个重跑）」；
// 其余照旧「（上游沿用上轮）」。pTarget = 目标这一轮的简报（找不到按不在区里说）
QString singleRunNote(const LocalRunResult& result, const vision::NodeBrief* pTarget) {
    // 1 起（R1）；穴位模式写「k 号穴」（P5a）
    if (result.report.nOnlyInstance >= 0) return QCoreApplication::translate("quartz::ui::RunSummary", "（只跑了 %1）").arg(abi::instanceTagText(result.report.nOnlyInstance, pTarget && pTarget->bCavity));
    if (pTarget && pTarget->nInstances >= 0) return QCoreApplication::translate("quartz::ui::RunSummary", "（区内上游按个重跑）");  // 20261031 ZJH 目标在逐个检测区里：区内上游是按个重跑的
    return QCoreApplication::translate("quartz::ui::RunSummary", "（上游沿用上轮）");  // 20261031 ZJH 其余：上游用的是上一轮的结果
}
}

// 20261031 ZJH 节点设置窗口里本节点那个胶囊：状态词、耗时与本次是整条还是到此
NodePill nodeRunPill(const LocalRunResult& result, const QString& strNode, const QString& strStopAt, bool bNodeEnabled) {
    NodePill pill;  // 20261031 ZJH 缺省胶囊：文字为空（界面显示「--」）、次要色
    // 20261031 ZJH 整次没跑成
    if (!result.bOk) {
        // 20260925 ZJH 整次没跑成（没工作图、实例化失败含训练失败、引擎异常）：没有任何节点摘要可取，
        // 原因只在 result.strError 里（它已经点了节点名）
        pill.strText = QCoreApplication::translate("quartz::ui::RunSummary", "本节点 出错");
        pill.strTip  = result.strError;  // 20261031 ZJH 原因只在整次的错误里
        pill.tone    = ResultTone::Ng;   // 20261031 ZJH 红色
        return pill;                     // 20261031 ZJH 不再看节点简报
    }
    // 20261031 ZJH 本节点停用
    if (!bNodeEnabled) {
        // 20260925 ZJH 停用：引擎整个跳过它，简报里是 Skipped 且 bOk 为真——只看 bOk 会显示成绿色 OK。
        // 不写耗时：它一次都没跑，摆一个「0.0 ms」等于说"跑了，快得很"
        pill.strText = QCoreApplication::translate("quartz::ui::RunSummary", "本节点 已停用");
        // 20261031 ZJH 悬停说明怎么让它重新参与
        pill.strTip  = QCoreApplication::translate("quartz::ui::RunSummary", "已停用：试跑时整个跳过——到流程里把它勾上才会跑");
        return pill;   // tone 缺省 Dim
    }
    if (!result.view.pDisplay) return pill;   // 20260925 ZJH 没有显示包就没有结论可言：保持「--」
    const vision::NodeBrief* pMine = nullptr;  // 20261031 ZJH 本节点在这一轮简报里的那条记录
    // 20261031 ZJH 在节点简报里按名字找本节点
    for (const vision::NodeBrief& b : result.view.pDisplay->nodes) {
        if (b.strNode == strNode) { pMine = &b; break; }  // 20261031 ZJH 找到就记下并停止查找
    }
    // 20261031 ZJH 这一轮没有本节点的记录
    if (!pMine) {
        // 20260925 ZJH 这一轮没有本节点的记录（正常路径下不会：整条与「到此」都跑到它，单跑就是它）
        pill.strText = QCoreApplication::translate("quartz::ui::RunSummary", "本节点 未运行");
        return pill;  // 20261031 ZJH 只写未运行，次要色
    }
    // 20260925 ZJH 状态与耗时出自这同一条记录；用词交给 FlowListRows，与清单、卡片逐字一致
    FlowListRow row;
    row.bHasResult = true;  // 20261031 ZJH 有结论，交给清单那套文字规则
    row.bOk        = pMine->bOk;  // 20261031 ZJH 合格与否
    row.status     = pMine->status;  // 20261031 ZJH 执行状态
    row.nUs        = pMine->nUs;     // 20261031 ZJH 耗时（微秒）
    row.strError   = pMine->strError;  // 20261031 ZJH 失败原因
    row.bEnabled   = true;   // 停用那一支上面已经走掉了
    // 20260928 ZJH ⑤b P4：逐个的带个数与第一个不合格（「NG（#3） · 6 个 · 72.0 ms」，与清单、卡片逐字一致）；
    // 只跑了第 k 个时不带——括号里已经说「只跑了 #k」，再写「1 个」「NG（#k）」是重复
    const bool bOnlyOne = !result.strRanOnly.isEmpty() && result.report.nOnlyInstance >= 0;
    row.nInstances = bOnlyOne ? -1 : pMine->nInstances;  // 20261031 ZJH 只跑了第 k 个时不带个数
    row.nFirstNg   = bOnlyOne ? -1 : pMine->nFirstNg;    // 20261031 ZJH 只跑了第 k 个时不带第一个不合格
    row.bCavity    = pMine->bCavity;   // 20260928 ZJH ⑤b P5a：「NG（3 号穴）」
    pill.tone = flowRowResultTone(row);                  // 20261031 ZJH 颜色档与流程清单同一套规则
    QString strText = QCoreApplication::translate("quartz::ui::RunSummary", "本节点 ") + flowRowResultText(row);  // 20261031 ZJH 「本节点」加状态词
    // 20260925 ZJH Skipped（「未重跑」）不写耗时，理由同上
    if (pMine->status != abi::ToolStatus::Skipped) strText += QStringLiteral(" · ") + flowRowTimeText(row);
    // 20261031 ZJH 单跑：后面补一句上游的情况
    if (!result.strRanOnly.isEmpty()) {
        // 20260925 ZJH 单跑：上游沿用上一轮的结果表，总耗时≈本节点耗时，不能写成「到此」
        strText += singleRunNote(result, pMine);   // 20260928 ZJH ⑤b P4：逐个检测区里另有两种说法
    } else if (!strStopAt.isEmpty()) {             // 20261031 ZJH 运行到此：补到此的总耗时
        strText += QCoreApplication::translate("quartz::ui::RunSummary", " ｜ 到此 ") + msText(result.nTotalUs);  // 20261031 ZJH 「到此」加总耗时
    } else {  // 20261031 ZJH 整条：补整条的总耗时
        strText += QCoreApplication::translate("quartz::ui::RunSummary", " ｜ 整条 ") + msText(result.nTotalUs);  // 20261031 ZJH 「整条」加总耗时
    }
    pill.strText = strText;  // 20261031 ZJH 胶囊上显示的文字
    // 20260925 ZJH 悬停提示：全文（胶囊限宽会省略）+ 本节点自己的原因。原因只取本节点的，
    // 不用 firstAbnormalText——那是整条第一个异常节点，可能是上游，挂在「本节点」胶囊上会指错人
    pill.strTip = pMine->strError.isEmpty() ? strText : strText + QCoreApplication::translate("quartz::ui::RunSummary", "\n原因：") + pMine->strError;
    return pill;  // 20261031 ZJH 返回拼好的胶囊
}

namespace {
// 20260928 ZJH ⑤b P5a：lstFilled（源的 cavityFilled，穴位模式才有）里为假的那一穴是空穴；无效值与引擎同口径算空（InstanceRun::cavityModeOf），缺位按有料
bool emptyCavityAt(const QVariantList& lstFilled, int k) {
    return k < lstFilled.size() && !lstFilled.at(k).toBool();  // 20261031 ZJH 下标在表内且明确为假才算空穴，缺位按有料
}
}

// 20261031 ZJH 「看第几个」下拉的选项文字：序号或穴号，空穴与不合格各补一个标记
QStringList instanceChoiceLabels(int nCount, const QVariantList& lstOks, bool bCavity, const QVariantList& lstFilled) {
    QStringList lst;  // 20261031 ZJH 选项文字表
    // 20261031 ZJH 逐个生成，个数即源这一轮找到的
    for (int k = 0; k < nCount; ++k) {
        const bool bNg = k < lstOks.size() && lstOks.at(k).isValid() && !lstOks.at(k).toBool();   // 占位（这一轮没跑的个）不算不合格
        QString strLabel = QCoreApplication::translate("quartz::ui::RunSummary", "看 ") + abi::instanceTagText(k, bCavity);               // 1 起（R1）；穴位「看 3 号穴」（P5a）
        if (emptyCavityAt(lstFilled, k)) strLabel += QCoreApplication::translate("quartz::ui::RunSummary", " · 空");                      // 20260928 ZJH ⑤b P5a：空穴（区内不跑）
        else if (bNg) strLabel += QStringLiteral(" · NG");  // 20261031 ZJH 不是空穴而不合格：补 NG
        lst << strLabel;  // 20261031 ZJH 收进选项
    }
    return lst;           // 20261031 ZJH 返回选项表，个数 0 时为空
}

// 20261031 ZJH 「看第几个」缺省选哪一个，没有可选的返回负一
int instanceChoiceDefault(int nCount, const QVariantList& lstOks, int nPicked, const QVariantList& lstFilled) {
    if (nCount <= 0) return -1;                             // 没有可选的
    if (nPicked >= 0 && nPicked < nCount) return nPicked;   // 用户亲手选的：还在就照旧（R14「看 #3」是用户的意图）
    // 20261031 ZJH 先找第一个不合格的
    for (int k = 0; k < nCount && k < lstOks.size(); ++k) {
        if (lstOks.at(k).isValid() && !lstOks.at(k).toBool()) return k;   // 缺省看第一个不合格的（R14）
    }
    // 20261031 ZJH 都合格：找第一个有料的
    for (int k = 0; k < nCount; ++k) {
        if (!emptyCavityAt(lstFilled, k)) return k;   // 20260928 ZJH ⑤b P5a：都合格 → 第一个有料的（空穴区内不跑，看它什么都没有）
    }
    return 0;   // 全空：看 #1（区内没有可测，看哪个都一样）
}

// 20261031 ZJH 流程清单底部那一行：单跑、到此或整条三种写法
FlowFooter flowRunFooter(const LocalRunResult& result, const QString& strStopAt) {
    FlowFooter footer;  // 20261031 ZJH 缺省：空文字、次要色
    if (!result.bOk || !result.view.pDisplay) return footer;   // 没跑成：调用方不该调；调了也不写
    // 20260925 ZJH 「几个节点」数**真跑了的**：停用与单跑时沿用上轮的上游都是 Skipped，把它们算进去
    // 会让「本地试跑 · 9 个节点」里有 7 个其实没跑
    int nRan = 0;
    for (const vision::NodeBrief& b : result.view.pDisplay->nodes) {  // 20261031 ZJH 数这一轮真跑了的节点
        if (b.status != abi::ToolStatus::Skipped) ++nRan;             // 20261031 ZJH 跳过的不算
    }
    const QString strMs = msText(result.nTotalUs);                    // 20261031 ZJH 总耗时的文字
    // 20260927 ZJH ③ P3：常驻的这一行也带上通信小结——提示区那句 5 秒就清，画布上拦下的节点又是绿色 OK，
    // 只有这里常驻着「这一轮拦下 / 发出了几条」；没有通信调用时为空
    const QString strComm = trialOutputsSummary(result.outputs);
    const QString strCommTail = strComm.isEmpty() ? QString() : QStringLiteral(" · %1").arg(strComm);  // 20261031 ZJH 有通信小结时接在句尾
    // 20261031 ZJH 单跑某一个节点
    if (!result.strRanOnly.isEmpty()) {
        // 20260928 ZJH ⑤b P4：只跑了第 k 个写成「只跑了「卡尺」的 #3」（括号里再说一遍「只跑了」就重复了）；
        // 其余括号里那句与胶囊同一个函数（逐个检测区里写「区内上游按个重跑」）
        const vision::NodeBrief* pTarget = nullptr;
        // 20261031 ZJH 在简报里找被单跑的那个节点
        for (const vision::NodeBrief& b : result.view.pDisplay->nodes) {
            if (b.strNode == result.strRanOnly) { pTarget = &b; break; }  // 20261031 ZJH 找到就记下并停止查找
        }
        // 20261031 ZJH 只跑了它的第 k 个实例
        if (result.report.nOnlyInstance >= 0) {
            // 20260928 ZJH ⑤b P5a：穴位模式写「的 3 号穴」
            footer.strText = QCoreApplication::translate("quartz::ui::RunSummary", "本地只跑了「%1」的 %2 · %3")
                                 .arg(result.strRanOnly, abi::instanceTagText(result.report.nOnlyInstance, pTarget && pTarget->bCavity), strMs) + strCommTail;
            return footer;  // 20261031 ZJH 返回只跑第 k 个的那句
        }
        // 20261031 ZJH 单跑整个节点：括号里的话与胶囊同一个函数
        footer.strText = QCoreApplication::translate("quartz::ui::RunSummary", "本地只跑了「%1」· %2%3").arg(result.strRanOnly, strMs, singleRunNote(result, pTarget)) + strCommTail;
        return footer;   // 事实句，次要色
    }
    // 20261031 ZJH 运行到此：报节点数与耗时
    if (!strStopAt.isEmpty()) {
        // 20261031 ZJH 「本地试跑到某节点 · 几个节点 · 耗时」
        footer.strText = QCoreApplication::translate("quartz::ui::RunSummary", "本地试跑到「%1」· %2 个节点 · %3").arg(strStopAt, QString::number(nRan), strMs) + strCommTail;
        return footer;   // 截断：判定节点可能没跑到，不写 OK/NG
    }
    const bool bPassed = result.view.pDisplay->bOk;   // 整条跑完才认工位判定口径
    // 20261031 ZJH 整条跑完：写工位判定 OK 或 NG，加节点数与耗时
    footer.strText = QCoreApplication::translate("quartz::ui::RunSummary", "本地试跑 %1 · %2 个节点 · %3")
                         .arg(bPassed ? QStringLiteral("OK") : QStringLiteral("NG"), QString::number(nRan), strMs) + strCommTail;
    footer.tone = bPassed ? ResultTone::Ok : ResultTone::Ng;  // 20261031 ZJH 整条才按判定上色
    return footer;  // 20261031 ZJH 返回底部那一行
}

}
