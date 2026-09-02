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
};
}
