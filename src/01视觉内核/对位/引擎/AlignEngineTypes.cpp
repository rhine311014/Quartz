// 20261005 ZJH BetterVision 对位复刻 P1-4（B 阶段）：引擎公共类型的实现——内部错误码的说明文字（接口说明见 AlignEngineTypes.h）
#include "AlignEngineTypes.h"
#include <QCoreApplication>   // QCoreApplication::translate：状态栏文字在产生处翻译

namespace quartz::align {

// 20261031 ZJH 内部错误码转状态栏说明文字，在产生处翻译
QString alignErrCodeText(AlignErrCode eCode) {
    // 20261005 ZJH 说明文字取 BV 状态栏 / 错误码注释的意思（VisionAlignErrCode.h），不追求逐字一致；枚举全覆盖、不写 default
    switch (eCode) {
        // 20261031 ZJH 错误码 0：指令执行成功
        case AlignErrCode::Ok:                                return QCoreApplication::translate("AlignEngine", "成功");
        case AlignErrCode::PlatformPosNumError:               return QCoreApplication::translate("AlignEngine", "平台位置数错误");   // 20261006 ZJH P2-2b 评审 m6
        // 20261031 ZJH 错误码 2000：品种号越界
        case AlignErrCode::ProductIndexOutOfRange:            return QCoreApplication::translate("AlignEngine", "品种号超出范围");
        // 20261031 ZJH 错误码 2001：品种为空
        case AlignErrCode::ProductDataNull:                   return QCoreApplication::translate("AlignEngine", "品种数据为空");
        // 20261031 ZJH 错误码 2006：品种带了当前不支持的功能
        case AlignErrCode::ProductDataErr:                    return QCoreApplication::translate("AlignEngine", "品种数据异常");
        // 20261031 ZJH 错误码 2007：品种写盘失败
        case AlignErrCode::SaveProductDataFail:               return QCoreApplication::translate("AlignEngine", "品种保存失败");
        // 20261031 ZJH 错误码 2008：补偿号越界
        case AlignErrCode::AlignOffsetIndexErr:               return QCoreApplication::translate("AlignEngine", "补偿号错误");
        // 20261031 ZJH 错误码 2009：读产品尺寸时尺寸为空
        case AlignErrCode::ProductSizeNull:                   return QCoreApplication::translate("AlignEngine", "产品尺寸为空");
        // 20261031 ZJH 错误码 2003：产品标定信息为空
        case AlignErrCode::CalibDataNull:                     return QCoreApplication::translate("AlignEngine", "标定信息为空");
        // 20261031 ZJH 错误码 2004：取不到标定参数
        case AlignErrCode::CalibParamNull:                    return QCoreApplication::translate("AlignEngine", "标定参数获取失败");
        // 20261031 ZJH 错误码 2005：标定槽号越界
        case AlignErrCode::CalibIndexErr:                     return QCoreApplication::translate("AlignEngine", "标定索引错误");
        // 20261031 ZJH 错误码 2010：位置没映射对象定位节点
        case AlignErrCode::ObjectSearchToolInvalid:           return QCoreApplication::translate("AlignEngine", "对象定位工具无效");
        // 20261031 ZJH 错误码 2011：位置没映射目标定位节点
        case AlignErrCode::TargetSearchToolInvalid:           return QCoreApplication::translate("AlignEngine", "目标定位工具无效");
        // 20261031 ZJH 错误码 2015：位置没映射标定定位节点
        case AlignErrCode::CalibSearchToolInvalid:            return QCoreApplication::translate("AlignEngine", "标定定位工具无效");
        // 20261031 ZJH 错误码 2016：大品种号越界
        case AlignErrCode::ProductIndexFaOutOfRange:          return QCoreApplication::translate("AlignEngine", "大品种号超出范围");
        // 20261031 ZJH 错误码 2017：小品种号越界
        case AlignErrCode::ProductIndexChdOutOfRange:         return QCoreApplication::translate("AlignEngine", "小品种号超出范围");
        // 20261031 ZJH 错误码 2018：全局品种号越界
        case AlignErrCode::ProductIndexAllOutOfRange:         return QCoreApplication::translate("AlignEngine", "全部品种号超出范围");
        // 20261031 ZJH 错误码 2019：新建品种失败
        case AlignErrCode::ProductNewFailed:                  return QCoreApplication::translate("AlignEngine", "新建品种失败");
        // 20261031 ZJH 错误码 2020：大品种清空失败
        case AlignErrCode::ProductEmptyFailed:                return QCoreApplication::translate("AlignEngine", "大品种清空失败");
        // 20261031 ZJH 错误码 2021：小品种清空失败，小品种复制失败也借用
        case AlignErrCode::ProductChdEmptyFailed:             return QCoreApplication::translate("AlignEngine", "小品种清空失败");
        // 20261031 ZJH 错误码 2022：品种复制失败
        case AlignErrCode::ProductCopyFailed:                 return QCoreApplication::translate("AlignEngine", "品种复制失败");
        // 20261031 ZJH 错误码 2023：品种名长度越界
        case AlignErrCode::ProductNameLengthOutOfRange:       return QCoreApplication::translate("AlignEngine", "品种名长度超出范围");
        // 20261031 ZJH 错误码 2024：对象尺寸复核超差
        case AlignErrCode::ObjectProductSizeWarn:             return QCoreApplication::translate("AlignEngine", "对象产品尺寸超差");
        // 20261031 ZJH 错误码 2025：目标尺寸复核超差
        case AlignErrCode::TargetProductSizeWarn:             return QCoreApplication::translate("AlignEngine", "目标产品尺寸超差");
        // 20261031 ZJH 错误码 2026：对象角度复核超差
        case AlignErrCode::ObjectProductAngleWarn:            return QCoreApplication::translate("AlignEngine", "对象产品角度超差");
        // 20261031 ZJH 错误码 2027：目标角度复核超差
        case AlignErrCode::TargetProductAngleWarn:            return QCoreApplication::translate("AlignEngine", "目标产品角度超差");
        // 20261031 ZJH 错误码 2028：对象偏离图像中心超出图像
        case AlignErrCode::ObjectImageSizeWarn:               return QCoreApplication::translate("AlignEngine", "对象相对图像中心的偏差超出图像");
        // 20261031 ZJH 错误码 2029：像点落在图像之外
        case AlignErrCode::TargetImageSizeWarn:               return QCoreApplication::translate("AlignEngine", "像点超出图像");
        // 20261031 ZJH 错误码 2030：目标偏离图像中心超出图像
        case AlignErrCode::ImageCenterSizeWarn:               return QCoreApplication::translate("AlignEngine", "目标相对图像中心的偏差超出图像");
        // 20261031 ZJH 错误码 2032：定位失败，日志里附位置
        case AlignErrCode::SearchToolSearchFailed:            return QCoreApplication::translate("AlignEngine", "定位失败");
        // 20261031 ZJH 错误码 2033：标定走位后定位失败
        case AlignErrCode::CalibSearchErr:                    return QCoreApplication::translate("AlignEngine", "标定定位失败");
        // 20261031 ZJH 错误码 2036：虚拟对象示教失败
        case AlignErrCode::SetVirtualAlnFail:                 return QCoreApplication::translate("AlignEngine", "设置虚拟 Mark 失败");
        // 20261031 ZJH 错误码 3000：相机没在采集
        case AlignErrCode::CameraNotGrab:                     return QCoreApplication::translate("AlignEngine", "相机未在采集");
        // 20261031 ZJH 错误码 3001：采集超时，附未到图的位置
        case AlignErrCode::CameraGrabTimeOut:                 return QCoreApplication::translate("AlignEngine", "相机采集超时");
        // 20261031 ZJH 错误码 3002：相机掉线
        case AlignErrCode::CameraOffline:                     return QCoreApplication::translate("AlignEngine", "相机掉线");
        // 20261031 ZJH 错误码 3003：采集失败
        case AlignErrCode::CameraGrabFailed:                  return QCoreApplication::translate("AlignEngine", "相机采集失败");
        // 20261031 ZJH 错误码 3010：曝光设置失败，只报警不中止
        case AlignErrCode::CameraExposureSetParamErr:         return QCoreApplication::translate("AlignEngine", "相机曝光设置失败");
        // 20261031 ZJH 错误码 4000：轴位缓存为空，取不到轴位
        case AlignErrCode::CommGetAxisPosIsNull:              return QCoreApplication::translate("AlignEngine", "获取平台轴位失败（缓存为空）");
        // 20261031 ZJH 错误码 4001：链路不通，发送失败
        case AlignErrCode::CommSendDataErr:                   return QCoreApplication::translate("AlignEngine", "通信发送失败");
        // 20261031 ZJH 错误码 4004：等应答超时
        case AlignErrCode::CommRecvDataTimeOut:               return QCoreApplication::translate("AlignEngine", "通信接收超时");
        // 20261031 ZJH 错误码 4005：寄存器打包失败，如整数化越界
        case AlignErrCode::CommProRegPackErr:                 return QCoreApplication::translate("AlignEngine", "寄存器数据打包失败");
        // 20261031 ZJH 错误码 4006：PLC 拒绝或应答不对
        case AlignErrCode::CommProRegAnalysizeReadDataErr:    return QCoreApplication::translate("AlignEngine", "寄存器读取数据解析失败");
        // 20261031 ZJH 错误码 4008：回复写不出去
        case AlignErrCode::CommProRegAnalysizeWriteResultErr: return QCoreApplication::translate("AlignEngine", "寄存器写入失败");
        // 20261031 ZJH 错误码 4021：跨 PC 读回的目标位置号不在后半
        case AlignErrCode::GetTargetMarkPlatformPosIndexErr:  return QCoreApplication::translate("AlignEngine", "接收的远程目标位置号不正确");
        // 20261031 ZJH 错误码 5000：指令参数不正确
        case AlignErrCode::CmdParamIsError:                   return QCoreApplication::translate("AlignEngine", "指令参数错误");
        // 20261031 ZJH 错误码 5001：指令不存在、未实现或握手失败
        case AlignErrCode::CmdCommCommandUnknow:              return QCoreApplication::translate("AlignEngine", "通信指令不存在");
        // 20261031 ZJH 错误码 6000：没开全局靶标标定
        case AlignErrCode::CalibWholeDmcodeFailed:            return QCoreApplication::translate("AlignEngine", "未开启全局靶标标定");
        // 20261031 ZJH 错误码 6004：标定计算失败
        case AlignErrCode::CalibExecuteFailed:                return QCoreApplication::translate("AlignEngine", "标定计算失败");
        // 20261031 ZJH 错误码 6008：关联模板没开
        case AlignErrCode::CalibTargetMarkEnable:             return QCoreApplication::translate("AlignEngine", "关联模板未开启");
        // 20261031 ZJH 错误码 6005：求精走位个数不是 3
        case AlignErrCode::CalibPlatformRefineMovePosErr:     return QCoreApplication::translate("AlignEngine", "求精需移动轴位置数量错误");
        // 20261031 ZJH 错误码 6011：标定走位生成失败或个数不对
        case AlignErrCode::GetCalibPlatformAxisMovePosFailed: return QCoreApplication::translate("AlignEngine", "获取标定时平台各轴的移动位置失败");
        // 20261031 ZJH 错误码 6012：对象基准位计算失败
        case AlignErrCode::ExecuteCalibrateForObjectBenchFailed: return QCoreApplication::translate("AlignEngine", "执行对象标准基准计算失败");
        // 20261031 ZJH 错误码 6013：标定自动拷贝失败
        case AlignErrCode::CalibCopyPosDataErr:               return QCoreApplication::translate("AlignEngine", "标定拷贝位置数据错误");
        // 20261031 ZJH 错误码 7000：目标没定位成功
        case AlignErrCode::TargetSearchErr:                   return QCoreApplication::translate("AlignEngine", "目标未定位成功");
        // 20261031 ZJH 错误码 7001：对象没定位成功
        case AlignErrCode::ObjectSearchErr:                   return QCoreApplication::translate("AlignEngine", "对象未定位成功");
        // 20261031 ZJH 错误码 7002：偏差超限，不下发运动
        case AlignErrCode::PlatformMoveOverFlow:              return QCoreApplication::translate("AlignEngine", "平台移动量超限");
        // 20261031 ZJH 错误码 7100：对位库报标定结果为空
        case AlignErrCode::AlignCalibEmpty:                   return QCoreApplication::translate("AlignEngine", "标定结果为空");
        // 20261031 ZJH 错误码 7101：对位库报标定信息无效
        case AlignErrCode::AlignCalibInvalid:                 return QCoreApplication::translate("AlignEngine", "标定信息无效");
        // 20261031 ZJH 错误码 7102：对象图像定位没有全部成功
        case AlignErrCode::AlignObjectImageNotOk:             return QCoreApplication::translate("AlignEngine", "对象图像坐标定位失败");
        // 20261031 ZJH 错误码 7103：目标图像定位没有全部成功
        case AlignErrCode::AlignTargetImageNotOk:             return QCoreApplication::translate("AlignEngine", "目标图像坐标定位失败");
        // 20261031 ZJH 错误码 7104：对象平台坐标算不出
        case AlignErrCode::AlignObjectPlatformFailed:         return QCoreApplication::translate("AlignEngine", "对象平台坐标计算失败");
        // 20261031 ZJH 错误码 7105：对象重构点算不出
        case AlignErrCode::AlignObjectRestructFailed:         return QCoreApplication::translate("AlignEngine", "对象平台坐标重构点计算失败");
        // 20261031 ZJH 错误码 7106：对象补偿算不出
        case AlignErrCode::AlignObjectOffsetFailed:           return QCoreApplication::translate("AlignEngine", "对象补偿计算失败");
        // 20261031 ZJH 错误码 7107：目标平台坐标算不出
        case AlignErrCode::AlignTargetPlatformFailed:         return QCoreApplication::translate("AlignEngine", "目标平台坐标计算失败");
        // 20261031 ZJH 错误码 7108：目标重构点算不出
        case AlignErrCode::AlignTargetRestructFailed:         return QCoreApplication::translate("AlignEngine", "目标平台坐标重构点计算失败");
        // 20261031 ZJH 错误码 7109：平台偏差算不出
        case AlignErrCode::AlignDeviationFailed:              return QCoreApplication::translate("AlignEngine", "平台偏差计算失败");
        // 20261031 ZJH 错误码 8002：精度设置里有非正值
        case AlignErrCode::AlignPrecisionIsNegative:          return QCoreApplication::translate("AlignEngine", "对位精度不是正数");
        // 20261031 ZJH 错误码 8003：最多对位次数越界
        case AlignErrCode::SetAlignerMaxTimeFail:             return QCoreApplication::translate("AlignEngine", "设置最多对位次数失败");
        // 20261031 ZJH 错误码 8005：补偿超上限
        case AlignErrCode::BeyondAlignOffSetRange:            return QCoreApplication::translate("AlignEngine", "补偿超出上限");
        // 20261031 ZJH 错误码 8006：设置补偿或精度失败
        case AlignErrCode::SetAlignOffSetFail:                return QCoreApplication::translate("AlignEngine", "设置补偿失败");
        // 20261031 ZJH 错误码 8014：目标固定补偿功能没开
        case AlignErrCode::TargetFixOffsetError:              return QCoreApplication::translate("AlignEngine", "目标补偿功能未开启");
        // 20261031 ZJH 错误码 8015：Mark 平台坐标换算失败
        case AlignErrCode::GetIsMarkPlatformPosError:         return QCoreApplication::translate("AlignEngine", "Mark 平台坐标无效");
        // 20261031 ZJH 错误码 8016：闭环对位次数用尽仍未达精度
        case AlignErrCode::MulAlignNumOver:                   return QCoreApplication::translate("AlignEngine", "限定次数内未达到对位精度");
        // 20261031 ZJH 错误码 9100：停止运行打断了这条指令
        case AlignErrCode::EngineStopped:                     return QCoreApplication::translate("AlignEngine", "停止运行，指令中断");
        // 20261031 ZJH 错误码 9101：当前阶段不做的分支
        case AlignErrCode::AlignNotImplemented:               return QCoreApplication::translate("AlignEngine", "功能尚未实现");
        // 20261031 ZJH 错误码 9102：手动选点取消、超时或界面没接上
        case AlignErrCode::ManualPickFailed:                  return QCoreApplication::translate("AlignEngine", "手动选点没有完成");
    }
    return QString();   // 20261005 ZJH 兜底（已全覆盖）
}

// 20261031 ZJH 对位库错误号转内部错误码，负 1 到负 10 依次对应 7100 到 7109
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

// 20261031 ZJH 算某个位置的定位节点要带回哪些辅助点，按位返回
int alignAuxMaskAt(const AlignLayout& layout, const AlignSolveParam& solve, int nPos) {
    const int nPairs = alignPairCount(layout);   // 20261006 ZJH 每侧点数（形态无效为 0）
    // 20261006 ZJH 形态无效或位置越界：什么都不要
    if (nPairs <= 0 || nPos < 0 || nPos >= layout.nMarkNum) {
        return 0;  // 20261031 ZJH 无效时返回空掩码
    }
    const int k = nPos % nPairs;                         // 20261006 ZJH 每侧下标（分离时对象 [0,n)、目标 [n,2n) 都映射到 0..n−1；不分离 N = n）
    const bool bRestruct = isRestructRequired(layout, solve);   // 20261006 ZJH 这个方式要做辅助点重构（与对位计算同一判定）
    constexpr int kAux01 = kAlignAuxMask0 | kAlignAuxMask1;     // 20261006 ZJH 重构 / 辅助边要的一对
    int nMask = 0;                                       // 20261006 ZJH 结果
    // 20261006 ZJH 2v2（N=2 不分离 / N=4 分离）
    if (nPairs == 2) {
        // 20261006 ZJH 方式 7/8：两点都重构，公共边 + 侧边各用一个辅助点（02 §2.5.4）
        if (bRestruct) {
            nMask |= kAux01;  // 20261031 ZJH 要 aux0 与 aux1
        }
        // 20261006 ZJH 方式 3：位置取 P0、角取下标 1 的辅助边 aux0→aux1；方式 4：位置取 P1、角取下标 0 的辅助边（位姿与补偿用位姿同口径）
        if (solve.e2v2 == Align2v2Mode::MainPosP1AuxL2 && k == 1) {
            nMask |= kAux01;  // 20261031 ZJH 方式 3 的下标 1 要辅助边
        }
        // 20261031 ZJH 方式 4：下标 0 要辅助边
        if (solve.e2v2 == Align2v2Mode::AuxL1MainPosP2 && k == 0) {
            nMask |= kAux01;  // 20261031 ZJH 要 aux0 与 aux1
        }
        // 20261006 ZJH 方式 5/6：两条辅助边求交作位置，两个下标都要
        if (solve.e2v2 == Align2v2Mode::AuxL12L1 || solve.e2v2 == Align2v2Mode::AuxL12L2) {
            nMask |= kAux01;  // 20261031 ZJH 两条辅助边都要
        }
        return nMask;   // 20261006 ZJH 返回
    }
    // 20261006 ZJH 4v4（N=4 不分离 / N=8 分离）
    if (nPairs == 4) {
        // 20261006 ZJH 方式 1/3/9/11：四边重构，每个角都用 aux0（横边）与 aux1（竖边）
        if (bRestruct) {
            nMask |= kAux01;  // 20261031 ZJH 每个角都要 aux0 与 aux1
        }
        const int nMode = static_cast<int>(solve.e4v4);   // 20261006 ZJH 方式整数值
        // 20261006 ZJH 方式 8–11：权重解（与补偿用位姿）只取圆相机的 aux2，圆位置越出 0..3 按 0（BAT:39163-39165、27537 一带）
        if (nMode >= static_cast<int>(Align4v4Mode::MainPosOptimizeWeight) && nMode <= static_cast<int>(Align4v4Mode::AuxPosGeometryWeight)) {
            constexpr int k4v4CircleMax = 3;   // 20261006 ZJH 4v4 圆位置上限
            const int nCircle = (solve.nCirclePos >= 0 && solve.nCirclePos <= k4v4CircleMax) ? solve.nCirclePos : 0;   // 20261006 ZJH 圆所在下标
            if (k == nCircle) {            // 20261031 ZJH 本下标就是圆位置
                nMask |= kAlignAuxMask2;   // 20261006 ZJH 只有圆位置要圆心
            }
        }
        return nMask;   // 20261006 ZJH 返回
    }
    // 20261006 ZJH 5v5：只有分离 N=10 的方式 2/4 重构（isRestructRequired 已判），四个非圆位置建四条边；圆位置不在 0..4 时 BV 什么都不做
    if (nPairs == 5 && bRestruct) {
        constexpr int k5v5Points = 5;   // 20261006 ZJH 5v5 每侧点数
        // 20261006 ZJH 圆位置合法且不是本下标：要
        if (solve.nCirclePos >= 0 && solve.nCirclePos < k5v5Points && k != solve.nCirclePos) {
            nMask |= kAux01;            // 20261031 ZJH 要 aux0 与 aux1
        }
    }
    return nMask;   // 20261006 ZJH 1v1、3v3 与其余：0
}

// 20261031 ZJH 把所有位置的辅助点掩码按位或，得到整个品种要的辅助点
int alignAuxMaskAll(const AlignLayout& layout, const AlignSolveParam& solve) {
    int nMask = 0;   // 20261006 ZJH 按位或的结果
    // 20261006 ZJH 逐个位置合起来
    for (int p = 0; p < layout.nMarkNum; ++p) {
        nMask |= alignAuxMaskAt(layout, solve, p);  // 20261031 ZJH 并入本位置的掩码
    }
    return nMask;   // 20261006 ZJH 返回
}

// 20261031 ZJH 把辅助点掩码写成可读文字，如 aux0..aux2
QString alignAuxMaskText(int nMask) {
    constexpr int kAuxBits = 4;   // 20261006 ZJH 端口最多映射 aux0..aux3
    int nTop = -1;                // 20261006 ZJH 置位的最高位
    QStringList lst;              // 20261006 ZJH 逐个列出的名字
    // 20261006 ZJH 逐位看
    for (int k = 0; k < kAuxBits; ++k) {
        if ((nMask & (1 << k)) != 0) {                 // 20261031 ZJH 该位被置上
            nTop = k;                                  // 20261006 ZJH 记最高位
            lst << QStringLiteral("aux%1").arg(k);     // 20261006 ZJH 收名字
        }
    }
    // 20261006 ZJH 从 aux0 起连续两个以上：写成区间（与原来的文案一致）
    if (nTop >= 1 && nMask == ((1 << (nTop + 1)) - 1)) {
        return QStringLiteral("aux0..aux%1").arg(nTop);  // 20261031 ZJH 写成区间形式
    }
    return lst.join(QStringLiteral(", "));   // 20261006 ZJH 否则逐个列出（0 为空串）
}

}  // namespace quartz::align
