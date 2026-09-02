#include "ResultTable.h"

namespace quartz::abi {

QString ResultTable::keyOf(const QString& strNode, const QString& strField) { return strNode + QLatin1Char('.') + strField; }
void ResultTable::setScalar(const QString& strNode, const QString& strField, const QVariantList& values) { m_mapScalar.insert(keyOf(strNode, strField), values); }
QVariantList ResultTable::scalar(const QString& strKey) const { return m_mapScalar.value(strKey); }
bool ResultTable::hasScalar(const QString& strKey) const { return m_mapScalar.contains(strKey); }
QStringList ResultTable::scalarKeys() const { return m_mapScalar.keys(); }
void ResultTable::setFrameMat(const QString& strNode, const QString& strField, const HalconCpp::HHomMat2D& hoMat) { m_mapFrameMat.insert(keyOf(strNode, strField), hoMat); }
HalconCpp::HHomMat2D ResultTable::frameMat(const QString& strKey) const {
    const auto it = m_mapFrameMat.constFind(strKey);
    if (it != m_mapFrameMat.constEnd()) return it.value();
    HalconCpp::HHomMat2D hoIdentity;
    hoIdentity.HomMat2dIdentity();   // 20260902 ZJH 缺键给单位阵：算子里不许出现「有没有基准坐标系」的分支（spec §5.4）
    return hoIdentity;
}
bool ResultTable::hasFrameMat(const QString& strKey) const { return m_mapFrameMat.contains(strKey); }
void ResultTable::setImage(const QString& strNode, const QString& strField, const HalconCpp::HImage& hoImage) { m_mapImage.insert(keyOf(strNode, strField), hoImage); }
HalconCpp::HImage ResultTable::image(const QString& strKey) const { return m_mapImage.value(strKey); }
bool ResultTable::hasImage(const QString& strKey) const { return m_mapImage.contains(strKey); }
void ResultTable::setPointCloud(const QString& strNode, const QString& strField, const QByteArray& raw) { m_mapCloud.insert(keyOf(strNode, strField), raw); }
QByteArray ResultTable::pointCloud(const QString& strKey) const { return m_mapCloud.value(strKey); }
void ResultTable::clear() { m_mapScalar.clear(); m_mapFrameMat.clear(); m_mapImage.clear(); m_mapCloud.clear(); }

}
