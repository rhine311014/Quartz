#include "LinkStatusText.h"
#include "LineTypes.h"        // 20261018 ZJH Q13f-T5：状态位（linebits）与状态词（lineBitsWord）
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 链路档位到「字、色、说明、闪不闪」的唯一映射
LinkStatusStyle linkStatusStyle(link::SessionState state, const ThemeTokens& tokens) {
    LinkStatusStyle style;  // 20261031 ZJH 待填的样式，按档位分支逐项填
    switch (state) {        // 20261031 ZJH 按四档链路状态分支
    case link::SessionState::Online:  // 20261031 ZJH 握手通过、正常收发的一档
        style.strText = QCoreApplication::translate("quartz::ui::LinkStatusText", "已上线");  // 20261031 ZJH chip 上显示的词
        style.color = tokens.colorOkText;  // 20261031 ZJH 绿字表示正常
        style.strTip = QCoreApplication::translate("quartz::ui::LinkStatusText", "握手通过，正常收发");  // 20261031 ZJH 悬停说明
        return style;                      // 20261031 ZJH 在线这一档填完
    case link::SessionState::Handshaking:  // 20261031 ZJH 连上了但还在握手的一档
        // 20260914 ZJH 握手中：连上了但还不许发业务消息（LinkSession.h 的明文）。用黄不用绿——
        // 它还不能干活；也不用红——它没出错。这一档常常只存在几百毫秒，但它是排查"为什么上不了线"
        // 最有用的一档（能停在这里说明网通了、是握手本身不过），所以推送而不是轮询才看得见它
        style.strText = QCoreApplication::translate("quartz::ui::LinkStatusText", "握手中");
        style.color = tokens.colorWarnText;  // 20261031 ZJH 黄字：还不能干活但没出错
        style.strTip = QCoreApplication::translate("quartz::ui::LinkStatusText", "已连上，正在握手；此阶段还不收发业务消息");  // 20261031 ZJH 悬停说明握手期不收发业务消息
        return style;                        // 20261031 ZJH 握手中这一档填完
    case link::SessionState::Connecting:     // 20261031 ZJH 正在按退避重连的一档
        // 20260914 ZJH **这一档的文案最要紧，不许写成「失败」或「断开」**（架构线文档 §2③ 特意提醒）。
        // 它是"正在按退避重试"——100 ms 起一路翻倍到 5 s 封顶，所以可能持续很久而链路其实一直在
        // 正常工作。写成「失败」会让现场去重启机器、拔网线，而正确的处置是**等**。
        // 用黄 + 闪：黄说明"不是错"，闪说明"它在动"，两者合起来才是"正在重试"这个意思
        style.strText = QCoreApplication::translate("quartz::ui::LinkStatusText", "重试中");
        style.color = tokens.colorWarnText;  // 20261031 ZJH 黄字：不是错
        style.bBlink = true;                 // 20261031 ZJH 闪烁表示它在动
        style.strTip = QCoreApplication::translate("quartz::ui::LinkStatusText", "暂时连不上，正在自动重连（间隔逐次翻倍，最长 5 秒）。\n这不是故障，通常不需要人工处理");  // 20261031 ZJH 悬停说明这不是故障、正确处置是等
        return style;                        // 20261031 ZJH 重试中这一档填完
    case link::SessionState::Offline:        // 20261031 ZJH 没连也没在重连的一档
        // 20260914 ZJH 离线：没连、也没在重连（还没 start 或已 stop）。这一档才是红的——
        // 它意味着**没有任何人在努力恢复**，要人来管
        style.strText = QCoreApplication::translate("quartz::ui::LinkStatusText", "离线");
        style.color = tokens.colorNgText;  // 20261031 ZJH 红字：要人来管
        style.strTip = QCoreApplication::translate("quartz::ui::LinkStatusText", "未连接，且没有在重连（尚未启动或已停止）");  // 20261031 ZJH 悬停说明没有在重连
        return style;                      // 20261031 ZJH 离线这一档填完
    }
    // 20260914 ZJH 四个 case 已覆盖全部枚举值，这一支堵 /W4 C4715（不用 default——新增档位时
    // 编译器照样警告，这正是文案层最怕漏的那种改动）
    style.strText = QCoreApplication::translate("quartz::ui::LinkStatusText", "未知");
    style.color = tokens.colorTextDim;  // 20261031 ZJH 未知档用暗文字色
    return style;                       // 20261031 ZJH 交回兜底的样式
}

// 20261031 ZJH 链路 chip 的字：链路名加档位词
QString linkChipText(const QString& strLink, link::SessionState state) {
    // 20260914 ZJH 用 ThemeTokens 的默认值只为取文案，颜色在这一层用不上——调用方要颜色自己调
    // linkStatusStyle。这么写是为了让"状态显示成哪个词"只有一处定义
    const LinkStatusStyle style = linkStatusStyle(state, darkTokens());
    return QStringLiteral("%1 · %2").arg(strLink, style.strText);  // 20261031 ZJH 「链路名 · 档位词」
}

// 20261018 ZJH Q13f-T5：从机产线状态那一截（见头文件）
QString slaveLineText(link::SessionState state, bool bKnown, quint16 nBits) {
    if (state != link::SessionState::Online) return QString();   // 20261018 ZJH 不在线：链路状态已经说了
    if (!bKnown) return QCoreApplication::translate("quartz::ui::LinkStatusText", "状态未知");   // 20261018 ZJH 在线但还没报（或老版本从机）
    return vision::lineBitsWord(nBits);   // 20261018 ZJH 状态位的那个词（与运行时同一处定义）
}

// 20261018 ZJH Q13f-T5：从机产线要不要人去看（见头文件）
bool slaveLineAlarming(link::SessionState state, bool bKnown, quint16 nBits) {
    // 20261019 ZJH Q13f 评审 A-M2：只认出错（停机报不到主机，见头文件）
    return state == link::SessionState::Online && bKnown && (nBits & vision::linebits::kError) != 0;
}

// 20261019 ZJH Q13f 评审 B-I5：从机出错进报警台账的去重（见头文件）
bool SlaveLineAlarms::raiseOnChange(const QString& strLink, bool bKnown, int nBits) {
    if (!bKnown) return false;                       // 20261018 ZJH 不知道：不判、也不改记着的
    const int nWas = m_mapLast.value(strLink, 0);    // 20261018 ZJH 上一份状态位（没有 = 0）
    m_mapLast.insert(strLink, nBits);                // 20261018 ZJH 记下这一份
    const int nErr = vision::linebits::kError;       // 20261018 ZJH 出错位
    return (nBits & nErr) != 0 && (nWas & nErr) == 0;   // 20261018 ZJH 刚进出错态才报
}

// 20261031 ZJH 件号错位横幅那句话：哪一站、为什么不可信、该做什么
QString partMisalignedText(const QString& strStation, const QString& strWhy) {
    // 20260914 ZJH 这是整套里最要紧的一句话。件号一旦错位，**每条记录看着都正常、汇总照样"凑齐"，
    // 只是凑的是别的件的数据**——没有任何别的现象能让人发现它（架构线文档 §2① 的原话）。
    // 所以这句话必须自己说清三件事，不能指望操作员去别处查：
    //   ① 哪一站；② 为什么不可信（strWhy 里带着"从机报第 A 件、主机在第 B 件"这两个数——
    //      只说"错位了"的话他没法判断是差一点还是差得离谱）；③ 该做什么。
    // 第 ③ 件尤其不能省：架构线**故意不自动重连对齐**（自动修会把故障悄悄抹平），
    // 所以不点一次「复位对齐」的话，失准状态**永远清不掉**
    QString strText = QCoreApplication::translate("quartz::ui::LinkStatusText", "工位「%1」件号错位").arg(strStation);
    if (!strWhy.isEmpty()) strText += QCoreApplication::translate("quartz::ui::LinkStatusText", "：%1").arg(strWhy);  // 20261031 ZJH 有原因才接在后面
    strText += QCoreApplication::translate("quartz::ui::LinkStatusText", "。该工位的结果从此不可信，请点「复位对齐」");                   // 20261031 ZJH 结尾说明后果与处置
    return strText;  // 20261031 ZJH 交回整句
}

// 20261031 ZJH 漏件计数那句话，0 返回空串
QString missedPartsText(quint64 nMissed) {
    // 20260914 ZJH 为 0 不占地方：正常产线上它恒为 0，天天摆一个"漏件 0"只会让人对它失去敏感
    if (nMissed == 0) return QString();
    // 20260914 ZJH 说"一次都没检"而不是"漏了 N 件"：后者容易被读成"检了但结果丢了"，
    // 而真实情况是这些件**从头到尾没被本线看过一眼**（件号从 42 跳到 45 ⇒ 中间两件没进过流程）
    return QCoreApplication::translate("quartz::ui::LinkStatusText", "漏件 %1（这些件本线一次都没检）").arg(nMissed);
}


// 20261031 ZJH 全线判定 chip 短句与 tooltip 明细
LineVerdictText lineVerdictText(const link::PartVerdict& v) {
    LineVerdictText out;  // 20261031 ZJH 待填的结果
    out.bOk = v.bOk;      // 20261031 ZJH 整体判定原样带出
    // 20260914 ZJH chip 上只放三样：整体判定、件号、是不是超时凑出来的。「超时」必须上 chip 而不只进 tooltip：
    // 超时判 NG 与齐了判 NG 是两回事——前者八成是某一站慢了或掉了，后者才是真有坏件
    out.strChip = QCoreApplication::translate("quartz::ui::LinkStatusText", "全线 %1 · 件 %2%3")
                      .arg(v.bOk ? QStringLiteral("OK") : QStringLiteral("NG"))
                      .arg(v.nPartKey)
                      .arg(v.bTimedOut ? QCoreApplication::translate("quartz::ui::LinkStatusText", "（超时）") : QString());
    QStringList lstLines;  // 20261031 ZJH tooltip 的逐行明细
    lstLines << QCoreApplication::translate("quartz::ui::LinkStatusText", "到了 %1 / 该到 %2 个工位").arg(v.nReported).arg(v.nExpected);  // 20261031 ZJH 第一行：到了几个、该到几个
    // 20260914 ZJH 两张名单各自成句、各用各的词。「未到」与「不合格」绝不能混——文档 Q2 的原话
    if (!v.lstMissing.isEmpty()) lstLines << QCoreApplication::translate("quartz::ui::LinkStatusText", "未到：%1").arg(v.lstMissing.join(QCoreApplication::translate("quartz::ui::LinkStatusText", "、")));
    if (!v.lstNotOk.isEmpty())   lstLines << QCoreApplication::translate("quartz::ui::LinkStatusText", "不合格：%1").arg(v.lstNotOk.join(QCoreApplication::translate("quartz::ui::LinkStatusText", "、")));  // 20261031 ZJH 有不合格的才列不合格名单
    if (v.bTimedOut) lstLines << QCoreApplication::translate("quartz::ui::LinkStatusText", "这一件是等不到才按缺席判的，不是全部到齐后判 NG");  // 20261031 ZJH 超时凑出来的判定要单独说明
    lstLines << QCoreApplication::translate("quartz::ui::LinkStatusText", "从第一条到出判定 %1 ms").arg(v.nSpanUs / 1000.0, 0, 'f', 1);  // 20261031 ZJH 最后一行：从第一条到出判定的跨度，微秒换毫秒
    out.strTip = lstLines.join(QStringLiteral("\n"));  // 20261031 ZJH 逐行拼成 tooltip
    return out;  // 20261031 ZJH 交回 chip 字、明细与 OK 与否
}
}
