#pragma once
// 20261111 ZJH P4（用户 11-11：多路检测工位每台相机各自一份标定）：一个工位的全部相机标定 + 「节点 → 来源相机」的静态解析。
//
// 为什么放视觉内核：产线的 StationRunner 与调机的本地试跑（LocalFlowRunner）都要按节点取标定，界面层也要问「这个工具量的是哪台相机」（未标定提示、向导入口），
// 三处必须是同一份逻辑——所以这里是唯一出处，界面层不另写。
//
// 来源相机怎么定（沿「数值 / 图是从哪张图上来的」往上追，直到图像源）：
//   · 一个节点的上游 = 它参数里点名的节点（imageFrom / nodeA / nodeB / 表达式里的 {节点.字段} 等，按「节点名.字段」的最后一个点切）；
//     参数里一个节点都没点名时退回连线的上游（先后顺序线）。
//   · 图像源（ImageSource）：它的 camera 参数就是来源相机（空 / 主相机 = 主相机；读文件 / 文件夹的也算主相机）。
//   · 经过几何校正（Rectify，mode = calib）的节点：把「经过了这个校正节点」记在路径上——它之后量到的像素坐标是校正图坐标。
//   · 输入来自几台不同相机：配置错误，「先各自换算成毫米再合并」；一路经过几何校正、一路没有（或经过不同的校正节点）：配置错误。
//   · 找不到图像源：按主相机。
#include "ICalibView.h"
#include "CalibTable.h"
#include "Flow.h"
#include <QHash>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <memory>

namespace quartz::vision {

struct StationDef;

// 20261111 ZJH 一个节点的输入来源：去重后的（相机键，经过的几何校正节点名）路径集合
struct CalibOrigin {
    struct Path {
        QString strCamera;   // 20261111 ZJH 相机键（空 = 主相机）
        QString strRectify;  // 20261111 ZJH 路径上经过的几何校正节点（空 = 没经过）
        bool operator==(const Path& o) const { return strCamera == o.strCamera && strRectify == o.strRectify; }
    };
    QVector<Path> vecPaths;   // 20261111 ZJH 去重保序
    QStringList cameras() const;   // 20261111 ZJH 涉及的相机键（去重保序）
};

// 20261111 ZJH 解析一个节点的输入来源（不含节点自己的效果：它是几何校正节点时，自己不算「经过」）。
// strPrimaryCamera = 主相机名（lstCameras 第一台），用来把图像源的 camera 参数规整成相机键
CalibOrigin calibOriginOf(const Flow& flow, const QString& strNode, const QString& strPrimaryCamera);

// 20261111 ZJH 这个节点量的是哪台相机（相机键，空 = 主相机）：只有一台相机时给它；跨相机 / 找不到时给主相机（空串）。界面（未标定提示、向导入口）用
QString calibCameraKeyOf(const Flow& flow, const QString& strNode, const QString& strPrimaryCamera);

// 20261111 ZJH 一个工位全部相机的标定表 + 每个节点的绑定。工位运行器与本地试跑各持一份；装好之后只读（多线程安全）
class CalibSet final : public abi::ICalibSource {
public:
    CalibSet() = default;
    // 20261111 ZJH 按工位定义装配：流程 / 相机表取自 def，标定文件取 def.strCalibration（主相机）与 def.mapCameraCalibrations。
    // 装不上的文件记进 loadErrors()、该相机就当没标定。bLog = 真时按 StationRunner 的口径写日志
    void assemble(const StationDef& def, bool bLog = true);
    // 20261111 ZJH 更底层的装配（本地试跑用）：流程、主相机名、相机总数、各相机标定键 → 已装好的表（共享，表由调用方缓存）
    void assemble(const Flow& flow, const QString& strPrimaryCamera, int nCameraCount, const QMap<QString, std::shared_ptr<const CalibTable>>& mapTables);

    // 20261111 ZJH 这台相机的标定表（键空 = 主相机）；没有 / 装不上返回空
    const CalibTable* tableOf(const QString& strCameraKey) const;
    const abi::ICalibView* primary() const { return tableOf(QString()); }   // 20261111 ZJH 主相机那一份（老接口 calibration() 用）
    QMap<QString, QString> loadErrors() const { return m_mapLoadErrors; }   // 20261111 ZJH 装不上的文件：相机键 → 原因

    abi::CalibBinding bindingOf(const QString& strNode) const override;   // 20261111 ZJH 本节点的标定绑定（规则见头注）

private:
    Flow                                              m_flow;          // 20261111 ZJH 流程副本（装好后只读）
    QString                                           m_strPrimary;    // 20261111 ZJH 主相机名
    int                                               m_nCameras = 0;  // 20261111 ZJH 工位相机总数（≥ 2 才说「这一路（相机 X）没有标定」）
    QMap<QString, std::shared_ptr<const CalibTable>>  m_mapTables;     // 20261111 ZJH 相机键 → 标定表
    QMap<QString, QString>                            m_mapLoadErrors; // 20261111 ZJH 相机键 → 装载失败原因
    QHash<QString, CalibOrigin>                       m_mapOrigins;    // 20261111 ZJH 节点名 → 输入来源（装配时一次算好）
};

}   // namespace quartz::vision
