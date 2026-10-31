#pragma once
// 20261010 ZJH Q1-11 虚拟场景（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §7、裁定 Q1-o）。
// 仿真平台配一个虚拟场景时：按相机模型与平台位姿，把每台相机看到的目标 Mark（固定在世界里的方框）与对象 Mark（随平台走的方块）画成 PNG，
// 模拟相机用文件夹回放读它（每次出帧重读文件），位置工位里的粗定位节点按参考图训练的模板去定位——整条链和真机一样走图像。
// 对好时对象方块正好在目标方框的中心（套环式 Mark），产品偏差 P → 0。
// 世界模型（与对位库的轴向口径一致）：rotCenter(a) = rc0 + (sX·aX, sY·aY)；
//   对象 Mark p 在轴位 a：rotCenter(a) + R(sD·aD)(O0[p] − rc0)，O0[p] = R(e.d)(T[p] − rc0) + rc0 + (e.x, e.y)（e = 这一件放偏的量）；
//   世界 → 像素：图心 + R(−rot)(w − c)/scale（像素坐标按 HALCON 口径：整数落在像素中心）。
// 真标定：H = scale·R(rot)、m = 图心、B = c − rotCenter(q)、Q = q、φ = rot（Q1 没有标定节点，演示与用例都用它）
// 20261014 ZJH Q10b-T5（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md §4、裁定 Q10b-R8）：随动相机——
// vCenter / rot 是轴位 0 时的视野中心与转角；轴位 a 时视野中心 = rotCenter(a) + R(θc)(c − rc0)、转角 = rot + θc（θc：眼在手上 s_D·a_D，随 XY 0）。
// 真标定：随 XY B = c − rc0、H = scale·R(rot)、φ = rot；眼在手上 B = R(s_D·q_D)(c − rc0)、H = scale·R(rot + s_D·q_D)、φ = rot + s_D·q_D。
// 安装方式不写在场景里：组合根按装配定义（asmCameraMount）设，界面上改了安装方式仿真跟着变
#include "AlignTypes.h"   // align::Vec2 / Axis3 / AxisSign / CalibInfo
#include "AsmTypes.h"     // 20261014 ZJH Q10b-T5 AsmMount：场景相机的安装方式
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
    align::Vec2 vCenter;              // 视野中心（世界，mm；20261014 ZJH Q10b-T5 随动相机是轴位 0 时的）
    AsmMount    eMount = AsmMount::Fixed;   // 20261014 ZJH Q10b-T5 安装方式（组合根按装配定义设）
};

// 20261013 ZJH Q9c-T5 料盘里的一颗料（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §6、裁定 Q9c-R8 / R18）：
// 料坐标 = 「放好时的世界坐标」（底面 Mark = 对象 Mark 的料坐标就是目标点）；顶面 Mark 在料坐标里的位置由场景给。
// 料在料盘里的位姿 (x, y, deg)：料坐标绕顶面 Mark 的中心 c 转 deg，c 落在世界 (x, y)——world(p) = R(deg)(p − c) + (x, y)
struct AsmSceneTray {
    QString              strCamera;       // 料盘相机
    QVector<align::Vec2> vecMarks;        // 顶面 Mark 在料坐标里的位置（下标 = Mark 序号 − 1，1–2 个）
    double               dMarkPx = 60.0;  // 画多大（像素，实心带纹理的方块）
    align::Pose          poseStart;       // 场景给的起始位姿（参考图按它画）
};

// 20261010 ZJH 场景里的一个点：目标方框固定在 vTarget，对象方块随平台
struct AsmScenePoint {
    int         nPoint = 1;           // 点号
    QString     strCamera;            // 看它的相机
    align::Vec2 vTarget;              // 目标 Mark 中心（世界，mm）
};

// 20261031 ZJH 虚拟场景渲染器：按平台轴位把各相机看到的 Mark 画成图
class AsmSceneRenderer {
public:
    // 20261010 ZJH 读场景定义：路径相对配方根（strRecipesRoot）；轴向取工位平台的
    static bool fromJson(const QJsonObject& scene, const QString& strRecipesRoot, const align::AxisSign& sign, AsmSceneRenderer* pOut, QString* pErr);

    AsmSceneRenderer() = default;  // 20261031 ZJH 缺省构造：空场景
    AsmSceneRenderer(const AsmSceneRenderer& o);  // 20261031 ZJH 拷贝构造：互斥锁不能拷，逐项拷数据
    AsmSceneRenderer& operator=(const AsmSceneRenderer& o);  // 20261031 ZJH 拷贝赋值：同上，逐项拷数据

    // 20261010 ZJH 参考图（粗定位训练用）：每个点一张只有目标方框、一张只有对象方块，都在「对好」的位姿上
    bool writeReferences(QString* pErr) const;
    // 20261010 ZJH 按平台轴位画各相机的 frame.png（临时文件 + 改名）
    bool renderAt(const align::Axis3& axis, QString* pErr) const;
    // 20261010 ZJH 换一件：设这一件放偏的量（演示「换件」与用例造偏差）
    void setPartError(const align::Pose& err);
    align::Pose partError() const;  // 20261031 ZJH 读这一件放偏的量

    // 20261013 ZJH Q9c-T5 料盘：有没有、长什么样、此刻在哪、抓走没有
    bool hasTray() const { return m_bHasTray; }
    const AsmSceneTray& tray() const { return m_tray; }  // 20261031 ZJH 料盘几何（场景给的，构造后不变）
    align::Pose trayPose() const;                        // 20261031 ZJH 料此刻的位姿
    bool trayHeld() const;  // 20261031 ZJH 料已被抓走没有
    // 20261013 ZJH Q9c-T5 换一颗料：放回料盘、新位姿（演示「换料」与用例造偏差）
    void setTrayPose(const align::Pose& w);
    // 20261013 ZJH Q9c-T5 平台在轴位 a 抓走料：partError 换成抓到手里的放偏量（H0 = F(a)⁻¹ ∘ 料位姿：e.d = 料角 − s_D·a_d，e.xy = H0(rc0) − rc0），
    // 料从料盘上消失（料盘相机不再画它）。没有料盘 / 已经抓走返回 false
    bool graspTray(const align::Axis3& a, QString* pErr);
    // 20261013 ZJH Q9c-T5 料盘里那颗料的第 nMark 个顶面 Mark 的世界位置（此刻位姿）与角度
    align::Vec2 trayMarkWorld(int nMark) const;
    double trayMarkDeg() const;  // 20261031 ZJH 料此刻的角度（度）
    // 20261013 ZJH Q9c-T5 料 Mark 的参考图几何（按起始位姿画）：外框（含 4 px 余量）、中心、路径
    QRectF trayMarkRect(int nMark) const;
    align::Vec2 trayMarkCenterPx(int nMark) const;  // 20261031 ZJH 料 Mark 参考图里的中心（像素）
    QString trayRefImagePath(int nMark) const;      // 20261031 ZJH 料 Mark 参考图的绝对路径
    QString trayRefImageRel(int nMark) const;       // 20261031 ZJH 料 Mark 参考图相对配方根的路径

    // 20261010 ZJH 真标定（相机 strCamera、标定轴位 q）
    bool trueCalib(const QString& strCamera, const align::Axis3& q, align::CalibInfo* pOut) const;
    // 20261014 ZJH Q10b-T5 设一台相机的安装方式（相机不在场景里返回 false）
    bool setCameraMount(const QString& strCamera, AsmMount eMount);
    // 20261010 ZJH 模板几何：参考图里 Mark 的外框（像素，含 4 px 余量）与中心
    QRectF markRect(int nPoint, bool bTarget) const;
    align::Vec2 markCenterPx(int nPoint, bool bTarget) const;  // 20261031 ZJH 参考图里 Mark 的中心（像素）
    // 20261010 ZJH 参考图路径：绝对与相对配方根两种写法（方案里写相对的，换机器不用改）
    QString refImagePath(int nPoint, bool bTarget) const;
    QString refImageRel(int nPoint, bool bTarget) const;       // 20261031 ZJH 参考图相对配方根的路径

    const QVector<AsmSceneCamera>& cameras() const { return m_vecCam; }  // 20261031 ZJH 场景里的全部相机
    const QVector<AsmScenePoint>& points() const { return m_vecPoint; }  // 20261031 ZJH 场景里的全部点
    // 20261010 ZJH 世界（用例与界面的「对得准不准」）
    align::Vec2 objectWorld(int nPoint, const align::Axis3& a) const;
    double objectDeg(int nPoint, const align::Axis3& a) const;           // 20261031 ZJH 对象 Mark 在轴位 a 时的世界角度（度）
    align::Vec2 worldToPixel(const AsmSceneCamera& cam, const align::Vec2& w) const;   // 轴位 0 时（参考图、固定相机）
    // 20261014 ZJH Q10b-T5 轴位 a 时世界点 w 在相机里的像素；相机此刻跟着轴转了多少度（眼在手上 s_D·a_D，其余 0）
    align::Vec2 worldToPixelAt(const AsmSceneCamera& cam, const align::Vec2& w, const align::Axis3& a) const;
    double camTurnDeg(const AsmSceneCamera& cam, const align::Axis3& a) const;   // 20261031 ZJH 相机此刻跟着轴转了多少度
    double residualMm(const align::Axis3& a, double* pMaxDeg = nullptr) const;   // 对象与目标的最大偏差

private:
    const AsmSceneCamera* camera(const QString& strName) const;                  // 20261031 ZJH 按名字找相机，没有返回空
    const AsmScenePoint* point(int nPoint) const;  // 20261031 ZJH 按点号找点，没有返回空
    bool writePng(const QVector<unsigned char>& buf, int nW, int nH, const QString& strPath, QString* pErr) const;  // 20261031 ZJH 把灰度缓冲写成 PNG 文件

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
    bool                     m_bHasTray = false;         // 20261013 ZJH Q9c-T5 有料盘
    AsmSceneTray             m_tray;                     // 20261013 ZJH Q9c-T5 料盘里的料（几何）
    align::Pose              m_trayPose;                 // 20261013 ZJH Q9c-T5 料此刻的位姿（m_mutex 保护）
    bool                     m_bTrayHeld = false;        // 20261013 ZJH Q9c-T5 被抓走了（m_mutex 保护）
    // 20261013 ZJH Q9c-T5 料坐标 p 在位姿 w 时的世界位置
    align::Vec2 trayWorld(const align::Pose& w, const align::Vec2& p) const;
};

}   // namespace quartz::assembly
