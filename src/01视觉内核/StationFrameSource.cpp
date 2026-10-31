#include "StationFrameSource.h"

namespace quartz::vision {

namespace {
// 20260909 ZJH 与 ImageSourceParams::specs() 里 fps 那条声明保持同一组数字（缺省 10、范围 0.1–200）。
// 为什么这里要再钳一次而不是信任算子那边的 validate：本函数读的是**方案文件里原样的 params**（StationDef 是
// 纯数据结构，从没经过算子的两级 validate），手改过 JSON、或从别处导入的方案完全可能写出 fps=0 甚至负数。
// 0 fps 的后果是节拍器永不出帧——工位安静地不工作，现场只看得到"计数一直是 0"，是本项目最忌讳的那种失效
// （spec §2 原则 3）。两处数字将来若要改，改的是同一套现场语义，必须一起改
constexpr double kFpsDefault = 10.0;
constexpr double kFpsMin = 0.1;  // 20261031 ZJH 帧率下界，与算子参数声明一致
constexpr double kFpsMax = 200.0;  // 20261031 ZJH 帧率上界，与算子参数声明一致
}

// 20261031 ZJH 工位软触发时要戳哪几台相机：只对相机来源，去空去重
QStringList stationTriggerCameras(const StationDef& def) {
    if (frameSourceOf(def).kind != FrameSourceKind::Camera) return {};   // 20261026 ZJH 文件 / 文件夹 / 装配节拍：没有相机可戳
    QStringList lst;   // 20261026 ZJH 去空、去重后的相机（保持方案里的顺序：第一台是主帧）
    for (const QString& strCam : def.lstCameras) {                       // 20261031 ZJH 逐台过一遍方案里的相机
        if (!strCam.isEmpty() && !lst.contains(strCam)) lst << strCam;   // 20261031 ZJH 非空且没出现过才收
    }
    if (!def.vecCaptureSteps.isEmpty() && lst.size() > 1) lst = QStringList{lst.first()};   // 20261026 ZJH 多帧采集：只拍第一台（同装配器）
    return lst;   // 20261026 ZJH 交回
}

// 20261031 ZJH 看工位流程里的图像源节点，判定这个工位的帧从哪来
StationFrameSource frameSourceOf(const StationDef& def) {
    StationFrameSource out;   // 缺省即 Camera + 空节点名 + 10 fps，下面只在真找到图像源节点时改写
    // 20261010 ZJH Q1 装配工位（裁定 Q1-a）：自己不取图（拍照委托给位置工位），帧只是「这一轮开跑」的节拍。
    // 先于图像源判定：装配工位的流程里本来就不放图像源，放了也不按它取图
    if (isAssemblyStation(def)) {
        out.kind = FrameSourceKind::Tick;   // 20261010 ZJH 节拍
        return out;                         // 20261010 ZJH 不再看节点
    }
    for (const FlowNode& node : def.flow.nodes) {                      // 20261031 ZJH 按流程节点顺序找第一个图像源
        if (node.strType != QStringLiteral("ImageSource")) continue;   // 只认图像源节点，别的类型不参与判定
        out.strNode = node.strName;                                    // 点名是哪个节点决定的来源（日志/界面要说清楚）
        const QString strSource = node.params.value(QStringLiteral("source")).toString();  // 20261031 ZJH 图像源的来源键：file、folder 或 camera
        // 20260909 ZJH 只认 file/folder 两个键；缺键（U1-d 之前的老方案）、"camera"、以及任何拼错的值一律
        // 退回相机采集——与 ImageSourceParams::sourceFromKey 完全同一条规则。宁可多开一台相机（行为与从前一致），
        // 也不能因为一个拼错的枚举值就把相机关掉让工位彻底不出帧
        if (strSource == QStringLiteral("file")) out.kind = FrameSourceKind::File;
        else if (strSource == QStringLiteral("folder")) out.kind = FrameSourceKind::Folder;  // 20261031 ZJH 文件夹来源
        else return out;   // 相机采集：fps 对它没有意义，不必再读，直接带着节点名返回

        // 20260909 ZJH fps 只在文件/文件夹来源下有意义。toDouble() 对缺键/非数字都给 0，正好与"非法值"同一支处理
        const double dFps = node.params.value(QStringLiteral("fps")).toDouble();
        if (dFps <= 0.0) out.dFps = kFpsDefault;                 // 缺键、0、负数：退回缺省，绝不留下一个永不出帧的节拍器
        else if (dFps < kFpsMin) out.dFps = kFpsMin;             // 越界钳到边界（同 ParamSet::validate 对 Double 的既有语义）
        else if (dFps > kFpsMax) out.dFps = kFpsMax;             // 20261031 ZJH 高于上界钳到上界
        else out.dFps = dFps;  // 20261031 ZJH 范围内原样用
        return out;   // 取第一个图像源节点即定论，理由见头文件声明处注释
    }
    return out;   // 流程里一个图像源节点都没有：相机采集（与 U1-e 之前完全一致）
}

}
