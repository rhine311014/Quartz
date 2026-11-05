#include "ResultTable.h"

namespace quartz::abi {

QString ResultTable::keyOf(const QString& strNode, const QString& strField) { return strNode + QLatin1Char('.') + strField; }  // 20261031 ZJH 键 = 节点名 + 点 + 字段名
void ResultTable::setScalar(const QString& strNode, const QString& strField, const QVariantList& values) { m_mapScalar.insert(keyOf(strNode, strField), values); }  // 20261031 ZJH 写入或覆盖一个标量键
QVariantList ResultTable::scalar(const QString& strKey) const { return m_mapScalar.value(strKey); }  // 20261031 ZJH 读标量，缺键返回空列表
bool ResultTable::hasScalar(const QString& strKey) const { return m_mapScalar.contains(strKey); }    // 20261031 ZJH 有没有这个标量键
QStringList ResultTable::scalarKeys() const { return m_mapScalar.keys(); }  // 20261031 ZJH 全部标量键
void ResultTable::setFrameMat(const QString& strNode, const QString& strField, const HalconCpp::HHomMat2D& hoMat) { m_mapFrameMat.insert(keyOf(strNode, strField), hoMat); }  // 20261031 ZJH 写入或覆盖一个坐标系键
// 20261031 ZJH 读坐标系，缺键给单位阵
HalconCpp::HHomMat2D ResultTable::frameMat(const QString& strKey) const {
    const auto it = m_mapFrameMat.constFind(strKey);                        // 20261031 ZJH 在坐标系表里找这个键
    if (it != m_mapFrameMat.constEnd()) return it.value();                  // 20261031 ZJH 找到就返回存的矩阵
    HalconCpp::HHomMat2D hoIdentity;  // 20261031 ZJH 没找到：造一个矩阵并置成单位阵
    hoIdentity.HomMat2dIdentity();   // 20260902 ZJH 缺键给单位阵：算子里不许出现「有没有基准坐标系」的分支（spec §5.4）
    return hoIdentity;               // 20261031 ZJH 缺键返回单位阵
}
bool ResultTable::hasFrameMat(const QString& strKey) const { return m_mapFrameMat.contains(strKey); }  // 20261031 ZJH 有没有这个坐标系键
void ResultTable::setImage(const QString& strNode, const QString& strField, const HalconCpp::HImage& hoImage) { m_mapImage.insert(keyOf(strNode, strField), hoImage); }  // 20261031 ZJH 写入或覆盖一个图像键
HalconCpp::HImage ResultTable::image(const QString& strKey) const { return m_mapImage.value(strKey); }  // 20261031 ZJH 读图，缺键返回空图
bool ResultTable::hasImage(const QString& strKey) const { return m_mapImage.contains(strKey); }         // 20261031 ZJH 有没有这个图像键
void ResultTable::setPointCloud(const QString& strNode, const QString& strField, const QByteArray& raw) { m_mapCloud.insert(keyOf(strNode, strField), raw); }            // 20261031 ZJH 写入或覆盖一个点云键
QByteArray ResultTable::pointCloud(const QString& strKey) const { return m_mapCloud.value(strKey); }    // 20261031 ZJH 读点云原始字节，缺键返回空
void ResultTable::clear() { m_mapScalar.clear(); m_mapFrameMat.clear(); m_mapImage.clear(); m_mapCloud.clear(); }  // 20261031 ZJH 一次清空四张表

}
