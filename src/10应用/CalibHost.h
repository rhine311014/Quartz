#pragma once
// 20261111 ZJH P4 评审：组合根「运行画面请求标定某个工位的某台相机」那条接线里可以独立测的几块——
// 向导要标哪台相机 / 存到哪个文件 / 能从哪几台相机复制，复制的审计，图像源页按相机取像素当量与状态说明。
// 原来都写在 main.cpp 的一个大 lambda 里，没有任何用例碰得到；挪到这里，main.cpp 只剩「调它们 + 开向导 + 登记撤销」的胶水。
#include <QString>
#include <QVector>

namespace quartz::vision { struct StationDef; class StationRunner; }

namespace quartz::app {

// 20261111 ZJH 可复制的相机：名字 + 它已有的标定文件（文件在才列）
struct CalibCopySource {
    QString strCamera;   // 20261111 ZJH 相机名
    QString strFile;     // 20261111 ZJH 它的标定文件（方案里的路径）
};

// 20261111 ZJH 这一次标定的目标
struct CalibTarget {
    QString strCamName;                  // 20261111 ZJH 多相机工位里要标的相机真名；单相机工位 / 没有相机 = 空（向导不说「标哪台」，沿用老样子）
    QString strFileRel;                  // 20261111 ZJH 向导保存的标定文件（相对 recipes/）
    QString strOldPath;                  // 20261111 ZJH 方案里这台相机原来的标定路径（空 = 还没有）
    QVector<CalibCopySource> copySources;   // 20261111 ZJH 本工位其它相机里已标定的（多相机工位才有）
};

// 20261111 ZJH 定这次标定的目标。strCameraReq = 入口带来的相机名（空 = 单相机工位 / 主相机）。
// 标定一律按**相机名**归属（评审 S1）：文件优先沿用这台相机方案里已有的向导式文件名；默认 <工位>.calib.json（主相机）/ <工位>.<相机>.calib.json，
// 与本工位别的相机已占用的文件撞了就换成带相机名的那个——绝不盖掉别人的标定
CalibTarget planCalibTarget(const vision::StationDef& def, const QString& strStation, const QString& strCameraReq);

// 20261111 ZJH 复制标定记审计（谁的标定复制给了谁）
void recordCalibCopyAudit(const QString& strStation, const QString& strCamName, const QString& strSourceCamera);

// 20261111 ZJH 图像源页「像素当量」按相机取：strCamera 空 = 主相机。运行器没起来 / 这台相机没标定 / 映射要重做时交回 0
double calibMmPerPixelOf(const vision::StationRunner* pRunner, const QString& strCamera);
// 20261111 ZJH 图像源页「标定状态说明」按相机取（叠用 / 没叠用 / 映射要重做 / 比例 X ≠ Y / 复制自）；没有要说的交回空
QString calibNoteOf(const vision::StationRunner* pRunner, const QString& strCamera);

}   // namespace quartz::app
