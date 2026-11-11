// 20260903 ZJH 图像源：帧 → 结果表 image/width/height，多通道转灰度；没帧 BadInput；ok/items/overlay 键齐全
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QJsonObject>
#include <HalconCpp.h>
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
std::unique_ptr<ITool> loadTool(ToolRegistry& registry, const QString& strType) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(strType);
}
}
TEST_CASE("图像源: 灰度直通、RGB 转灰度、无帧 BadInput、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    CHECK(pTool->category() == "采集");
    // 20260918 ZJH P2：pickImage 按钮已删（「图片路径」改 File/Folder 型，属性表自带「浏览…」），少一个参数
    CHECK(pTool->paramSpecs().size() == 7);   // 20260909 ZJH U1-e A：toGray + source + imageFile + fps；20260929 ZJH M9 C6c：+ frameIndex；20261026 ZJH P2-c1：+ camera；20261102 ZJH 钉图 P1：+ setupImage
    CHECK(pTool->paramSpecs()[0].strKey == "toGray");
    CHECK(pTool->paramSpecs()[0].tier == ParamTier::Field);
    CHECK_FALSE(pTool->paramSpecs()[0].strGroup.isEmpty());
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "图像源";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.hasImage("图像源.image"));
    CHECK(table.image("图像源.image").Width() == 64);
    CHECK(table.scalar("图像源.width")[0].toLongLong() == 64);
    CHECK(table.scalar("图像源.height")[0].toLongLong() == 48);
    CHECK(table.scalar("图像源.ok")[0].toBool());
    CHECK(table.hasScalar("图像源.items"));
    CHECK(table.hasScalar("图像源.overlay"));
    // 20260903 ZJH RGB 三通道 → 灰度单通道
    auto pRgb = std::make_shared<Frame>();
    HalconCpp::HImage r, g, b;
    r.GenImageConst("byte", 32, 32); g.GenImageConst("byte", 32, 32); b.GenImageConst("byte", 32, 32);
    pRgb->hoImage = r.Compose3(g, b);
    rc.frame = pRgb;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").CountChannels() == 1);
    ps.set("toGray", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").CountChannels() == 3);
    // 20260903 ZJH 没帧：BadInput，ok=false
    rc.frame.reset();
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    CHECK_FALSE(table.scalar("图像源.ok")[0].toBool());
    CHECK_FALSE(ctx.strError.isEmpty());
    QJsonObject o; pTool->save(o);
    std::unique_ptr<ITool> pOther = registry.create("ImageSource");
    pOther->load(o);
    QJsonObject o2; pOther->save(o2);
    CHECK(o2 == o);
    CHECK(o.value("toGray").toBool() == false);
}

// 20260908 ZJH 「来源」功能：source=file 时忽略相机帧像素、读盘上的图当底图（缓存，路径变才重读）；无帧也能跑；
// 缺文件报 Failed 且原因非空；切回 camera 恢复用帧；save/load 带上新键。参考图取 HALCON 自带例图，路径走 ${HALCONEXAMPLES}
#include "PathExpand.h"
TEST_CASE("图像源: 单张图片来源读盘上的图代替相机帧，缺文件 Failed，切回相机恢复") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    QStringList lstKeys;
    for (const ParamSpec& s : pTool->paramSpecs()) lstKeys << s.strKey;
    // 20260918 ZJH P2：pickImage 已删，键表少一项（顺序与 specs() 返回的列表逐字对应）
    // 20260929 ZJH M9 C6c：末尾加了 frameIndex（多帧采集取第几帧）
    // 20261026 ZJH P2-c1：末尾加了 camera（多相机工位读哪台）
    // 20261102 ZJH 钉图 P1：末尾加了 setupImage（调机图，隐藏，产线不读）
    CHECK(lstKeys == QStringList{QStringLiteral("toGray"), QStringLiteral("source"), QStringLiteral("imageFile"), QStringLiteral("fps"), QStringLiteral("frameIndex"), QStringLiteral("camera"),
                                 QStringLiteral("setupImage")});
    const ParamSpec& src = pTool->paramSpecs()[1];
    CHECK(src.type == ParamType::Enum);
    CHECK(src.varDefault.toString() == "camera");
    CHECK(src.lstEnumValue.contains(QStringLiteral("file")));
    CHECK(pTool->paramSpecs()[2].strDependKey == "source");   // imageFile 只在 file 下显示
    // 20260918 ZJH P2：原下标 3 是 pickImage（Button），删掉之后这一位是 fps；顺带钉一下 imageFile 现在是 File 型
    CHECK(pTool->paramSpecs()[2].type == ParamType::File);
    CHECK(pTool->paramSpecs()[3].strKey == QStringLiteral("fps"));

    const QString strRel = QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png");
    HalconCpp::HImage ref;
    ref.ReadImage(expandEnv(strRel).toStdString().c_str());
    const int nRefW = static_cast<int>(ref.Width().L()), nRefH = static_cast<int>(ref.Height().L());
    REQUIRE(nRefW > 64);   // 与下面 64×48 的假帧明显不同，才能证明读的是文件不是帧

    ParamSet ps;
    ps.set(QStringLiteral("source"), QStringLiteral("file"));
    ps.set(QStringLiteral("imageFile"), strRel);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "图像源";
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").Width() == nRefW);
    CHECK(table.scalar("图像源.height")[0].toLongLong() == nRefH);
    CHECK(table.image("图像源.image").CountChannels() == 1);   // toGray 缺省真：例图若是彩色也转成单通道
    CHECK(table.scalar("图像源.ok")[0].toBool());
    // 文件来源不需要帧：只当作节拍
    rc.frame.reset();
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").Width() == nRefW);
    // 缺文件：Failed + 原因非空 + ok=false
    ps.set(QStringLiteral("imageFile"), QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/no_such_file.png"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Failed);
    CHECK_FALSE(ctx.strError.isEmpty());
    CHECK_FALSE(table.scalar("图像源.ok")[0].toBool());
    // 切回相机：又要帧了，且用帧的尺寸
    ps.set(QStringLiteral("source"), QStringLiteral("camera"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::BadInput);
    rc.frame = pFrame;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").Width() == 64);
    QJsonObject o; pTool->save(o);
    CHECK(o.value("source").toString() == "camera");
    CHECK(o.value("imageFile").toString().contains("no_such_file"));
}

// 20260909 ZJH U1-e A（设计 §3.2）：文件/文件夹来源的工位不开相机，节拍由工位内部节拍器（FrameClock）给，
// 出帧频率就配在这个 fps 参数上。它只对文件/文件夹来源可见（strDependKey=source），算子本身不消费它——
// 消费者是装配器（frameSourceOf 读它建节拍器）。本用例守：声明形状（类型/缺省/范围/组/依赖键）、
// 两级 validate 的钳制行为、以及 save/load 往返带上这个新键（老方案缺键时回到缺省 10）
TEST_CASE("图像源: fps 参数声明与往返（文件/文件夹来源下的内部节拍器帧率）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    const ParamSpec* pFps = nullptr;
    for (const ParamSpec& s : pTool->paramSpecs()) if (s.strKey == QStringLiteral("fps")) pFps = &s;
    REQUIRE(pFps != nullptr);
    CHECK(pFps->type == ParamType::Double);
    CHECK(pFps->varDefault.toDouble() == doctest::Approx(10.0));
    CHECK(pFps->varMin.toDouble() == doctest::Approx(0.1));
    CHECK(pFps->varMax.toDouble() == doctest::Approx(200.0));
    CHECK(pFps->nDecimals == 1);
    CHECK(pFps->strSuffix == QStringLiteral("fps"));
    CHECK(pFps->strGroup == QStringLiteral("采集"));
    CHECK(pFps->strDependKey == QStringLiteral("source"));   // 相机来源下这一项在属性表里不显示
    CHECK(pFps->lstShowWhen.contains(QStringLiteral("file")));
    CHECK(pFps->lstShowWhen.contains(QStringLiteral("folder")));
    CHECK_FALSE(pFps->strTip.isEmpty());

    // 缺键（老方案）→ 缺省 10；越界 → 钳进范围（ParamSet::validate 的既有语义）
    ParamSet ps;
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o; pTool->save(o);
    CHECK(o.value("fps").toDouble() == doctest::Approx(10.0));
    ps.set(QStringLiteral("fps"), 1000.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o2; pTool->save(o2);
    CHECK(o2.value("fps").toDouble() == doctest::Approx(200.0));
    // load(save()) 恒等：新键跟着走完一圈
    ps.set(QStringLiteral("fps"), 25.0);
    ps.set(QStringLiteral("source"), QStringLiteral("folder"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o3; pTool->save(o3);
    std::unique_ptr<ITool> pOther = registry.create("ImageSource");
    pOther->load(o3);
    QJsonObject o4; pOther->save(o4);
    CHECK(o4 == o3);
    CHECK(o4.value("fps").toDouble() == doctest::Approx(25.0));
}

// 20260908 ZJH 文件夹回放来源：source=folder 时扫目录（自然序）逐张出图、每轮前进一张、放完循环回第一张；
// 输出 sourceFile（当前图的文件名）供追溯。缺文件夹/空目录 Failed。用 HALCON 自带 brake_disk（20 张连续命名）
TEST_CASE("图像源: 文件夹回放逐张前进并循环，输出 sourceFile") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    // 枚举补了 folder；folder 只是 source 的一个取值，不新增参数（第 5 个参数 fps 是 U1-e A 加的节拍器帧率，与本条无关）
    // 20260918 ZJH P2：pickImage 按钮已删（「图片路径」改 File/Folder 型，属性表自带「浏览…」）——
    // 4 个 = toGray + source + imageFile + fps
    CHECK(pTool->paramSpecs().size() == 7);   // 20260929 ZJH M9 C6c：+ frameIndex；20261026 ZJH P2-c1：+ camera；20261102 ZJH 钉图 P1：+ setupImage
    CHECK(pTool->paramSpecs()[1].lstEnumValue.contains(QStringLiteral("folder")));

    ParamSet ps;
    ps.set(QStringLiteral("source"), QStringLiteral("folder"));
    ps.set(QStringLiteral("imageFile"), QStringLiteral("${HALCONEXAMPLES}/images/brake_disk"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);   // 帧只当节拍，文件夹来源不看它的像素
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "图像源";

    // 第一轮：出第 1 张，sourceFile 带 01；图宽用的是盘上图（远大于 64）
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    const QString strFirst = table.scalar("图像源.sourceFile")[0].toString();
    CHECK(strFirst.contains(QStringLiteral("brake_disk_bike_01")));
    CHECK(table.image("图像源.image").Width() > 64);
    // 第二轮前进到第 2 张
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("图像源.sourceFile")[0].toString().contains(QStringLiteral("brake_disk_bike_02")));
    // 跑满 20 张后循环回第 1 张（第 3~20 轮 + 第 21 轮回到 01）
    for (int i = 3; i <= 20; ++i) CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("图像源.sourceFile")[0].toString().contains(QStringLiteral("brake_disk_bike_01")));

    // 缺文件夹：Failed + 原因非空 + ok=false
    ps.set(QStringLiteral("imageFile"), QStringLiteral("${HALCONEXAMPLES}/images/no_such_dir"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Failed);
    CHECK_FALSE(ctx.strError.isEmpty());
    CHECK_FALSE(table.scalar("图像源.ok")[0].toBool());

    // 相机来源：sourceFile 为空（该字段只对文件/文件夹有意义）
    ps.set(QStringLiteral("source"), QStringLiteral("camera"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    rc.frame = pFrame;
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("图像源.sourceFile")[0].toString().isEmpty());
}

// 20260912 ZJH A1-T1：**来源类型**切换必须让缓存失效。原实现的失效判据只比展开后的路径
// （ImageSourceTool::applyParams 里原来那句 `if (expandEnv(imageFile) != m_strLoadedPath) invalidateCache();`），
// 路径文本一个字没动、只改来源类型时缓存原样留着，两个方向各有一条真实故障：
//   · **文件 → 文件夹**（本用例前半段）：prepareImage 的文件夹分支因 `strPath == m_strLoadedPath` 跳过重扫，
//     m_lstFolder 还是空的，而 m_strLoadError 因为上一轮单张图读**成功**也是空的，于是 prepareImage 文件夹分支的错误早退
//     放行，直接走到 `m_lstFolder.at(m_nFolderIndex % m_lstFolder.size())` —— size() 是 0，**整数除零**。
//     MSVC 下这是 SEH（EXCEPTION_INT_DIVIDE_BY_ZERO）而不是 C++ 异常，FlowEngine.cpp 的 catch(...) 接不住，
//     工位线程直接带走整个进程。现场触发路径很平常：先指到一张图，想改成文件夹回放，先翻来源下拉框、
//     还没来得及改路径，软件就没了。
//   · **文件夹 → 文件**（后半段）：文件分支同理跳过 ReadImage，m_hoFile 还是默认构造的未初始化 HImage，
//     被当作本轮底图交出去，报错要等到下游 CountChannels() 才抛，且报文与真实原因（缓存没失效）毫无关系。
// 判据刻意不依赖具体报文，只要求「不崩 + 状态正确 + 真的换了来源」：文件→文件夹后必须能出第一张图，
// 文件夹→文件后必须读到那张图本身
TEST_CASE("图像源 A1: 来源类型切换让缓存失效（文件↔文件夹，路径文本不变）") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    const QString strDir = QStringLiteral("${HALCONEXAMPLES}/images/brake_disk");
    const QString strFile = strDir + QStringLiteral("/brake_disk_bike_01.png");
    ParamSet ps;
    QString strErr;
    ResultTable table;
    RunContext rc; rc.pTable = &table;   // 文件/文件夹来源不看帧，rc.frame 留空
    ToolContext ctx(rc); ctx.strNode = "图像源";

    // ---- 方向一：文件 → 文件夹，路径**保持**为那个文件 ----
    // 第一步先让单张图片来源读成功（m_strLoadError 被清空，这是除零分支的前提）
    ps.set(QStringLiteral("source"), QStringLiteral("file"));
    ps.set(QStringLiteral("imageFile"), strFile);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    const Hlong nFileW = table.image("图像源.image").Width();
    REQUIRE(nFileW > 64);
    // 只翻来源下拉框，路径一个字不动：修复前这一句就是除零、进程当场消失
    ps.set(QStringLiteral("source"), QStringLiteral("folder"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 路径指的是一个文件而不是目录：修复前是 Failed（扫不到图）；20260916 起文件路径按它所在目录算（用户用「浏览…」
    // 选到目录里的一张图是最常见的填法），于是这一步就能出该目录的第一张——关键仍是不崩、缓存真的重扫了
    REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());
    CHECK(table.scalar("图像源.sourceFile")[0].toString().contains(QStringLiteral("brake_disk_bike_01")));
    // 再把路径改成真目录：缓存该在这一步重扫，第一张必须是 01
    ps.set(QStringLiteral("imageFile"), strDir);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("图像源.sourceFile")[0].toString().contains(QStringLiteral("brake_disk_bike_01")));

    // ---- 方向二：文件夹 → 文件，路径**保持**为那个目录 ----
    ps.set(QStringLiteral("source"), QStringLiteral("file"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 目录当单张图读不出来：Failed + 原因非空（修复前是交出未初始化 HImage，报文来自下游 CountChannels）
    CHECK(pTool->run(ctx) == ToolStatus::Failed);
    CHECK_FALSE(ctx.strError.isEmpty());
    // 路径改回真文件：必须真的读到它
    ps.set(QStringLiteral("imageFile"), strFile);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").Width() == nFileW);

    // ---- 方向三：文件夹 → 相机 → 文件夹，路径始终是那个目录 ----
    // 相机来源不碰 m_lstFolder，切回文件夹时若缓存没失效同样会落进空列表分支
    ps.set(QStringLiteral("source"), QStringLiteral("folder"));
    ps.set(QStringLiteral("imageFile"), strDir);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    ps.set(QStringLiteral("source"), QStringLiteral("camera"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    rc.frame = pFrame;
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.image("图像源.image").Width() == 64);
    ps.set(QStringLiteral("source"), QStringLiteral("folder"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
    // 重扫后从头出：又是第 1 张
    CHECK(table.scalar("图像源.sourceFile")[0].toString().contains(QStringLiteral("brake_disk_bike_01")));
}

// 20260916 ZJH 用户 09-16 报的缺陷：文件夹来源指到「C:/Users/.../红外同轴光 AA区(1)(1)/21」报错、且只出一张不循环。
// 复现出来的根因有两条：① 「浏览…」在文件夹来源下弹的仍是**选文件**框，用户只能选到目录里的一张图，imageFile 于是是文件
// 路径，文件夹分支拿文件路径当目录扫、扫不到图就报「文件夹没有图片」；② 扩展名过滤区分大小写，相机软件存的 .BMP 一张都不算。
// 本用例钉住：路径给的是目录里的某个文件也认（取它所在目录）、大写扩展名也扫、带空格/括号/中文的目录照常、逐张前进并循环、
// 目录不存在报「文件夹不存在」
TEST_CASE("图像源 09-16: 文件夹来源给文件路径也认、大写扩展名也扫、空格括号中文目录照常、不存在报文件夹不存在") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDir = QDir(tmp.path()).filePath(QStringLiteral("红外同轴光 AA区(1)(1)/21"));
    REQUIRE(QDir().mkpath(strDir));
    const QString strSrc = expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png"));
    REQUIRE(QFile::exists(strSrc));
    // 20260916 ZJH 真写成 BMP：HALCON 按扩展名选解码器，把 png 改名成 .BMP 会报「File is no BMP-File」（第一版用例就这么栽的）
    const QImage imgSrc(strSrc);
    REQUIRE_FALSE(imgSrc.isNull());
    REQUIRE(imgSrc.save(QDir(strDir).filePath(QStringLiteral("W62_CH4_01.BMP"))));   // 大写扩展名
    REQUIRE(imgSrc.save(QDir(strDir).filePath(QStringLiteral("W62_CH4_02.png"))));

    ParamSet ps;
    ps.set(QStringLiteral("source"), QStringLiteral("folder"));
    ps.set(QStringLiteral("imageFile"), QDir(strDir).filePath(QStringLiteral("W62_CH4_01.BMP")));   // 用户用「浏览…」选到的是一张图
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "图像源";

    REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());
    CHECK(table.scalar("图像源.sourceFile")[0].toString() == QStringLiteral("W62_CH4_01.BMP"));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("图像源.sourceFile")[0].toString() == QStringLiteral("W62_CH4_02.png"));
    CHECK(pTool->run(ctx) == ToolStatus::Ok);
    CHECK(table.scalar("图像源.sourceFile")[0].toString() == QStringLiteral("W62_CH4_01.BMP"));   // 两张放完循环

    // 直接给目录路径（带尾部斜杠也行）
    ps.set(QStringLiteral("imageFile"), strDir + QStringLiteral("/"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE_MESSAGE(pTool->run(ctx) == ToolStatus::Ok, ctx.strError.toStdString());
    CHECK(table.scalar("图像源.sourceFile")[0].toString() == QStringLiteral("W62_CH4_01.BMP"));

    // 目录不存在：报文点名「文件夹不存在」
    ps.set(QStringLiteral("imageFile"), QDir(tmp.path()).filePath(QStringLiteral("没有这个目录")));
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(ctx) == ToolStatus::Failed);
    CHECK(ctx.strError.contains(QStringLiteral("文件夹不存在")));
}

TEST_CASE("M9 C6c 图像源帧序号：组帧取第 k 帧、-1 取整组多通道、越界报错；单帧上 >0 报错说清，0 照常") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    REQUIRE(pTool->paramSpecs().size() == 7);   // 20261026 ZJH P2-c1：末尾多了 camera（frameIndex 仍是第 5 个）；20261102 ZJH 钉图 P1：再多 setupImage
    CHECK(pTool->paramSpecs()[4].strKey == "frameIndex");
    HalconCpp::HImage c1, c2, c3;
    c1.GenImageConst("byte", 32, 24);
    c2.GenImageConst("byte", 32, 24);
    c3.GenImageConst("byte", 32, 24);
    c1 = c1.ScaleImage(0.0, 10.0);
    c2 = c2.ScaleImage(0.0, 20.0);
    c3 = c3.ScaleImage(0.0, 30.0);
    auto pGroup = std::make_shared<Frame>();
    pGroup->hoImage = c1.Compose3(c2, c3);
    pGroup->nGroupFrames = 3;
    auto runWith = [&](const std::shared_ptr<Frame>& pFrame, int nIndex, ResultTable* pTable, QString* pErr) {
        ParamSet ps;
        ps.set(QStringLiteral("frameIndex"), nIndex);
        QString strErr;
        REQUIRE(pTool->applyParams(ps, &strErr));
        RunContext rc; rc.frame = pFrame; rc.pTable = pTable;
        ToolContext ctx(rc); ctx.strNode = "图像源";
        const ToolStatus st = pTool->run(ctx);
        if (pErr) *pErr = ctx.strError;
        return st;
    };
    ResultTable t1;
    QString strErr;
    REQUIRE(runWith(pGroup, 1, &t1, &strErr) == ToolStatus::Ok);
    CHECK(t1.image("图像源.image").CountChannels().L() == 1);
    CHECK(static_cast<int>(t1.image("图像源.image").GetGrayval(0, 0).D()) == 20);   // 第 1 帧（0 起）
    ResultTable t2;
    REQUIRE(runWith(pGroup, -1, &t2, &strErr) == ToolStatus::Ok);
    CHECK(t2.image("图像源.image").CountChannels().L() == 3);                       // 整组：不转灰度
    ResultTable t3;
    CHECK(runWith(pGroup, 3, &t3, &strErr) == ToolStatus::BadInput);
    CHECK(strErr.contains(QStringLiteral("超出")));
    auto pSingle = std::make_shared<Frame>();
    pSingle->hoImage.GenImageConst("byte", 32, 24);
    ResultTable t4;
    CHECK(runWith(pSingle, 1, &t4, &strErr) == ToolStatus::BadInput);
    CHECK(strErr.contains(QStringLiteral("单帧")));
    ResultTable t5;
    CHECK(runWith(pSingle, 0, &t5, &strErr) == ToolStatus::Ok);
    // 存盘带上帧序号、读回来照样取那一帧（方案重开后多帧采集工位的图像源不能悄悄退回第 0 帧）
    ParamSet ps2;
    ps2.set(QStringLiteral("frameIndex"), 2);
    REQUIRE(pTool->applyParams(ps2, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value(QStringLiteral("frameIndex")).toInt() == 2);
    std::unique_ptr<ITool> pOther = registry.create("ImageSource");
    REQUIRE(pOther);
    pOther->load(o);
    ResultTable t6;
    RunContext rc6; rc6.frame = pGroup; rc6.pTable = &t6;
    ToolContext ctx6(rc6); ctx6.strNode = "图像源";
    REQUIRE(pOther->run(ctx6) == ToolStatus::Ok);
    CHECK(static_cast<int>(t6.image("图像源.image").GetGrayval(0, 0).D()) == 30);   // 第 2 帧
}

// 20261102 ZJH 钉图 P1（用户 11-02「模板之所以叫模板就是在固定的一张图上做所有工具」）：调机图记进配方——图像源多一个隐藏的 setupImage
// （文件类、缺省空）；没钉过不写进存盘（老方案逐字节不变）、钉过跟着 save / load 走一圈；**跑图不读它**（单张图片照旧读 imageFile）
TEST_CASE("pin P1 image source setupImage: a hidden file-type key, empty by default, saved only when set, round-trips, and never read by the run") {
    ToolRegistry registry;                                                  // 20261102 ZJH 插件注册表
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");      // 20261102 ZJH 被测：图像源
    REQUIRE(pTool);                                                         // 20261102 ZJH 插件要在
    const ParamSpec* pSpec = nullptr;   // 20261102 ZJH setupImage 那条规格
    for (const ParamSpec& s : pTool->paramSpecs()) {
        if (s.strKey == QStringLiteral("setupImage")) pSpec = &s;   // 20261102 ZJH 找到就记下
    }
    REQUIRE(pSpec);                                    // 20261102 ZJH 有这条规格
    CHECK(pSpec->tier == ParamTier::Hidden);           // 20261102 ZJH 不上属性表
    CHECK(pSpec->type == ParamType::File);             // 20261102 ZJH 文件类（粘贴参数不跨节点粘）
    CHECK(pSpec->varDefault.toString().isEmpty());     // 20261102 ZJH 缺省没钉过
    QJsonObject o0;                                    // 20261102 ZJH 没钉过：存盘不带这个键
    pTool->save(o0);
    CHECK_FALSE(o0.contains(QStringLiteral("setupImage")));
    // 20261102 ZJH 单张图片来源 + 一张不存在的调机图：照旧读 imageFile（产线不读调机图）
    QTemporaryDir tmp;                                 // 20261102 ZJH 临时目录
    REQUIRE(tmp.isValid());                            // 20261102 ZJH 建得出来
    const QString strImg = tmp.path() + QStringLiteral("/a.png");   // 20261102 ZJH 图像源真读的图（灰 77）
    HalconCpp::HImage img;                             // 20261102 ZJH 造图
    img.GenImageConst("byte", 32, 24);                 // 20261102 ZJH 32×24 全 0
    img = img.ScaleImage(0.0, 77.0);                   // 20261102 ZJH 全换成 77
    img.WriteImage("png", 0, strImg.toStdString().c_str());   // 20261102 ZJH 落盘
    ParamSet ps;                                       // 20261102 ZJH 参数
    ps.set(QStringLiteral("source"), QStringLiteral("file"));   // 20261102 ZJH 单张图片
    ps.set(QStringLiteral("imageFile"), strImg);                // 20261102 ZJH 读这张
    ps.set(QStringLiteral("setupImage"), QStringLiteral("assets/S1/no_such_setup.png"));   // 20261102 ZJH 调机图指着一张不存在的
    QString strErr;                                    // 20261102 ZJH 应用失败的原因
    REQUIRE(pTool->applyParams(ps, &strErr));          // 20261102 ZJH 应用得上
    ResultTable table;                                 // 20261102 ZJH 结果表
    RunContext rc; rc.pTable = &table;                 // 20261102 ZJH 没帧（文件来源只当节拍）
    ToolContext ctx(rc); ctx.strNode = "图像源";        // 20261102 ZJH 节点名
    REQUIRE(pTool->run(ctx) == ToolStatus::Ok);        // 20261102 ZJH 跑得通（不碰调机图）
    CHECK(static_cast<int>(table.image("图像源.image").GetGrayval(0, 0).D()) == 77);   // 20261102 ZJH 读的是 imageFile
    // 20261102 ZJH 钉过：存盘带上、读回来还是它
    QJsonObject o;                                     // 20261102 ZJH 存盘
    pTool->save(o);                                    // 20261102 ZJH 写出
    CHECK(o.value(QStringLiteral("setupImage")).toString() == QStringLiteral("assets/S1/no_such_setup.png"));
    std::unique_ptr<ITool> pOther = registry.create("ImageSource");   // 20261102 ZJH 另一个实例
    REQUIRE(pOther);                                   // 20261102 ZJH 建得出来
    pOther->load(o);                                   // 20261102 ZJH 读回
    QJsonObject o2;                                    // 20261102 ZJH 再存一次
    pOther->save(o2);                                  // 20261102 ZJH 写出
    CHECK(o2 == o);                                    // 20261102 ZJH 恒等
}

// 20261111 ZJH 评审 G1：文件夹来源不收同组帧（_C<n>）——游标只在主帧之间前进，件数不翻倍
TEST_CASE("image source folder: peer frames (_C<n>) are not played, the cursor only walks the main frames") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadTool(registry, "ImageSource");
    REQUIRE(pTool);
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    // 20261111 ZJH 两件：每件一张主帧加一张同组帧（名字相邻）
    for (const char* szName : {"NG_100000_001_P1_S1.bmp", "NG_100000_001_P1_S1_C2.bmp", "NG_100001_001_P2_S2.bmp", "NG_100001_001_P2_S2_C2.bmp"}) {
        QImage img(8, 8, QImage::Format_Grayscale8);
        img.fill(0);
        REQUIRE(img.save(tmp.path() + QLatin1Char('/') + QString::fromLatin1(szName)));
    }
    ParamSet ps;
    ps.set(QStringLiteral("source"), QStringLiteral("folder"));
    ps.set(QStringLiteral("imageFile"), tmp.path());
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    auto pFrame = std::make_shared<Frame>();
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    ResultTable table;
    RunContext rc; rc.frame = pFrame; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = "图像源";
    // 20261111 ZJH 跑 4 轮：只在两张主帧间循环（S1、S2、S1、S2），一次都不出 _C2
    const QStringList lstWant{QStringLiteral("_S1.bmp"), QStringLiteral("_S2.bmp"), QStringLiteral("_S1.bmp"), QStringLiteral("_S2.bmp")};
    for (const QString& strWant : lstWant) {
        REQUIRE(pTool->run(ctx) == ToolStatus::Ok);
        const QString strFile = table.scalar("图像源.sourceFile")[0].toString();
        INFO(strFile.toStdString());
        CHECK(strFile.endsWith(strWant));
        CHECK_FALSE(strFile.contains(QStringLiteral("_C2")));
    }
}
