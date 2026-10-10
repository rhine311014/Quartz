#pragma once
// 20261010 ZJH Q1-3 装配工位的标定存取（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.3、裁定 Q1-g）。
// 每个拍照位置一份 CalibInfo，按工位存、不分品种（标定是机构与相机的事，换型不重标）：recipes/assembly/<工位>/calib.json。
// Q1 只存像素 → 平台（XYD、固定相机）用到的 H、B、m、Q、φ、有效；畸变、求精中间量等随 Q2 的标定节点一起补
#include "AlignTypes.h"   // align::CalibInfo
#include <QMap>
#include <QMutex>
#include <QString>
#include <QStringList>

namespace quartz::assembly {

class AsmCalibStore {
public:
    // 20261010 ZJH strFile = recipes/assembly/<工位>/calib.json
    explicit AsmCalibStore(const QString& strFile);

    // 20261010 ZJH 读：不存在 = 空、不告警；读坏了 = 空 + 告警，坏文件另存 .bad。总返回 true
    bool load(QString* pWarn);
    // 20261010 ZJH 落盘（临时文件 + 改名）
    bool save(QString* pErr);
    // 20261010 ZJH 取某个位置的标定（没有返回 false）
    bool calib(const QString& strPosition, align::CalibInfo* pOut) const;
    // 20261010 ZJH 写某个位置的标定（内存里；save 才落盘）
    void setCalib(const QString& strPosition, const align::CalibInfo& info);
    // 20261010 ZJH 有标定的位置名（升序）
    QStringList positions() const;
    // 20261010 ZJH 文件路径
    QString filePath() const { return m_strFile; }

private:
    QString                          m_strFile;   // 文件路径
    mutable QMutex                   m_mutex;     // 保护 m_map
    QMap<QString, align::CalibInfo>  m_map;       // 位置名 → 标定
};

}   // namespace quartz::assembly
