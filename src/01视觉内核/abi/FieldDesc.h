#pragma once
#include <QString>
namespace quartz::abi {
// 20260902 ZJH 算子输出自描述（spec §5.3）：清单与判定算子按它找字段，不猜
struct FieldDesc {
    QString strName;
    QString strDisplay;
    int     nType = 0;         // QMetaType::Type
    QString strUnit;
    bool    bMultiRow = false;
    // 20260928 ZJH ⑤a（abi v3，一图多件铺路；约定见架构 spec §5.3「多值约定」）：列表字段自描述。**尾部追加**，改布局即升 kAbiVersion。
    // nType 为 QVariantList 时，元素是什么（QMetaType）：Double / QString / QVariantMap（检查项、叠加）/ QVariantList（位姿六元组）。
    // 标量字段恒 0。判定「多值取法」的拾取器、引用体检按它分「数值列表」与「检查项 / 文本列表」
    int     nElemType = 0;
    // 20260928 ZJH ⑤a：平行列表的轴名。同一节点里轴名相同的列表同序，要么等长、要么为空（这一轮没产出），同一下标是同一个目标。
    // "instance" = 实例源（三个匹配）的逐实例列表，将来逐实例展开就沿这条轴；空 = 独立列表（载荷数组）。标量字段恒空
    QString strAxis;
};
}
