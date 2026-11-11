#pragma once
// 20261111 ZJH P4（用户 11-11：多路检测工位每台相机各自一份标定）：一个工位的全部相机标定 + 「节点 → 来源相机」的静态解析。
//
// 为什么放视觉内核：产线的 StationRunner 与调机的本地试跑（LocalFlowRunner）都要按节点取标定，界面层也要问「这个工具量的是哪台相机」（未标定提示、向导入口），
// 三处必须是同一份逻辑——所以这里是唯一出处，界面层不另写。
//
// 来源相机怎么定（沿「数值 / 图是从哪张图上来的」往上追，直到图像源）：
//   · 一个节点的上游 = 内核的引用解析（NodeRefs::referencedNodes：有效值——没写的键取规格缺省、只算此刻用着的槽——与引擎同一口径，20261111 评审 I1）；
//     参数里一个引用都没有（纯先后顺序的节点）时才退回连线的上游。
//   · 图像源（ImageSource）：它的 camera 参数就是来源相机（空 / 主相机 = 主相机）。读文件 / 文件夹的图像源：camera 填了就按那台相机取，
//     **没填**（多相机工位里）就是「读盘图像、没有指明相机」——不许悄悄用主相机的标定（20261111 评审 I2）。
//   · 经过几何校正（Rectify，mode = calib）的节点：把「经过了这个校正节点」记在路径上——它之后量到的像素坐标是校正图坐标。
//   · 输入来自几台不同相机：配置错误，「先各自换算成毫米再合并」；一路经过几何校正、一路没有（或经过不同的校正节点）：配置错误。
//   · 多相机工位里追不到任何图像源：配置错误（不借用主相机，评审 m3）；单相机工位按那一份。
//
// 线程：标定表装好后只读；「节点 → 来源」是不可变快照，可在工作线程上整份换新（refreshOrigins，热改参之后重算），读的一侧（工作线程里的算子、界面线程）拿快照，互不阻塞。
#include "ICalibView.h"
#include "CalibTable.h"
#include "Flow.h"
#include "ParamSpec.h"
#include <QHash>
#include <QMap>
#include <QMutex>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>
#include <memory>

namespace quartz::vision {

struct StationDef;
class ToolRegistry;

// 20261111 ZJH 按类型名取参数规格的函数（引用解析要规格：槽位、显示条件、缺省值）。注册表是它的唯一来源
using ParamSpecsFn = std::function<QVector<abi::ParamSpec>(const QString& strType)>;
// 20261111 ZJH 从注册表造一个（注册表要比返回的函数活得久）
ParamSpecsFn paramSpecsOf(const ToolRegistry& registry);

// 20261111 ZJH 一个节点的输入来源：去重后的（相机键，经过的几何校正节点名）路径集合
struct CalibOrigin {
    struct Path {
        QString strCamera;               // 20261111 ZJH 相机键（空 = 主相机）
        QString strRectify;              // 20261111 ZJH 路径上经过的几何校正节点（空 = 没经过）
        bool    bDiskNoCamera = false;   // 20261111 ZJH 评审 I2：读盘图像源且没有指明是哪台相机拍的
        bool operator==(const Path& o) const { return strCamera == o.strCamera && strRectify == o.strRectify && bDiskNoCamera == o.bDiskNoCamera; }
    };
    QVector<Path> vecPaths;   // 20261111 ZJH 去重保序
    QStringList cameras() const;   // 20261111 ZJH 涉及的相机键（去重保序；读盘没指明相机的不算一台相机）
    bool hasDiskNoCamera() const;  // 20261111 ZJH 有没有「读盘、没指明相机」的路径
};

// 20261111 ZJH 解析一个节点的输入来源（不含节点自己的效果：它是几何校正节点时，自己不算「经过」）。
// strPrimaryCamera = 主相机名（lstCameras 第一台），用来把图像源的 camera 参数规整成相机键；fnSpecs = 参数规格来源（引用解析要它）
CalibOrigin calibOriginOf(const Flow& flow, const QString& strNode, const QString& strPrimaryCamera, const ParamSpecsFn& fnSpecs);

// 20261111 ZJH 这个节点量的是哪台相机（相机键，空 = 主相机）：只有一台相机时给它；跨相机 / 找不到时给主相机（空串）。界面（未标定提示、向导入口）用
QString calibCameraKeyOf(const Flow& flow, const QString& strNode, const QString& strPrimaryCamera, const ParamSpecsFn& fnSpecs);

// 20261111 ZJH 一个工位全部相机的标定表 + 每个节点的绑定。工位运行器与本地试跑各持一份；标定表装好之后只读，「节点 → 来源」可整份换新（见头注）
class CalibSet final : public abi::ICalibSource {
public:
    CalibSet() = default;
    CalibSet(const CalibSet& o);                // 20261111 ZJH 拷贝：表共享（只读）、来源快照共享（不可变）
    CalibSet& operator=(const CalibSet& o);
    // 20261111 ZJH 按工位定义装配：流程 / 相机表取自 def，标定文件取 def.strCalibration（主相机）与 def.mapCameraCalibrations。
    // 装不上的文件记进 loadErrors()、该相机就当没标定。bLog = 真时按 StationRunner 的口径写日志
    void assemble(const StationDef& def, const ParamSpecsFn& fnSpecs, bool bLog = true);
    // 20261111 ZJH 更底层的装配（本地试跑用）：流程、主相机名、相机总数、各相机标定键 → 已装好的表（共享，表由调用方缓存）。
    // mapLoadErrors = 装不上的文件原因（相机键 → 原因），没有可传空
    void assemble(const Flow& flow, const QString& strPrimaryCamera, int nCameraCount, const QMap<QString, std::shared_ptr<const CalibTable>>& mapTables,
                  const ParamSpecsFn& fnSpecs, const QMap<QString, QString>& mapLoadErrors = {});
    // 20261111 ZJH 评审 S2：流程的引用变了（热改 imageFrom / nodeA / 图像源的来源 / 相机）后重算每个节点的来源。
    // 可在任一线程调；换的是整份不可变快照，正在读旧快照的一侧不受影响。flow 要带**此刻生效的**参数（引擎实例里的那份）
    void refreshOrigins(const Flow& flow);

    // 20261111 ZJH 这台相机的标定表（键空 = 主相机）；没有 / 装不上返回空
    const CalibTable* tableOf(const QString& strCameraKey) const;
    const abi::ICalibView* primary() const { return tableOf(QString()); }   // 20261111 ZJH 主相机那一份（老接口 calibration() 用）
    QMap<QString, QString> loadErrors() const { return m_mapLoadErrors; }   // 20261111 ZJH 装不上的文件：相机键 → 原因

    abi::CalibBinding bindingOf(const QString& strNode) const override;   // 20261111 ZJH 本节点的标定绑定（规则见头注）

private:
    struct Origins {   // 20261111 ZJH 一份不可变的「节点 → 来源」快照
        QHash<QString, CalibOrigin> mapOrigins;
    };
    std::shared_ptr<const Origins> originsSnapshot() const;   // 20261111 ZJH 取当前快照（短锁）
    void rebuildOrigins(const Flow& flow);                    // 20261111 ZJH 按流程算一份新快照并换上

    QString                                           m_strPrimary;    // 20261111 ZJH 主相机名
    int                                               m_nCameras = 0;  // 20261111 ZJH 工位相机总数（≥ 2 才说「这一路（相机 X）没有标定」）
    QMap<QString, std::shared_ptr<const CalibTable>>  m_mapTables;     // 20261111 ZJH 相机键 → 标定表（装好后不变）
    QMap<QString, QString>                            m_mapLoadErrors; // 20261111 ZJH 相机键 → 装载失败原因（装好后不变）
    ParamSpecsFn                                      m_fnSpecs;       // 20261111 ZJH 参数规格来源（重算来源要）
    mutable QMutex                                    m_mutex;         // 20261111 ZJH 只护下面这根指针的读写（一两条指令的临界区）
    std::shared_ptr<const Origins>                    m_pOrigins;      // 20261111 ZJH 当前「节点 → 来源」快照
};

}   // namespace quartz::vision
