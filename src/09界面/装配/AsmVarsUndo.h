// 20261025 ZJH P2-b5c 引擎变量与装配标定的撤销步（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md「b5 细则」）。
// 引擎变量（recipes/assembly/<工位>/<品种>.vars.json；20261102 ZJH 第 2 刀起 recipes/<资产前缀>/assembly/<工位>/vars.json）与标定（calib.json）是运行时数据，不在方案里：撤销只换回这一次动作改的那一段
// （补偿表、EWMA 偏置、拾取段；标定连带作废的目标 Mark 与归零的 EWMA），别的段（试跑学到的、最近一次输出）照此刻的留着；
// 登记成不碰方案的反向命令，运行时按工位现取（重装后是新的一个）。
#pragma once

#include "AsmVars.h"   // 20261025 ZJH AsmVarsData（值成员要完整类型）

#include <QByteArray>
#include <QString>
#include <functional>
#include <memory>

namespace quartz::assembly {
class AsmRuntime;   // 20261025 ZJH 装配运行时（引擎变量与标定都在它手里）
}

namespace quartz::ui {

class UndoSession;   // 20261025 ZJH 方案会话的撤销栈

// 20261025 ZJH 按工位取此刻的运行时（没装配上 = 空）
using AsmRuntimeFn = std::function<std::shared_ptr<assembly::AsmRuntime>(const QString& strStation)>;

// 20261025 ZJH 引擎变量的哪一段
enum class AsmVarsPart {
    Offsets,        // 20261025 ZJH 补偿表 + 基础补偿 + 目标补偿（检查器改补偿量）
    Ewma,           // 20261025 ZJH EWMA 偏置（检查器「清零」）
    Pick,           // 20261025 ZJH 拾取段（记抓取位、清示教槽）
    CalibDerived,   // 20261025 ZJH 标定连带改的：目标 Mark（作废）+ EWMA（归零）
    Refs,           // 20261026 ZJH P2-g3 目标+对象的基准（设为基准）
};

// 20261025 ZJH 把 from 的这一段拷进 *pTo（别的段不动）
void copyAsmVarsPart(AsmVarsPart ePart, const assembly::AsmVarsData& from, assembly::AsmVarsData* pTo);
// 20261025 ZJH 两份的这一段一样吗（按写盘的 JSON 比）
bool sameAsmVarsPart(AsmVarsPart ePart, const assembly::AsmVarsData& a, const assembly::AsmVarsData& b);

// 20261025 ZJH 一次改引擎变量的动作（fnDo，同步；交回它的结论）包成撤销栈里的一步：动作前后取当前品种的快照，这一段变了才登记——
// 撤销 = 这一段换回动作之前并落盘、重做 = 换回动作之后；那时品种换了 / 没装配上：拒（说原因）。pSession 空 = 只做动作不登记。
// 20261026 ZJH 评审 1：引擎变量在方案之外，生产态、PLC、试跑都会改——撤 / 重做之前核这一段此刻还是这一步做完（撤）/ 撤完（重做）的样子，
// 不是就拒（说「之后又被改过」），不拿旧值盖掉后来学到 / 示教的
bool runAsmVarsStep(UndoSession* pSession, const QString& strText, const QString& strStation, const AsmRuntimeFn& fnRuntime, AsmVarsPart ePart,
                    const std::function<bool()>& fnDo);

// 20261025 ZJH 装配标定的撤销：发标定之前取一份（标定文件的字节、当前品种的引擎变量）
struct AsmCalibUndoToken {
    bool bValid = false;              // 20261025 ZJH 取到了（装配上了）
    QString strStation;               // 20261025 ZJH 装配工位
    QString strFile;                  // 20261025 ZJH 标定文件（calib.json）
    bool bHadFile = false;            // 20261025 ZJH 那时有没有这个文件
    QByteArray baFile;                // 20261025 ZJH 那时的字节
    QString strOwner;                 // 20261025 ZJH 那时的品种（20261102 ZJH 第 2 刀：那时这份引擎变量是谁的——配方的资产前缀）
    assembly::AsmVarsData vars;       // 20261025 ZJH 那时的引擎变量
};
// 20261026 ZJH 评审 2：标定文件在、却读不开（杀毒 / 备份占用）——取不到（bValid 假）：不能把它当成「原来没有 / 原来是空的」，撤销会写坏标定
AsmCalibUndoToken beginAsmCalibUndo(const QString& strStation, const AsmRuntimeFn& fnRuntime);
// 20261025 ZJH 标定做完之后交回：标定文件变了才登记（反向命令：撤销 = 标定文件写回改之前、运行时重读，目标 Mark 与 EWMA 换回；重做反过来）。
// 交回登记了没有；pSession 空 / 没取到：不登记。20261026 ZJH 评审 3d：不登记的原因值得告诉用户时（换了品种、标定文件读不开）写 *pWhy
// （标定没做成、文件没变：不写）。评审 1：撤 / 重做之前核标定文件此刻还是这一步做完 / 撤完的字节，不是（之后 PLC / 别处又标过）就拒
bool endAsmCalibUndo(UndoSession* pSession, const AsmCalibUndoToken& tok, const AsmRuntimeFn& fnRuntime, const QString& strText, QString* pWhy = nullptr);

}   // namespace quartz::ui
