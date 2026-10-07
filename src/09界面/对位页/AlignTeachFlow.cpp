// 20261007 ZJH BetterVision 对位复刻 P2-5b：虚拟对象示教页的纯逻辑（说明见 AlignTeachFlow.h）
#include "AlignTeachFlow.h"

#include <QCoreApplication>   // QCoreApplication::translate：提示文字

namespace quartz::ui {

int alignTeachPositionCount(int nPositionNum, bool bSeparate) {
    if (nPositionNum <= 0) return 0;                  // 20261007 ZJH 没有位置
    return bSeparate ? nPositionNum / 2 : nPositionNum;   // 20261007 ZJH 分离只用对象侧
}

bool alignTeachManualAllowed(int nPositionNum, bool bSeparate) {
    return !bSeparate && nPositionNum == 2;           // 20261007 ZJH 只不分离 2 位置
}

namespace {

// 20261007 ZJH 表里第 i 项（越界按假：没取到的状态当「没有」）
bool at(const QVector<bool>& vec, int i) { return i >= 0 && i < vec.size() && vec.at(i); }

}  // namespace

QString alignTeachBlockReason(const AlignTeachContext& ctx, AlignTeachStep eStep, int nPos, bool bManualMode) {
    // 20261007 ZJH ① 引擎没跑：示教的每一步都在引擎线程上执行（拍照要相机与 PLC 轴位）
    if (!ctx.bEngineRunning) {
        return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "这个工位的对位引擎没在运行：示教要拍照、读轴位，先在「运行」页启动对位（产线要在跑）");
    }
    // 20261007 ZJH ② 品种没开虚拟对象 Mark：BV 运行页根本不显示「计算虚拟对象位置」按钮（GetVirtualObjectMarkEnable，ui-run-03 §2.3）
    if (!ctx.bProductKnown || !ctx.bProductVirtual) {
        return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "当前品种没有开启虚拟对象 Mark：在「品种」页打开后再示教");
    }
    const int nTeach = alignTeachPositionCount(ctx.nPositionNum, ctx.bSeparate);   // 20261007 ZJH 示教用的位置个数
    switch (eStep) {   // 20261007 ZJH 各步自己的闸（枚举全覆盖、不写 default）
        case AlignTeachStep::SnapObject:
            if (nPos < 0 || nPos >= nTeach) {   // 20261007 ZJH 位置越界（防御：页上只摆示教用的位置）
                return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "示教位置 %1 不在 1..%2").arg(nPos + 1).arg(nTeach);
            }
            if (!at(ctx.vecObjectNode, nPos)) {   // 20261007 ZJH 没映射对象定位节点（BV m_bValidObjectSearchTool 假）
                return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "位置 %1 没有映射对象 Mark 节点（「工位」页位置映射表）").arg(nPos + 1);
            }
            return QString();   // 20261007 ZJH 放行
        case AlignTeachStep::SnapVirtual:
            if (bManualMode) {   // 20261007 ZJH 手动输入模式：BV 两个「搜虚拟对象」按钮禁用
                return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "手动输入偏移模式下不搜虚拟对象（切回「在线搜索」）");
            }
            if (nPos < 0 || nPos >= nTeach) {   // 20261007 ZJH 位置越界
                return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "示教位置 %1 不在 1..%2").arg(nPos + 1).arg(nTeach);
            }
            if (!at(ctx.vecVirtualNode, nPos)) {   // 20261007 ZJH 没映射虚拟对象定位节点（BV m_bValidVirtualSearchTool 假）
                return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "位置 %1 没有映射虚拟对象 Mark 节点（「工位」页位置映射表）").arg(nPos + 1);
            }
            return QString();   // 20261007 ZJH 放行
        case AlignTeachStep::Compute:
        case AlignTeachStep::ComputeManual: {
            const bool bManual = eStep == AlignTeachStep::ComputeManual;   // 20261007 ZJH 手输偏移
            // 20261007 ZJH 手输只支持不分离 2 位置（引擎 CalculateObjectToVirtualMarkOffset_NoVirtualSearch）
            if (bManual && !alignTeachManualAllowed(ctx.nPositionNum, ctx.bSeparate)) {
                return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "手动输入偏移只支持不分离的 2 位置工位");
            }
            // 20261007 ZJH BV DlgCalcuVirtualObject.cpp:943-1038 前置条件：对象位置都搜成功；在线模式下虚拟位置也都要搜成功
            for (int k = 0; k < nTeach; ++k) {
                if (!at(ctx.vecObjectOk, k)) {
                    return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "对象位置 %1 还没有搜索成功：先「搜对象」").arg(k + 1);
                }
            }
            if (!bManual) {
                for (int k = 0; k < nTeach; ++k) {
                    if (!at(ctx.vecVirtualOk, k)) {
                        return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "虚拟对象位置 %1 还没有搜索成功：先「搜虚拟对象」").arg(k + 1);
                    }
                }
            }
            return QString();   // 20261007 ZJH 放行
        }
        case AlignTeachStep::Save:
            if (!ctx.bHasOffsets) {   // 20261007 ZJH BV 保存的是计算出来的 offs
                return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "先计算偏移再保存");
            }
            return QString();   // 20261007 ZJH 放行
    }
    return QString();   // 20261007 ZJH 不会到这里（枚举全覆盖）
}

QString alignTeachStepText(AlignTeachStep eStep, int nPos) {
    switch (eStep) {   // 20261007 ZJH 五步各自的名字
        case AlignTeachStep::SnapObject: return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "搜对象位置 %1").arg(nPos + 1);          // 20261007 ZJH 搜对象
        case AlignTeachStep::SnapVirtual: return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "搜虚拟对象位置 %1").arg(nPos + 1);     // 20261007 ZJH 搜虚拟对象
        case AlignTeachStep::Compute: return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "计算偏移");                              // 20261007 ZJH 计算
        case AlignTeachStep::ComputeManual: return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "按手输偏移计算");                  // 20261007 ZJH 手输计算
        case AlignTeachStep::Save: return QCoreApplication::translate("quartz::ui::AlignTeachFlow", "保存偏移");                                 // 20261007 ZJH 保存
    }
    return QString();   // 20261007 ZJH 不会到这里（枚举全覆盖）
}

}  // namespace quartz::ui
