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

#include <utility>   // 20261028 ZJH P3-z：std::move（取底色的函数交给图标引擎）

namespace quartz::ui {

namespace {

constexpr int kCacheLimit = 2000;   // 20261028 ZJH 缓存上限：超了整个清掉重来（正常用量是几十个图标 × 两三种颜色 × 两三种尺寸）

// 20261028 ZJH 已读进来的 SVG 原文（名字 → 字节）；读过一次就不再碰资源
QHash<QString, QByteArray>& svgSources() {
    static QHash<QString, QByteArray> s_map;   // 20261028 ZJH 函数内静态：首次调用才建（避开跨文件静态初始化次序）
    return s_map;                              // 20261028 ZJH 交回同一份表
}

// 20261028 ZJH 渲染缓存（键 = 名字 | 颜色 | 尺寸 | 缩放比×100）
QHash<QString, QImage>& imageCache() {
    static QHash<QString, QImage> s_map;       // 20261028 ZJH 函数内静态：首次调用才建
    return s_map;                              // 20261028 ZJH 交回同一份缓存
}

// 20261028 ZJH 读一个图标的 SVG 原文；不存在返回空、并只警告一次（同一个错名字不刷屏）
QByteArray svgSource(const QString& strName) {
    auto& map = svgSources();                  // 20261028 ZJH 原文表
    const auto it = map.constFind(strName);                         // 20261028 ZJH 先查读过没有
    if (it != map.constEnd()) return it.value();                    // 20261028 ZJH 读过
    QFile f(QStringLiteral(":/icons/%1.svg").arg(strName));         // 20261028 ZJH 资源里的 SVG 文件
    QByteArray bytes;                          // 20261028 ZJH 读到的字节（读不到保持空）
    if (f.open(QIODevice::ReadOnly)) bytes = f.readAll();           // 20261028 ZJH 资源里有
    if (bytes.isEmpty()) {                     // 20261028 ZJH 没读到：名字不对或资源没编进来
        static QSet<QString> s_warned;                              // 20261028 ZJH 已经警告过的名字
        if (!s_warned.contains(strName)) {                          // 20261028 ZJH 这个名字头一回出错才警告
            s_warned.insert(strName);          // 20261028 ZJH 记下已警告
            qWarning("icon not found in resources: %s", qPrintable(strName));   // 20261028 ZJH 警告：资源里没有这个图标
        }
    }
    map.insert(strName, bytes);                                     // 20261028 ZJH 空的也记下，下次直接返回空
    return bytes;                              // 20261028 ZJH 交回原文（可能为空）
}

// 20261028 ZJH 按当前主题取色、按缩放比渲染的图标引擎（QIcon 每次要画 / 要位图时来问它）
class TintedSvgIconEngine : public QIconEngine {
public:
    TintedSvgIconEngine(const QString& strName, IconTone tone, IconTone toneChecked)
        : m_strName(strName), m_tone(tone), m_toneChecked(toneChecked) {}           // 20261028 ZJH 记下图标名、平时语气与勾上语气

    // 20261028 ZJH 直接画到画家上（按目标设备的缩放比渲染）
    void paint(QPainter* pPainter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override {
        if (!pPainter || rect.isEmpty()) return;                                    // 20261028 ZJH 没地方画
        const qreal dDpr = pPainter->device() ? pPainter->device()->devicePixelRatioF() : 1.0;   // 20261028 ZJH 目标设备缩放比
        const int nSide = qMin(rect.width(), rect.height());                        // 20261028 ZJH 方形图标，取短边
        const QImage img = iconImage(m_strName, colorFor(mode, state), nSide, dDpr);             // 20261028 ZJH 按模式 / 状态取色、按目标缩放比渲染（有缓存）
        if (img.isNull()) return;                                                   // 20261028 ZJH 名字不对：什么都不画
        const QRect rcTarget(rect.x() + (rect.width() - nSide) / 2, rect.y() + (rect.height() - nSide) / 2, nSide, nSide);   // 20261028 ZJH 居中
        pPainter->drawImage(rcTarget, img);            // 20261028 ZJH 画上去（位图带缩放比，按逻辑尺寸摆）
    }

    // 20261028 ZJH 老接口要位图：转到带缩放比的那个
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);   // 20261028 ZJH 没给缩放比的老接口：按 1 倍
    }

    // 20261028 ZJH Qt 6 按缩放比要位图走这里（按钮、标签都会来）
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal dScale) override {
        const int nSide = qMin(size.width(), size.height());                         // 20261028 ZJH 逻辑边长
        if (nSide <= 0) return QPixmap();                                            // 20261028 ZJH 尺寸非法
        // 20261028 ZJH 按模式 / 状态取色、按要的缩放比渲染（缩放比非法按 1 倍）
        const QImage img = iconImage(m_strName, colorFor(mode, state), nSide, dScale > 0 ? dScale : 1.0);
        return img.isNull() ? QPixmap() : QPixmap::fromImage(img);                   // 20261028 ZJH fromImage 保留缩放比
    }

    // 20261028 ZJH 实际尺寸：方形，取短边
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override {
        const int nSide = qMin(size.width(), size.height());   // 20261028 ZJH 方形
        return QSize(nSide, nSide);                            // 20261028 ZJH 交回方形尺寸
    }

    QIconEngine* clone() const override { return new TintedSvgIconEngine(m_strName, m_tone, m_toneChecked); }   // 20261028 ZJH 复制：同名、同两种语气
    QString key() const override { return QStringLiteral("quartzTintedSvg"); }   // 20261028 ZJH 引擎种类名
    QString iconName() override { return m_strName; }                            // 20261028 ZJH 图标名（用例按它认）
    bool isNull() override { return !iconExists(m_strName); }                    // 20261028 ZJH 资源里没有就是空图标

private:
    // 20261028 ZJH 模式 / 状态 → 颜色：禁用取禁用字、勾上取 toneChecked（主色实心底上要白）、其余取平时的语气
    QColor colorFor(QIcon::Mode mode, QIcon::State state) const {
        const ThemeTokens& t = Theme::instance().tokens();                          // 20261028 ZJH 画的这一刻的主题
        if (mode == QIcon::Disabled) return iconToneColor(t, IconTone::Faint);      // 20261028 ZJH 禁用：禁用字色
        if (mode == QIcon::Selected) return iconToneColor(t, IconTone::OnAccent);   // 20261028 ZJH 列表选中行是主色底
        if (state == QIcon::On) return iconToneColor(t, m_toneChecked);             // 20261028 ZJH 勾上：toneChecked（主色实心底上要白）
        return iconToneColor(t, m_tone);   // 20261028 ZJH 其余：平时的语气
    }

    QString m_strName;        // 20261028 ZJH 图标名
    IconTone m_tone;          // 20261028 ZJH 平时
    IconTone m_toneChecked;   // 20261028 ZJH 勾上时
};

// 20261028 ZJH P3-z：彩底方块图标的引擎——底色每次画时经 fnFill 按当前令牌取，图标取彩底白字；禁用时底色换禁用字色
class TintedTileIconEngine : public QIconEngine {
public:
    // 20261028 ZJH 记下图标名与取底色的函数
    TintedTileIconEngine(const QString& strName, std::function<QColor(const ThemeTokens&)> fnFill)
        : m_strName(strName), m_fnFill(std::move(fnFill)) {}   // 20261028 ZJH 记下图标名与取底色的函数

    // 20261028 ZJH 直接画到画家上（按目标设备的缩放比渲染）
    void paint(QPainter* pPainter, const QRect& rect, QIcon::Mode mode, QIcon::State) override {
        if (!pPainter || rect.isEmpty()) return;                                    // 20261028 ZJH 没地方画
        const qreal dDpr = pPainter->device() ? pPainter->device()->devicePixelRatioF() : 1.0;   // 20261028 ZJH 目标设备缩放比
        const int nSide = qMin(rect.width(), rect.height());                        // 20261028 ZJH 方形，取短边
        const QImage img = imageFor(mode, nSide, dDpr);                             // 20261028 ZJH 按此刻主题渲染（有缓存）
        if (img.isNull()) return;                                                   // 20261028 ZJH 名字不对：什么都不画
        const QRect rcTarget(rect.x() + (rect.width() - nSide) / 2, rect.y() + (rect.height() - nSide) / 2, nSide, nSide);   // 20261028 ZJH 居中
        pPainter->drawImage(rcTarget, img);   // 20261028 ZJH 画上去（位图带缩放比，按逻辑尺寸摆）
    }

    // 20261028 ZJH 老接口要位图：转到带缩放比的那个
    QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override {
        return scaledPixmap(size, mode, state, 1.0);   // 20261028 ZJH 没给缩放比的老接口：按 1 倍
    }

    // 20261028 ZJH Qt 6 按缩放比要位图走这里（树项、标签都会来）
    QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State, qreal dScale) override {
        const int nSide = qMin(size.width(), size.height());                         // 20261028 ZJH 逻辑边长
        if (nSide <= 0) return QPixmap();                                            // 20261028 ZJH 尺寸非法
        const QImage img = imageFor(mode, nSide, dScale > 0 ? dScale : 1.0);         // 20261028 ZJH 按缩放比渲染
        return img.isNull() ? QPixmap() : QPixmap::fromImage(img);                   // 20261028 ZJH fromImage 保留缩放比
    }

    // 20261028 ZJH 实际尺寸：方形，取短边
    QSize actualSize(const QSize& size, QIcon::Mode, QIcon::State) override {
        const int nSide = qMin(size.width(), size.height());   // 20261028 ZJH 方形
        return QSize(nSide, nSide);                            // 20261028 ZJH 交回方形尺寸
    }

    QIconEngine* clone() const override { return new TintedTileIconEngine(m_strName, m_fnFill); }   // 20261028 ZJH 复制：同名同取色函数
    QString key() const override { return QStringLiteral("quartzTintedTile"); }                      // 20261028 ZJH 引擎种类名
    QString iconName() override { return m_strName; }                                                // 20261028 ZJH 图标名（用例按它认）
    bool isNull() override { return !iconExists(m_strName); }                                        // 20261028 ZJH 资源里没有就是空图标

private:
    // 20261028 ZJH 模式 → 位图：禁用时底色换禁用字色（整块变灰），其余取 fnFill 给的底色；图标一律彩底白字
    QImage imageFor(QIcon::Mode mode, int nSide, qreal dDpr) const {
        const ThemeTokens& t = Theme::instance().tokens();                               // 20261028 ZJH 画的这一刻的主题
        const QColor colorFill = (mode == QIcon::Disabled || !m_fnFill) ? t.colorTextFaint : m_fnFill(t);   // 20261028 ZJH 底色
        return tileIconImage(m_strName, colorFill, t.colorOnAccent, nSide, dDpr);        // 20261028 ZJH 交回渲染好的方块图标
    }

    QString m_strName;                                       // 20261028 ZJH 图标名
    std::function<QColor(const ThemeTokens&)> m_fnFill;      // 20261028 ZJH 按令牌取底色
};

constexpr qreal kTileRadiusRatio = 0.25;   // 20261028 ZJH 方块圆角 = 边长的 1/4（原型 A：18 px 色块 4 px 圆角）
constexpr qreal kTileGlyphRatio = 2.0 / 3.0;   // 20261028 ZJH 方块上的图标 = 边长的 2/3（原型 A：18 px 色块压 12 px 图标）

}  // 20261028 ZJH namespace

// 20261028 ZJH 语气 → 令牌色（纯函数）
QColor iconToneColor(const ThemeTokens& t, IconTone tone) {
    switch (tone) {                            // 20261028 ZJH 按语气分派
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

// 20261028 ZJH 资源里有没有这个图标（空名字算没有）
bool iconExists(const QString& strName) {
    return !strName.isEmpty() && !svgSource(strName).isEmpty();   // 20261028 ZJH 读得到原文就算有
}

// 20261028 ZJH 资源里全部图标名（按名字排序）
QStringList iconNames() {
    QStringList lst;   // 20261028 ZJH 输出
    const QStringList lstFiles = QDir(QStringLiteral(":/icons")).entryList(QStringList{QStringLiteral("*.svg")}, QDir::Files, QDir::Name);   // 20261028 ZJH 资源目录下全部 .svg（按名字排序）
    for (const QString& strFile : lstFiles) lst << strFile.chopped(4);   // 20261028 ZJH 去掉 .svg
    return lst;        // 20261028 ZJH 交回名字表
}

// 20261028 ZJH 着色后按缩放比渲染成位图（规则见头文件）；名字不对或参数非法返回空图
QImage iconImage(const QString& strName, const QColor& color, int nSizePx, qreal dDpr) {
    if (nSizePx <= 0 || dDpr <= 0) return QImage();                                   // 20261028 ZJH 参数非法
    // 20261028 ZJH 评审次要 9：键含物理边长与千分缩放比（原来 qRound(dpr×100) 与 qCeil 物理边长口径不一，理论上会撞）
    const QString strKey = QStringLiteral("%1|%2|%3|%4|%5").arg(strName, color.name(QColor::HexArgb)).arg(nSizePx).arg(qCeil(nSizePx * dDpr)).arg(qRound(dDpr * 1000));
    auto& cache = imageCache();   // 20261028 ZJH 渲染缓存
    const auto it = cache.constFind(strKey);   // 20261028 ZJH 找画过的
    if (it != cache.constEnd()) return it.value();                                    // 20261028 ZJH 画过
    QByteArray bytes = svgSource(strName);     // 20261028 ZJH SVG 原文（拷一份：下面要替换颜色）
    if (bytes.isEmpty()) return QImage();                                             // 20261028 ZJH 没有这个图标
    bytes.replace("currentColor", color.name(QColor::HexRgb).toLatin1());             // 20261028 ZJH 着色（透明度在下面用画家的不透明度给）
    QSvgRenderer renderer(bytes);              // 20261028 ZJH 用着好色的原文建渲染器
    if (!renderer.isValid()) return QImage();                                         // 20261028 ZJH SVG 坏了
    const int nPhys = qCeil(nSizePx * dDpr);                                          // 20261028 ZJH 物理像素边长
    QImage img(nPhys, nPhys, QImage::Format_ARGB32_Premultiplied);                    // 20261028 ZJH 物理像素画布
    img.fill(Qt::transparent);                 // 20261028 ZJH 先铺透明
    {
        QPainter p(&img);                      // 20261028 ZJH 画在位图上（出了花括号就结束绘制）
        p.setRenderHint(QPainter::Antialiasing, true);   // 20261028 ZJH 线条抗锯齿
        p.setOpacity(color.alphaF());                                                 // 20261028 ZJH 半透明颜色
        renderer.render(&p, QRectF(0, 0, nPhys, nPhys));                              // 20261028 ZJH 铺满整张画布
    }
    img.setDevicePixelRatio(dDpr);                                                    // 20261028 ZJH 记下缩放比：Qt 按逻辑尺寸摆放
    if (cache.size() >= kCacheLimit) cache.clear();                                   // 20261028 ZJH 防无限涨
    cache.insert(strKey, img);                           // 20261028 ZJH 记进缓存
    return img;   // 20261028 ZJH 交回位图
}

// 20261028 ZJH 跟主题走的图标（规则见头文件）
QIcon themedIcon(const QString& strName, IconTone tone, IconTone toneChecked) {
    return QIcon(new TintedSvgIconEngine(strName, tone, toneChecked));   // 20261028 ZJH QIcon 接管引擎的所有权
}

// 20261028 ZJH 彩底方块图标（规则见头文件）；名字不对或参数非法返回空图
QImage tileIconImage(const QString& strName, const QColor& colorFill, const QColor& colorGlyph, int nSizePx, qreal dDpr) {
    if (nSizePx <= 0 || dDpr <= 0) return QImage();                                   // 20261028 ZJH 参数非法
    // 20261028 ZJH 缓存键：「tile|」前缀与线性图标的键分开；含底色、图标色、逻辑边长、千分缩放比
    const QString strKey = QStringLiteral("tile|%1|%2|%3|%4|%5").arg(strName, colorFill.name(QColor::HexArgb), colorGlyph.name(QColor::HexArgb))
                               .arg(nSizePx).arg(qRound(dDpr * 1000));   // 20261028 ZJH 缓存键
    auto& cache = imageCache();                                       // 20261028 ZJH 与线性图标共用的缓存（切主题清掉）
    const auto it = cache.constFind(strKey);                          // 20261028 ZJH 找画过的
    if (it != cache.constEnd()) return it.value();                                    // 20261028 ZJH 画过
    const int nGlyph = qMax(1, qRound(nSizePx * kTileGlyphRatio));                    // 20261028 ZJH 上面那个图标的逻辑边长
    const QImage imgGlyph = iconImage(strName, colorGlyph, nGlyph, dDpr);             // 20261028 ZJH 着好色的线性图标（同缩放比）
    if (imgGlyph.isNull()) return QImage();                                           // 20261028 ZJH 没有这个图标：整块都不画
    const int nPhys = qCeil(nSizePx * dDpr);                                          // 20261028 ZJH 物理像素边长
    QImage img(nPhys, nPhys, QImage::Format_ARGB32_Premultiplied);   // 20261028 ZJH 物理像素画布
    img.fill(Qt::transparent);                                                        // 20261028 ZJH 方块外的四角透明
    img.setDevicePixelRatio(dDpr);                                                    // 20261028 ZJH 先记缩放比：下面按逻辑坐标画
    {
        QPainter p(&img);   // 20261028 ZJH 画在方块图上
        p.setRenderHint(QPainter::Antialiasing, true);                                // 20261028 ZJH 圆角抗锯齿
        p.setPen(Qt::NoPen);                                                          // 20261028 ZJH 方块不描边
        p.setBrush(colorFill);                                                        // 20261028 ZJH 类别色
        // 20261028 ZJH P3-z1 评审：画布物理边长是向上取整的（1.25 倍时 18 → 23 不是 22.5），按画布的逻辑边长铺满，右下不留半像素透明
        const qreal dSide = nPhys / dDpr;                                             // 20261028 ZJH 画布的逻辑边长
        const qreal dRadius = dSide * kTileRadiusRatio;                               // 20261028 ZJH 圆角（逻辑像素）
        p.drawRoundedRect(QRectF(0, 0, dSide, dSide), dRadius, dRadius);              // 20261028 ZJH 色块铺满整格
        const qreal dOff = (dSide - nGlyph) / 2.0;                                    // 20261028 ZJH 图标居中的偏移
        p.drawImage(QRectF(dOff, dOff, nGlyph, nGlyph), imgGlyph);                    // 20261028 ZJH 压上白色图标（物理像素 1:1）
    }
    if (cache.size() >= kCacheLimit) cache.clear();                                   // 20261028 ZJH 防无限涨
    cache.insert(strKey, img);   // 20261028 ZJH 记进缓存
    return img;                                                                       // 20261028 ZJH 交回方块图标
}

// 20261028 ZJH 跟主题走的彩底方块图标（规则见头文件）
QIcon themedTileIcon(const QString& strName, std::function<QColor(const ThemeTokens&)> fnFill) {
    return QIcon(new TintedTileIconEngine(strName, std::move(fnFill)));   // 20261028 ZJH QIcon 接管引擎的所有权
}

int iconCacheSize() { return static_cast<int>(imageCache().size()); }     // 20261028 ZJH 缓存里有几张位图（测试用）

void clearIconCache() { imageCache().clear(); }                           // 20261028 ZJH 清缓存（切主题时调）

}
