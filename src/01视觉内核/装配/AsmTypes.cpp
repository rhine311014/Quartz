// 20261010 ZJH Q1-1 公共枚举与文字
#include "AsmTypes.h"
#include <QCoreApplication>   // QCoreApplication::translate：界面文字过翻译

namespace quartz::assembly {

// 20261031 ZJH 动作的界面文字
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

// 20261031 ZJH 来源的界面文字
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

// 20261031 ZJH 错误码的界面文字
QString errText(AsmErr eErr) {
    // 20261010 ZJH 按错误码给界面文字（设计 §5.6）
    switch (eErr) {
    case AsmErr::None: return QCoreApplication::translate("AsmTypes", "无错误");                  // 20261010 ZJH 0
    case AsmErr::Busy: return QCoreApplication::translate("AsmTypes", "忙");                      // 20261010 ZJH 1
    case AsmErr::UnknownCommand: return QCoreApplication::translate("AsmTypes", "未知命令");      // 20261010 ZJH 2
    case AsmErr::ProductOutOfRange: return QCoreApplication::translate("AsmTypes", "品种号越界");  // 20261010 ZJH 3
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
    case AsmErr::NoReference: return QCoreApplication::translate("AsmTypes", "没设基准");             // 20261026 ZJH P2-g1 19
    case AsmErr::TemplateNotTrained: return QCoreApplication::translate("AsmTypes", "标定模板没训");  // 20261106 ZJH 现场简化 P4 20
    }
    return QString::number(static_cast<int>(eErr));   // 20261010 ZJH 越界整数：原样给数字
}

// 20261031 ZJH 拍照阶段的界面文字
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

// 20261014 ZJH Q10c-T3 拍照阶段的写法（方案格式，改名 = 改格式）
QString asmShotKey(AsmShot eShot) {
    switch (eShot) {  // 20261031 ZJH 按阶段给方案写法
    case AsmShot::Target: return QStringLiteral("target");     // 20261014 ZJH 0   i18n: skip（方案里的写法）
    case AsmShot::Object: return QStringLiteral("object");     // 20261014 ZJH 1   i18n: skip
    case AsmShot::Recheck: return QStringLiteral("recheck");   // 20261014 ZJH 2   i18n: skip
    case AsmShot::Calib: return QStringLiteral("calib");       // 20261014 ZJH 3   i18n: skip
    case AsmShot::Pick: return QStringLiteral("pick");         // 20261014 ZJH 4   i18n: skip
    }
    return QString::number(static_cast<int>(eShot));            // 20261014 ZJH 越界整数：原样给数字（反查认不得）
}

// 20261014 ZJH Q10c-T3 写法 → 拍照阶段（认不得 -1）
int asmShotOfKey(const QString& strKey) {
    for (int n = 0; n <= kAsmMaxShot; ++n) {                     // 20261014 ZJH 逐个阶段比写法
        if (asmShotKey(static_cast<AsmShot>(n)) == strKey) return n;  // 20261031 ZJH 写法对上就返回阶段号
    }
    return -1;                                                   // 20261014 ZJH 认不得
}

// 20261031 ZJH 安装方式的界面文字
QString mountText(AsmMount eMount) {
    // 20261014 ZJH Q10b-T3 安装方式文字（校验报错与界面共用）
    switch (eMount) {
    case AsmMount::Fixed: return QCoreApplication::translate("AsmTypes", "固定");          // 20261014 ZJH 固定在机架上
    case AsmMount::Follow: return QCoreApplication::translate("AsmTypes", "随动");         // 20261014 ZJH 只随 XY 平移
    case AsmMount::FollowRot: return QCoreApplication::translate("AsmTypes", "眼在手上");   // 20261014 ZJH 随 XY 也随转角
    }
    return QString::number(static_cast<int>(eMount));   // 20261014 ZJH 越界整数：原样给数字
}

// 20261031 ZJH 安装方式的悬停说明
QString mountTip(AsmMount eMount) {
    // 20261014 ZJH Q10b-T6 安装方式说明（向导与装配页的安装下拉共用）
    switch (eMount) {
    case AsmMount::Fixed:  // 20261031 ZJH 固定安装
        // 20261031 ZJH 固定安装的说明
        return QCoreApplication::translate("AsmTypes", "固定：相机装在机架上，平台带着对象 Mark 走；标定看对象位置（或标定点）");
    case AsmMount::Follow:  // 20261031 ZJH 随动安装
        // 20261014 ZJH Q10b 评审 A-I4 / B-M1：两个 Mark 要同一高度；拍照位姿不归视觉
        return QCoreApplication::translate("AsmTypes", "随动：相机装在 XY 运动部件上（随平台平移、不随转角，只用于 XYθ 平台）；标定九宫格看世界里固定的 Mark（标定点 / 目标 / 料），"
                                                       "D± 看随平台走的对象 Mark——两个 Mark 要在同一高度（或用远心镜头），否则旋转中心偏出去；拍照位姿由 PLC / 机器人程序走到，视觉只读拍照那一刻的轴位");
    case AsmMount::FollowRot:  // 20261031 ZJH 眼在手上
        // 20261031 ZJH 眼在手上的说明
        return QCoreApplication::translate("AsmTypes", "眼在手上：相机装在转台或机械手法兰上（随平台平移也随转角）；标定看世界里固定的 Mark（标定点 / 目标 / 料）；"
                                                       "拍照位姿由 PLC / 机器人程序走到，视觉只读拍照那一刻的轴位");
    }
    return QString();   // 20261014 ZJH 越界整数
}

// 20261031 ZJH 安装方式转成方案写法
QString asmMountKey(AsmMount eMount) {
    // 20261014 ZJH Q10b-T3 方案 / 标定文件里的写法（改名 = 改格式）
    switch (eMount) {
    case AsmMount::Fixed: return QStringLiteral("fixed");           // 20261014 ZJH 固定
    case AsmMount::Follow: return QStringLiteral("follow");         // 20261014 ZJH 随动（只随 XY）
    case AsmMount::FollowRot: return QStringLiteral("followRot");   // 20261014 ZJH 眼在手上
    }
    return QStringLiteral("fixed");   // 20261014 ZJH 越界整数（读入只认三种，到不了这里）
}

// 20261031 ZJH 方案写法转成安装方式，认不得返回假且不写输出
bool asmMountFromKey(const QString& strKey, AsmMount* pOut) {
    AsmMount e = AsmMount::Fixed;   // 20261014 ZJH 认出来的安装方式
    // 20261014 ZJH 逐个比写法（大小写照原样：方案只由本程序写）
    if (strKey == QStringLiteral("fixed")) e = AsmMount::Fixed;
    else if (strKey == QStringLiteral("follow")) e = AsmMount::Follow;  // 20261031 ZJH 随动
    else if (strKey == QStringLiteral("followRot")) e = AsmMount::FollowRot;  // 20261031 ZJH 眼在手上
    else return false;              // 20261014 ZJH 认不得：不写输出
    if (pOut) *pOut = e;            // 20261014 ZJH 写出
    return true;                    // 20261014 ZJH 认得
}

// 20261031 ZJH 位置用途的界面文字
QString roleText(AsmRole eRole) {
    // 20261010 ZJH 用途文字（校验报错与界面共用）
    switch (eRole) {
    case AsmRole::Target: return QCoreApplication::translate("AsmTypes", "目标");   // 20261010 ZJH 目标
    case AsmRole::Object: return QCoreApplication::translate("AsmTypes", "对象");   // 20261010 ZJH 对象
    case AsmRole::Calib: return QCoreApplication::translate("AsmTypes", "标定点");   // 20261012 ZJH Q9b-T2 标定点
    case AsmRole::Part: return QCoreApplication::translate("AsmTypes", "料");       // 20261013 ZJH Q9c-T2 料
    case AsmRole::TargetRef: return QCoreApplication::translate("AsmTypes", "目标+对象");   // 20261026 ZJH P2-g1
    }
    return QString::number(static_cast<int>(eRole));   // 20261010 ZJH 越界整数
}

bool asmIsNgError(AsmErr eErr) {   // 20261018 ZJH 见头文件（原在 AsmPlcPoller.cpp 里，Q2a 评审 I4 加了卡槽判 NG）
    // 20261018 ZJH 返回真 = 工艺上不合格的四种（超限、闭环没收敛、复检超差、卡槽判 NG）；其余失败算出错
    return eErr == AsmErr::OverRun || eErr == AsmErr::NotConverged || eErr == AsmErr::RecheckOutOfTol || eErr == AsmErr::SlotNg;
}

// 20261031 ZJH 整数转动作：只认 1 到上限，认不得返回假
bool actionFromInt(int nValue, AsmAction* pOut) {
    // 20261010 ZJH 只认 1–5：0 是「无」、不是一个可以下发的动作；越界是 PLC 写错了。20261011 ZJH Q2a-T5 加 6 标定
    if (nValue < static_cast<int>(AsmAction::Target) || nValue > kAsmMaxAction) {   // 20261013 ZJH Q9c-T3 上限一处定
        return false;   // 20261010 ZJH 认不出：不写输出
    }
    if (pOut) *pOut = static_cast<AsmAction>(nValue);   // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 认得
}

// 20261031 ZJH 整数转来源：0 到 4 合法
bool sourceFromInt(int nValue, AsmSource* pOut) {
    // 20261010 ZJH 0–4 都合法（0 = 不明）
    if (nValue < static_cast<int>(AsmSource::Unknown) || nValue > static_cast<int>(AsmSource::Robot)) {
        return false;   // 20261010 ZJH 越界
    }
    if (pOut) *pOut = static_cast<AsmSource>(nValue);   // 20261010 ZJH 写出
    return true;   // 20261010 ZJH 认得
}

}   // namespace quartz::assembly
