#pragma once
#include "AbiExport.h"
#include "CheckItem.h"   // 20260927 ZJH ④：isBranchSkipped 用保留字段名常量 kFieldSkipped
#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <HalconCpp.h>

namespace quartz::abi {

// 20260902 ZJH 结果表（spec §5.3）：键固定为「节点名.字段名」；标量值一律 QVariantList（单值即 N=1）；
// 坐标系表存 HHomMat2D，图像表存 HImage，点云只留槽位。每次运行新建一张，由工位线程独占写，运行结束冻结，所以不加锁
class ResultTable {
public:
    QUARTZ_ABI_API static QString keyOf(const QString& strNode, const QString& strField);
    QUARTZ_ABI_API void         setScalar(const QString& strNode, const QString& strField, const QVariantList& values);
    QUARTZ_ABI_API QVariantList scalar(const QString& strKey) const;          // 缺键返回空表
    QUARTZ_ABI_API bool         hasScalar(const QString& strKey) const;
    QUARTZ_ABI_API QStringList  scalarKeys() const;
    QUARTZ_ABI_API void                 setFrameMat(const QString& strNode, const QString& strField, const HalconCpp::HHomMat2D& hoMat);
    QUARTZ_ABI_API HalconCpp::HHomMat2D frameMat(const QString& strKey) const;   // 缺键返回单位阵
    QUARTZ_ABI_API bool                 hasFrameMat(const QString& strKey) const;
    QUARTZ_ABI_API void              setImage(const QString& strNode, const QString& strField, const HalconCpp::HImage& hoImage);
    QUARTZ_ABI_API HalconCpp::HImage image(const QString& strKey) const;      // 缺键返回空 HImage
    QUARTZ_ABI_API bool              hasImage(const QString& strKey) const;
    QUARTZ_ABI_API void       setPointCloud(const QString& strNode, const QString& strField, const QByteArray& raw);   // 槽位：只存不解释
    QUARTZ_ABI_API QByteArray pointCloud(const QString& strKey) const;
    QUARTZ_ABI_API void clear();
private:
    QHash<QString, QVariantList>          m_mapScalar;
    QHash<QString, HalconCpp::HHomMat2D>  m_mapFrameMat;
    QHash<QString, HalconCpp::HImage>     m_mapImage;
    QHash<QString, QByteArray>            m_mapCloud;
};

// 20260927 ZJH ④ 条件跳过：这个节点这一件是不是「不适用」（条件没放行，引擎写了 <节点>.skipped 标记，CheckItem.h 的 kFieldSkipped）。
// 判定据此当它不参与、PLC 写 / 发送结果据此给它的字段发中性值。「有且非空」才算：单跑沿用上一轮的表时，节点真跑会把
// 自己的旧标记写成空列表。header-only 内联，不进导出表、不动类布局（kAbiVersion 不变）
inline bool isBranchSkipped(const ResultTable& table, const QString& strNode) {
    const QVariantList lst = table.scalar(ResultTable::keyOf(strNode, QLatin1String(kFieldSkipped)));   // 缺键返回空表
    return !lst.isEmpty() && !lst.first().toString().isEmpty();
}

}
