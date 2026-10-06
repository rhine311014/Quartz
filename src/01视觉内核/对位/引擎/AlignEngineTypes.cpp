// 20261005 ZJH BetterVision 对位复刻 P1-4（B 阶段）：引擎公共类型的实现——内部错误码的说明文字（接口说明见 AlignEngineTypes.h）
#include "AlignEngineTypes.h"
#include <QCoreApplication>   // QCoreApplication::translate：状态栏文字在产生处翻译

namespace quartz::align {

QString alignErrCodeText(AlignErrCode eCode) {
    // 20261005 ZJH 说明文字取 BV 状态栏 / 错误码注释的意思（VisionAlignErrCode.h），不追求逐字一致；枚举全覆盖、不写 default
    switch (eCode) {
        case AlignErrCode::Ok:                                return QCoreApplication::translate("AlignEngine", "成功");
        case AlignErrCode::ProductIndexOutOfRange:            return QCoreApplication::translate("AlignEngine", "品种号超出范围");
        case AlignErrCode::ProductDataNull:                   return QCoreApplication::translate("AlignEngine", "品种数据为空");
        case AlignErrCode::ProductDataErr:                    return QCoreApplication::translate("AlignEngine", "品种数据异常");
        case AlignErrCode::SaveProductDataFail:               return QCoreApplication::translate("AlignEngine", "品种保存失败");
        case AlignErrCode::AlignOffsetIndexErr:               return QCoreApplication::translate("AlignEngine", "补偿号错误");
        case AlignErrCode::CalibDataNull:                     return QCoreApplication::translate("AlignEngine", "标定信息为空");
        case AlignErrCode::CalibParamNull:                    return QCoreApplication::translate("AlignEngine", "标定参数获取失败");
        case AlignErrCode::CalibIndexErr:                     return QCoreApplication::translate("AlignEngine", "标定索引错误");
        case AlignErrCode::ObjectSearchToolInvalid:           return QCoreApplication::translate("AlignEngine", "对象定位工具无效");
        case AlignErrCode::TargetSearchToolInvalid:           return QCoreApplication::translate("AlignEngine", "目标定位工具无效");
        case AlignErrCode::CalibSearchToolInvalid:            return QCoreApplication::translate("AlignEngine", "标定定位工具无效");
        case AlignErrCode::SearchToolSearchFailed:            return QCoreApplication::translate("AlignEngine", "定位失败");
        case AlignErrCode::CalibSearchErr:                    return QCoreApplication::translate("AlignEngine", "标定定位失败");
        case AlignErrCode::CameraNotGrab:                     return QCoreApplication::translate("AlignEngine", "相机未在采集");
        case AlignErrCode::CameraGrabTimeOut:                 return QCoreApplication::translate("AlignEngine", "相机采集超时");
        case AlignErrCode::CameraOffline:                     return QCoreApplication::translate("AlignEngine", "相机掉线");
        case AlignErrCode::CameraGrabFailed:                  return QCoreApplication::translate("AlignEngine", "相机采集失败");
        case AlignErrCode::CameraExposureSetParamErr:         return QCoreApplication::translate("AlignEngine", "相机曝光设置失败");
        case AlignErrCode::CommGetAxisPosIsNull:              return QCoreApplication::translate("AlignEngine", "获取平台轴位失败（缓存为空）");
        case AlignErrCode::CommSendDataErr:                   return QCoreApplication::translate("AlignEngine", "通信发送失败");
        case AlignErrCode::CommRecvDataTimeOut:               return QCoreApplication::translate("AlignEngine", "通信接收超时");
        case AlignErrCode::CommProRegPackErr:                 return QCoreApplication::translate("AlignEngine", "寄存器数据打包失败");
        case AlignErrCode::CommProRegAnalysizeReadDataErr:    return QCoreApplication::translate("AlignEngine", "寄存器读取数据解析失败");
        case AlignErrCode::CommProRegAnalysizeWriteResultErr: return QCoreApplication::translate("AlignEngine", "寄存器写入失败");
        case AlignErrCode::CmdParamIsError:                   return QCoreApplication::translate("AlignEngine", "指令参数错误");
        case AlignErrCode::CmdCommCommandUnknow:              return QCoreApplication::translate("AlignEngine", "通信指令不存在");
        case AlignErrCode::CalibWholeDmcodeFailed:            return QCoreApplication::translate("AlignEngine", "未开启全局靶标标定");
        case AlignErrCode::CalibExecuteFailed:                return QCoreApplication::translate("AlignEngine", "标定计算失败");
        case AlignErrCode::CalibTargetMarkEnable:             return QCoreApplication::translate("AlignEngine", "关联模板未开启");
        case AlignErrCode::CalibPlatformRefineMovePosErr:     return QCoreApplication::translate("AlignEngine", "求精需移动轴位置数量错误");
        case AlignErrCode::GetCalibPlatformAxisMovePosFailed: return QCoreApplication::translate("AlignEngine", "获取标定时平台各轴的移动位置失败");
        case AlignErrCode::ExecuteCalibrateForObjectBenchFailed: return QCoreApplication::translate("AlignEngine", "执行对象标准基准计算失败");
        case AlignErrCode::CalibCopyPosDataErr:               return QCoreApplication::translate("AlignEngine", "标定拷贝位置数据错误");
        case AlignErrCode::TargetSearchErr:                   return QCoreApplication::translate("AlignEngine", "目标未定位成功");
        case AlignErrCode::ObjectSearchErr:                   return QCoreApplication::translate("AlignEngine", "对象未定位成功");
        case AlignErrCode::PlatformMoveOverFlow:              return QCoreApplication::translate("AlignEngine", "平台移动量超限");
        case AlignErrCode::AlignCalibEmpty:                   return QCoreApplication::translate("AlignEngine", "标定结果为空");
        case AlignErrCode::AlignCalibInvalid:                 return QCoreApplication::translate("AlignEngine", "标定信息无效");
        case AlignErrCode::AlignObjectImageNotOk:             return QCoreApplication::translate("AlignEngine", "对象图像坐标定位失败");
        case AlignErrCode::AlignTargetImageNotOk:             return QCoreApplication::translate("AlignEngine", "目标图像坐标定位失败");
        case AlignErrCode::AlignObjectPlatformFailed:         return QCoreApplication::translate("AlignEngine", "对象平台坐标计算失败");
        case AlignErrCode::AlignObjectRestructFailed:         return QCoreApplication::translate("AlignEngine", "对象平台坐标重构点计算失败");
        case AlignErrCode::AlignObjectOffsetFailed:           return QCoreApplication::translate("AlignEngine", "对象补偿计算失败");
        case AlignErrCode::AlignTargetPlatformFailed:         return QCoreApplication::translate("AlignEngine", "目标平台坐标计算失败");
        case AlignErrCode::AlignTargetRestructFailed:         return QCoreApplication::translate("AlignEngine", "目标平台坐标重构点计算失败");
        case AlignErrCode::AlignDeviationFailed:              return QCoreApplication::translate("AlignEngine", "平台偏差计算失败");
        case AlignErrCode::AlignPrecisionIsNegative:          return QCoreApplication::translate("AlignEngine", "对位精度不是正数");
        case AlignErrCode::SetAlignerMaxTimeFail:             return QCoreApplication::translate("AlignEngine", "设置最多对位次数失败");
        case AlignErrCode::BeyondAlignOffSetRange:            return QCoreApplication::translate("AlignEngine", "补偿超出上限");
        case AlignErrCode::SetAlignOffSetFail:                return QCoreApplication::translate("AlignEngine", "设置补偿失败");
        case AlignErrCode::TargetFixOffsetError:              return QCoreApplication::translate("AlignEngine", "目标补偿功能未开启");
        case AlignErrCode::MulAlignNumOver:                   return QCoreApplication::translate("AlignEngine", "限定次数内未达到对位精度");
        case AlignErrCode::EngineStopped:                     return QCoreApplication::translate("AlignEngine", "停止运行，指令中断");
        case AlignErrCode::AlignNotImplemented:               return QCoreApplication::translate("AlignEngine", "功能尚未实现");
    }
    return QString();   // 20261005 ZJH 兜底（已全覆盖）
}

AlignErrCode alignErrCodeOf(AlignError eErr) {
    // 20261005 ZJH −1…−10 与 7100…7109 一一对应（S-PIX-10、BVA:54079）；枚举全覆盖、不写 default
    switch (eErr) {
        case AlignError::CalibEmpty:               return AlignErrCode::AlignCalibEmpty;             // 20261005 ZJH −1
        case AlignError::CalibInvalid:             return AlignErrCode::AlignCalibInvalid;           // 20261005 ZJH −2
        case AlignError::ObjectSearchNotAllOk:     return AlignErrCode::AlignObjectImageNotOk;       // 20261005 ZJH −3
        case AlignError::TargetSearchNotAllOk:     return AlignErrCode::AlignTargetImageNotOk;       // 20261005 ZJH −4
        case AlignError::ObjectPlatformCalcFailed: return AlignErrCode::AlignObjectPlatformFailed;   // 20261005 ZJH −5
        case AlignError::ObjectRestructFailed:     return AlignErrCode::AlignObjectRestructFailed;   // 20261005 ZJH −6
        case AlignError::ObjectOffsetFailed:       return AlignErrCode::AlignObjectOffsetFailed;     // 20261005 ZJH −7
        case AlignError::TargetPlatformCalcFailed: return AlignErrCode::AlignTargetPlatformFailed;   // 20261005 ZJH −8
        case AlignError::TargetRestructFailed:     return AlignErrCode::AlignTargetRestructFailed;   // 20261005 ZJH −9
        case AlignError::PlatformOffsetCalcFailed: return AlignErrCode::AlignDeviationFailed;        // 20261005 ZJH −10
        case AlignError::None:                     return AlignErrCode::AlignDeviationFailed;        // 20261005 ZJH 失败却没有错误号：按平台偏差计算失败记
    }
    return AlignErrCode::AlignDeviationFailed;   // 20261005 ZJH 兜底（已全覆盖）
}

int alignAuxPointsNeeded(const AlignLayout& layout, const AlignSolveParam& solve) {
    int nNeed = 0;   // 20261006 ZJH 要的辅助点个数（aux0..aux(n−1)）
    // 20261006 ZJH 要做辅助点重构（2v2 方式 7/8、4v4 方式 1/3/9/11、5v5 方式 2/4）：公共边用 aux0、侧边用 aux1（02 §2.5.4）
    if (isRestructRequired(layout, solve)) {
        nNeed = 2;
    }
    // 20261006 ZJH 4v4 方式 8–11：权重解的位姿取圆相机的 aux2（圆心，02 §2.7.1 表）——只在每侧 4 个点时生效
    if (alignPairCount(layout) == 4 && solve.e4v4 >= Align4v4Mode::MainPosOptimizeWeight && solve.e4v4 <= Align4v4Mode::AuxPosGeometryWeight) {
        nNeed = 3;
    }
    return nNeed;   // 20261006 ZJH 返回
}

}  // namespace quartz::align
