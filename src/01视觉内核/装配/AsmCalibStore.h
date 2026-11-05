#pragma once
// 20261010 ZJH Q1-3 装配工位的标定存取（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.3、裁定 Q1-g）。
// 按工位存、不分品种（标定是机构与相机的事，换型不重标）：recipes/assembly/<工位>/calib.json。
// 20261011 ZJH Q2a-T4（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §4.1、裁定 Q2a-3）：
//   键改成「相机/用途」（如 相机1/object）——一台相机管同一用途的几个位置共用一份；位置改名、两个位置互换名字不丢不串（Q1 Minor M4）。
//   不只按相机：目标与对象的 Mark 平面不同（BV 也是分槽存），各一份。每份另存走位像点、轴位、求精量、评价、时刻，重启后能复算评价。
//   读 Q1 的 version 1（按位置名）：先放在「旧条目」里，由运行时拿工位定义调 migrateLegacy 换成新键；下次落盘写 version 2
#include "AlignTypes.h"   // align::CalibInfo
#include "AsmTypes.h"     // AsmRole
#include <QHash>    // 20261026 ZJH P2-f2b：相机 → 指纹
#include <QMap>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::assembly {

struct AssemblyDef;  // 20261031 ZJH 前置声明，只用到引用不必包含头文件

// 20261011 ZJH 一份标定的附带信息（标定节点写；Q1 的位置标定没有，读进来是空）
struct AsmCalibExtra {
    QVector<align::Axis3> vecAxes;          // 走位轴位（与 CalibInfo::arrObjectImg 同序）
    QVector<double>       vecResidual;      // 逐点残差（mm，评价用）
    double                dMaxResidual = 0.0;   // 最大残差（mm）
    qint64                nTsMs = 0;        // 标定时刻（墙钟毫秒）
    QString               strPosition;      // 用哪个拍照位置标的
    // 20261012 ZJH Q8 图幅（标定走位时取到的图像宽高，像素；0 = 不知道——老标定、取尺寸失败）。机台示意据此画视野四角；
    // calib.json 可选键 size: [w, h]（h 键已被单应矩阵占了），不知道时不写
    int                   nImageW = 0;      // 20261012 ZJH 图宽
    int                   nImageH = 0;      // 20261012 ZJH 图高
    // 20261014 ZJH Q10b-T3 标定时这台相机的安装方式（裁定 Q10b-R7）：随动标定的 H / B 与固定的换算式不同，取标定时对不上 = 没标。
    // calib.json 可选键 mount，只在随动时写（固定的老标定文件存一次逐字节不变）；写法认不得按坏文件（读成固定会错得不声不响）
    AsmMount              eMount = AsmMount::Fixed;
    // 20261026 ZJH P2-f2b（裁定 P2f2-5）：标定指纹（asmCalibFingerprint：相机 | 安装方式 | 平台段 | 标定方式）。calib.json 可选键 fp，空不写；
    // 与此刻的指纹对不上 = 没标（改了平台构型 / 轴向 / 方式要重标）。空 = 老标定，照认
    QString               strFp;
};

// 20261031 ZJH 装配工位的标定库：管一个 calib.json 里各相机各用途的标定结果读写
class AsmCalibStore {  // 20261031 ZJH 现行格式按「相机/用途」分份存，v1 按位置名的旧条目待迁移
public:
    // 20261010 ZJH strFile = recipes/assembly/<工位>/calib.json
    explicit AsmCalibStore(const QString& strFile);

    // 20261010 ZJH 读：不存在 = 空、不告警；读坏了 = 空 + 告警，坏文件另存 .bad。总返回 true。
    // 20261011 ZJH version 1 读进旧条目（不算坏）；版本认不得、v2 里有一份字段不全都按坏文件
    bool load(QString* pWarn);
    // 20261010 ZJH 落盘（临时文件 + 改名）；20261011 ZJH 写 version 2（旧条目迁完才写得进去，没迁的不写）；
    // 盘上还是 v1 时先另存一份 .v1 再覆盖，另存失败就不覆盖
    bool save(QString* pErr);

    // 20261011 ZJH 键：「相机/用途」
    static QString keyOf(const QString& strCamera, AsmRole eRole);
    // 20261011 ZJH 取某台相机某个用途的标定（没有返回 false）
    // 20261014 ZJH Q10b-T3 eMount = 这台相机此刻的安装方式：标定记录的安装方式对不上也返回 false（当没标）。
    // 缺省固定——漏传时随动相机报「没有有效标定」，不会拿随动的标定按固定换算
    bool calibFor(const QString& strCamera, AsmRole eRole, align::CalibInfo* pOut, AsmMount eMount = AsmMount::Fixed) const;
    // 20261011 ZJH 写某台相机某个用途的标定（内存里；save 才落盘）
    void setCalibFor(const QString& strCamera, AsmRole eRole, const align::CalibInfo& info, const AsmCalibExtra& extra = AsmCalibExtra());
    // 20261011 ZJH 取附带信息（没有返回 false）
    bool extraFor(const QString& strCamera, AsmRole eRole, AsmCalibExtra* pOut) const;
    // 20261011 ZJH 有标定的键（升序）
    QStringList keys() const;
    // 20261026 ZJH P2-f2b：此刻各台相机的标定指纹（运行时装上 / 换定义时给）。calibFor 按它核：那一份记了指纹、这里也有这台相机、两者不同 = 没标
    void setFingerprints(const QHash<QString, QString>& mapCameraFp);

    // 20261011 ZJH 把 Q1 的旧条目（按位置名）按工位定义换成「相机/用途」：位置不在定义里的丢掉、同一键几份不一样的留位置表里靠前的那份，
    // 都追加进告警（一样的不告警）；新键已有的不覆盖。迁完旧条目清空。返回迁出几个键
    int migrateLegacy(const AssemblyDef& def, QStringList* pWarnings);
    // 20261011 ZJH 还没迁的旧条目数（用例与告警用）
    int legacyCount() const;

    // 20261010 ZJH 文件路径
    QString filePath() const { return m_strFile; }

private:
    // 20261011 ZJH 一份
    struct Entry {
        align::CalibInfo info;    // 标定
        AsmCalibExtra    extra;   // 附带
    };
    QString                  m_strFile;     // 文件路径
    mutable QMutex           m_mutex;       // 保护下面三项
    QMap<QString, Entry>     m_map;         // 「相机/用途」→ 一份
    QMap<QString, Entry>     m_mapLegacy;   // Q1 旧条目：位置名 → 一份（迁完清空）
    bool                     m_bFileIsV1 = false;   // 盘上还是 v1（第一次落盘前另存 .v1）
    QHash<QString, QString>  m_mapFp;               // 20261026 ZJH P2-f2b：相机 → 此刻的标定指纹（空表 = 不核）
};

}   // namespace quartz::assembly
