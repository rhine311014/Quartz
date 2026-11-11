// 20261111 ZJH P4 评审：组合根标定接线里可独立测的几块（见头文件）
#include "CalibHost.h"
#include "Audit.h"
#include "CalibWizardLogic.h"   // ui::calibFileFor：标定文件名（与标定向导存盘同一口径）
#include "ICalibView.h"
#include "PathExpand.h"         // abi::resolveRecipePath：复制来源的文件在不在
#include "Station.h"
#include "StationRunner.h"
#include <QDir>
#include <QFileInfo>

namespace quartz::app {
namespace {

// 20261111 ZJH 路径比较口径：正反斜杠不分、Windows 不分大小写
QString pathKey(const QString& strPath) { return QDir::cleanPath(strPath).toLower(); }

}   // namespace

// 20261111 ZJH 定这次标定的目标
CalibTarget planCalibTarget(const vision::StationDef& def, const QString& strStation, const QString& strCameraReq) {
    CalibTarget target;   // 20261111 ZJH 结果
    const QString strKey = def.calibKeyOf(strCameraReq);   // 20261111 ZJH 标定键（主相机 = 空）
    const bool bMulti = def.lstCameras.size() >= 2 && !vision::isAssemblyStation(def);   // 20261111 ZJH 多相机检测工位才在向导里说「标哪台」（评审 m6：对位整站不按相机分标定）
    target.strCamName = bMulti ? (strKey.isEmpty() ? def.lstCameras.value(0) : strKey) : QString();   // 20261111 ZJH 主相机也写真名
    const QString strCamForName = strKey.isEmpty() ? def.lstCameras.value(0) : strKey;   // 20261111 ZJH 带相机名的那个文件名用的相机（主相机用它的真名）
    target.strOldPath = def.calibrationOf(strKey);   // 20261111 ZJH 方案里这台相机原来的路径
    // 20261111 ZJH 本工位别的相机已占用的文件（不含这台自己的）：不许写到它们头上
    QSet<QString> setOthers;
    if (!strKey.isEmpty() && !def.strCalibration.isEmpty()) setOthers.insert(pathKey(def.strCalibration));   // 20261111 ZJH 这台不是主相机：主相机那份是别人的
    for (auto it = def.mapCameraCalibrations.constBegin(); it != def.mapCameraCalibrations.constEnd(); ++it) {
        if (it.key() != strKey) setOthers.insert(pathKey(it.value()));   // 20261111 ZJH 别的相机的
    }
    // 20261111 ZJH 候选文件名，按顺序取第一个没被别人占着的：① 这台相机已有的向导式文件名（沿用）② 默认名 ③ 带相机名的名字
    QStringList lstCand;
    if (!target.strOldPath.isEmpty()) {
        const QString strOldKey = pathKey(target.strOldPath);   // 20261111 ZJH 已有路径
        if (strOldKey == pathKey(ui::calibFileFor(strStation, QString())) || strOldKey == pathKey(ui::calibFileFor(strStation, strCamForName))) lstCand << target.strOldPath;
    }
    lstCand << ui::calibFileFor(strStation, strKey);        // 20261111 ZJH 默认：主相机 <工位>.calib.json，其余 <工位>.<相机>.calib.json
    lstCand << ui::calibFileFor(strStation, strCamForName); // 20261111 ZJH 兜底：带相机名
    target.strFileRel = lstCand.last();   // 20261111 ZJH 都被占就用兜底（带相机名，不会与别的相机的文件名撞）
    for (const QString& strCand : lstCand) {
        if (!setOthers.contains(pathKey(strCand))) { target.strFileRel = strCand; break; }   // 20261111 ZJH 第一个没被占的
    }
    // 20261111 ZJH 其它相机里已标定（文件在）的：向导「从其它相机复制标定…」的来源
    if (bMulti) {
        for (const QString& strOther : def.lstCameras) {
            if (def.calibKeyOf(strOther) == strKey) continue;   // 20261111 ZJH 就是这台自己
            const QString strFile = def.calibrationOf(strOther);   // 20261111 ZJH 它的标定文件
            if (!strFile.isEmpty() && QFileInfo::exists(abi::resolveRecipePath(strFile))) target.copySources.push_back({strOther, strFile});
        }
    }
    return target;   // 20261111 ZJH 交回
}

// 20261111 ZJH 复制标定记审计
void recordCalibCopyAudit(const QString& strStation, const QString& strCamName, const QString& strSourceCamera) {
    foundation::Audit::record(QStringLiteral("标定/从其它相机复制"), QStringLiteral("%1 / %2").arg(strStation, strCamName),   // i18n: skip（审计）
                              QStringLiteral("复制自 %1").arg(strSourceCamera));   // i18n: skip（审计）
}

// 20261111 ZJH 图像源页「像素当量」按相机取
double calibMmPerPixelOf(const vision::StationRunner* pRunner, const QString& strCamera) {
    const abi::ICalibView* pCalib = pRunner ? pRunner->calibrationOf(strCamera) : nullptr;   // 20261111 ZJH 这台相机载入的标定（空相机 = 主相机）
    return (pCalib && pCalib->hasScale()) ? pCalib->mmPerPixel() : 0.0;   // 20261111 ZJH 没装起来 / 没标定 / 映射要重做 = 0
}

// 20261111 ZJH 图像源页「标定状态说明」按相机取
QString calibNoteOf(const vision::StationRunner* pRunner, const QString& strCamera) {
    const abi::ICalibView* pCalib = pRunner ? pRunner->calibrationOf(strCamera) : nullptr;   // 20261111 ZJH 这台相机载入的标定
    return pCalib ? pCalib->statusNote() : QString();   // 20261111 ZJH 没标定 = 没有要说的
}

}   // namespace quartz::app
