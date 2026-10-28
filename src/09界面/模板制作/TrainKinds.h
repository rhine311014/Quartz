#pragma once
// ============================================================================
// 20261011 ZJH Q2c-T2：训练能力表（设计 docs/superpowers/specs/2026-10-11-quartz-q2c-template-page-design.md §2）。
//
// 哪些节点「要训练」、改哪些键要重训、哪些键改了就生效——原先散在三处各自判（ModelSetup::needsModeling、
// 属性面板的 train 按钮、窗口里的 BV 只读规则），口径不一。本层把它收成一张表：工具类型 → 训练方式 + 键集。
//
// 为什么界面自持一份而不问插件：插件 ABI 里没有「能力声明」，加字段要升 kAbiVersion、重编全部插件
// （调研 2026-10-11-q2-survey-template-infra.md §2）。与 TemplateList / BvTemplateEdit 同一种处理——
// 界面这边是第二份口径，TestTrainKinds 逐键对着插件的真实规格核（键在、类型对），改了任一边那里会红。
// 已知类型查表；没登记的类型按规格推（有 refImage 的当模板类、有训练文件夹 + 完成计数的当训练集类、
// 有 modelDir 的当交付包类），键集取保守交集。
// ============================================================================
#include "ParamSpec.h"   // abi::ParamSpec（规格里有哪些键、什么类型）

#include <QString>
#include <QStringList>
#include <QVector>
#include <optional>

namespace quartz::ui {

// 20261011 ZJH 训练方式
enum class TrainKind {
    None,       // 不需要训练（读码、测量、判定……不进模板清单）
    Template,   // 模板类：参考图 + 模型框建模（形状匹配、灰度匹配、形变匹配）——走候选、回测、版本
    BvSlot,     // BV 粗定位：模板 0 + 候补，可按品种——同样走候选、回测、版本
    Counter,    // 训练集类：差分比对（加图、文件夹训练、完成），按计数器动，不回测不留版本
    Package,    // 交付包类：深度学习三个工具（外部训练，只认模型交付包目录）
};

// 20261011 ZJH 一种工具的训练键集
struct TrainKeys {
    QStringList lstLive;        // 查找期键：改了就生效、记审计，不进版本快照
    QStringList lstModel;       // 建模键：模型来源 + 建模输入；改了要训练（候选 → 回测 → 生效），进版本快照
    QStringList lstThreshold;   // 判「找到」的门限键：取这些键当前值的最大者
    QString     strScore;       // 结果表里的分数字段（单实例），如 "score"
    QString     strScores;      // 多实例时的分数字段，如 "scores"（空 = 没有）
    QString     strRoiKey;      // 模型框参数键（模板页「模型框」画的就是它；BV 几何方式另见 strRoiKeyAlt）
    QString     strRoiKeyAlt;   // BV 几何方式的训练框键（区域方式用 strRoiKey）
    QString     strMaskKey;     // 掩模参数键（空 = 这个工具没有掩模，模板页的「掩模」灰掉）
    QString     strClutterKey;  // 20261011 ZJH Q2c-T10 负区域参数键（空 = 没有负区域，模板页的「负区域」灰掉；只有形状匹配有）
    QString     strRefKey;      // 参考图参数键
    QString     strModelFileKey;   // 模型文件参数键（空 = 没有）
    bool        bOrigin = false;       // 有原点可设（模板页的「原点」可用）
    bool        bOriginLive = false;   // 原点是查找期键（BV 模型点：改了就生效）；假 = 原点进建模（形状匹配：要训练）
    QStringList lstCounters;    // 训练集类的计数器键（「加一帧」「文件夹训练」「完成」「清空」）
    QString     strFolderKey;   // 训练集类的训练文件夹键 / 交付包类的交付包目录键
};

// 20261011 ZJH 模板制作页的图上工具（Q2c-T10 从页面控制器挪来：训练统一入口的路由判定也要用）。
// 数值是页面按钮组的编号，前三个不动；负区域排最后
// 20261026 ZJH P2-t5：擦边（点模型轮廓去掉那一段）排在负区域后面
enum class TplTool { Box, Mask, Origin, Clutter, Erase };

// 20261011 ZJH 工具类型 → 训练方式。已知类型查表；没登记的按规格推
TrainKind trainKindOf(const QString& strType, const QVector<abi::ParamSpec>& specs);
// 20261011 ZJH 工具类型 → 键集（只含规格里真有的键；None 交回空）
TrainKeys trainKeysOf(const QString& strType, const QVector<abi::ParamSpec>& specs);
// 20261011 ZJH Q2c-T10 训练统一入口（设计 §8）的三处路由判定，宿主接了模板制作页时才用：
// 属性面板按钮（strKey：train / editMask / editClutter）→ 模板页的哪个工具（不转 = 空）
std::optional<TplTool> templateToolForButton(const QString& strKey, TrainKind eKind, bool bTransferLocked);
// 卡片双击（bTrained：节点训练过没有）→ 模板页的哪个工具（不转 = 空）
std::optional<TplTool> templateToolForCard(TrainKind eKind, bool bTrained, bool bTransferLocked);
// 工作台框选条不再列的区域键（模型框只在模板页画；搜索区照旧）
QStringList templatePageRoiKeys(TrainKind eKind, const TrainKeys& keys, bool bTransferLocked);

// 20261011 ZJH 训练方式的显示名（「模板」「BV 模板」「训练集」「交付包」；None 空串）
QString trainKindText(TrainKind eKind);

}   // namespace quartz::ui
