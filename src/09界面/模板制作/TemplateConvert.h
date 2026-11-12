#pragma once
// ============================================================================
// 20261112 ZJH 走查 D：单模板节点「新增模板」转成清单写法时，原模板的版本记录跟着走（纯逻辑，不碰部件、不碰方案）。
//
// 背景：转换发生在 TemplateAccess::addTemplateItem——节点从「平键就是模板」变成「templates 清单里有第 0 份」。条目键从「工位/节点」
// 变成「工位/节点#模板名」，版本清单文件按条目键定名，所以原来的版本记录留在旧位置、新条目下一份都看不见（显示「未登记 / 还没回测过 / 还没有版本」）。
//
// 用户拍板的口径：
//   1. 版本清单跟着迁到第 0 份；旧版本照样列出，标「单模板时期」，不能撤回到（建模键整套 ↔ 清单里一份只有 5 个键，撤回不回去）；
//   2. 转换当时自动登记一版，作为第 0 份的线上版本（「线上版本 / 回测状态」不再显示未登记）；
//   3. 撤销「新增模板」把清单迁回原键、内容与转换前一致（自动登记的那一版去掉）；重做再迁过去；
//   4. 删到只剩一份仍是清单写法，不转回单模板（不归本文件管）。
// 「单模板时期」的判定依据是版本条目上明确落下的标记（TemplateVersion::strEra），不靠建模键的键集去猜。
// ============================================================================
#include "TemplateEntries.h"   // TemplateEntry
#include "TemplateVersions.h"  // TemplateVersion / TemplateVersionStore

#include <QJsonObject>
#include <QString>
#include <QVariantMap>
#include <QVector>
#include <functional>

namespace quartz::ui {

// 20261112 ZJH 版本条目的「时期」标记取值（TemplateVersion::strEra）：单模板时期 / 多模板时期；空 = 与条目现在的写法同一时期
QString eraSingleTag();
QString eraMultiTag();
// 20261112 ZJH 转换时自动登记的那一版的种类（TemplateVersion::strKind；现有取值是 train / legacy / copy）
QString convertKindTag();
// 20261112 ZJH 时期的界面用语（版本行上的小标）：空时期交回空串
QString eraLabelOf(const QString& strEra);

// 20261112 ZJH 转换那一刻自动登记一版所需的原料（由调用方按转换后的方案算好）
struct ConvertAuto {
    bool                                bRegister = false;   // 要不要自动登记（原模板没训练过 = 没有东西可登记，不造版本）
    QString                             strUser;             // 谁
    qint64                              nTimeMs = 0;         // 转换时刻（毫秒时间戳）
    QString                             strNote;             // 版本说明（数据，照旧中文）
    QVariantMap                         paramsBefore;        // 转换前单模板的建模键现值（用来认「转换前的线上版本」：回测绑的版本号要跟着改）
    QVariantMap                         params;              // 转换后第 0 份的建模键快照（自动登记那一版的参数）
    QVector<vision::TemplateFileRef>    files;               // 那一版用到的文件（相对路径 + 指纹）
};

// 20261112 ZJH 一次转换留下的记录：撤销 / 重做之间传递（一个转换步骤一份，撤销栈的回调持有）
struct ConvertTrace {
    int     nAutoVersion = 0;        // 转换时自动登记的那一版的版本号（0 = 没登记）；撤销时凭它找到并去掉
    int     nOldOnline = 0;          // 转换前线上版本号（0 = 没有）；撤销时把回测绑的版本号改回去
    QString strArchivedAtNew;        // 转换时在目标键位置挤走的遗留清单（收成 .orphan 的路径；撤销时放回）
    QString strArchivedAtOld;        // 撤销时在原键位置挤走的遗留清单（重做时放回）
    // 20261112 ZJH 遗留修 1：同一资产目录下别的配方还按原键找这份版本记录——转换时复制过去、原键下那份留着；撤销时把改好的内容写回原键（覆盖），不把它当遗留清单收走
    bool    bKeepOld = false;
};

// 20261112 ZJH 纯函数：对版本表做「单模板 → 清单」的改动——转换前的版本标单模板时期（多模板时期的老版本撤销过一次转换留下的，标记清掉）、
// 登记一版（kind = convert，号 = 最大号 + 1）、最近一次回测绑着转换前线上那一版的，改绑到登记的这一版（那一版的回测也带上它）。结果写进 *pTrace
bool applyConvertForward(QVector<vision::TemplateVersion>* pVersions, QJsonObject* pLastBacktest, const ConvertAuto& autoReg, ConvertTrace* pTrace);
// 20261112 ZJH 纯函数：撤销转换——去掉自动登记的那一版、单模板时期标记清掉、转换后做的版本（没有标记的）标多模板时期、回测绑的版本号改回转换前的
bool applyConvertBack(QVector<vision::TemplateVersion>* pVersions, QJsonObject* pLastBacktest, const ConvertTrace& trace);

// 20261112 ZJH 把条目位置腾空的回调（控制器的 clearManifestSlot）：位置上是非活条目遗留的清单就收成 .orphan（*pArchivedTo 写收到哪了），
// 是活条目的 / 属主不明的拒绝（交回假、*pWhy 写原因）
using SlotClearFn = std::function<bool(const TemplateEntry& eAt, QString* pArchivedTo, QString* pWhy)>;

// 20261112 ZJH 迁移一次：bForward 真 = 单模板 → 清单（eFrom = 单模板条目、eTo = 第 0 份），假 = 撤销（eFrom = 第 0 份、eTo = 单模板条目）。
// 先把 eTo 的位置腾空，再把 eFrom 的清单搬过去并改版本表（moveEntryEdited：整步要么成要么不动）；对头那步在 eFrom 位置挤走过的遗留清单放回。
// 失败：盘上都回到调用前、交回假、*pWhy 写原因、*pTrace 不动
bool convertVersionsMove(vision::TemplateVersionStore& store, const TemplateEntry& eFrom, const TemplateEntry& eTo, bool bForward, const ConvertAuto& autoReg,
                         ConvertTrace* pTrace, const SlotClearFn& fnClear, QString* pWhy);

}   // namespace quartz::ui
