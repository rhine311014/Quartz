#pragma once
// ============================================================================
// 20261105 ZJH P6-1（用户 11-05「模板 mark 只能用轮廓定位不能自己选择其他定位工具」）：拍照位置「定位方式」下拉的共用填法——
// Mark 卡、① 位置表、六步页 ① 表三处同一份：七种定位方式（形状 / 灰度 / 形变匹配、找圆、找矩形、找顶点、Blob 质心）、各自的悬停说明；
// 标定点只给三种匹配（标定走位时件在图里挪动，几何类的搜索区不跟着走，同 AssemblyDef::validate 的拒因）。
// 下拉的数据 = 定位方式键（assembly::kAsmLocator*，空 = 形状匹配），与方案存盘同一个值
// ============================================================================
#include <QString>

class QComboBox;   // 20261105 ZJH 要填的下拉

namespace quartz::ui {

// 20261105 ZJH 定位方式的显示名（空 = 「形状匹配」；认不得的原样交回）
QString asmLocatorText(const QString& strLocator);
// 20261105 ZJH 定位方式的悬停说明（什么时候选它、出不出角度、要不要训练）
QString asmLocatorTip(const QString& strLocator);
// 20261105 ZJH 往下拉里填定位方式（先清空）：bCalib = 标定点（只给三种匹配）；每项带悬停说明
void fillAsmLocatorCombo(QComboBox* pCombo, bool bCalib);
// 20261105 ZJH 下拉对到某个定位方式（不发信号由调用方自己挡）；下拉里没有这一项交回假、选第一项
bool selectAsmLocator(QComboBox* pCombo, const QString& strLocator);
// 20261105 ZJH 填 + 对上（三处下拉都走它）：bCalib = 只给三种匹配；bKeepCurrent = 此刻那种不在清单里也补一项照实显示
// （标定卡：没有标定点时产品位置当标定来源，它可能是找圆等）。项没变不重填（展开着的下拉不收）；全程挡住下拉的信号（程序化改不算编辑）；
// 交回此刻选上的定位方式键（不在清单里又不补 = 第一项，形状匹配）
QString syncAsmLocatorCombo(QComboBox* pCombo, bool bCalib, const QString& strLocator, bool bKeepCurrent);

}   // namespace quartz::ui
