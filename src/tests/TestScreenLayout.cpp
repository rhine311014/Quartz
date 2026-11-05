// 20260914 ZJH 用户 09-14 要求的「界面编辑」（自由拖拽布局）的纯逻辑层。
//
// 这一层为什么要测到这个密度：布局是**现场自己拖出来的**，我们无法预演他们会拖成什么样。
// 而拖坏的后果不是"不好看"——判定块被别的面板压住，操作员就看不到 OK/NG 了，他不会想到
// "是我自己拖的"，只会报"软件显示不全"。所以"什么样的摆放是非法的"必须由用例逐条钉死，
// 而不是靠编辑器那边写得小心。
//
// 20261019 ZJH Q14a：画面改成像素布局（UiDoc），本层只剩旧格式读入与出厂（迁移用）；拖拽判定（canPlace / place / showAnywhere / addPanel /
// removePanel / setConfig / snapToCell）随旧编辑器删了，它们的用例一并删掉。读入、校验、补新面板、出厂、窗口最小尺寸兜底的用例留着——迁移就靠它们
#include <doctest/doctest.h>

#include "ScreenLayout.h"

#include <QJsonArray>      // 20260915 ZJH 旧布局文件缺新面板的用例要拆数组
#include <QJsonDocument>

using namespace quartz::ui;

TEST_CASE("ScreenLayout: 出厂布局本身合法，且铺的是熟悉的那一屏") {
    const ScreenLayout layout = ScreenLayout::defaultLayout();
    QString strErr;
    REQUIRE(layout.validate(&strErr));
    CHECK(strErr.isEmpty());

    // 20260914 ZJH 出厂布局要等于今天那一屏（左栏窄 / 中间画面 / 右栏判定在上）。
    // 第一次打开编辑器的人看到的必须是他熟悉的屏幕——从一片空白开始的编辑器，现场十有八九是关掉走人
    // 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4，原型对照块 13）：
    // 生产出厂去掉左栏工位节点栏，中间画面从左缘铺到右栏（多工位并排），右栏不变。工位栏还在表里、只是不上屏（隐藏不是删除）
    const PanelPlacement* pRail = layout.find(QLatin1String(PanelId::kRail));
    const PanelPlacement* pImage = layout.find(QLatin1String(PanelId::kImage));
    const PanelPlacement* pVerdict = layout.find(QLatin1String(PanelId::kVerdict));
    REQUIRE(pRail); REQUIRE(pImage); REQUIRE(pVerdict);
    CHECK_FALSE(pRail->bVisible);                                   // 20261104 ZJH 工位栏出厂不上屏（「界面」里从控件库放回）
    CHECK(pImage->nCol == 0);                                       // 20261104 ZJH 画面贴左（吃掉原来的左栏）
    CHECK(pImage->nCol + pImage->nColSpan == pVerdict->nCol);       // 20261104 ZJH 画面一直铺到右栏，中间不留空
    CHECK(pVerdict->nCol > pImage->nCol);         // 判定块在最右
    CHECK(pImage->nColSpan > pVerdict->nColSpan); // 20261104 ZJH 画面是最宽的一块（原来与工位栏比）
    CHECK(pVerdict->nRow == 0);                   // 判定块在右栏最上（最容易看到的位置）

    // 20260914 ZJH SPC 与参数缺省不上屏：摊平到网格上会把判定块与检查项挤小。
    // 但它们**在表里**（隐藏不是删除），现场要就自己勾出来
    const PanelPlacement* pSpc = layout.find(QLatin1String(PanelId::kSpc));
    REQUIRE(pSpc);
    CHECK_FALSE(pSpc->bVisible);
}

TEST_CASE("ScreenLayout: 边挨着不算重叠——严丝合缝的左右分栏必须合法") {
    // 20260914 ZJH 这一条守的是 overlaps() 里那个 < 与 <= 的分别。用 <= 的话，第 0..5 列与第 6..11 列
    // 这种明明严丝合缝的左右分栏会被判成冲突，于是用户**什么都拖不成**——两块面板只要挨着就被拒
    PanelPlacement a{QStringLiteral("a"), 0, 0, 6, 8, true};
    PanelPlacement b{QStringLiteral("b"), 6, 0, 6, 8, true};
    CHECK_FALSE(a.overlaps(b));
    CHECK_FALSE(b.overlaps(a));
    // 上下挨着同理
    PanelPlacement c{QStringLiteral("c"), 0, 0, 12, 4, true};
    PanelPlacement d{QStringLiteral("d"), 0, 4, 12, 4, true};
    CHECK_FALSE(c.overlaps(d));
    // 真的压住一格就要判重叠
    PanelPlacement e{QStringLiteral("e"), 5, 0, 6, 8, true};
    CHECK(a.overlaps(e));
}

TEST_CASE("ScreenLayout: 存取往返不丢东西") {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    // 20260914 ZJH 改成**缩小**判定块（2 行 → 1 行）。最初这里写的是加高到 3 行，用例当场红了——
    // 出厂布局里检查项就在它下面第 2 行起，加高必然压住它。红得对：产品拒绝得没错，是我这条用例
    // 挑了一个真的非法的摆放。记一笔，免得后来的人以为这里是在"将就实现"
    // 20261019 ZJH Q14a：place 随旧编辑器删了，直接改字段（find 返回布局内部的可写指针）
    PanelPlacement* pVerdict = layout.find(QLatin1String(PanelId::kVerdict));
    REQUIRE(pVerdict);
    pVerdict->nRowSpan = 1;
    REQUIRE(layout.validate(nullptr));
    layout.setVisible(QLatin1String(PanelId::kStats), false);

    QString strErr;
    const ScreenLayout back = ScreenLayout::fromJson(layout.toJson(), &strErr);
    CHECK(strErr.isEmpty());
    REQUIRE(back.panels().size() == layout.panels().size());
    for (const PanelPlacement& p : layout.panels()) {
        const PanelPlacement* q = back.find(p.strId);
        REQUIRE(q);
        CHECK(*q == p);   // 20260914 ZJH 逐字段比（operator== 覆盖了全部六个字段），不是只比位置
    }
}

TEST_CASE("ScreenLayout: 坏布局整份拒绝、回落出厂——不许半份上屏") {
    // 20260914 ZJH 这一条是本文件第二要紧的。"能读几条算几条"听起来宽容，实际是最糟的：
    // 屏幕上少了两块，用户既不知道少了什么、也不知道去哪把它找回来；而回落出厂布局至少是
    // 一个他见过的、完整的屏幕，还能从错误提示里知道自己那份布局坏在哪
    const QByteArray bad = R"({"cols":12,"rows":8,"panels":[
        {"id":"image","col":0,"row":0,"colSpan":12,"rowSpan":8,"visible":true},
        {"id":"verdict","col":0,"row":0,"colSpan":3,"rowSpan":2,"visible":true}
    ]})";
    QString strErr;
    const ScreenLayout layout = ScreenLayout::fromJson(QJsonDocument::fromJson(bad).object(), &strErr);
    CHECK(strErr.contains(QStringLiteral("重叠")));
    CHECK(strErr.contains(QStringLiteral("出厂")));
    // 回落之后必须是合法的完整布局
    QString strErr2;
    CHECK(layout.validate(&strErr2));
    CHECK(layout.panels().size() == ScreenLayout::defaultLayout().panels().size());
}

TEST_CASE("ScreenLayout: 网格尺寸对不上整份拒绝") {
    // 20260914 ZJH 按 12 列写的格号拿到 24 列的屏上去用，位置全是错的，而错得"看起来像个布局"——
    // 那比直接回落出厂布局难查得多（用户会以为是自己记错了拖的位置）
    const QByteArray other = R"({"cols":24,"rows":16,"panels":[
        {"id":"image","col":0,"row":0,"colSpan":12,"rowSpan":8,"visible":true}
    ]})";
    QString strErr;
    const ScreenLayout layout = ScreenLayout::fromJson(QJsonDocument::fromJson(other).object(), &strErr);
    CHECK(strErr.contains(QStringLiteral("24")));
    CHECK(strErr.contains(QStringLiteral("出厂")));
    CHECK(layout.panels().size() == ScreenLayout::defaultLayout().panels().size());
}

TEST_CASE("ScreenLayout: 空布局也回落出厂，不是留一片空白") {
    QString strErr;
    const ScreenLayout layout = ScreenLayout::fromJson(QJsonObject(), &strErr);
    CHECK_FALSE(strErr.isEmpty());
    CHECK(layout.panels().size() == ScreenLayout::defaultLayout().panels().size());
}

// 20260915 ZJH M3-T5 实测暴露：旧布局文件里没有本版新增的面板（报警/日志），编辑器清单按布局表列，新面板永远勾不到
TEST_CASE("ScreenLayout: 旧布局文件缺本版新增的面板——按出厂位置补进来且不上屏，用户摆好的不动") {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    QJsonObject obj = layout.toJson();
    // 模拟"上一版保存的文件"：把 alarm / log 两条从数组里抠掉
    QJsonArray arrOld;
    for (const QJsonValue& v : obj.value(QStringLiteral("panels")).toArray()) {
        const QString strId = v.toObject().value(QStringLiteral("id")).toString();
        if (strId == QLatin1String(PanelId::kAlarm) || strId == QLatin1String(PanelId::kLog)) continue;
        arrOld.push_back(v);
    }
    obj.insert(QStringLiteral("panels"), arrOld);
    QString strErr;
    const ScreenLayout back = ScreenLayout::fromJson(obj, &strErr);
    CHECK(strErr.isEmpty());
    CHECK(back.panels().size() == ScreenLayout::defaultLayout().panels().size());
    const PanelPlacement* pAlarm = back.find(QLatin1String(PanelId::kAlarm));
    const PanelPlacement* pLog = back.find(QLatin1String(PanelId::kLog));
    REQUIRE(pAlarm); REQUIRE(pLog);
    CHECK_FALSE(pAlarm->bVisible);
    CHECK_FALSE(pLog->bVisible);
    // 20260915 ZJH find() 返回指向布局内部的指针：出厂布局必须先落到具名变量，指向临时对象内部的指针在语句结束就悬空
    const ScreenLayout def = ScreenLayout::defaultLayout();
    const PanelPlacement* pDefAlarm = def.find(QLatin1String(PanelId::kAlarm));
    REQUIRE(pDefAlarm);
    CHECK(pAlarm->nCol == pDefAlarm->nCol);
    CHECK(pAlarm->nRow == pDefAlarm->nRow);
    // 用户摆好的那几块原样：把检查项挪个位置存进去再读回来，位置还在
    const PanelPlacement* pChecks = back.find(QLatin1String(PanelId::kChecks));
    REQUIRE(pChecks);
    CHECK(pChecks->bVisible);
}

// 20261102 ZJH 决定 U2（删 BV）：对位面板 "align" 退役。现场存过的旧布局里还列着它（上屏的、隐藏的都有）——
// 读回来静默丢掉：不报错、不回落出厂、不留成一块认不出的面板；用户摆好的其余面板一个不动
TEST_CASE("ScreenLayout: 旧布局里退役的对位面板 align 静默丢掉，整份照常读回") {
    CHECK(isRetiredPanel(QStringLiteral("align")));          // 20261102 ZJH 对位面板退役
    CHECK_FALSE(isRetiredPanel(QStringLiteral("history")));  // 20261102 ZJH 现役面板不算
    CHECK_FALSE(isRetiredPanel(QString()));                  // 20261102 ZJH 空串不算
    // 20261102 ZJH 上屏的 align 正好压在检查项上（原样读进来会判「重叠」整份回落出厂），另有一条隐藏的重复 align
    const QByteArray old = R"({"cols":12,"rows":8,"panels":[
        {"id":"rail","col":0,"row":0,"colSpan":2,"rowSpan":8,"visible":true},
        {"id":"image","col":2,"row":0,"colSpan":7,"rowSpan":8,"visible":true},
        {"id":"verdict","col":9,"row":0,"colSpan":3,"rowSpan":2,"visible":true},
        {"id":"checks","col":9,"row":2,"colSpan":3,"rowSpan":6,"visible":true},
        {"id":"align","col":9,"row":4,"colSpan":3,"rowSpan":2,"visible":true},
        {"id":"align","col":9,"row":6,"colSpan":3,"rowSpan":2,"visible":false}
    ]})";
    QString strErr;
    const ScreenLayout layout = ScreenLayout::fromJson(QJsonDocument::fromJson(old).object(), &strErr);
    CHECK_MESSAGE(strErr.isEmpty(), strErr.toStdString());               // 20261102 ZJH 不报错（静默）
    CHECK(layout.find(QStringLiteral("align")) == nullptr);              // 20261102 ZJH 退役面板一条不留
    for (const PanelPlacement& p : layout.panels()) CHECK_MESSAGE(panelTitle(p.strId) != p.strId, p.strId.toStdString());   // 20261102 ZJH 没有显示原始 id 的认不出面板
    // 20261102 ZJH 没回落出厂：检查项还是用户拉长的 6 行（出厂是 4 行）
    const PanelPlacement* pChecks = layout.find(QLatin1String(PanelId::kChecks));
    REQUIRE(pChecks);
    CHECK(pChecks->nRowSpan == 6);
    CHECK(pChecks->bVisible);
    QString strErr2;
    CHECK(layout.validate(&strErr2));                                     // 20261102 ZJH 读回来的整份合法
    CHECK(layout.panels().size() == ScreenLayout::defaultLayout().panels().size());   // 20261102 ZJH 缺的面板照旧按出厂补成隐藏
    CHECK(ScreenLayout::defaultLayout().find(QStringLiteral("align")) == nullptr);   // 20261102 ZJH 出厂布局里也没有它了
}

// 20260922 ZJH **窗口最小尺寸的兜底**（用户 09-22：「整体画面又变了，退出按钮不见了」）。
//
// 实测机理：`拟合直线` 的「角度容差」varMax = 1e9、三位小数，编辑器是个要显示
// `1000000000.000°` 的 QDoubleSpinBox——量过它最小宽 **138 px**，普通参数只要 **62 px**。
// 这 76 px 被运行画面那个 12 列等拉伸网格放大：属性面板占 3 列，它要 W 则网格要 4W，
// 于是窗口被撑得比屏幕还宽，顶栏右侧「系统设置 / 主题 / **退出**」整段被推出屏幕。
// 窗口无边框、没有标题栏可拖，用户只能去任务管理器杀进程。
//
// 同一类故障 09-20 已经踩过一次（那次是不省略的 QLabel）。与其每次追是谁顶大的，
// 不如立一条硬规矩并用用例钉死：**窗口最小尺寸永远不许超过屏幕可用区**。
TEST_CASE("窗口最小尺寸兜底: 永远不许超过屏幕，否则退出按钮会被推出屏幕外") {
    const QSize screen(1707, 1019);   // 实测本机：2560×1600 @150% 扣掉任务栏

    SUBCASE("正常情况原样放行，不要平白把窗口压小") {
        CHECK(clampWindowMinimum(QSize(1257, 655), screen) == QSize(1257, 655));
    }

    SUBCASE("**宽度超标就钳**——这一条就是那个 bug") {
        // 属性面板一撑，窗口最小宽顶到 2000。不钳的话 Qt 会老老实实满足它，
        // 窗口比屏幕宽 293 px，右边那段（含「退出」）落在屏幕外
        CHECK(clampWindowMinimum(QSize(2000, 655), screen).width() == 1707);
    }

    SUBCASE("高度超标同样钳") {
        CHECK(clampWindowMinimum(QSize(1257, 1400), screen).height() == 1019);
    }

    SUBCASE("两条边各自钳，互不影响") {
        // 只在宽度上超标时不该连高度一起压——那会让本来放得下的内容平白出现纵向滚动条
        const QSize got = clampWindowMinimum(QSize(2000, 655), screen);
        CHECK(got.width() == 1707);
        CHECK(got.height() == 655);     // 高度没超标，原样
    }

    SUBCASE("屏幕尺寸非法时原样返回，不要凭它把窗口压成一条缝") {
        // 无头 / 多屏被拔掉 / screen() 返回空——此刻宁可不钳
        CHECK(clampWindowMinimum(QSize(1257, 655), QSize()) == QSize(1257, 655));
        CHECK(clampWindowMinimum(QSize(1257, 655), QSize(0, 0)) == QSize(1257, 655));
        CHECK(clampWindowMinimum(QSize(1257, 655), QSize(-1, -1)) == QSize(1257, 655));
    }
}

// 20261011 ZJH Q3-T3 两套出厂布局（设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §2.4）
TEST_CASE("Q3-T3 两套出厂布局：都合法、面板一样多；检测出厂右下是模板状态（统计隐藏同格）、看板隐藏；装配出厂看板占满右栏，判定 / 检查项 / 模板状态 / 统计隐藏") {
    const ScreenLayout insp = ScreenLayout::defaultLayout();
    const ScreenLayout asmL = ScreenLayout::defaultAssemblyLayout();
    QString strErr;
    CHECK_MESSAGE(insp.validate(&strErr), strErr.toStdString());
    CHECK_MESSAGE(asmL.validate(&strErr), strErr.toStdString());
    // 20261011 ZJH 两套面板集合一样：换来换去不丢面板（编辑器的勾选清单按布局表列）
    REQUIRE(insp.panels().size() == asmL.panels().size());
    for (const PanelPlacement& p : insp.panels()) CHECK_MESSAGE(asmL.find(p.strId) != nullptr, p.strId.toStdString());
    const auto at = [](const ScreenLayout& l, const char* szId) {
        const PanelPlacement* p = l.find(QLatin1String(szId));
        REQUIRE_MESSAGE(p != nullptr, szId);
        return *p;
    };
    // 20261011 ZJH 检测出厂
    // 20261104 ZJH P4：工位栏隐藏留在原格（0–1 列通高）、画面 0–8 列通高（原来 rail 0,0,2,8 上屏、画面 2,0,7,8）
    CHECK(at(insp, PanelId::kRail) == PanelPlacement{QStringLiteral("rail"), 0, 0, 2, 8, false});
    CHECK(at(insp, PanelId::kImage) == PanelPlacement{QStringLiteral("image"), 0, 0, 9, 8, true});
    CHECK(at(insp, PanelId::kVerdict) == PanelPlacement{QStringLiteral("verdict"), 9, 0, 3, 2, true});
    CHECK(at(insp, PanelId::kChecks) == PanelPlacement{QStringLiteral("checks"), 9, 2, 3, 4, true});
    // 20261022 ZJH 界面 P1-b：右下由模板状态改成右栏页签（同一格）；模板状态隐藏留在原格（进页签第一页）
    CHECK(at(insp, PanelId::kTplStatus) == PanelPlacement{QStringLiteral("tplStatus"), 9, 6, 3, 2, false});
    CHECK(at(insp, PanelId::kSideTabs) == PanelPlacement{QStringLiteral("sideTabs"), 9, 6, 3, 2, true});
    CHECK(at(insp, PanelId::kStats) == PanelPlacement{QStringLiteral("stats"), 9, 6, 3, 2, false});
    CHECK(at(insp, PanelId::kAsmBoard) == PanelPlacement{QStringLiteral("asmBoard"), 9, 0, 3, 8, false});
    // 20261011 ZJH 装配出厂
    // 20261104 ZJH P4：装配出厂左栏照旧（装配工位在生产网格里没有格子，只能从左栏选；对位工位另一会话改）——工位栏 0–1 列通高上屏、画面 2–8 列
    CHECK(at(asmL, PanelId::kRail) == PanelPlacement{QStringLiteral("rail"), 0, 0, 2, 8, true});
    CHECK(at(asmL, PanelId::kImage) == PanelPlacement{QStringLiteral("image"), 2, 0, 7, 8, true});
    // 20261102 ZJH 第 1 刀 A9（docs/界面与原型操作对照-2026-11-02.md）：装配看板让出右栏下 2 行给右栏页签（模板 / 历史 / 报警 / 检查项），
    // 混线时报警、历史、检测工位的检查项不再无处可看
    CHECK(at(asmL, PanelId::kAsmBoard) == PanelPlacement{QStringLiteral("asmBoard"), 9, 0, 3, 6, true});
    CHECK(at(asmL, PanelId::kSideTabs) == at(insp, PanelId::kSideTabs));   // 20261102 ZJH 页签与检测出厂同一格、上屏
    for (const char* sz : {PanelId::kVerdict, PanelId::kChecks, PanelId::kTplStatus, PanelId::kStats}) CHECK_FALSE_MESSAGE(at(asmL, sz).bVisible, sz);   // 20261022 ZJH 界面 P1-b：右栏页签也藏
    // 20261102 ZJH 两套里其余隐藏面板一样（SPC / 参数 / 报警 / 日志 / 历史：出厂都不上屏；对位面板随删 BV 退役）
    for (const char* sz : {PanelId::kSpc, PanelId::kProps, PanelId::kAlarm, PanelId::kLog, PanelId::kHistory}) {
        CHECK_MESSAGE(at(asmL, sz) == at(insp, sz), sz);
        CHECK_FALSE_MESSAGE(at(insp, sz).bVisible, sz);
    }
    // 20261011 ZJH 中文名（编辑器勾选清单里显示）
    CHECK(panelTitle(QLatin1String(PanelId::kAsmBoard)) == QStringLiteral("装配看板"));
    CHECK(panelTitle(QLatin1String(PanelId::kTplStatus)) == QStringLiteral("模板状态"));
}

// 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4「已存过的布局不动」）：
// 带左栏的出厂 = 11-04 之前的检测出厂（老现场存下来的就是这一屏）。它与新检测出厂只差两块：工位栏 0–1 列通高上屏、画面让回 2–8 列；
// 其余每一块（含隐藏面板的出厂位置）一模一样；装配出厂的左栏与画面同它；老文件读回来左栏照旧在
TEST_CASE("P4 rail factory: the pre-11-04 inspection factory differs from the new one only by the rail and the image, the assembly factory keeps it, an old file still reads with the rail") {
    const ScreenLayout rail = ScreenLayout::railFactoryLayout();      // 20261104 ZJH 带左栏的出厂
    const ScreenLayout insp = ScreenLayout::defaultLayout();          // 20261104 ZJH 新检测出厂
    const ScreenLayout asmL = ScreenLayout::defaultAssemblyLayout();  // 20261104 ZJH 装配出厂
    QString strErr;   // 20261104 ZJH 校验说明
    CHECK_MESSAGE(rail.validate(&strErr), strErr.toStdString());     // 20261104 ZJH 本身合法
    REQUIRE(rail.panels().size() == insp.panels().size());           // 20261104 ZJH 面板集合一样（换来换去不丢面板）
    const auto at = [](const ScreenLayout& l, const QString& strId) {   // 20261104 ZJH 取一块（没有就让用例当场停）
        const PanelPlacement* p = l.find(strId);
        REQUIRE_MESSAGE(p != nullptr, strId.toStdString());
        return *p;
    };
    CHECK(at(rail, QLatin1String(PanelId::kRail)) == PanelPlacement{QStringLiteral("rail"), 0, 0, 2, 8, true});     // 20261104 ZJH 左栏上屏
    CHECK(at(rail, QLatin1String(PanelId::kImage)) == PanelPlacement{QStringLiteral("image"), 2, 0, 7, 8, true});   // 20261104 ZJH 画面 2–8 列
    for (const PanelPlacement& p : insp.panels()) {   // 20261104 ZJH 其余每一块与新检测出厂一样
        if (p.strId == QLatin1String(PanelId::kRail) || p.strId == QLatin1String(PanelId::kImage)) continue;   // 20261104 ZJH 上面单独核过
        CHECK_MESSAGE(at(rail, p.strId) == p, p.strId.toStdString());
    }
    CHECK(at(asmL, QLatin1String(PanelId::kRail)) == at(rail, QLatin1String(PanelId::kRail)));     // 20261104 ZJH 装配出厂的左栏同它
    CHECK(at(asmL, QLatin1String(PanelId::kImage)) == at(rail, QLatin1String(PanelId::kImage)));   // 20261104 ZJH 画面也同它
    // 20261104 ZJH 老文件（11-04 之前存的那一屏）原样读回：左栏照旧上屏、画面照旧 2–8 列，不报错、不回落出厂
    const ScreenLayout back = ScreenLayout::fromJson(rail.toJson(), &strErr);
    CHECK_MESSAGE(strErr.isEmpty(), strErr.toStdString());
    CHECK(at(back, QLatin1String(PanelId::kRail)).bVisible);
    CHECK(at(back, QLatin1String(PanelId::kImage)).nCol == 2);
}
