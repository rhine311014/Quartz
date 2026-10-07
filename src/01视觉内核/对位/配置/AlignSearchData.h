#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：一个品种的上次搜索结果缓存——recipes/align/<BV工位>/search/NNN.json 的数据模型。
//
// 对应 BV 的 Jobs\NNN\SearchData.xml（04 §5.5、07 §6.4、S-SNP-10）：目标 / 对象各 N 个结果槽，每槽带
// PlatAxisPos（拍照时的平台轴位 = 轴位槽）、CamAxisPos、CamAxisPlatformAxisPos、ImagePos{Valid、主点、角度、4 个辅助点}。
// Quartz 另记一项 BV 没有的：**成功的候补模板号**（引擎「上次成功候补号」，候补搜索从它开始，重启后不丢）。
// 扩展节点 ProducetMultiExTarget<e>、多目标 MutiTargetResult<j>、贴合轴节点（P2+）原样留在 extra。
// 20261006 ZJH P2-2a：扩展节点与多目标节点改成有类型的 vecEx / vecMultiTarget（引擎拍照写当前槽、对位前按槽装载，S-SNP-13）；贴合轴仍在 extra。
//
// 为什么要落盘：「目标拍过一次后，只发 FOBJ → 对位」的现场节拍依赖它——切品种或重启后从这里恢复 OK 状态（含 Valid，C-04）。
// 写入时机由引擎决定（拍照指令只在非自动对位或自动对位第 1 轮落盘、对位成功清状态后再写一次，S-RT-11），本类只管数据。
// ============================================================================
#include "AlignDataFile.h"   // AlignStoreShape
#include "AlignTypes.h"      // Axis3、Vec2、CoordPos
#include <QJsonObject>       // extra 与 JSON 读写
#include <QString>           // 报错
#include <QVector>           // 结果槽

namespace quartz::align {

// 20261005 ZJH 一个结果槽（TargetResult<i> / ObjectResult<i>）
struct AlignSearchSlot {
    bool bValid = false;        // 20261005 ZJH ImagePos.Valid：这个槽有没有有效结果（恢复后就是 OK 状态）
    CoordPos coord;             // 20261005 ZJH ImagePos 的 ImageX/Y/D 与 ImageAuxiliaryX/Y/D0..3（像素与度）
    Axis3 axisPlatform;         // 20261005 ZJH PlatAxisPos{PosX, PosY, PosD}：拍照时的平台轴位（轴位槽）
    Vec2 vCamAxis;              // 20261005 ZJH CamAxisPos{PosX, PosY}（相机随轴时用，P6）
    Vec2 vCamAxisPlatform;      // 20261005 ZJH CamAxisPlatformAxisPos{PosX, PosY}（P6）
    int nCandidate = 0;         // 20261005 ZJH Quartz 补充：这次成功用的模板号 j（0 = 基准 M0，1..4 = 候补）
    QJsonObject extra;          // 20261005 ZJH 未知键
};

// 20261006 ZJH P2-2a：一个多标定扩展号 e 的结果槽（BV SearchData.xml 的 ProducetMultiExTarget<e> / ProducetMultiExObject<e>，原拼写；
// 内存里是 m_vmpTarget/ObjectMarkImagePos_MultiEx[e] 与 m_vvpTarget/ObjectPlatformAxisPos_MultiEx[e][i]）。
// 对象槽的 axisPlatform 存的是每轮都写的「交给对位库的」轴位（BV SetTempObjectPlatformAxisPos_MultiEx 每轮都调），不是首轮 Temp 槽
struct AlignSearchExSlots {
    QVector<AlignSearchSlot> vecTarget;   // 20261006 ZJH 目标结果槽（N 个）
    QVector<AlignSearchSlot> vecObject;   // 20261006 ZJH 对象结果槽（N 个）
};

// 20261006 ZJH P2-2a：一个多目标槽 k（BV MutiTargetResult<k>：TargetResult<i>{PlatAxisPos, ImagePos} + TargetResultOK；没有相机轴位）
struct AlignSearchMultiTarget {
    bool bOk = false;                     // 20261006 ZJH TargetResultOK（m_vbMutiTargetMarkOK[k]）：这一组目标拍好没有
    QVector<AlignSearchSlot> vecTarget;   // 20261006 ZJH 目标结果槽（N 个；像点 + Valid + 轴位）
};

// 20261005 ZJH 一个品种的 SearchData（search/NNN.json 整个文件）
struct AlignSearchData {
    QVector<AlignSearchSlot> vecTarget;   // 20261005 ZJH 目标结果槽（N 个）
    QVector<AlignSearchSlot> vecObject;   // 20261005 ZJH 对象结果槽（N 个）
    // 20261006 ZJH P2-2a：扩展槽（启用多标定扩展时 1 + 扩展数 组；没启用为空）与多目标槽（启用多目标时 8 组；没启用为空）。
    // 两个键缺失 = 空（P2-2a 以前的文件照读），空表不写出（老文件存一次逐字不变）
    QVector<AlignSearchExSlots> vecEx;               // 20261006 ZJH 扩展槽（下标 = 扩展号 e）
    QVector<AlignSearchMultiTarget> vecMultiTarget;  // 20261006 ZJH 多目标槽（下标 = 多目标号 k，≤ 8）
    QJsonObject extra;                    // 20261005 ZJH 顶层未知键（贴合轴节点等）

    // 20261005 ZJH 按形状建一份空缓存（两侧各 N 个槽，全部 Valid=false）
    static AlignSearchData makeDefault(const AlignStoreShape& shape);
    // 20261005 ZJH 解析整个文件（含文件头）。类型 / 范围 / 长度不对点名报错，*pOut 只在成功时改写
    static bool fromJson(const QJsonObject& o, AlignSearchData* pOut, QString* pErr);
    // 20261005 ZJH 写出整个文件（含文件头）
    QJsonObject toJson() const;
    // 20261005 ZJH 形状是否与工位一致（两侧各 N 个槽）；不一致返回假并说明。
    // 20261006 ZJH P2-2a：扩展槽与多目标槽里每一侧也必须恰好 N 个槽（组数不在这里核：组数随平台选项变，由引擎装载时按选项取舍）
    bool matchesShape(const AlignStoreShape& shape, QString* pErr) const;
};

}  // namespace quartz::align
