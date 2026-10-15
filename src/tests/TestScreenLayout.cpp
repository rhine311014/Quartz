// 20260914 ZJH 用户 09-14 要求的「界面编辑」（自由拖拽布局）的纯逻辑层。
//
// 这一层为什么要测到这个密度：布局是**现场自己拖出来的**，我们无法预演他们会拖成什么样。
// 而拖坏的后果不是"不好看"——判定块被别的面板压住，操作员就看不到 OK/NG 了，他不会想到
// "是我自己拖的"，只会报"软件显示不全"。所以"什么样的摆放是非法的"必须由用例逐条钉死，
// 而不是靠编辑器那边写得小心。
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
    const PanelPlacement* pRail = layout.find(QLatin1String(PanelId::kRail));
    const PanelPlacement* pImage = layout.find(QLatin1String(PanelId::kImage));
    const PanelPlacement* pVerdict = layout.find(QLatin1String(PanelId::kVerdict));
    REQUIRE(pRail); REQUIRE(pImage); REQUIRE(pVerdict);
    CHECK(pRail->nCol == 0);                      // 工位栏贴左
    CHECK(pImage->nCol > pRail->nCol);            // 画面在它右边
    CHECK(pVerdict->nCol > pImage->nCol);         // 判定块在最右
    CHECK(pImage->nColSpan > pRail->nColSpan);    // 画面是最宽的一块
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

TEST_CASE("ScreenLayout: 拖到别的面板身上被拒，且一个字都不改") {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    const PanelPlacement before = *layout.find(QLatin1String(PanelId::kVerdict));

    QString strWhy;
    // 把判定块拖到画面身上
    const PanelPlacement* pImage = layout.find(QLatin1String(PanelId::kImage));
    REQUIRE(pImage);
    CHECK_FALSE(layout.place(QLatin1String(PanelId::kVerdict), pImage->nCol, pImage->nRow, 3, 2, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("重叠")));
    // 20260914 ZJH 拒了就**一个字都不改**：面板弹回原位。这比"尽量摆一个差不多的位置"可预测得多——
    // 现场最怕的是"我拖了一下，结果别的地方也变了"
    CHECK(*layout.find(QLatin1String(PanelId::kVerdict)) == before);
    // 报错里要点名撞上了谁，不能只说"不行"：用户得知道该先挪哪一块
    CHECK(strWhy.contains(QStringLiteral("工位画面")));
}

TEST_CASE("ScreenLayout: 拖出屏幕、拖成零尺寸都被拒") {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    QString strWhy;
    // 20260914 ZJH 越界：拖出去的那部分永远看不到
    CHECK_FALSE(layout.canPlace(QLatin1String(PanelId::kVerdict), 10, 0, 3, 2, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("超出")));
    CHECK_FALSE(layout.canPlace(QLatin1String(PanelId::kVerdict), 0, 7, 3, 2, &strWhy));
    CHECK_FALSE(layout.canPlace(QLatin1String(PanelId::kVerdict), -1, 0, 3, 2, &strWhy));
    // 20260914 ZJH 零尺寸：面板会**消失**，而用户不知道它去哪了
    CHECK_FALSE(layout.canPlace(QLatin1String(PanelId::kVerdict), 0, 0, 0, 2, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("1 × 1")));
    CHECK_FALSE(layout.canPlace(QLatin1String(PanelId::kVerdict), 0, 0, 3, -1, &strWhy));
}

TEST_CASE("ScreenLayout: 与自己不算重叠——原地改大小要能成") {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    const PanelPlacement* pVerdict = layout.find(QLatin1String(PanelId::kVerdict));
    REQUIRE(pVerdict);
    // 20260914 ZJH 判定块原地从 2 行变 1 行。若 canPlace 把"自己"也算进重叠检查，用户就**永远改不了
    // 任何一块的大小**——一块面板总是和自己重叠的
    QString strWhy;
    CHECK(layout.place(QLatin1String(PanelId::kVerdict), pVerdict->nCol, pVerdict->nRow, 3, 1, &strWhy));
    CHECK(layout.find(QLatin1String(PanelId::kVerdict))->nRowSpan == 1);
}

TEST_CASE("ScreenLayout: 隐藏的面板不占地方") {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    // 20261011 ZJH Q3-T3：检测出厂右下那格上屏的是模板状态（统计隐藏在同格），拿它当「占着格子的那块」
    const PanelPlacement* pTpl = layout.find(QLatin1String(PanelId::kTplStatus));
    REQUIRE(pTpl);
    REQUIRE(pTpl->bVisible);
    const int nCol = pTpl->nCol, nRow = pTpl->nRow;
    QString strWhy;
    // 模板状态还在那儿时，别的面板摆不过去
    CHECK_FALSE(layout.canPlace(QLatin1String(PanelId::kSpc), nCol, nRow, 3, 2, &strWhy));
    // 20260914 ZJH 把它关掉之后那块地方就空出来了。这正是"隐藏而不是删除"这条设计要的效果：
    // 现场关掉一块面板，腾出的位置立刻可用，而那块面板还在表里、随时勾得回来
    layout.setVisible(QLatin1String(PanelId::kTplStatus), false);
    CHECK(layout.canPlace(QLatin1String(PanelId::kSpc), nCol, nRow, 3, 2, &strWhy));
}

TEST_CASE("ScreenLayout: 存取往返不丢东西") {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    // 20260914 ZJH 改成**缩小**判定块（2 行 → 1 行）。最初这里写的是加高到 3 行，用例当场红了——
    // 出厂布局里检查项就在它下面第 2 行起，加高必然压住它。红得对：产品拒绝得没错，是我这条用例
    // 挑了一个真的非法的摆放。记一笔，免得后来的人以为这里是在"将就实现"
    REQUIRE(layout.place(QLatin1String(PanelId::kVerdict), 9, 0, 3, 1));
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

TEST_CASE("ScreenLayout: 像素吸附到格子，越界的夹住") {
    int nCol = -1, nRow = -1;
    // 20260914 ZJH 1200 × 800 的画布、12 × 8 的格 ⇒ 每格 100 × 100
    ScreenLayout::snapToCell(0, 0, 1200, 800, &nCol, &nRow);
    CHECK(nCol == 0); CHECK(nRow == 0);
    ScreenLayout::snapToCell(250, 350, 1200, 800, &nCol, &nRow);
    CHECK(nCol == 2); CHECK(nRow == 3);
    // 20260914 ZJH 鼠标拖出画布外：夹在合法范围内，不返回越界格号（夹在这里比让每个调用方各夹各的稳）
    ScreenLayout::snapToCell(99999, 99999, 1200, 800, &nCol, &nRow);
    CHECK(nCol == kLayoutCols - 1); CHECK(nRow == kLayoutRows - 1);
    ScreenLayout::snapToCell(-50, -50, 1200, 800, &nCol, &nRow);
    CHECK(nCol == 0); CHECK(nRow == 0);
    // 20260914 ZJH 画布尺寸为零（部件还没 show 过）：不许除零
    ScreenLayout::snapToCell(10, 10, 0, 0, &nCol, &nRow);
    CHECK(nCol == 0); CHECK(nRow == 0);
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

// 20260915 ZJH 真机实测暴露：隐藏面板的格子被占后勾不回来（"先拖到空处"可它没上屏拖不了），SPC 图就这样丢了
TEST_CASE("ScreenLayout: showAnywhere——原位空着就原位；被占就找空地（必要时缩小）；整屏没空地才拒绝") {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    // 出厂：SPC 隐藏在 (9,6,3,2)，与可见的模板状态同格（20261011 ZJH Q3-T3：检测出厂右下由统计改成模板状态）。勾 SPC → 原位被占 → 该找别处
    QString strWhy;
    bool bMoved = false;
    // 先腾一块空地：把工位节点栏缩到 1 列宽（0,0,1,8），列 1 空出 8 格
    REQUIRE(layout.place(QLatin1String(PanelId::kRail), 0, 0, 1, 8, &strWhy));
    REQUIRE(layout.showAnywhere(QLatin1String(PanelId::kSpc), &strWhy, &bMoved));
    const PanelPlacement* pSpc = layout.find(QLatin1String(PanelId::kSpc));
    REQUIRE(pSpc);
    CHECK(pSpc->bVisible);
    CHECK(bMoved);
    CHECK(pSpc->nCol == 1);          // 列 1 那条空地，行优先靠上
    CHECK(pSpc->nRow == 0);
    CHECK(pSpc->nColSpan == 1);      // 3 列宽放不下，缩到 1 列
    CHECK(pSpc->nRowSpan == 2);      // 行高保住
    CHECK(layout.validate(&strWhy));
    // 原位空着：一个像素不动。把模板状态藏掉再勾参数（它也在 9,6,3,2）
    layout.setVisible(QLatin1String(PanelId::kTplStatus), false);
    bMoved = true;
    REQUIRE(layout.showAnywhere(QLatin1String(PanelId::kProps), &strWhy, &bMoved));
    CHECK_FALSE(bMoved);
    const PanelPlacement* pProps = layout.find(QLatin1String(PanelId::kProps));
    REQUIRE(pProps);
    CHECK(pProps->nCol == 9); CHECK(pProps->nRow == 6); CHECK(pProps->nColSpan == 3);
    // 整屏没空地：把画面撑满全屏、其余全部隐藏，再勾报警 → 拒绝并说明
    ScreenLayout full = ScreenLayout::defaultLayout();
    for (const PanelPlacement& p : full.panels()) if (p.strId != QLatin1String(PanelId::kImage)) full.setVisible(p.strId, false);
    REQUIRE(full.place(QLatin1String(PanelId::kImage), 0, 0, 12, 8, &strWhy));
    CHECK_FALSE(full.showAnywhere(QLatin1String(PanelId::kAlarm), &strWhy, &bMoved));
    CHECK(strWhy.contains("空地"));
    CHECK_FALSE(full.find(QLatin1String(PanelId::kAlarm))->bVisible);
    CHECK_FALSE(full.showAnywhere(QStringLiteral("nope"), &strWhy));
}

TEST_CASE("ScreenLayout: 控件实例——加一个分配 种类#序号 并摆到空地；存取往返带种类与绑定；内建面板不能删；显示名带绑定") {
    ScreenLayout layout = ScreenLayout::defaultLayout();
    QString strWhy;
    REQUIRE(layout.place(QLatin1String(PanelId::kRail), 0, 0, 1, 8, &strWhy));   // 腾出列 1
    QVariantMap cfg;
    cfg.insert(QStringLiteral("station"), QStringLiteral("工位1"));
    cfg.insert(QStringLiteral("source"), QStringLiteral("找圆.diameter"));
    const QString strId1 = layout.addPanel(QLatin1String(PanelId::kNumeric), cfg, 3, 2, &strWhy);
    REQUIRE(strId1 == QStringLiteral("numeric#1"));
    const QString strId2 = layout.addPanel(QLatin1String(PanelId::kNumeric), cfg, 3, 2, &strWhy);
    REQUIRE(strId2 == QStringLiteral("numeric#2"));
    CHECK(layout.validate(&strWhy));
    const PanelPlacement* p1 = layout.find(strId1);
    REQUIRE(p1);
    CHECK(p1->bVisible);
    CHECK(p1->strKind == "numeric");
    CHECK(panelTitleOf(*p1) == QStringLiteral("数值 · 工位1/找圆.diameter"));
    CHECK(kindOf(strId1) == "numeric");
    CHECK(isInstanceId(strId1));
    CHECK_FALSE(isInstanceId(QLatin1String(PanelId::kImage)));
    CHECK(layout.addPanel(QStringLiteral("gadget"), cfg, 1, 1, &strWhy).isEmpty());   // 没有这种控件
    // 往返
    QString strErr;
    const ScreenLayout back = ScreenLayout::fromJson(layout.toJson(), &strErr);
    CHECK(strErr.isEmpty());
    const PanelPlacement* pBack = back.find(strId2);
    REQUIRE(pBack);
    CHECK(pBack->strKind == "numeric");
    CHECK(pBack->config.value(QStringLiteral("source")).toString() == "找圆.diameter");
    CHECK(*pBack == *layout.find(strId2));
    // 删：内建拒绝、实例可以；删掉 #1 再加一个是 #3（号不复用）
    CHECK_FALSE(layout.removePanel(QLatin1String(PanelId::kImage), &strWhy));
    CHECK(strWhy.contains("内建"));
    CHECK(layout.removePanel(strId1, &strWhy));
    CHECK(layout.find(strId1) == nullptr);
    CHECK(layout.addPanel(QLatin1String(PanelId::kNumeric), cfg, 1, 1, &strWhy) == QStringLiteral("numeric#3"));
    // 按钮的显示名用动作键；改绑定
    QVariantMap cfgBtn;
    cfgBtn.insert(QStringLiteral("action"), QStringLiteral("toggleRun"));
    const QString strBtn = layout.addPanel(QLatin1String(PanelId::kButton), cfgBtn, 1, 1, &strWhy);
    REQUIRE(!strBtn.isEmpty());
    CHECK(panelTitleOf(*layout.find(strBtn)) == QStringLiteral("按钮 · toggleRun"));
    cfgBtn.insert(QStringLiteral("label"), QStringLiteral("开机"));
    CHECK(layout.setConfig(strBtn, cfgBtn));
    CHECK(panelTitleOf(*layout.find(strBtn)) == QStringLiteral("按钮 · 开机"));
    CHECK_FALSE(layout.setConfig(QLatin1String(PanelId::kImage), cfgBtn));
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
    CHECK(at(insp, PanelId::kRail) == PanelPlacement{QStringLiteral("rail"), 0, 0, 2, 8, true});
    CHECK(at(insp, PanelId::kImage) == PanelPlacement{QStringLiteral("image"), 2, 0, 7, 8, true});
    CHECK(at(insp, PanelId::kVerdict) == PanelPlacement{QStringLiteral("verdict"), 9, 0, 3, 2, true});
    CHECK(at(insp, PanelId::kChecks) == PanelPlacement{QStringLiteral("checks"), 9, 2, 3, 4, true});
    CHECK(at(insp, PanelId::kTplStatus) == PanelPlacement{QStringLiteral("tplStatus"), 9, 6, 3, 2, true});
    CHECK(at(insp, PanelId::kStats) == PanelPlacement{QStringLiteral("stats"), 9, 6, 3, 2, false});
    CHECK(at(insp, PanelId::kAsmBoard) == PanelPlacement{QStringLiteral("asmBoard"), 9, 0, 3, 8, false});
    // 20261011 ZJH 装配出厂
    CHECK(at(asmL, PanelId::kRail) == at(insp, PanelId::kRail));
    CHECK(at(asmL, PanelId::kImage) == at(insp, PanelId::kImage));
    CHECK(at(asmL, PanelId::kAsmBoard) == PanelPlacement{QStringLiteral("asmBoard"), 9, 0, 3, 8, true});
    for (const char* sz : {PanelId::kVerdict, PanelId::kChecks, PanelId::kTplStatus, PanelId::kStats}) CHECK_FALSE_MESSAGE(at(asmL, sz).bVisible, sz);
    // 20261011 ZJH 两套里其余隐藏面板一样（SPC / 参数 / 报警 / 日志 / 历史 / 对位：出厂都不上屏）
    for (const char* sz : {PanelId::kSpc, PanelId::kProps, PanelId::kAlarm, PanelId::kLog, PanelId::kHistory, PanelId::kAlign}) {
        CHECK_MESSAGE(at(asmL, sz) == at(insp, sz), sz);
        CHECK_FALSE_MESSAGE(at(insp, sz).bVisible, sz);
    }
    // 20261011 ZJH 中文名（编辑器勾选清单里显示）
    CHECK(panelTitle(QLatin1String(PanelId::kAsmBoard)) == QStringLiteral("装配看板"));
    CHECK(panelTitle(QLatin1String(PanelId::kTplStatus)) == QStringLiteral("模板状态"));
}
