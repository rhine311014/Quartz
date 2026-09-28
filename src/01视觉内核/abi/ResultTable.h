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
    // 20260928 ZJH ⑤b 逐个检测：删掉一个节点的全部键（标量 / 坐标系 / 图 / 点云）。按键的**最后一个点**切出节点名、整段相等才删
    //（与 NodeRefs 的 renamedResultKey 同口径：节点名可以带点，「卡尺」与「卡尺.左」并存时删「卡尺」不碰「卡尺.左」的键）。
    // 引擎每一个开跑前把区内节点的旧键清掉、写回前清主表里区内节点上一轮的键。类内 inline：不进导出表、不动布局（kAbiVersion 不变）
    void removeNode(const QString& strNode) {
        removeKeysOf(m_mapScalar, strNode);
        removeKeysOf(m_mapFrameMat, strNode);
        removeKeysOf(m_mapImage, strNode);
        removeKeysOf(m_mapCloud, strNode);
    }
private:
    // 20260928 ZJH removeNode 的一张表：逐个比节点名、命中就删（erase 返回下一个，边删边走）
    template <typename Map>
    static void removeKeysOf(Map& map, const QString& strNode) {
        for (auto it = map.begin(); it != map.end();) {
            const qsizetype nDot = it.key().lastIndexOf(QLatin1Char('.'));   // 没有点的键不属于任何节点
            if (nDot > 0 && QStringView(it.key()).left(nDot) == strNode) it = map.erase(it);
            else ++it;
        }
    }
    QHash<QString, QVariantList>          m_mapScalar;
    QHash<QString, HalconCpp::HHomMat2D>  m_mapFrameMat;
    QHash<QString, HalconCpp::HImage>     m_mapImage;
    QHash<QString, QByteArray>            m_mapCloud;
};

// 20260927 ZJH ④ 条件跳过：这个节点这一件是不是「不适用」（条件没放行，引擎写了 <节点>.skipped 标记，CheckItem.h 的 kFieldSkipped）。
// 判定据此当它不参与、PLC 写 / 发送结果据此给它的字段发中性值。「有且非空」才算：单跑沿用上一轮的表时，节点真跑会把
// 自己的旧标记写成空列表。header-only 内联，不进导出表、不动类布局（kAbiVersion 不变）
// 20260928 ZJH ⑤b：标记多了一种值 noinstance（逐个检测的源这一件一个都没有，区内「没有可测」）。本函数对**两种都**返回真——
// 判定据此当它不参与（同 J2）、PLC 写 / 发送结果据此发中性值，两种跳过对它们是一回事；要分原因用下面两个函数
inline bool isBranchSkipped(const ResultTable& table, const QString& strNode) {
    const QVariantList lst = table.scalar(ResultTable::keyOf(strNode, QLatin1String(kFieldSkipped)));   // 缺键返回空表
    return !lst.isEmpty() && !lst.first().toString().isEmpty();
}

// 20260928 ZJH ⑤b：标记的原因（第一个元素：kSkipBranch / kSkipNoInstance）；没有标记返回空串。引擎单跑播种「不适用」只认 branch
inline QString skipMarkerOf(const ResultTable& table, const QString& strNode) {
    const QVariantList lst = table.scalar(ResultTable::keyOf(strNode, QLatin1String(kFieldSkipped)));
    return lst.isEmpty() ? QString() : lst.first().toString();
}

// 20260928 ZJH ⑤b：这个节点这一件「没有可测」时，是哪个逐个检测的源没有（标记第二个元素）；不是这种标记返回空串。判定点名源用
inline QString noInstanceSourceOf(const ResultTable& table, const QString& strNode) {
    const QVariantList lst = table.scalar(ResultTable::keyOf(strNode, QLatin1String(kFieldSkipped)));
    if (lst.size() < 2 || lst.first().toString() != QLatin1String(kSkipNoInstance)) return QString();
    return lst.at(1).toString();
}

}
