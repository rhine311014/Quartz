// 20261010 ZJH Q1-1 公共枚举与文字
#include "AsmTypes.h"
#include <QCoreApplication>   // QCoreApplication::translate：界面文字过翻译

namespace quartz::assembly {

QString actionText(AsmAction eAction) {
    // 20261010 ZJH 按动作给界面文字；枚举 switch 不写 default（漏枚举值由 /w44062 报出来）
    switch (eAction) {
    case AsmAction::None: return QCoreApplication::translate("AsmTypes", "无");          // 20261010 ZJH 头节点缺省值
    case AsmAction::Target: return QCoreApplication::translate("AsmTypes", "拍目标");    // 20261010 ZJH 动作 1
    case AsmAction::Object: return QCoreApplication::translate("AsmTypes", "拍对象");    // 20261010 ZJH 动作 2
    case AsmAction::Compute: return QCoreApplication::translate("AsmTypes", "计算");     // 20261010 ZJH 动作 3
    case AsmAction::Recheck: return QCoreApplication::translate("AsmTypes", "复检");     // 20261010 ZJH 动作 4
    case AsmAction::Full: return QCoreApplication::translate("AsmTypes", "全流程");      // 20261010 ZJH 动作 5
    case AsmAction::Calibrate: return QCoreApplication::translate("AsmTypes", "标定");   // 20261011 ZJH 动作 6
    case AsmAction::PickTeach: return QCoreApplication::translate("AsmTypes", "拾取示教");   // 20261013 ZJH Q9c-T3 动作 7
    case AsmAction::Pick: return QCoreApplication::translate("AsmTypes", "拾取");            // 20261013 ZJH Q9c-T3 动作 8
    }
    return QString::number(static_cast<int>(eAction));   // 20261010 ZJH 越界整数（从 PLC 读来的坏值）：原样给数字
}

QString sourceText(AsmSource eSource) {
    // 20261010 ZJH 按来源给界面文字
    switch (eSource) {
    case AsmSource::Unknown: return QCoreApplication::translate("AsmTypes", "软触发");   // 20261010 ZJH 不经中枢直接跑的一轮
    case AsmSource::Manual: return QCoreApplication::translate("AsmTypes", "手动");      // 20261010 ZJH 界面按钮
    case AsmSource::Plc: return QCoreApplication::translate("AsmTypes", "PLC");          // 20261010 ZJH PLC 命令字
    case AsmSource::Io: return QCoreApplication::translate("AsmTypes", "IO");            // 20261010 ZJH IO 沿
    case AsmSource::Robot: return QCoreApplication::translate("AsmTypes", "机器人");     // 20261010 ZJH 机器人请求（Q9）
    }
    return QString::number(static_cast<int>(eSource));   // 20261010 ZJH 越界整数：原样给数字
}

QString errText(AsmErr eErr) {
    // 20261010 ZJH 按错误码给界面文字（设计 §5.6）
    switch (eErr) {
    case AsmErr::None: return QCoreApplication::translate("AsmTypes", "无错误");                  // 20261010 ZJH 0
    case AsmErr::Busy: return QCoreApplication::translate("AsmTypes", "忙");                      // 20261010 ZJH 1
    case AsmErr::UnknownCommand: return QCoreApplication::translate("AsmTypes", "未知命令");      // 20261010 ZJH 2
    case AsmErr::ProductOutOfRange: return QCoreApplication::translate("AsmTypes", "品种号越界"); // 20261010 ZJH 3
    case AsmErr::CaptureFailed: return QCoreApplication::translate("AsmTypes", "拍照失败");       // 20261010 ZJH 4
    case AsmErr::NoCalib: return QCoreApplication::translate("AsmTypes", "没有标定");             // 20261010 ZJH 5
    case AsmErr::MissingMarks: return QCoreApplication::translate("AsmTypes", "缺目标或对象");    // 20261010 ZJH 6
    case AsmErr::ComputeFailed: return QCoreApplication::translate("AsmTypes", "计算失败");       // 20261010 ZJH 7
    case AsmErr::OverRun: return QCoreApplication::translate("AsmTypes", "超限");                 // 20261010 ZJH 8
    case AsmErr::MotionTimeout: return QCoreApplication::translate("AsmTypes", "运动超时");       // 20261010 ZJH 9
    case AsmErr::NotConverged: return QCoreApplication::translate("AsmTypes", "闭环未收敛");      // 20261010 ZJH 10
    case AsmErr::RecheckOutOfTol: return QCoreApplication::translate("AsmTypes", "复检超差");     // 20261010 ZJH 11
    case AsmErr::Aborted: return QCoreApplication::translate("AsmTypes", "被中止");               // 20261010 ZJH 12
    case AsmErr::Config: return QCoreApplication::translate("AsmTypes", "配置错");                // 20261010 ZJH 13
    case AsmErr::CalibFailed: return QCoreApplication::translate("AsmTypes", "标定失败");         // 20261011 ZJH 14
    case AsmErr::SlotNg: return QCoreApplication::translate("AsmTypes", "卡槽判 NG");             // 20261011 ZJH Q2a-T9 15
    case AsmErr::SectionAbsent: return QCoreApplication::translate("AsmTypes", "工位没生成这一段");   // 20261011 ZJH Q2e 16
    case AsmErr::PickNotTaught: return QCoreApplication::translate("AsmTypes", "拾取没示教");         // 20261013 ZJH Q9c-T1 17
    case AsmErr::GripNotRecorded: return QCoreApplication::translate("AsmTypes", "没记抓取位");       // 20261013 ZJH Q9c 评审 A-I2 18
    }
    return QString::number(static_cast<int>(eErr));   // 20261010 ZJH 越界整数：原样给数字
}

QString shotText(AsmShot eShot) {
    // 20261011 ZJH Q2a-T9 拍照阶段文字（拍照阶段节点的输出与界面共用）
    switch (eShot) {
    case AsmShot::Target: return QCoreApplication::translate("AsmTypes", "拍目标");    // 20261011 ZJH 0
    case AsmShot::Object: return QCoreApplication::translate("AsmTypes", "拍对象");    // 20261011 ZJH 1
    case AsmShot::Recheck: return QCoreApplication::translate("AsmTypes", "复检");     // 20261011 ZJH 2
    case AsmShot::Calib: return QCoreApplication::translate("AsmTypes", "标定走位");   // 20261011 ZJH 3
    case AsmShot::Pick: return QCoreApplication::translate("AsmTypes", "拾取");        // 20261013 ZJH Q9c-T3 4
    }
    return QString::number(static_cast<int>(eShot));   // 20261011 ZJH 越界整数：原样给数字
}

QString roleText(AsmRole eRole) {
    // 20261010 ZJH 用途文字（校验报错与界面共用）
    switch (eRole) {
    case AsmRole::Target: return QCoreApplication::translate("AsmTypes", "目标");   // 20261010 ZJH 目标
    case AsmRole::Object: return QCoreApplication::translate("AsmTypes", "对象");   // 20261010 ZJH 对象
    case AsmRole::Calib: return QCoreApplication::translate("AsmTypes", "标定点");   // 20261012 ZJH Q9b-T2 标定点
    case AsmRole::Part: return QCoreApplication::translate("AsmTypes", "料");       // 20261013 ZJH Q9c-T2 料
    }
    return QString::number(static_cast<int>(eRole));   // 20261010 ZJH 越界整数
}

bool actionFromInt(int nValue, AsmAction* pOut) {
    // 20261010 ZJH 只认 1–5：0 是「无」、不是一个可以下发的动作；越界是 PLC 写错了。20261011 ZJH Q2a-T5 加 6 标定
    if (nValue < static_cast<int>(AsmAction::Target) || nValue > kAsmMaxAction) {   // 20261013 ZJH Q9c-T3 上限一处定
        return false;   // 20261010 ZJH 认不出：不写输出
    }
    if (pOut) *pOut = static_cast<AsmAction>(nValue);   // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 认得
}

bool sourceFromInt(int nValue, AsmSource* pOut) {
    // 20261010 ZJH 0–4 都合法（0 = 不明）
    if (nValue < static_cast<int>(AsmSource::Unknown) || nValue > static_cast<int>(AsmSource::Robot)) {
        return false;   // 20261010 ZJH 越界
    }
    if (pOut) *pOut = static_cast<AsmSource>(nValue);   // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 认得
}

}   // namespace quartz::assembly
