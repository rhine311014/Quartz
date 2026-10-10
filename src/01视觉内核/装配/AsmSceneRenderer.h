#pragma once
// 20261010 ZJH Q1-11 虚拟场景（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §7、裁定 Q1-o）。
// 仿真平台配一个虚拟场景时：按相机模型与平台位姿，把每台相机看到的目标 Mark（固定在世界里的方框）与对象 Mark（随平台走的方块）画成 PNG，
// 模拟相机用文件夹回放读它（每次出帧重读文件），位置工位里的粗定位节点按参考图训练的模板去定位——整条链和真机一样走图像。
// 对好时对象方块正好在目标方框的中心（套环式 Mark），产品偏差 P → 0。
// 世界模型（与对位库的轴向口径一致）：rotCenter(a) = rc0 + (sX·aX, sY·aY)；
//   对象 Mark p 在轴位 a：rotCenter(a) + R(sD·aD)(O0[p] − rc0)，O0[p] = R(e.d)(T[p] − rc0) + rc0 + (e.x, e.y)（e = 这一件放偏的量）；
//   世界 → 像素：图心 + R(−rot)(w − c)/scale（像素坐标按 HALCON 口径：整数落在像素中心）。
// 真标定：H = scale·R(rot)、m = 图心、B = c − rotCenter(q)、Q = q、φ = rot（Q1 没有标定节点，演示与用例都用它）
#include "AlignTypes.h"   // align::Vec2 / Axis3 / AxisSign / CalibInfo
#include <QJsonObject>
#include <QMutex>
#include <QRectF>
#include <QString>
#include <QVector>

namespace quartz::assembly {

// 20261010 ZJH 场景里的一台相机
struct AsmSceneCamera {
    QString     strName;              // 相机名（方案 cameras 段的键）
    QString     strFolder;            // 模拟相机回放的文件夹（绝对路径；frame.png 写在里面）
    int         nWidth = 640;         // 图宽
    int         nHeight = 480;        // 图高
    double      dScale = 0.02;        // 像素当量（mm / px）
    double      dRotDeg = 0.0;        // 相机相对世界的转角（度）
    align::Vec2 vCenter;              // 视野中心（世界，mm）
};

// 20261010 ZJH 场景里的一个点：目标方框固定在 vTarget，对象方块随平台
struct AsmScenePoint {
    int         nPoint = 1;           // 点号
    QString     strCamera;            // 看它的相机
    align::Vec2 vTarget;              // 目标 Mark 中心（世界，mm）
};

class AsmSceneRenderer {
public:
    // 20261010 ZJH 读场景定义：路径相对配方根（strRecipesRoot）；轴向取工位平台的
    static bool fromJson(const QJsonObject& scene, const QString& strRecipesRoot, const align::AxisSign& sign, AsmSceneRenderer* pOut, QString* pErr);

    AsmSceneRenderer() = default;
    AsmSceneRenderer(const AsmSceneRenderer& o);
    AsmSceneRenderer& operator=(const AsmSceneRenderer& o);

    // 20261010 ZJH 参考图（粗定位训练用）：每个点一张只有目标方框、一张只有对象方块，都在「对好」的位姿上
    bool writeReferences(QString* pErr) const;
    // 20261010 ZJH 按平台轴位画各相机的 frame.png（临时文件 + 改名）
    bool renderAt(const align::Axis3& axis, QString* pErr) const;
    // 20261010 ZJH 换一件：设这一件放偏的量（演示「换件」与用例造偏差）
    void setPartError(const align::Pose& err);
    align::Pose partError() const;

    // 20261010 ZJH 真标定（相机 strCamera、标定轴位 q）
    bool trueCalib(const QString& strCamera, const align::Axis3& q, align::CalibInfo* pOut) const;
    // 20261010 ZJH 模板几何：参考图里 Mark 的外框（像素，含 4 px 余量）与中心
    QRectF markRect(int nPoint, bool bTarget) const;
    align::Vec2 markCenterPx(int nPoint, bool bTarget) const;
    // 20261010 ZJH 参考图路径：绝对与相对配方根两种写法（方案里写相对的，换机器不用改）
    QString refImagePath(int nPoint, bool bTarget) const;
    QString refImageRel(int nPoint, bool bTarget) const;

    const QVector<AsmSceneCamera>& cameras() const { return m_vecCam; }
    const QVector<AsmScenePoint>& points() const { return m_vecPoint; }
    // 20261010 ZJH 世界（用例与界面的「对得准不准」）
    align::Vec2 objectWorld(int nPoint, const align::Axis3& a) const;
    double objectDeg(int nPoint, const align::Axis3& a) const;
    align::Vec2 worldToPixel(const AsmSceneCamera& cam, const align::Vec2& w) const;
    double residualMm(const align::Axis3& a, double* pMaxDeg = nullptr) const;   // 对象与目标的最大偏差

private:
    const AsmSceneCamera* camera(const QString& strName) const;
    const AsmScenePoint* point(int nPoint) const;
    bool writePng(const QVector<unsigned char>& buf, int nW, int nH, const QString& strPath, QString* pErr) const;

    mutable QMutex           m_mutex;          // 保护 m_partError（渲染在工位线程、换件在界面线程）
    QVector<AsmSceneCamera>  m_vecCam;         // 相机
    QVector<AsmScenePoint>   m_vecPoint;       // 点
    align::Vec2              m_vRc0;           // 轴位 0 时的旋转中心
    align::AxisSign          m_sign;           // 平台轴向
    align::Pose              m_partError;      // 这一件放偏的量
    QString                  m_strRefDir;      // 参考图目录（绝对）
    QString                  m_strRefDirRel;   // 参考图目录（相对配方根，写进方案用）
    double                   m_dTargetOuterPx = 240.0;   // 目标方框外边长（像素）
    double                   m_dTargetInnerPx = 180.0;   // 目标方框内孔边长
    double                   m_dObjectPx = 60.0;         // 对象方块边长
};

}   // namespace quartz::assembly
