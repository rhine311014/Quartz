#pragma once
// 20260929 ZJH M9 C4b：设备窗口「相机」页右侧参数表的纯逻辑——列哪些参数、改动怎么分组、输入怎么吸附成合法值。
// 不碰任何部件，单测覆盖（TestDeviceModels.cpp）；窗口只负责把它画出来、把结果交给组合根给的钩子
#include "ICamera.h"   // vision::FeatureInfo

#include <QMap>
#include <QPair>
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20260929 ZJH 参数表的一项：GenICam 语义名 + 中文名
struct DeviceFeatureItem {
    QString strKey;     // 相机插件认的名字（海康插件有别名表，见 HikCamera.cpp::vendorNodeName）
    QString strLabel;   // 界面上的中文名
};

// 20260929 ZJH 设备页列出的参数，顺序即界面顺序：先成像（曝光、增益、帧率），再结构（像素格式、宽、高、偏移），最后传输（包大小）。
// 不列触发参数（归「工位」页）与只读诊断量
QVector<DeviceFeatureItem> deviceFeatureCatalog();

// 20260929 ZJH 参数表的一行
struct DeviceFeatureRow {
    QString             strKey;
    QString             strLabel;
    QString             strPlanValue;          // 方案里写的值（空 = 方案没写）
    bool                bHasInfo = false;      // 相机给了描述（没打开 / 1.0 插件 / 相机没有这个参数 = false）
    vision::FeatureInfo info;                  // 相机给的描述（当前值、范围、步长、枚举项、读写）
    bool                bStructural = false;   // 结构参数：改了要存方案后重建相机
    bool                bEditable = false;     // 相机说可写（access = rw）且不是触发参数
};

// 20260929 ZJH 用户填的新值按生效方式分两组；与方案值、相机当前值都一样的不进（等于没改）。数值按数比（"8000" 与 "8000.0" 相同）
struct FeatureEdits {
    QVector<QPair<QString, QString>> vecLive;         // 即时参数：在线直写 + 写回方案
    QVector<QPair<QString, QString>> vecStructural;   // 结构参数：写回方案后重建相机
};
FeatureEdits splitEdits(const QVector<DeviceFeatureRow>& rows, const QMap<QString, QString>& mapEdited);

// 20260929 ZJH 按描述把输入吸附成合法值：整数钳进范围、按步长取整（以下限为起点）；浮点只钳范围；枚举必须是其中一项；布尔规范成 true / false。
// 合法返回 true（*pValue 可能被改成吸附后的值，被改了 *pNote 说明改成了什么）；非法（不是数、不在枚举里）返回 false，*pNote 说为什么
bool snapToInfo(const vision::FeatureInfo& info, QString* pValue, QString* pNote);

}
