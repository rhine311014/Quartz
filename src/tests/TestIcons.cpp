// 20261028 ZJH P3-b 视觉体系：界面图标（设计 docs/superpowers/specs/2026-10-28-quartz-p3-visual-system-design.md §2）。
// 测试进程只有 QCoreApplication，建不了 QPixmap / 按钮——测「着色 + 按缩放比渲染 + 缓存」的 iconImage、图标名表、
// 跟主题的语气取色，以及部署（Qt6Svg.dll 要拷到 exe 旁）。按钮上的图标靠界面子进程场景与实机截图
#include <doctest/doctest.h>

#include "IconNames.h"
#include "Icons.h"
#include "Theme.h"
#include "ThemeTokens.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QSet>
#include <QString>

using namespace quartz::ui;

namespace {

// 20261028 ZJH 仓库根（recipes 的上一级）
QString repoRoot() {
    return QDir(QString::fromUtf8(QUARTZ_REPO_RECIPES) + QStringLiteral("/..")).absolutePath();
}

// 20261028 ZJH 读仓库里的文本文件（读不到返回空）
QString readRepoText(const QString& strRel) {
    QFile f(repoRoot() + QLatin1Char('/') + strRel);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

// 20261028 ZJH 图里有没有一个「大半不透明、颜色就是它」的像素。Lucide 线宽 2 / 24，16 px 时只有 1.33 px，常常没有一个像素被完全盖住——
// 所以不要求不透明度 255；转成非预乘 ARGB 后颜色分量与给定色差在容差内即算
bool hasOpaquePixelOf(const QImage& img, const QColor& color) {
    const QImage argb = img.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < argb.height(); ++y)
        for (int x = 0; x < argb.width(); ++x) {
            const QColor c = argb.pixelColor(x, y);
            if (c.alpha() >= 128 && qAbs(c.red() - color.red()) + qAbs(c.green() - color.green()) + qAbs(c.blue() - color.blue()) <= 12) return true;
        }
    return false;
}

}  // namespace

TEST_CASE("P3-b 图标名表: IconNames.h 里每个名字资源里都有，资源里至少 80 个") {
    const QString strSrc = readRepoText(QStringLiteral("src/09界面/主题/IconNames.h"));
    REQUIRE_FALSE(strSrc.isEmpty());
    const QRegularExpression re(QStringLiteral("constexpr const char\\* k\\w+ = \"([a-z0-9-]+)\""));
    int nNames = 0;
    for (auto it = re.globalMatch(strSrc); it.hasNext();) {
        const QString strName = it.next().captured(1);
        CAPTURE(strName.toStdString());
        CHECK(iconExists(strName));   // 20261028 ZJH 名表里写了，资源里就得有
        ++nNames;
    }
    CHECK(nNames >= 60);               // 20261028 ZJH 名表没被正则漏抓（漏抓会让上面的检查空转）
    CHECK(iconNames().size() >= 80);   // 20261028 ZJH 资源确实编进来了（静态库上的资源初始化没丢）
}

TEST_CASE("P3-b 图标渲染: 着色是给定颜色、按缩放比放大位图、记下缩放比") {
    const QColor colorRed(QStringLiteral("#FF3B3B"));
    const QImage img1 = iconImage(QString::fromLatin1(icons::kStop), colorRed, 16, 1.0);
    REQUIRE_FALSE(img1.isNull());
    CHECK(img1.width() == 16);
    CHECK(img1.height() == 16);
    CHECK(hasOpaquePixelOf(img1, colorRed));                    // 20261028 ZJH currentColor 换成了给定颜色
    CHECK_FALSE(hasOpaquePixelOf(img1, QColor(Qt::black)));      // 20261028 ZJH 没有落回 SVG 缺省的黑
    const QImage img2 = iconImage(QString::fromLatin1(icons::kStop), colorRed, 16, 2.0);
    CHECK(img2.width() == 32);                                   // 20261028 ZJH 缩放比 2：物理像素翻倍
    CHECK(img2.devicePixelRatio() == doctest::Approx(2.0));      // 20261028 ZJH 记下缩放比，Qt 按 16 逻辑像素摆
    const QImage img15 = iconImage(QString::fromLatin1(icons::kStop), colorRed, 16, 1.5);
    CHECK(img15.width() == 24);                                  // 20261028 ZJH 150% 屏：24 物理像素
    // 20261028 ZJH 角上透明（不是整块涂色）
    CHECK(img1.convertToFormat(QImage::Format_ARGB32).pixelColor(0, 0).alpha() == 0);
}

TEST_CASE("P3-b 图标缓存: 同一张只画一次、换颜色另画、清缓存归零；名字不对返回空图不崩") {
    clearIconCache();
    CHECK(iconCacheSize() == 0);
    iconImage(QString::fromLatin1(icons::kPlay), QColor(Qt::white), 16, 1.0);
    CHECK(iconCacheSize() == 1);
    iconImage(QString::fromLatin1(icons::kPlay), QColor(Qt::white), 16, 1.0);
    CHECK(iconCacheSize() == 1);                                  // 20261028 ZJH 命中缓存
    iconImage(QString::fromLatin1(icons::kPlay), QColor(Qt::green), 16, 1.0);
    CHECK(iconCacheSize() == 2);                                  // 20261028 ZJH 颜色不同另一张
    iconImage(QString::fromLatin1(icons::kPlay), QColor(Qt::white), 16, 1.5);
    CHECK(iconCacheSize() == 3);                                  // 20261028 ZJH 缩放比不同另一张
    clearIconCache();
    CHECK(iconCacheSize() == 0);
    CHECK(iconImage(QStringLiteral("no-such-icon-p3b"), QColor(Qt::white)).isNull());
    CHECK_FALSE(iconExists(QStringLiteral("no-such-icon-p3b")));
    CHECK_FALSE(iconExists(QString()));
    CHECK(iconImage(QString::fromLatin1(icons::kPlay), QColor(Qt::white), 0, 1.0).isNull());   // 20261028 ZJH 尺寸非法
    CHECK(themedIcon(QStringLiteral("no-such-icon-p3b")).isNull());
    CHECK_FALSE(themedIcon(QString::fromLatin1(icons::kPlay)).isNull());
}

TEST_CASE("P3-b 图标语气: 取的是令牌里的颜色（面板上的状态色用文字那套）") {
    for (const ThemeTokens& t : {darkTokens(), lightTokens()}) {
        CAPTURE(themeKindName(t.kind));
        CHECK(iconToneColor(t, IconTone::Text) == t.colorText);
        CHECK(iconToneColor(t, IconTone::Dim) == t.colorTextDim);
        CHECK(iconToneColor(t, IconTone::Faint) == t.colorTextFaint);
        CHECK(iconToneColor(t, IconTone::Accent) == t.colorAccent);
        CHECK(iconToneColor(t, IconTone::Ok) == t.colorOkText);
        CHECK(iconToneColor(t, IconTone::Ng) == t.colorNgText);
        CHECK(iconToneColor(t, IconTone::Warn) == t.colorWarnText);
        CHECK(iconToneColor(t, IconTone::OnAccent) == t.colorOnAccent);
        CHECK(iconToneColor(t, IconTone::OnWarn) == t.colorOnWarn);   // 20261028 ZJH 评审：琥珀实心底上的深色
    }
}

TEST_CASE("P3-b 图标部署: Qt6Svg.dll 随主程序与测试程序拷到 exe 旁，许可证在资源目录里") {
    // 20261028 ZJH 漏拷的表现是现场机器（没装 Qt）双击报「找不到 Qt6Svg.dll」——开发机 PATH 上有 Qt，编译期与本机都看不出来（CLAUDE.md #9 同类坑）
    CHECK(readRepoText(QStringLiteral("src/10应用/CMakeLists.txt")).contains(QStringLiteral("$<TARGET_FILE:Qt6::Svg>")));
    CHECK(readRepoText(QStringLiteral("src/tests/CMakeLists.txt")).contains(QStringLiteral("$<TARGET_FILE:Qt6::Svg>")));
    // 20261028 ZJH 评审：不只看 CMake 文本——测试程序旁边真有 Qt6Svg（Debug 是 Qt6Svgd.dll）
    const QString strExeDir = QCoreApplication::applicationDirPath();
    CHECK((QFile::exists(strExeDir + QStringLiteral("/Qt6Svgd.dll")) || QFile::exists(strExeDir + QStringLiteral("/Qt6Svg.dll"))));
    const QString strLicense = readRepoText(QStringLiteral("resources/icons/LICENSE"));
    CHECK(strLicense.contains(QStringLiteral("ISC License")));   // 20261028 ZJH Lucide 的许可证随图标一起
}


// 20261028 ZJH P3-z（设计 §2 工具库类别图标，原型 A 色块）：彩底方块图标——四角透明、色块是给定底色、上面压着给定颜色的图标、按缩放比放大位图
TEST_CASE("P3-z tile icon: a rounded fill square with the glyph on top, scaled by the device pixel ratio") {
    const QColor colorFill(QStringLiteral("#2B5FA8"));   // 20261028 ZJH 类别色（采集那种蓝）
    const QColor colorGlyph(Qt::white);                   // 20261028 ZJH 彩底白字
    const QImage img = tileIconImage(QString::fromLatin1(icons::kCatAcquire), colorFill, colorGlyph, 18, 1.0);
    REQUIRE_FALSE(img.isNull());
    CHECK(img.width() == 18);
    const QImage a = img.convertToFormat(QImage::Format_ARGB32);   // 20261028 ZJH 方便取像素
    CHECK(a.pixelColor(0, 0).alpha() < 128);                        // 20261028 ZJH 圆角：四角透明
    CHECK(hasOpaquePixelOf(img, colorFill));                         // 20261028 ZJH 色块
    // 20261028 ZJH 上面的白色图标：小尺寸时线宽不到 2 px、像素全是与色块的混色，放大到 48 px 再找纯白（判的是「压了图标色」，不是小图的锐度）
    CHECK(hasOpaquePixelOf(tileIconImage(QString::fromLatin1(icons::kCatAcquire), colorFill, colorGlyph, 48, 1.0), colorGlyph));
    const QImage img15 = tileIconImage(QString::fromLatin1(icons::kCatAcquire), colorFill, colorGlyph, 16, 1.5);
    CHECK(img15.width() == 24);                                      // 20261028 ZJH 150% 屏：24 物理像素
    CHECK(img15.devicePixelRatio() == doctest::Approx(1.5));         // 20261028 ZJH 记下缩放比
    CHECK(tileIconImage(QStringLiteral("no-such-icon-p3z"), colorFill, colorGlyph).isNull());   // 20261028 ZJH 名字不对：空图不崩
}
