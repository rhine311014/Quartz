#pragma once
// ============================================================================
// 20261011 ZJH Q2a-T8 检查器的显示文字（纯函数，不碰 QWidget；见 TestAsmBoardRows.cpp；设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §5）。
//
// 检查器（调机态右栏「检查器」页）按选中的主干工步显示：名称与锁定 → 实现说明 → 上次用的参数（现在改过的标出来）→ 上次输入 / 输出 →
// 附加内容（判定列超限值、拍照逐位置）→ 用上次输入重放与差异 → 最近改动（审计）。各段文字都在这里出，部件（AsmInspector）只管摆
// ============================================================================
#include "AsmCapsule.h"      // assembly::AsmCapsule / AsmFields
#include "AssemblyDef.h"     // assembly::AssemblyDef：超限值
#include "AsmVars.h"         // 20261013 ZJH Q9c-T6 assembly::AsmPickVars：示教槽表
#include "FlowListRows.h"    // ResultTone
#include "ParamSet.h"        // abi::ParamSet

#include <QHash>     // 20261021 ZJH Q17-P4：显示名表
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::ui {

// 20261011 ZJH 一行「键 · 值」（字段表、参数表共用）
struct AsmFieldRow {
    QString strKey;          // 字段名 / 参数键
    QString strValue;        // 值文字（参数改过的写「旧 → 新」）
    bool    bChanged = false;   // 变了（重放差异 / 参数改过）：高亮
    QString strLabel;        // 20261021 ZJH Q17-P4：显示名（中文；空 = 界面写原键）
};

// 20261011 ZJH 值文字：浮点四位小数、布尔「是 / 否」、整数与字符串原样；多个值逗号分隔；空列表「—」
QString asmValueText(const QVariantList& lst);
// 20261011 ZJH 字段表的行（键升序）；lstChanged 里的键标出来
QVector<AsmFieldRow> asmFieldRows(const assembly::AsmFields& f, const QStringList& lstChanged = QStringList());
// 20261011 ZJH 参数表的行（键升序）：上次用的值；现在（镜像）改过的写「旧 → 新」并标出来；现在多出来的键也列
QVector<AsmFieldRow> asmParamRows(const abi::ParamSet& used, const abi::ParamSet& now);
// 20261021 ZJH Q17-P4（设计 R4、取舍 D-e）：检查器键名换中文。输入字段（胶囊「给人看的输入」）按对照表；查不到 = 空
QString asmInputLabel(const QString& strKey);
// 20261021 ZJH 给一张表的行贴显示名与枚举文字：mapLabels 有的用它，bInputs 时再查输入对照表，都没有就空着（界面写原键）；
// mapEnumTexts 是「键 → (值文字 → 枚举文字)」，值文字是「旧 → 新」时两头分别换
void asmLabelRows(QVector<AsmFieldRow>* pRows, const QHash<QString, QString>& mapLabels,
                  const QHash<QString, QHash<QString, QString>>& mapEnumTexts, bool bInputs);
// 20261011 ZJH 实现说明：主干每个工步（含门与头节点）一句；不认识的节点给通用说明
QString asmNodeDescription(const QString& strNode);
// 20261011 ZJH 最近改动：从审计行里挑「参数 <工位>/<节点>.键」与「参数 <工位>/<节点>」（整批）那些，最新在前、最多 nMax 条；
// 显示「MM-dd HH:mm:ss 人  键：旧 → 新」
QStringList asmAuditRows(const QStringList& lstLines, const QString& strStation, const QString& strNode, int nMax = 10);
// 20261011 ZJH 附加内容：判定节点列超限值；拍照定位逐位置一行（位置、像素、找没找到）；其余节点没有
QStringList asmExtraLines(const QString& strNode, const assembly::AsmCapsule& cap, const assembly::AssemblyDef& def);
// 20261011 ZJH 胶囊抬头：「第 N 轮 · 时刻 · OK」/「… · NG · 原因」；*pTone 交回语气（可空）
QString asmCapsuleHead(const assembly::AsmCapsule& cap, ResultTone* pTone);

// 20261013 ZJH Q9c-T6 拾取求解页的示教槽表一行（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §7：槽、朝向、示教时刻、抓取位姿）
struct AsmPickSlotRow {
    QString strSlot;      // 「槽 0」（分槽时说朝向：「朝向约 90°（槽 1）」，与拾取求解同一句）
    QString strTime;      // 示教时刻「10-13 08:12:30」；没示教「—」
    QString strGrip;      // 抓取位姿「(x, y, d°)」；没示教「—」
    QString strFrame;     // 示教时的料坐标系「(x, y) θ°」+ 两个 Mark 时的间距；没示教「—」
    bool    bTaught = false;   // 示教过（清这一槽按钮亮不亮）
    int     nSlot = 0;         // 20261013 ZJH Q9c 评审 B-M10 槽号（不分槽时行号不等于槽号）
};
// 20261013 ZJH bSlots = 拾取求解开了「按朝向分槽」：列 4 槽；不分槽列槽 0，另外示教过的槽列在后面、写「不分槽时用不到」
//（20261013 ZJH Q9c 评审 B-M10：原来不列，阶段板「已示教 n 槽」数着它们、检查器却看不到也清不了）
QVector<AsmPickSlotRow> asmPickSlotRows(const assembly::AsmPickVars& pick, bool bSlots);

}  // namespace quartz::ui
