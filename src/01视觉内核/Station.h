#pragma once
#include "Flow.h"
#include "FrameQueue.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace quartz::vision {

// 20260903 ZJH 四种触发共用一条通路（spec §5.5）：Continuous/Hardware 帧到即跑，Software 软触发后带超时等帧，Comm 由 S3 的 CommTrigger 转成软触发
enum class TriggerMode { Continuous, Hardware, Software, Comm };
const char* triggerModeName(TriggerMode mode);
bool        triggerModeFromName(const QString& strName, TriggerMode* pOut);

// 20260903 ZJH 工位定义（spec §5.5）：名字、执行器（local 或 slave:<名字>）、相机列表、触发、队列、标定引用、流程；未知键保留
struct StationDef {
    QString     strName;
    QString     strExecutor = QStringLiteral("local");
    QStringList lstCameras;
    TriggerMode trigger = TriggerMode::Continuous;
    int         nTriggerTimeoutMs = 500;
    int         nQueueCapacity = kDefaultFrameQueueCapacity;
    qint64      nQueueMaxAgeMs = kDefaultFrameMaxAgeMs;
    QString     strCalibration;
    Flow        flow;
    QJsonObject extra;

    bool        fromJson(const QJsonObject& o, QString* pErr);   // 20260903 ZJH queue.policy 只认 DropOldest（v1）
    QJsonObject toJson() const;
};

}
