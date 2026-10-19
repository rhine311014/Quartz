// 20261019 ZJH Q14e-T1：见 DataVizModel.h 头注
#include "DataVizModel.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>   // 20261019 ZJH 评审 A：有没有 jpg 解码插件
#include <QSaveFile>
#include <QSet>
#include <QVariantMap>

#include <algorithm>   // 20261019 ZJH std::sort / std::min / std::max
#include <cmath>       // 20261019 ZJH std::isfinite / std::floor / std::ceil / std::pow / std::log10

namespace quartz::ui {

// ---------------------------------------------------------------- 趋势缓存

// 20261019 ZJH 键（见头文件）
QString ExposeTrendStore::keyOf(const QString& strStation, const QString& strNode, const QString& strRef) {
    return strStation + QChar(0x1f) + strNode + QChar(0x1f) + strRef;   // 20261019 ZJH 单元分隔符：名字里不会有
}

// 20261019 ZJH 换登记（见头文件）
void ExposeTrendStore::setRegistrations(const QVector<TrendReg>& vecRegs) {
    QHash<QString, int> hashCap;   // 20261019 ZJH 新登记：键 → 容量（同一项取最大）
    QHash<QString, QString> hashStation;   // 20261019 ZJH 键 → 工位
    for (const TrendReg& r : vecRegs) {   // 20261019 ZJH 每条登记
        const QString strKey = keyOf(r.strStation, r.strNode, r.strRef);   // 20261019 ZJH 这一项的键
        const int nCap = std::clamp(r.nCapacity, 1, kMaxCapacity);   // 20261019 ZJH 钳进 [1, 上限]
        hashCap[strKey] = std::max(hashCap.value(strKey, 0), nCap);   // 20261019 ZJH 同一项取最大
        hashStation.insert(strKey, r.strStation);   // 20261019 ZJH 记工位
    }
    for (auto it = m_hashSeries.begin(); it != m_hashSeries.end();) {   // 20261019 ZJH 旧的：不再登记的丢
        if (!hashCap.contains(it.key())) it = m_hashSeries.erase(it);   // 20261019 ZJH 丢（连数据）
        else ++it;   // 20261019 ZJH 留着
    }
    for (auto it = hashCap.constBegin(); it != hashCap.constEnd(); ++it) {   // 20261019 ZJH 新登记的每一项
        Series& s = m_hashSeries[it.key()];   // 20261019 ZJH 有就取、没有就建（引用只在这一轮用：下面不再改表）
        s.nCapacity = it.value();   // 20261019 ZJH 容量
        if (s.vecPoints.size() > s.nCapacity) s.vecPoints.remove(0, s.vecPoints.size() - s.nCapacity);   // 20261019 ZJH 变小了：从最旧的截
    }
    m_hashByStation.clear();   // 20261019 ZJH 工位索引重建
    for (auto it = hashStation.constBegin(); it != hashStation.constEnd(); ++it) m_hashByStation[it.value()] << it.key();   // 20261019 ZJH 工位 → 键
}

// 20261019 ZJH 记一件（见头文件）
bool ExposeTrendStore::record(const QString& strStation, quint64 nPartNo, const QVector<vision::ExposedValue>& vecExposed) {
    const auto itKeys = m_hashByStation.constFind(strStation);   // 20261019 ZJH 这个工位登记了的项
    if (itKeys == m_hashByStation.constEnd()) return false;   // 20261019 ZJH 一项都没登记：不记
    for (const QString& strKey : itKeys.value()) {   // 20261019 ZJH 每一项
        const QString strNode = strKey.section(QChar(0x1f), 1, 1);   // 20261019 ZJH 节点
        const QString strRef = strKey.section(QChar(0x1f), 2, 2);    // 20261019 ZJH 引用
        TrendPoint pt;   // 20261019 ZJH 这一件的点（缺省无效）
        pt.nPartNo = nPartNo;   // 20261019 ZJH 件号
        for (const vision::ExposedValue& v : vecExposed) {   // 20261019 ZJH 在这一件的开放值里按节点 + 引用找（同 exposedValueOf）
            if (v.strNode != strNode || v.strRef != strRef) continue;   // 20261019 ZJH 不是它
            const bool bNumber = v.value.typeId() == QMetaType::Bool || v.value.typeId() == QMetaType::Int || v.value.typeId() == QMetaType::Float;   // 20261019 ZJH 布尔 / 整数 / 浮点才画
            if ((v.nFlags & vision::exposeflag::kValid) && bNumber) {   // 20261019 ZJH 有效的数值
                pt.dValue = v.value.toDouble();   // 20261019 ZJH 转成小数
                pt.bValid = std::isfinite(pt.dValue);   // 20261019 ZJH 有限才算（防御）
            }
            break;   // 20261019 ZJH 找到了
        }
        Series& s = m_hashSeries[strKey];   // 20261019 ZJH 这一项的序列（登记了才在索引里，一定在）
        s.vecPoints.push_back(pt);   // 20261019 ZJH 记一点
        if (s.vecPoints.size() > s.nCapacity) s.vecPoints.remove(0, s.vecPoints.size() - s.nCapacity);   // 20261019 ZJH 超容量：丢最旧的
    }
    return true;   // 20261019 ZJH 记了
}

// 20261019 ZJH 一项的序列（见头文件）
QVector<TrendPoint> ExposeTrendStore::series(const QString& strStation, const QString& strNode, const QString& strRef) const {
    return m_hashSeries.value(keyOf(strStation, strNode, strRef)).vecPoints;   // 20261019 ZJH 没登记：空
}

// 20261019 ZJH 清数据（见头文件）
void ExposeTrendStore::clear() {
    for (Series& s : m_hashSeries) s.vecPoints.clear();   // 20261019 ZJH 每项清空（登记与容量留着）
}

// 20261019 ZJH 多值整串能不能显示（见头文件）
bool exposedValuesUsable(const vision::ExposedValue& v) {
    return !v.lstValues.isEmpty() && (v.nFlags & vision::exposeflag::kComputed) && !(v.nFlags & vision::exposeflag::kNodeFailed);   // 20261019 ZJH 三条都满足
}

// ---------------------------------------------------------------- 表格

// 20261019 ZJH 属性 → 单元格清单（见头文件）
QVector<UiTableCell> uiTableCellsFromProp(const QVariant& v, int nRows, int nCols) {
    QHash<QPair<int, int>, UiTableCell> hash;   // 20261019 ZJH 行列 → 格子（重复的后一个盖前一个）
    for (const QVariant& item : v.toList()) {   // 20261019 ZJH 每一项
        if (item.typeId() != QMetaType::QVariantMap) continue;   // 20261019 ZJH 不是对象：跳过
        const QVariantMap m = item.toMap();   // 20261019 ZJH 这一项
        bool bR = false;   // 20261019 ZJH 行读得出
        bool bC = false;   // 20261019 ZJH 列读得出
        UiTableCell c;   // 20261019 ZJH 这一格
        c.nRow = m.value(QStringLiteral("r")).toInt(&bR);   // 20261019 ZJH 行
        c.nCol = m.value(QStringLiteral("c")).toInt(&bC);   // 20261019 ZJH 列
        if (!bR || !bC || c.nRow < 0 || c.nRow >= nRows || c.nCol < 0 || c.nCol >= nCols) continue;   // 20261019 ZJH 读不出 / 出界：丢
        c.strText = m.value(QStringLiteral("text")).toString();   // 20261019 ZJH 文字（原样：空白也算用户写的）
        c.strExpose = m.value(QStringLiteral("expose")).toString().trimmed();   // 20261019 ZJH 开放项名（去空白）
        if (c.strText.isEmpty() && c.strExpose.isEmpty()) {   // 20261019 ZJH 空格：不存（之前同位置的也清掉）
            hash.remove(qMakePair(c.nRow, c.nCol));   // 20261019 ZJH 清
            continue;   // 20261019 ZJH 下一项
        }
        hash.insert(qMakePair(c.nRow, c.nCol), c);   // 20261019 ZJH 收下（重复的盖掉）
    }
    QVector<UiTableCell> vec = hash.values();   // 20261019 ZJH 收下的（Qt 6 里 QList 就是 QVector）
    std::sort(vec.begin(), vec.end(), [](const UiTableCell& a, const UiTableCell& b) { return a.nRow != b.nRow ? a.nRow < b.nRow : a.nCol < b.nCol; });   // 20261019 ZJH 先行后列
    return vec;   // 20261019 ZJH 交回
}

// 20261019 ZJH 单元格清单 → 属性（见头文件）
QVariantList uiTableCellsToProp(const QVector<UiTableCell>& vecCells) {
    QVariantList lst;   // 20261019 ZJH 结果
    for (const UiTableCell& c : vecCells) {   // 20261019 ZJH 每一格
        QVariantMap m;   // 20261019 ZJH 这一项
        m.insert(QStringLiteral("r"), c.nRow);   // 20261019 ZJH 行
        m.insert(QStringLiteral("c"), c.nCol);   // 20261019 ZJH 列
        if (!c.strText.isEmpty()) m.insert(QStringLiteral("text"), c.strText);   // 20261019 ZJH 文字
        if (!c.strExpose.isEmpty()) m.insert(QStringLiteral("expose"), c.strExpose);   // 20261019 ZJH 开放项
        lst << m;   // 20261019 ZJH 收下
    }
    return lst;   // 20261019 ZJH 交回
}

// 20261019 ZJH 表格每格显示什么（见头文件）
QVector<UiTableShown> uiTableFill(int nRows, int nCols, bool bVertical, const QVector<UiTableCell>& vecCells, const QHash<QPair<int, int>, UiTableCellValue>& hashValues) {
    QVector<UiTableShown> vec(std::max(0, nRows) * std::max(0, nCols));   // 20261019 ZJH 按行优先
    if (vec.isEmpty()) return vec;   // 20261019 ZJH 没有格子
    const auto at = [nCols](int r, int c) { return r * nCols + c; };   // 20261019 ZJH 行列 → 下标
    QSet<int> setBound;   // 20261019 ZJH 连了开放项的格子（铺值撞上它就停）
    for (const UiTableCell& c : vecCells) {   // 20261019 ZJH 先放固定文字
        if (c.nRow < 0 || c.nRow >= nRows || c.nCol < 0 || c.nCol >= nCols) continue;   // 20261019 ZJH 出界（防御）
        vec[at(c.nRow, c.nCol)].strText = c.strText;   // 20261019 ZJH 固定文字
        vec[at(c.nRow, c.nCol)].strTip = c.strText;    // 20261019 ZJH 悬停看全文（放不下省略时）
        if (!c.strExpose.isEmpty()) setBound.insert(at(c.nRow, c.nCol));   // 20261019 ZJH 连了开放项
    }
    for (const UiTableCell& c : vecCells) {   // 20261019 ZJH 再放值（按先行后列）
        if (c.strExpose.isEmpty() || c.nRow < 0 || c.nRow >= nRows || c.nCol < 0 || c.nCol >= nCols) continue;   // 20261019 ZJH 没连 / 出界
        const UiTableCellValue val = hashValues.value(qMakePair(c.nRow, c.nCol));   // 20261019 ZJH 这一格的值（没给 = 没有值）
        UiTableShown& first = vec[at(c.nRow, c.nCol)];   // 20261019 ZJH 起始格
        first.bValue = true;   // 20261019 ZJH 是值
        first.strTip = val.strTip;   // 20261019 ZJH 悬停：来源 / 原因
        if (val.lstTexts.isEmpty()) {   // 20261019 ZJH 没有有效值
            first.strText = QStringLiteral("—");   // 20261019 ZJH 同 Q14c 标签（符号，i18n: skip）
            continue;   // 20261019 ZJH 下一格
        }
        first.strText = val.lstTexts.first();   // 20261019 ZJH 第一个值盖过文字（同 MERLIC）
        first.strTip = val.strTip.isEmpty() ? first.strText : first.strText + QLatin1Char('\n') + val.strTip;   // 20261019 ZJH 评审 B-D12：悬停先给完整的值（放不下省略了也看得到）、再给来源
        int r = c.nRow;   // 20261019 ZJH 往后铺的位置
        int col = c.nCol;   // 20261019 ZJH 同上
        int nShown = 1;   // 20261019 ZJH 已放了几个
        for (; nShown < val.lstTexts.size(); ++nShown) {   // 20261019 ZJH 其余的值
            if (bVertical) ++r; else ++col;   // 20261019 ZJH 下一格（垂直往下、水平往右）
            if (r >= nRows || col >= nCols) break;   // 20261019 ZJH 到边：截掉
            if (setBound.contains(at(r, col))) break;   // 20261019 ZJH 撞上另一个连了开放项的格子：截掉（它有自己的值）
            UiTableShown& s = vec[at(r, col)];   // 20261019 ZJH 这一格
            s.strText = val.lstTexts.at(nShown);   // 20261019 ZJH 值盖过文字
            s.strTip = val.strTip.isEmpty() ? s.strText : s.strText + QLatin1Char('\n') + val.strTip;   // 20261019 ZJH 悬停：这一格完整的值 + 来源
            s.bValue = true;   // 20261019 ZJH 是值
        }
        const int nCut = static_cast<int>(val.lstTexts.size()) - nShown;   // 20261019 ZJH 截掉几个
        if (nCut > 0) first.strTip += QCoreApplication::translate("quartz::ui::DataViz", "（还有 %1 个没显示：格子不够）").arg(nCut);   // 20261019 ZJH 说一声
    }
    return vec;   // 20261019 ZJH 交回
}

// ---------------------------------------------------------------- 函数图

// 20261019 ZJH Y 量程（见头文件）
UiPlotRange uiPlotRange(const QVector<QVector<double>>& vecCurves, bool bAuto, double dFixMin, double dFixMax, bool bLimits, double dLower, double dUpper) {
    UiPlotRange r;   // 20261019 ZJH 结果
    if (!bAuto) {   // 20261019 ZJH 固定
        r.dMin = std::min(dFixMin, dFixMax);   // 20261019 ZJH 反了对调
        r.dMax = std::max(dFixMin, dFixMax);   // 20261019 ZJH 同上
        if (r.dMax == r.dMin) r.dMax = r.dMin + 1;   // 20261019 ZJH 相等：上面加 1（不让量程为 0）
        return r;   // 20261019 ZJH 交回
    }
    bool bAny = false;   // 20261019 ZJH 有没有有限值
    double dLo = 0;   // 20261019 ZJH 最小
    double dHi = 0;   // 20261019 ZJH 最大
    const auto take = [&](double d) {   // 20261019 ZJH 收一个值
        if (!std::isfinite(d)) return;   // 20261019 ZJH 断线 / 无穷：不算
        if (!bAny) { dLo = dHi = d; bAny = true; return; }   // 20261019 ZJH 第一个
        dLo = std::min(dLo, d);   // 20261019 ZJH 更小
        dHi = std::max(dHi, d);   // 20261019 ZJH 更大
    };
    for (const QVector<double>& vec : vecCurves) for (double d : vec) take(d);   // 20261019 ZJH 每条曲线的每个值
    if (bLimits) { take(dLower); take(dUpper); }   // 20261019 ZJH 显示着的边界也要看得见
    if (!bAny) return r;   // 20261019 ZJH 没有值：0–1
    // 20261019 ZJH 全是同一个值：上下各加宽 max(1, |值|×5%)（评审 A：极大值 ±1 被浮点吞掉、量程为 0 → 坐标 0/0）
    const double dPad = dHi == dLo ? std::max(1.0, std::abs(dLo) * 0.05) : (dHi - dLo) * 0.05;   // 20261019 ZJH 各留 5%
    r.dMin = dLo - dPad;   // 20261019 ZJH 下
    r.dMax = dHi + dPad;   // 20261019 ZJH 上
    if (!std::isfinite(r.dMin) || !std::isfinite(r.dMax) || !(r.dMax > r.dMin)) return UiPlotRange{};   // 20261019 ZJH 还是退化（溢出）：0–1
    return r;   // 20261019 ZJH 交回
}

// 20261019 ZJH 刻度（见头文件）
QVector<double> uiNiceTicks(double dMin, double dMax, int nMaxTicks, double dMinStep) {
    QVector<double> vec;   // 20261019 ZJH 结果
    if (!std::isfinite(dMin) || !std::isfinite(dMax) || dMax <= dMin) return {dMin, dMax};   // 20261019 ZJH 退化：两端
    const int nWant = std::max(2, nMaxTicks);   // 20261019 ZJH 至少 2 个
    const double dRaw = (dMax - dMin) / (nWant - 1);   // 20261019 ZJH 粗步长
    const double dMag = std::pow(10.0, std::floor(std::log10(dRaw)));   // 20261019 ZJH 数量级
    double dStep = dMag * 10;   // 20261019 ZJH 缺省 10 × 数量级（下面挑最小的够用的）
    for (double dMul : {1.0, 2.0, 5.0, 10.0}) {   // 20261019 ZJH 1 / 2 / 5 / 10 倍
        if (dMag * dMul >= dRaw) { dStep = dMag * dMul; break; }   // 20261019 ZJH 第一个不小于粗步长的
    }
    if (dMinStep > 0 && dStep < dMinStep) dStep = dMinStep;   // 20261019 ZJH 评审 A：不小于最小步长（横轴按整数走）
    const double dFirst = std::ceil(dMin / dStep - 1e-9) * dStep;   // 20261019 ZJH 第一个落在范围里的刻度
    for (int i = 0; vec.size() < nWant + 1; ++i) {   // 20261019 ZJH 逐个（评审 A：按 第一个 + i × 步长 算，不累加浮点误差）
        const double d = dFirst + i * dStep;   // 20261019 ZJH 第 i 个
        if (d > dMax + dStep * 1e-9) break;   // 20261019 ZJH 出了范围：停
        vec << d;   // 20261019 ZJH 收下（Q14e 变异 M23：第一个 = 整数 × 步长，落在 0 的那个恰好是 +0，不用再夹）
    }
    if (vec.size() < 2) return {dMin, dMax};   // 20261019 ZJH 范围太窄落不下两个：两端
    return vec;   // 20261019 ZJH 交回
}

// ---------------------------------------------------------------- 图片

// 20261019 ZJH 拷图（见头文件）
QString uiImportImage(const QString& strSrcPath, const QString& strAssetPrefix, const QString& strRecipesRoot, QString* pWhy) {
    const QFileInfo fi(strSrcPath);   // 20261019 ZJH 源文件
    const QString strExt = fi.suffix().toLower();   // 20261019 ZJH 扩展名（小写）
    static const QStringList s_lstExt{QStringLiteral("png"), QStringLiteral("bmp"), QStringLiteral("jpg"), QStringLiteral("jpeg")};   // 20261019 ZJH 认的格式（现场部署了这几种的解码）
    if (!s_lstExt.contains(strExt)) {   // 20261019 ZJH 不认
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::DataViz", "只认 png / bmp / jpg 图片");   // 20261019 ZJH 说原因
        return QString();   // 20261019 ZJH 失败
    }
    QFile src(strSrcPath);   // 20261019 ZJH 读源
    if (!src.open(QIODevice::ReadOnly)) {   // 20261019 ZJH 打不开
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::DataViz", "读不了「%1」").arg(QDir::toNativeSeparators(strSrcPath));   // 20261019 ZJH 说原因
        return QString();   // 20261019 ZJH 失败
    }
    constexpr qint64 kMaxBytes = 50LL * 1024 * 1024;   // 20261019 ZJH 评审 A：上限 50 MB（界面线程整个读进来解一遍，选错一个几百 MB 的文件会卡住）
    if (src.size() > kMaxBytes) {   // 20261019 ZJH 太大
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::DataViz", "「%1」太大（超过 50 MB）").arg(fi.fileName());   // 20261019 ZJH 说原因
        return QString();   // 20261019 ZJH 失败
    }
    const QByteArray arrBytes = src.readAll();   // 20261019 ZJH 整个读进来
    src.close();   // 20261019 ZJH 关
    QImage img;   // 20261019 ZJH 试解一下：读不出来的图不收
    if ((strExt == QLatin1String("jpg") || strExt == QLatin1String("jpeg")) && !QImageReader::supportedImageFormats().contains("jpeg")) {   // 20261019 ZJH 评审 A：这台机器没有 jpg 解码插件
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::DataViz", "这台机器读不了 jpg（缺图片格式插件 qjpeg）：换成 png");   // 20261019 ZJH 说清（不说成「不是能读的图片」）
        return QString();   // 20261019 ZJH 失败
    }
    if (arrBytes.isEmpty() || !img.loadFromData(arrBytes)) {   // 20261019 ZJH 空 / 解不出
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::DataViz", "「%1」不是能读的图片").arg(fi.fileName());   // 20261019 ZJH 说原因
        return QString();   // 20261019 ZJH 失败
    }
    const QString strHash = QString::fromLatin1(QCryptographicHash::hash(arrBytes, QCryptographicHash::Sha1).toHex().left(12));   // 20261019 ZJH 按内容命名（同一张图只拷一份）
    const QString strPrefix = strAssetPrefix.trimmed().isEmpty() ? QStringLiteral("assets") : QDir::fromNativeSeparators(strAssetPrefix.trimmed());   // 20261019 ZJH 资产前缀（空 = 缺省 assets）
    const QString strRel = QDir::cleanPath(strPrefix + QStringLiteral("/ui/") + strHash + QLatin1Char('.') + strExt);   // 20261019 ZJH 相对 recipes 根（评审 A：前缀带尾斜杠时不出 //）
    const QString strDst = QDir(strRecipesRoot).filePath(strRel);   // 20261019 ZJH 绝对路径
    if (QFileInfo::exists(strDst)) return strRel;   // 20261019 ZJH 已经有这张图（内容一样）：直接用
    if (!QDir().mkpath(QFileInfo(strDst).absolutePath())) {   // 20261019 ZJH 建目录失败
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::DataViz", "建不了目录「%1」").arg(QDir::toNativeSeparators(QFileInfo(strDst).absolutePath()));   // 20261019 ZJH 说原因
        return QString();   // 20261019 ZJH 失败
    }
    QSaveFile dst(strDst);   // 20261019 ZJH 原子写（写一半不留半截文件）
    if (!dst.open(QIODevice::WriteOnly) || dst.write(arrBytes) != arrBytes.size() || !dst.commit()) {   // 20261019 ZJH 写失败
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::DataViz", "写不了「%1」").arg(QDir::toNativeSeparators(strDst));   // 20261019 ZJH 说原因
        return QString();   // 20261019 ZJH 失败
    }
    return strRel;   // 20261019 ZJH 交回相对路径
}

// 20261019 ZJH 图片路径 → 绝对路径（见头文件）
QString uiImagePath(const QString& strRel, const QString& strRecipesRoot) {
    if (strRel.trimmed().isEmpty()) return QString();   // 20261019 ZJH 没图
    const QString str = QDir::fromNativeSeparators(strRel.trimmed());   // 20261019 ZJH 统一斜杠
    if (QDir::isAbsolutePath(str)) return str;   // 20261019 ZJH 手改成绝对路径的：原样
    return QDir(strRecipesRoot).filePath(str);   // 20261019 ZJH 拼 recipes 根
}

}  // namespace quartz::ui
