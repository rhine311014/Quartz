// 20261105 ZJH P6-1 定位方式下拉的共用填法（见头文件）
#include "AsmLocatorUi.h"

#include "AssemblyDef.h"   // assembly::kAsmLocator*：定位方式键；asmLocatorCalibOk：标定点能用哪几种

#include <QComboBox>
#include <QCoreApplication>
#include <QSignalBlocker>
#include <QStringList>

namespace quartz::ui {

namespace {

// 20261105 ZJH 七种定位方式在下拉里的顺序：三种匹配在前（要训练），四种几何在后（不用训练，框与参数就地调）
constexpr const char* s_arrLocators[] = {"", assembly::kAsmLocatorNcc, assembly::kAsmLocatorDeform, assembly::kAsmLocatorCircle,
                                         assembly::kAsmLocatorRect, assembly::kAsmLocatorCorner, assembly::kAsmLocatorBlob};

}   // namespace

// 20261105 ZJH 见头文件
QString asmLocatorText(const QString& strLocator) {
    if (strLocator.isEmpty()) return QCoreApplication::translate("AsmLocatorUi", "形状匹配");                                     // 20261105 ZJH 缺省：按轮廓
    if (strLocator == QLatin1String(assembly::kAsmLocatorNcc)) return QCoreApplication::translate("AsmLocatorUi", "灰度匹配");     // 20261105 ZJH 按灰度
    if (strLocator == QLatin1String(assembly::kAsmLocatorDeform)) return QCoreApplication::translate("AsmLocatorUi", "形变匹配");  // 20261105 ZJH 轮廓会变形
    if (strLocator == QLatin1String(assembly::kAsmLocatorCircle)) return QCoreApplication::translate("AsmLocatorUi", "找圆");      // 20261105 ZJH 圆心
    if (strLocator == QLatin1String(assembly::kAsmLocatorRect)) return QCoreApplication::translate("AsmLocatorUi", "找矩形");      // 20261105 ZJH 中心 + 角度
    if (strLocator == QLatin1String(assembly::kAsmLocatorCorner)) return QCoreApplication::translate("AsmLocatorUi", "找顶点");    // 20261105 ZJH 两边求交
    if (strLocator == QLatin1String(assembly::kAsmLocatorBlob)) return QCoreApplication::translate("AsmLocatorUi", "Blob 质心");   // 20261105 ZJH 最大斑的中心
    return strLocator;   // 20261105 ZJH 认不得：原样（读入时已经拒过，这里兜底）
}

// 20261105 ZJH 见头文件
QString asmLocatorTip(const QString& strLocator) {
    if (strLocator.isEmpty()) {   // 20261105 ZJH 形状匹配
        return QCoreApplication::translate("AsmLocatorUi", "形状匹配：按轮廓找 Mark，出位置 + 角度（缺省；光照变化、局部遮挡都稳）。要训练模板");
    }
    if (strLocator == QLatin1String(assembly::kAsmLocatorNcc)) {   // 20261105 ZJH 灰度匹配
        return QCoreApplication::translate("AsmLocatorUi", "灰度匹配：按灰度找，出位置 + 角度（纹理多、轮廓弱的 Mark；不耐光照变化与缩放）。要训练模板");
    }
    if (strLocator == QLatin1String(assembly::kAsmLocatorDeform)) {   // 20261105 ZJH 形变匹配
        return QCoreApplication::translate("AsmLocatorUi", "形变匹配：轮廓会有点变形也认（软料、印刷拉伸），出位置 + 角度。要训练模板");
    }
    if (strLocator == QLatin1String(assembly::kAsmLocatorCircle)) {   // 20261105 ZJH 找圆
        return QCoreApplication::translate("AsmLocatorUi", "找圆：在框里用卡尺拟合圆，圆心当这个位置的点（不出角度；不用训练，框与参数就地调；不发基准：这个位置挂的卡槽工具不跟着件走）");
    }
    if (strLocator == QLatin1String(assembly::kAsmLocatorRect)) {   // 20261105 ZJH 找矩形
        return QCoreApplication::translate("AsmLocatorUi", "找矩形：在框里拟合矩形四边，中心 + 角度当这个位置的点（不用训练，框与参数就地调；不发基准：这个位置挂的卡槽工具不跟着件走）");
    }
    if (strLocator == QLatin1String(assembly::kAsmLocatorCorner)) {   // 20261105 ZJH 找顶点
        return QCoreApplication::translate("AsmLocatorUi", "找顶点：两条边各拟合一条直线求交，角点 + 边 1 朝向当这个位置的点（不用训练；两个框就地调，边缘来源可选 AI 边缘）");
    }
    if (strLocator == QLatin1String(assembly::kAsmLocatorBlob)) {   // 20261105 ZJH Blob 质心
        return QCoreApplication::translate("AsmLocatorUi", "Blob 质心：阈值分出斑，最大那个斑的中心当这个位置的点（不出角度；一个斑都没有算没找到；不用训练；不发基准：这个位置挂的卡槽工具不跟着件走）");
    }
    return QString();   // 20261105 ZJH 认不得：不说
}

// 20261105 ZJH 见头文件
void fillAsmLocatorCombo(QComboBox* pCombo, bool bCalib) {
    if (!pCombo) return;   // 20261105 ZJH 没给下拉
    pCombo->clear();       // 20261105 ZJH 整份重填（标定点 ↔ 产品位置切换时项数不同）
    for (const char* psz : s_arrLocators) {   // 20261105 ZJH 七种按固定顺序
        const QString strLoc = QLatin1String(psz);                    // 20261105 ZJH 定位方式键
        if (bCalib && !assembly::asmLocatorCalibOk(strLoc)) continue; // 20261105 ZJH 标定点只给匹配类
        pCombo->addItem(asmLocatorText(strLoc), strLoc);              // 20261105 ZJH 显示名 + 数据键
        pCombo->setItemData(pCombo->count() - 1, asmLocatorTip(strLoc), Qt::ToolTipRole);   // 20261105 ZJH 每项的悬停说明
    }
}

// 20261105 ZJH 见头文件
bool selectAsmLocator(QComboBox* pCombo, const QString& strLocator) {
    if (!pCombo) return false;                       // 20261105 ZJH 没给下拉
    const int nIdx = pCombo->findData(strLocator);   // 20261105 ZJH 按数据键找
    pCombo->setCurrentIndex(nIdx >= 0 ? nIdx : 0);   // 20261105 ZJH 没有：选第一项（形状匹配）
    pCombo->setToolTip(asmLocatorTip(pCombo->currentData().toString()));   // 20261105 ZJH 下拉本身悬停说此刻选的那种
    return nIdx >= 0;                                // 20261105 ZJH 对上没有
}

// 20261105 ZJH 见头文件
QString syncAsmLocatorCombo(QComboBox* pCombo, bool bCalib, const QString& strLocator, bool bKeepCurrent) {
    if (!pCombo) return QString();                   // 20261105 ZJH 没给下拉
    const QSignalBlocker blk(pCombo);                // 20261105 ZJH 程序化改：clear / 选项都不发信号
    QStringList lstWant;                             // 20261105 ZJH 该有的项（数据键，按顺序）
    for (const char* psz : s_arrLocators) {
        const QString strLoc = QLatin1String(psz);
        if (!bCalib || assembly::asmLocatorCalibOk(strLoc)) lstWant << strLoc;   // 20261105 ZJH 标定点只要匹配类
    }
    // 20261105 ZJH 照实显示：此刻那种认得但不在清单里（标定卡上的找圆等）——补在最后
    const bool bExtra = bKeepCurrent && !lstWant.contains(strLocator) && assembly::asmLocatorKnown(strLocator);
    if (bExtra) lstWant << strLocator;
    QStringList lstHave;                             // 20261105 ZJH 下拉里此刻的项
    for (int i = 0; i < pCombo->count(); ++i) lstHave << pCombo->itemData(i).toString();
    if (lstHave != lstWant) {                        // 20261105 ZJH 项变了才重填
        fillAsmLocatorCombo(pCombo, bCalib);
        if (bExtra) {                                // 20261105 ZJH 补上此刻那种（悬停说标定会丢）
            pCombo->addItem(asmLocatorText(strLocator), strLocator);
            pCombo->setItemData(pCombo->count() - 1,
                                QCoreApplication::translate("AsmLocatorUi", "%1\n这个位置是标定来源：标定走位时件在图里挪动，它的搜索区不跟着走，可能拍丢——换成形状 / 灰度 / 形变匹配，或加一个标定点")
                                    .arg(asmLocatorTip(strLocator)),
                                Qt::ToolTipRole);
        }
    }
    selectAsmLocator(pCombo, strLocator);            // 20261105 ZJH 对上（没有 = 第一项）
    return pCombo->currentData().toString();         // 20261105 ZJH 交回此刻选上的
}

}   // namespace quartz::ui
