#include "Icons.h"
#include "Theme.h"

#include <QDir>
#include <QFile>
#include <QHash>
#include <QIconEngine>
#include <QPainter>
#include <QPixmap>
#include <QSet>
#include <QSvgRenderer>
#include <QtMath>

namespace quartz::ui {

namespace {

constexpr int kCacheLimit = 2000;   // 20261028 ZJH 缓存上限：超了整个清掉重来（正常用量是几十个图标 × 两三种颜色 × 两三种尺寸）

// 20261028 ZJH 已读进来的 SVG 原文（名字 → 字节）；读过一次就不再碰资源
QHash<QString, QByteArray>& svgSources() {
    static QHash<QString, QByteArray> s_map;
    return s_map;
}

// 20261028 ZJH 渲染缓存（键 = 名字 | 颜色 | 尺寸 | 缩放比×100）
QHash<QString, QImage>& imageCache() {
    static QHash<QString, QImage> s_map;
    return s_map;
}

// 20261028 ZJH 读一个图标的 SVG 原文；不存在返回空、并只警告一次（同一个错名字不刷屏）
QByteArray svgSource(const QString& strName) {
    auto& map = svgSources();
    const auto it = map.constFind(strName);
    if (it != map.constEnd()) return it.value();                    // 20261028 ZJH 读过
    QFile f(QStringLiteral(":/icons/%1.svg").arg(strName));
    QByteArray bytes;
    if (f.open(QIODevice::ReadOnly)) bytes = f.readAll();           // 20261028 ZJH 资源里有
    if (bytes.isEmpty()) {
        static QSet<QString> s_warned;                              // 20261028 ZJH 已经警告过的名字
        if (!s_warned.contains(strName)) {
            s_warned.insert(strName);
            qWarning("icon not found in resources: %s", qPrintable(strName));
        }
    }
    map.insert(strName, bytes);                                     // 20261028 ZJH 空的也记下，下次直接返回空
    return bytes;
}

// 20261028 ZJH 按当前主题取色、按缩放比渲染的图标引擎（QIcon 每次要画 / 要位图时来问它）
class TintedSvgIconEngine : public QIconEngine {
public:
    TintedSvgIconEngine(const QString& strName, IconTone tone, IconTone toneChecked)
        : m_strName(strName), m_tone(tone), m_toneChecked(toneChecked) {}

    // 20261028 ZJH 直接画到画家上（按目标设备的缩放比渲染）
    void paint(QPainter* pPainter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        if (!pPainter || rect.isEmpty()) return;                                    // 20261028 ZJH 没地方画
        const qreal dDpr = pPainter->device() ? pPainter->device()->devicePixelRatioF() : 1.0;   // 20261028 ZJH 目标设备缩放比
        const int nSide = qMin(rect.width(), rect.height());                        // 20261028 ZJH 方形图标，取短边
        const QImage img = iconImage(m_strName, colorFor(mode, state), nSide, dDpr);
        if (img.isNull()) return;                                                   // 20261028 ZJH 名字不对：什么都不画
        const QRect rcTarget(rect.x() + (rect.width() - nSide) / 2, rect.y() + (rect.height() - nSide) / 2, nSide, nSide);   // 20261028 ZJH 居中
        pPainter->drawImage(rcTarget, img);
    }

    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);   // 20261028 ZJH 没给缩放比的老接口：按 1 倍
    }

    // 20261028 ZJH Qt 6 按缩放比要位图走这里（按钮、标签都会来）
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal dScale) override {
        const int nSide = qMin(size.width(), size.height());                         // 20261028 ZJH 逻辑边长
        if (nSide <= 0) return QPixmap();                                            // 20261028 ZJH 尺寸非法
        const QImage img = iconImage(m_strName, colorFor(mode, state), nSide, dScale > 0 ? dScale : 1.0);
        return img.isNull() ? QPixmap() : QPixmap::fromImage(img);                   // 20261028 ZJH fromImage 保留缩放比
    }

    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override {
        const int nSide = qMin(size.width(), size.height());   // 20261028 ZJH 方形
        return QSize(nSide, nSide);
    }

    QIconEngine* clone() const override { return new TintedSvgIconEngine(m_strName, m_tone, m_toneChecked); }
    QString key() const override { return QStringLiteral("quartzTintedSvg"); }
    QString iconName() override { return m_strName; }
    bool isNull() override { return !iconExists(m_strName); }

private:
    // 20261028 ZJH 模式 / 状态 → 颜色：禁用取禁用字、勾上取 toneChecked（主色实心底上要白）、其余取平时的语气
    QColor colorFor(QIcon::Mode mode, QIcon::State state) const {
        const ThemeTokens& t = Theme::instance().tokens();
        if (mode == QIcon::Disabled) return iconToneColor(t, IconTone::Faint);
        if (mode == QIcon::Selected) return iconToneColor(t, IconTone::OnAccent);   // 20261028 ZJH 列表选中行是主色底
        if (state == QIcon::On) return iconToneColor(t, m_toneChecked);
        return iconToneColor(t, m_tone);
    }

    QString m_strName;        // 20261028 ZJH 图标名
    IconTone m_tone;          // 20261028 ZJH 平时
    IconTone m_toneChecked;   // 20261028 ZJH 勾上时
};

}  // namespace

QColor iconToneColor(const ThemeTokens& t, IconTone tone) {
    switch (tone) {
    case IconTone::Text:     return t.colorText;       // 20261028 ZJH 正文
    case IconTone::Dim:      return t.colorTextDim;    // 20261028 ZJH 次要
    case IconTone::Faint:    return t.colorTextFaint;  // 20261028 ZJH 禁用 / 空状态
    case IconTone::Accent:   return t.colorAccent;     // 20261028 ZJH 强调
    case IconTone::Ok:       return t.colorOkText;     // 20261028 ZJH 面板上的 OK（文字色那套，不是填充色）
    case IconTone::Ng:       return t.colorNgText;     // 20261028 ZJH 面板上的 NG
    case IconTone::Warn:     return t.colorWarnText;   // 20261028 ZJH 面板上的警示
    case IconTone::OnAccent: return t.colorOnAccent;   // 20261028 ZJH 彩底（主色 / OK / NG 实心）上的白
    case IconTone::OnWarn:   return t.colorOnWarn;     // 20261028 ZJH 评审 P3-bcd 重要 3：琥珀实心底（预览停检）上的深色
    }
    return t.colorText;   // 20261028 ZJH 兜底：不会走到（switch 覆盖全部枚举）
}

bool iconExists(const QString& strName) {
    return !strName.isEmpty() && !svgSource(strName).isEmpty();   // 20261028 ZJH 读得到原文就算有
}

QStringList iconNames() {
    QStringList lst;
    const QStringList lstFiles = QDir(QStringLiteral(":/icons")).entryList(QStringList{QStringLiteral("*.svg")}, QDir::Files, QDir::Name);
    for (const QString& strFile : lstFiles) lst << strFile.chopped(4);   // 20261028 ZJH 去掉 .svg
    return lst;
}

QImage iconImage(const QString& strName, const QColor& color, int nSizePx, qreal dDpr) {
    if (nSizePx <= 0 || dDpr <= 0) return QImage();                                   // 20261028 ZJH 参数非法
    // 20261028 ZJH 评审次要 9：键含物理边长与千分缩放比（原来 qRound(dpr×100) 与 qCeil 物理边长口径不一，理论上会撞）
    const QString strKey = QStringLiteral("%1|%2|%3|%4|%5").arg(strName, color.name(QColor::HexArgb)).arg(nSizePx).arg(qCeil(nSizePx * dDpr)).arg(qRound(dDpr * 1000));
    auto& cache = imageCache();
    const auto it = cache.constFind(strKey);
    if (it != cache.constEnd()) return it.value();                                    // 20261028 ZJH 画过
    QByteArray bytes = svgSource(strName);
    if (bytes.isEmpty()) return QImage();                                             // 20261028 ZJH 没有这个图标
    bytes.replace("currentColor", color.name(QColor::HexRgb).toLatin1());             // 20261028 ZJH 着色（透明度在下面用画家的不透明度给）
    QSvgRenderer renderer(bytes);
    if (!renderer.isValid()) return QImage();                                         // 20261028 ZJH SVG 坏了
    const int nPhys = qCeil(nSizePx * dDpr);                                          // 20261028 ZJH 物理像素边长
    QImage img(nPhys, nPhys, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setOpacity(color.alphaF());                                                 // 20261028 ZJH 半透明颜色
        renderer.render(&p, QRectF(0, 0, nPhys, nPhys));
    }
    img.setDevicePixelRatio(dDpr);                                                    // 20261028 ZJH 记下缩放比：Qt 按逻辑尺寸摆放
    if (cache.size() >= kCacheLimit) cache.clear();                                   // 20261028 ZJH 防无限涨
    cache.insert(strKey, img);
    return img;
}

QIcon themedIcon(const QString& strName, IconTone tone, IconTone toneChecked) {
    return QIcon(new TintedSvgIconEngine(strName, tone, toneChecked));   // 20261028 ZJH QIcon 接管引擎的所有权
}

int iconCacheSize() { return static_cast<int>(imageCache().size()); }

void clearIconCache() { imageCache().clear(); }

}
