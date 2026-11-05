// 20261025 ZJH P2-b5c 引擎变量与装配标定的撤销步（见头文件）
#include "AsmVarsUndo.h"

#include "AsmCalibStore.h"   // 20261025 ZJH 标定的读写方（filePath / load）
#include "AsmRuntime.h"      // 20261025 ZJH 装配运行时
#include "AtomicFile.h"      // 20261025 ZJH foundation::writeFileAtomic：标定文件写回
#include "UndoSession.h"     // 20261025 ZJH 方案会话的撤销栈

#include <QCoreApplication>
#include <QFile>
#include <QJsonObject>

namespace quartz::ui {

namespace {

// 20261025 ZJH 读一个文件的字节（*pExists = 在不在）。20261026 ZJH 评审 2：交回读没读到——在、却读不开（杀毒 / 备份占用）交回假，
// 调用方不能把它当成「原来没有 / 原来是空的」（撤销会删掉或写空标定）
bool readAll(const QString& strPath, bool* pExists, QByteArray* pBytes) {
    QFile f(strPath);                       // 20261025 ZJH 文件
    *pExists = f.exists();                  // 20261025 ZJH 在不在
    pBytes->clear();                        // 20261026 ZJH 先按空写
    if (!*pExists) return true;             // 20261026 ZJH 不在：读到了「没有」
    if (!f.open(QIODevice::ReadOnly)) return false;   // 20261026 ZJH 在、读不开：读不到
    *pBytes = f.readAll();                  // 20261025 ZJH 全部字节
    return true;                            // 20261026 ZJH 读到了
}

// 20261026 ZJH 评审 1：这一段叫什么（「之后又被改过」的说法里点名）
QString partName(AsmVarsPart ePart) {
    // 20261031 ZJH 按段挑名字
    switch (ePart) {
    case AsmVarsPart::Offsets: return QCoreApplication::translate("quartz::ui::AsmVarsUndo", "补偿量");  // 20261031 ZJH 补偿段
    case AsmVarsPart::Ewma: return QCoreApplication::translate("quartz::ui::AsmVarsUndo", "EWMA 偏置");  // 20261031 ZJH EWMA 段
    case AsmVarsPart::Pick: return QCoreApplication::translate("quartz::ui::AsmVarsUndo", "拾取段（抓取位 / 示教槽）");  // 20261031 ZJH 拾取段
    case AsmVarsPart::Refs: return QCoreApplication::translate("quartz::ui::AsmVarsUndo", "基准");   // 20261026 ZJH P2-g3
    case AsmVarsPart::CalibDerived: break;  // 20261031 ZJH 标定连带的那段：落到下面统一的说法
    }
    return QCoreApplication::translate("quartz::ui::AsmVarsUndo", "目标 Mark 与 EWMA");   // 20261026 ZJH 标定连带的
}

// 20261025 ZJH 只有这一段的一份（别的段缺省），写盘口径的 JSON
QJsonObject partJson(AsmVarsPart ePart, const assembly::AsmVarsData& d) {
    assembly::AsmVarsData only;             // 20261025 ZJH 缺省的一份
    copyAsmVarsPart(ePart, d, &only);       // 20261025 ZJH 只拷这一段
    QJsonObject o;                          // 20261025 ZJH 写盘口径
    QString strErr;                         // 20261025 ZJH 非有限数（不会：落过盘的都是有限数）
    only.toJson(&o, &strErr);               // 20261031 ZJH 只要 JSON，非有限数的告警丢掉不看
    return o;                               // 20261025 ZJH 交回
}

// 20261025 ZJH 把这一段换成 src（当前品种还是 strOwner 才换）并落盘；拒 / 告警写 *pWhy。
// 20261026 ZJH 评审 1：pExpect 非空时先核这一段此刻还是 *pExpect——不是（之后试跑 / 生产 / PLC 又改过）就不动、拒
bool putVarsPart(const AsmRuntimeFn& fnRuntime, const QString& strStation, const QString& strOwner, AsmVarsPart ePart,
                 const assembly::AsmVarsData& src, const assembly::AsmVarsData* pExpect, QString* pWhy) {
    const std::shared_ptr<assembly::AsmRuntime> pRt = fnRuntime ? fnRuntime(strStation) : nullptr;   // 20261025 ZJH 此刻的运行时
    if (!pRt) {   // 20261025 ZJH 没装配上：撤不回去
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "装配工位「%1」没装配上：引擎变量撤不回去（启动一次或重装之后再撤）").arg(strStation);  // 20261031 ZJH 原因：没装配上，要先启动或重装
        return false;             // 20261031 ZJH 拒：引擎变量没地方写
    }
    bool bChangedSince = false;   // 20261026 ZJH 评审 1：这一段之后又被改过
    const bool bSame = pRt->vars().updateForOwner(strOwner, [&](assembly::AsmVarsData& d) {  // 20261031 ZJH 当前品种还是 strOwner 才在锁里改，交回品种对不对得上
        if (pExpect && !sameAsmVarsPart(ePart, d, *pExpect)) {   // 20261026 ZJH 锁里核：此刻不是这一步留下的样子
            bChangedSince = true;          // 20261031 ZJH 记下：之后又被改过
            return;   // 20261026 ZJH 不动
        }
        copyAsmVarsPart(ePart, src, &d);   // 20261025 ZJH 锁里换这一段
    });
    if (!bSame) {   // 20261025 ZJH 品种换了：不往别的品种里写
        // 20261102 ZJH 第 2 刀 P2（U1）：品种并进配方——对不上就是换过配方了（运行时是新的一个），说清怎么办
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "装配工位「%1」换过配方了：换型之前那份引擎变量撤不回去（切回原来的配方再撤）").arg(strStation);
        return false;      // 20261031 ZJH 拒：不往别的品种里写
    }
    if (bChangedSince) {   // 20261026 ZJH 评审 1：之后又被改过——拒，不拿旧值盖掉后来的
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "装配工位「%1」的%2在这一步之后又被改过（试跑 / 生产 / PLC）：不撤，免得盖掉后来的值")  // 20261031 ZJH 原因：这一段之后又被改过，点名是哪一段
                              .arg(strStation, partName(ePart));
        return false;      // 20261031 ZJH 拒：不拿旧值盖掉后来的值
    }
    QString strErr;   // 20261025 ZJH 落盘失败的原因
    if (!pRt->vars().save(&strErr) && pWhy) {   // 20261025 ZJH 内存里已换回：照样算撤成，告警
        *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "引擎变量已换回，但没落盘（%1）：重启之后会丢").arg(strErr);  // 20261031 ZJH 告警：内存已换回、盘上没写成
    }
    return true;   // 20261025 ZJH 换回了
}

}   // namespace

// 20261031 ZJH 把 from 的某一段拷进 pTo（别的段不动）
void copyAsmVarsPart(AsmVarsPart ePart, const assembly::AsmVarsData& from, assembly::AsmVarsData* pTo) {
    switch (ePart) {             // 20261031 ZJH 按段拷
    case AsmVarsPart::Offsets:   // 20261025 ZJH 补偿：三样一起
        pTo->vecOffsetGroups = from.vecOffsetGroups;   // 20261026 ZJH 补偿表 25 组
        pTo->baseOffset = from.baseOffset;             // 20261026 ZJH 基础补偿
        pTo->targetOffset = from.targetOffset;         // 20261026 ZJH 目标补偿
        break;
    case AsmVarsPart::Ewma:      // 20261025 ZJH EWMA 偏置整段
        pTo->ewma = from.ewma;   // 20261026 ZJH 含瞄准令牌、标定指纹
        break;
    case AsmVarsPart::Pick:      // 20261025 ZJH 拾取段整段
        pTo->pick = from.pick;   // 20261026 ZJH 示教槽、抓取位、最近一次拾取
        break;
    case AsmVarsPart::CalibDerived:   // 20261025 ZJH 标定连带改的：目标 Mark 与 EWMA
        pTo->mapTargets = from.mapTargets;   // 20261026 ZJH 目标 Mark（换标定作废）
        pTo->ewma = from.ewma;               // 20261026 ZJH EWMA（换标定归零）
        break;
    case AsmVarsPart::Refs:   // 20261026 ZJH P2-g3 基准整段
        pTo->mapRefs = from.mapRefs;         // 20261031 ZJH 基准表整份换
        break;
    }
}

// 20261031 ZJH 两份引擎变量的某一段是否相同（按写盘口径比）
bool sameAsmVarsPart(AsmVarsPart ePart, const assembly::AsmVarsData& a, const assembly::AsmVarsData& b) {
    return partJson(ePart, a) == partJson(ePart, b);   // 20261025 ZJH 按写盘的口径比
}

// 20261031 ZJH 包一次引擎变量动作：做完这一段变了就压一步可撤销
bool runAsmVarsStep(UndoSession* pSession, const QString& strText, const QString& strStation, const AsmRuntimeFn& fnRuntime, AsmVarsPart ePart,
                    const std::function<bool()>& fnDo) {
    const std::shared_ptr<assembly::AsmRuntime> pRt = (pSession && fnRuntime) ? fnRuntime(strStation) : nullptr;   // 20261025 ZJH 此刻的运行时
    if (!pRt || pSession->stepping()) return fnDo();   // 20261025 ZJH 不登记（没会话 / 没装配上 / 撤 / 重做途中）：只做动作
    const QString strOwner = pRt->vars().owner();            // 20261025 ZJH 动作前的品种（20261102 ZJH 第 2 刀：动作前这份引擎变量的 owner）
    const assembly::AsmVarsData before = pRt->vars().snapshot();   // 20261025 ZJH 动作前
    const bool bOk = fnDo();                                     // 20261025 ZJH 做（运行时自己记审计、落盘）
    const std::shared_ptr<assembly::AsmRuntime> pRtNow = fnRuntime(strStation);   // 20261025 ZJH 做完的运行时（同一个）
    if (!pRtNow || pRtNow->vars().owner() != strOwner) return bOk;   // 20261025 ZJH 期间换了品种（20261102 ZJH 第 2 刀：换了配方）：不登记（改前对不上）
    const assembly::AsmVarsData after = pRtNow->vars().snapshot();   // 20261025 ZJH 动作后
    if (sameAsmVarsPart(ePart, before, after)) return bOk;       // 20261025 ZJH 这一段没变（没做成 / 本来就是）：不压
    // 20261031 ZJH 压一步不碰方案的撤销：撤销 / 重做各自换回动作前 / 后的那一段
    pSession->recordNeutralAction(strText,
                                  [fnRuntime, strStation, strOwner, ePart, before, after](QString* pWhy) {
                                      return putVarsPart(fnRuntime, strStation, strOwner, ePart, before, &after, pWhy);   // 20261025 ZJH 撤销：换回动作之前（20261026 ZJH 此刻得是动作之后）
                                  },
                                  [fnRuntime, strStation, strOwner, ePart, before, after](QString* pWhy) {
                                      return putVarsPart(fnRuntime, strStation, strOwner, ePart, after, &before, pWhy);   // 20261025 ZJH 重做：换回动作之后（20261026 ZJH 此刻得是动作之前）
                                  });
    return bOk;   // 20261025 ZJH 交回动作的结论
}

// 20261031 ZJH 标定开始前取一份令牌：标定文件原样字节、品种与引擎变量
AsmCalibUndoToken beginAsmCalibUndo(const QString& strStation, const AsmRuntimeFn& fnRuntime) {
    AsmCalibUndoToken tok;   // 20261025 ZJH 交回
    const std::shared_ptr<assembly::AsmRuntime> pRt = fnRuntime ? fnRuntime(strStation) : nullptr;   // 20261025 ZJH 此刻的运行时
    if (!pRt) return tok;    // 20261025 ZJH 没装配上：标定也发不出去
    tok.strStation = strStation;                          // 20261026 ZJH 哪个装配工位
    tok.strFile = pRt->calib().filePath();                // 20261025 ZJH calib.json
    if (!readAll(tok.strFile, &tok.bHadFile, &tok.baFile)) return tok;   // 20261026 ZJH 评审 2：在、却读不开——取不到（不登记，免得撤销写坏）
    tok.strOwner = pRt->vars().owner();               // 20261025 ZJH 那时的品种（20261102 ZJH 第 2 刀：那时这份引擎变量的 owner）
    tok.vars = pRt->vars().snapshot();                    // 20261025 ZJH 那时的引擎变量
    tok.bValid = true;                                    // 20261026 ZJH 取到了
    return tok;                                           // 20261026 ZJH 交回
}

namespace {

// 20261025 ZJH 标定文件写成 ba（bExists 假 = 删掉）、运行时重读标定，再把目标 Mark 与 EWMA 换成 vars 的。
// 20261026 ZJH 评审 1：先核标定文件此刻还是 (bExpectExists, baExpect)——不是（之后 PLC / 向导又标过）就不动、拒。目标 Mark 与 EWMA 不核：
// 它们跟着标定走（换回旧标定时，新标定下拍的 Mark、学的 EWMA 本来就作废），一并换回
bool putCalib(const AsmRuntimeFn& fnRuntime, const AsmCalibUndoToken& tok, bool bExpectExists, const QByteArray& baExpect, bool bExists, const QByteArray& ba,
              const assembly::AsmVarsData& vars, QString* pWhy) {
    const std::shared_ptr<assembly::AsmRuntime> pRt = fnRuntime ? fnRuntime(tok.strStation) : nullptr;   // 20261025 ZJH 此刻的运行时
    if (!pRt) {   // 20261025 ZJH 没装配上
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "装配工位「%1」没装配上：标定撤不回去（启动一次或重装之后再撤）").arg(tok.strStation);  // 20261031 ZJH 原因：没装配上，要先启动或重装
        return false;          // 20261031 ZJH 拒：标定没地方换
    }
    bool bNowExists = false;   // 20261026 ZJH 此刻有没有
    QByteArray baNow;          // 20261026 ZJH 此刻的字节
    if (!readAll(tok.strFile, &bNowExists, &baNow)) {   // 20261026 ZJH 评审 2：读不开——不知道是不是被改过，不写
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "标定文件 %1 读不开（被占用？）：这一步先不撤").arg(tok.strFile);  // 20261031 ZJH 原因：标定文件此刻读不开
        return false;          // 20261031 ZJH 拒：不知道有没有被改过，不写
    }
    if (bNowExists != bExpectExists || baNow != baExpect) {   // 20261026 ZJH 评审 1：之后又标过
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "装配工位「%1」的标定在这一步之后又被改过（PLC / 别处又标了一次）：不撤，免得盖掉新的标定").arg(tok.strStation);  // 20261031 ZJH 原因：之后又标过一次
        return false;  // 20261031 ZJH 拒：不盖掉新的标定
    }
    QString strErr;   // 20261025 ZJH 写 / 删失败的原因
    if (!bExists) {   // 20261025 ZJH 那时没有标定文件：删掉
        if (QFile::exists(tok.strFile) && !QFile::remove(tok.strFile)) {  // 20261031 ZJH 文件还在且删不掉
            if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "删不掉标定文件 %1").arg(tok.strFile);  // 20261031 ZJH 原因：删不掉
            return false;  // 20261031 ZJH 拒：标定文件没换回
        }
    } else if (!foundation::writeFileAtomic(tok.strFile, ba, false, &strErr)) {   // 20261025 ZJH 原子写回
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "写不回标定文件 %1：%2").arg(tok.strFile, strErr);  // 20261031 ZJH 原因：写回失败，附写盘错误
        return false;  // 20261031 ZJH 拒：标定文件没换回
    }
    QString strWarn;   // 20261025 ZJH 重读的告警
    pRt->calib().load(&strWarn);   // 20261025 ZJH 运行时按盘上重读（下一轮就用撤回去的标定）
    QString strVarsWhy;   // 20261025 ZJH 引擎变量换不回的原因
    // 20261031 ZJH 目标 Mark 与 EWMA 跟着标定一并换回（不核此刻值）
    if (!putVarsPart(fnRuntime, tok.strStation, tok.strOwner, AsmVarsPart::CalibDerived, vars, nullptr, &strVarsWhy) && pWhy) {
        *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "标定已换回；%1").arg(strVarsWhy);   // 20261025 ZJH 标定换回了：照样算撤成，告警
    }
    return true;   // 20261025 ZJH 换回了
}

}   // namespace

// 20261031 ZJH 标定结束时：标定文件真变了就压一步可撤销
bool endAsmCalibUndo(UndoSession* pSession, const AsmCalibUndoToken& tok, const AsmRuntimeFn& fnRuntime, const QString& strText, QString* pWhy) {
    if (pWhy) pWhy->clear();   // 20261026 ZJH 先按「没什么要说」写
    if (!pSession || !tok.bValid || pSession->stepping()) return false;   // 20261025 ZJH 不登记
    const std::shared_ptr<assembly::AsmRuntime> pRt = fnRuntime ? fnRuntime(tok.strStation) : nullptr;   // 20261025 ZJH 此刻的运行时
    if (!pRt) return false;   // 20261025 ZJH 没装配上：不登记
    if (pRt->vars().owner() != tok.strOwner) {   // 20261025 ZJH 期间换了品种（20261102 ZJH 第 2 刀：换了配方）：不登记（改前对不上）
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "「%1」标定完成，但期间换了配方：这一次不进撤销").arg(tok.strStation);  // 20261031 ZJH 原因：期间换了品种
        return false;       // 20261031 ZJH 不登记
    }
    bool bHasNow = false;   // 20261025 ZJH 此刻有没有标定文件
    QByteArray baNow;       // 20261025 ZJH 此刻的字节
    if (!readAll(tok.strFile, &bHasNow, &baNow)) {   // 20261026 ZJH 评审 2：读不开——不登记（重做时不知道该写回什么）
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::AsmVarsUndo", "「%1」标定完成，但标定文件读不开（被占用？）：这一次不进撤销").arg(tok.strStation);  // 20261031 ZJH 原因：标定文件读不开
        return false;       // 20261031 ZJH 不登记
    }
    if (bHasNow == tok.bHadFile && baNow == tok.baFile) return false;   // 20261025 ZJH 标定没换（没做成）：不压
    const assembly::AsmVarsData varsNow = pRt->vars().snapshot();   // 20261025 ZJH 此刻的引擎变量
    // 20261031 ZJH 压一步不碰方案的撤销：撤销换回标定前、重做换回标定后
    pSession->recordNeutralAction(strText,
                                  [fnRuntime, tok, bHasNow, baNow](QString* pWhyStep) {   // 20261025 ZJH 撤销：换回标定之前（20261026 ZJH 此刻得是标定之后）
                                      return putCalib(fnRuntime, tok, bHasNow, baNow, tok.bHadFile, tok.baFile, tok.vars, pWhyStep);  // 20261031 ZJH 写回标定前的文件与引擎变量
                                  },
                                  [fnRuntime, tok, bHasNow, baNow, varsNow](QString* pWhyStep) {   // 20261025 ZJH 重做：换回标定之后（20261026 ZJH 此刻得是标定之前）
                                      return putCalib(fnRuntime, tok, tok.bHadFile, tok.baFile, bHasNow, baNow, varsNow, pWhyStep);   // 20261031 ZJH 写回标定后的文件与引擎变量
                                  });
    return true;   // 20261025 ZJH 登记了
}

}   // namespace quartz::ui
