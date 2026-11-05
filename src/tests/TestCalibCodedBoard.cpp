// 20260913 ZJH M5-T2 Q4：DataMatrix 编码棋盘格检测。**真板实拍图**用例
//（`tests_data/calib/coded_board_01.png`，用户 09-13 提供的现场图，格距 1 mm）。
//
// 这一份不是「函数跑通了」的用例，守的是四件会静默出错的事：
//   ① 码要**全部**解出来。find_data_code_2d 默认 stop_after_result_num=1，找到一个就收工——
//      不设这个参数回来的是 1 个，而且换套参数回来的还是**不同的**那一个，看着像检测不稳定。
//      这张图实际有 4 个码，用例把这个数钉死。
//   ② 码内容解析成板坐标。"80,10" 这种文本对不上约定时必须**拒绝而不是猜**：
//      拿错了板还硬推，标定照样解得出来，只是每个读数都错。
//   ③ 角点的板坐标必须**自洽**：同一格点只能有一个像素坐标，且实测格距要与标称对得上。
//   ④ 格距填错时要报出来。这是现场最容易犯的配置错，而它不会让检测失败、只会让读数整体缩放。
#include <doctest/doctest.h>
#include "CalibCodedBoard.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QString>
#include <cmath>

using namespace quartz::vision;
using namespace HalconCpp;

namespace {

// 20260913 ZJH 测试资产跟着仓库走，不依赖任何人的桌面路径。
// 找不到就**响亮地失败**——与仓库其余用真图的用例同一条纪律
QString boardImagePath() {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        const QString strTry = dir.absoluteFilePath(QStringLiteral("tests_data/calib/coded_board_01.png"));
        if (QFileInfo::exists(strTry)) return strTry;
        if (!dir.cdUp()) break;
    }
    return QString();
}

HImage loadBoard() {
    const QString strPath = boardImagePath();
    REQUIRE_MESSAGE(!strPath.isEmpty(), "找不到 tests_data/calib/coded_board_01.png");
    HImage hoImage;
    hoImage.ReadImage(strPath.toUtf8().constData());
    return hoImage;
}

}   // namespace

// ============================================================================
// ① 码全部解出 + ② 身份解析
// ============================================================================
TEST_CASE("编码板 ①: 四个码全部解出，内容解析成板坐标") {
    const HImage hoImage = loadBoard();
    CalibCodedBoardSpec spec;                      // 缺省即 1 mm 格距
    const CalibBoardDetection det = CalibCodedBoardDetector::detect(hoImage, spec);
    REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
    INFO(det.strHint.toStdString());

    // 20260913 ZJH **这一条就是 stop_after_result_num 那个坑的回归护栏**：
    // 忘了设它的话这里只会有 1 个
    REQUIRE(det.vecCodes.size() == 4);

    // 四个码的内容与板坐标（实测）
    QHash<QString, QPair<int, int>> mapExpect;
    mapExpect.insert(QStringLiteral("80,10"), qMakePair(80, 10));
    mapExpect.insert(QStringLiteral("80,20"), qMakePair(80, 20));
    mapExpect.insert(QStringLiteral("90,10"), qMakePair(90, 10));
    mapExpect.insert(QStringLiteral("90,20"), qMakePair(90, 20));
    for (const CalibBoardCode& c : det.vecCodes) {
        REQUIRE_MESSAGE(mapExpect.contains(c.strText), c.strText.toStdString());
        CHECK(c.nCellX == mapExpect.value(c.strText).first);
        CHECK(c.nCellY == mapExpect.value(c.strText).second);
        mapExpect.remove(c.strText);
    }
    CHECK(mapExpect.isEmpty());                    // 四个都出现过，没有重复也没有遗漏
}

// ============================================================================
// ③ 角点自洽
// ============================================================================
// 20260913 ZJH 三条判据合起来才说明「身份赋对了」：格点不重号、实测格距与标称对得上、
// 吸附残差小。只看「找到很多角点」是没有意义的——码内部那一堆角点也会被找到
TEST_CASE("编码板 ③: 角点的板坐标自洽，格距与标称吻合") {
    const HImage hoImage = loadBoard();
    const CalibBoardDetection det = CalibCodedBoardDetector::detect(hoImage, CalibCodedBoardSpec());
    REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
    INFO(det.strHint.toStdString());

    CHECK(det.vecCorners.size() > 100);            // 这张图铺满棋盘格，角点应当很多
    CHECK(det.vecCorners.size() < det.nRawCorners);   // 码内部与噪声的角点确实被滤掉了

    // 20260913 ZJH 实测格距 52.5 px（自相关主周期 105 px 是黑白一对）。
    // 检测器由码的板坐标推出来的那个数必须与它吻合——对不上就说明身份赋错了位
    INFO("实测格距 ", det.dCellPitchPx, " px");
    CHECK(det.dCellPitchPx == doctest::Approx(52.5).epsilon(0.05));

    // 20260913 ZJH 吸附残差：角点投回板坐标后离整格点多远。**实测 0.116 格（约 6.1 px）**，门槛取 0.18。
    //
    // 这个数看着大，但它不是检测器的误差，而是**镜头畸变**：吸附用的映射是投影的，
    // 投影能精确描述「针孔相机看一个平面」，装不下畸变。换句话说这一项量的正是
    // 「这只镜头有多歪」——而那恰恰是后面标定要建模的东西，不该由这里负责。
    //
    // 赋号赋得对不对由另外三条证明，它们与这个残差无关：
    //   · 认出 421 个角点，与这张图应有的数量（934×1216 / 52.5 px ≈ 18×23）吻合；
    //   · 同一格点没有重号；
    //   · 由码推出的格距 52.55 px 与独立用自相关量的 52.5 px 吻合。
    // 第一版这里写的是 < 0.1，那是**没测就拍的**门槛——测出来 0.116 才发现，按实测改
    CHECK(det.dSnapRmsCell < 0.18);

    // **同一格点只能有一个像素坐标**。重号意味着标定会看到自相矛盾的观测
    QHash<qint64, int> mapSeen;
    for (const CalibBoardCorner& c : det.vecCorners) {
        const qint64 nKey = (static_cast<qint64>(c.nCellX) << 32) ^ static_cast<quint32>(c.nCellY);
        CHECK_FALSE(mapSeen.contains(nKey));
        mapSeen.insert(nKey, 1);
        // 板物理坐标 = 格坐标 × 格距，格距 1 mm 时两者数值相等
        CHECK(c.dXMm == doctest::Approx(c.nCellX * 1.0));
        CHECK(c.dYMm == doctest::Approx(c.nCellY * 1.0));
    }

    // 20260913 ZJH 角点的板坐标应当落在码所标的那一片附近（码是 80–90 / 10–20）。
    // 若身份整体偏了一个量级或跑到别处，这一条会红
    int nXMin = 1 << 30, nXMax = -(1 << 30), nYMin = 1 << 30, nYMax = -(1 << 30);
    for (const CalibBoardCorner& c : det.vecCorners) {
        nXMin = std::min(nXMin, c.nCellX); nXMax = std::max(nXMax, c.nCellX);
        nYMin = std::min(nYMin, c.nCellY); nYMax = std::max(nYMax, c.nCellY);
    }
    INFO("角点板坐标范围 X[", nXMin, ",", nXMax, "] Y[", nYMin, ",", nYMax, "]");
    CHECK(nXMin < 85);
    CHECK(nXMax > 85);
    CHECK(nYMin < 15);
    CHECK(nYMax > 15);
}

// ============================================================================
// ④ 配置错要报出来
// ============================================================================
TEST_CASE("编码板 ④: 格距非法与分隔符不符时给得出原因") {
    const HImage hoImage = loadBoard();

    CalibCodedBoardSpec bad;
    bad.dCellPitchMm = 0.0;
    CalibBoardDetection d1 = CalibCodedBoardDetector::detect(hoImage, bad);
    CHECK_FALSE(d1.bOk);
    CHECK(d1.strError.contains(QStringLiteral("格距")));

    // 20260913 ZJH 分隔符填错 = 码文本解析不出板坐标。此时必须**拒绝**，
    // 不能拿解不出的码硬推——推错了标定照样解得出，只是每个读数都错
    CalibCodedBoardSpec sep;
    sep.strCodeSeparator = QStringLiteral(";");
    CalibBoardDetection d2 = CalibCodedBoardDetector::detect(hoImage, sep);
    CHECK_FALSE(d2.bOk);
    CHECK(d2.strError.contains(QStringLiteral("码")));

    // 20260913 ZJH 格距填错不会让检测失败，只会让物理坐标整体缩放——这是现场最难发现的配置错。
    // 用例钉住「像素与格坐标一个不变、只有 mm 跟着变」，好让上层能据此做交叉检查
    CalibCodedBoardSpec p1, p2;
    p2.dCellPitchMm = 2.0;
    const CalibBoardDetection a = CalibCodedBoardDetector::detect(hoImage, p1);
    const CalibBoardDetection b = CalibCodedBoardDetector::detect(hoImage, p2);
    REQUIRE(a.bOk);
    REQUIRE(b.bOk);
    REQUIRE(a.vecCorners.size() == b.vecCorners.size());
    CHECK(a.vecCorners[0].nCellX == b.vecCorners[0].nCellX);
    CHECK(a.vecCorners[0].dRow == doctest::Approx(b.vecCorners[0].dRow));
    CHECK(b.vecCorners[0].dXMm == doctest::Approx(a.vecCorners[0].dXMm * 2.0));
}

// ============================================================================
// ⑤ 生产板 BH-CF240-R1.0：全式码内容 + 模块尺寸梯队
// ============================================================================
// 20260913 ZJH 这一组用的是**另一块板**（`tests_data/calib/coded_board_02.png`，
// 从用户 09-13 提供的全分辨率实拍图 `111.bmp` 3648×5472 上裁出来的 2062×1259 一块，
// 裁法：解出全部 13 个码，取离图心最近的 3 个，按它们的外接框四边各放 200 px）。
//
// **为什么非要再加一块板**：第一版检测器是照着 `1234.bmp` 那张样图写的，拿到真正的生产板
// 上一个码都解不出来。两块板差在四处，每一处都能单独让检测归零：
//
//   |          | coded_board_01（样图） | coded_board_02（生产板 BH-CF240-R1.0） |
//   |----------|------------------------|----------------------------------------|
//   | 符号规格 | 10×10 模块             | **16×16 模块**                         |
//   | 极性     | dark_on_light          | **light_on_dark**                      |
//   | 码内容   | `"80,10"`              | **`"75,95 V1 P2 MM"`**                 |
//   | 模块尺寸 | 9.5 px                 | **18.4 px**                            |
//   | 格距     | 52.55 px               | **166.26 px**                          |
//   | 码间距   | 10 格                  | **5 格，且呈棋盘式隔一个放一个**       |
//
// 极性与符号规格 HALCON 自己会试，不用管；真正要处理的是**内容格式**与**模块尺寸**。
// 两块板都进回归，往后谁改检测器都得同时顾到两种，而不是把其中一种改挂了才发现。
namespace {

QString prodBoardPath() {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        const QString strTry = dir.absoluteFilePath(QStringLiteral("tests_data/calib/coded_board_02.png"));
        if (QFileInfo::exists(strTry)) return strTry;
        if (!dir.cdUp()) break;
    }
    return QString();
}

HImage loadProdBoard() {
    const QString strPath = prodBoardPath();
    REQUIRE_MESSAGE(!strPath.isEmpty(), "找不到 tests_data/calib/coded_board_02.png");
    HImage hoImage;
    hoImage.ReadImage(strPath.toUtf8().constData());
    return hoImage;
}

}   // namespace

TEST_CASE("编码板 ⑤: 生产板的全式码内容解得出，单位字段认得出") {
    const HImage hoImage = loadProdBoard();
    const CalibBoardDetection det = CalibCodedBoardDetector::detect(hoImage, CalibCodedBoardSpec());
    REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
    INFO(det.strHint.toStdString());

    // 这一块裁下来正好含 3 个码。全式内容 `X,Y V<版本> P<符号跨几格> <单位>`：
    // 逗号后面跟着的不止一个字段，**第一版那个「按逗号切成两半、两半都当数字」的解析器
    // 在这里会把 "105 V1 P2 MM" 整段丢给 toDouble 而失败**，一个码都认不出来
    REQUIRE(det.vecCodes.size() == 3);
    QHash<QString, QPair<int, int>> mapExpect;
    mapExpect.insert(QStringLiteral("85,105 V1 P2 MM"), qMakePair(85, 105));
    mapExpect.insert(QStringLiteral("75,105 V1 P2 MM"), qMakePair(75, 105));
    mapExpect.insert(QStringLiteral("80,100 V1 P2 MM"), qMakePair(80, 100));
    for (const CalibBoardCode& c : det.vecCodes) {
        REQUIRE_MESSAGE(mapExpect.contains(c.strText), c.strText.toStdString());
        CHECK(c.nCellX == mapExpect.value(c.strText).first);
        CHECK(c.nCellY == mapExpect.value(c.strText).second);
        // 单位字段必须被认出来：它决定那对数字是毫米还是格
        CHECK(c.bUnitFromCode);
        CHECK(c.strUnit == QStringLiteral("MM"));
        mapExpect.remove(c.strText);
    }
    CHECK(mapExpect.isEmpty());

    // 20260913 ZJH 实测格距 165.45 px（全幅原图上是 166.26 px；裁出来的这块偏小一点，
    // 因为它不在画面正中，而投影映射的局部尺度随位置变）。这个数与 1 mm 的标称一起，
    // 定出这套光学的放大倍率——165 px/mm，一个像素 6.0 µm
    INFO("实测格距 ", det.dCellPitchPx, " px");
    CHECK(det.dCellPitchPx == doctest::Approx(165.45).epsilon(0.01));

    // 角点数：这一块是 12.5 × 7.6 格，理论上限 13×8 = 104，实测 99（边缘几个没检出）
    INFO("角点 ", det.vecCorners.size(), " / 原始 ", det.nRawCorners);
    CHECK(det.vecCorners.size() > 90);
    CHECK(det.vecCorners.size() <= 13 * 8);
    CHECK(det.vecCorners.size() < det.nRawCorners);

    // 板坐标必须落在 3 个码所标的那一片（X 75–85、Y 100–105）周围
    int nXMin = 1 << 30, nXMax = -(1 << 30), nYMin = 1 << 30, nYMax = -(1 << 30);
    QSet<qint64> setSeen;
    for (const CalibBoardCorner& c : det.vecCorners) {
        nXMin = std::min(nXMin, c.nCellX); nXMax = std::max(nXMax, c.nCellX);
        nYMin = std::min(nYMin, c.nCellY); nYMax = std::max(nYMax, c.nCellY);
        const qint64 nKey = (static_cast<qint64>(c.nCellX) << 32) ^ static_cast<quint32>(c.nCellY);
        CHECK_FALSE(setSeen.contains(nKey));       // 同一格点只能有一个像素坐标
        setSeen.insert(nKey);
        CHECK(c.dXMm == doctest::Approx(c.nCellX * 1.0));   // 格距 1 mm ⇒ 格号即毫米
        CHECK(c.dYMm == doctest::Approx(c.nCellY * 1.0));
    }
    INFO("角点板坐标范围 X[", nXMin, ",", nXMax, "] Y[", nYMin, ",", nYMax, "]");
    CHECK(nXMin >= 70);
    CHECK(nXMax <= 90);
    CHECK(nYMin >= 95);
    CHECK(nYMax <= 110);
}

// ============================================================================
// 20260913 ZJH 模块尺寸梯队：解不出就换下一档
// ============================================================================
// 这块板的模块是 18.4 px、样图是 9.5 px，差着一倍；换一套镜头还会再差一倍。
// 所以不能写死一个窗口。但也**不能开一个大窗口**——实测 2–100 在 3648×5472 的全幅真图上
// 一个码都解不出来（搜索空间炸了），15–60 立刻解出 13 个。折中就是按窗口逐档试。
//
// 缺省梯队的第 0 档（2–20）对手上这两块板都够用，所以**光靠真图证明不了梯队真的会往下走**。
// 这里把第 0 档故意开成解不出来的 2–4，逼它落到第 1 档，机制才算被证明过。
TEST_CASE("编码板 ⑤: 第一档解不出时自动落到下一档，结果一模一样") {
    const HImage hoImage = loadProdBoard();

    CalibCodedBoardSpec base;
    const CalibBoardDetection ref = CalibCodedBoardDetector::detect(hoImage, base);
    REQUIRE(ref.bOk);
    CHECK(ref.nModuleWindowUsed == 0);             // 缺省梯队第一档就够

    CalibCodedBoardSpec ladder;
    ladder.vecModuleWindows = {{2, 4}, {12, 40}};  // 2–4 覆盖不到 18.4 px 的模块
    const CalibBoardDetection det = CalibCodedBoardDetector::detect(hoImage, ladder);
    REQUIRE_MESSAGE(det.bOk, det.strError.toStdString());
    CHECK(det.nModuleWindowUsed == 1);             // 确实往下走了一档
    // 落到哪一档不该影响结果：同样的码、同样的角点、同样的格距
    CHECK(det.vecCodes.size() == ref.vecCodes.size());
    CHECK(det.vecCorners.size() == ref.vecCorners.size());
    CHECK(det.dCellPitchPx == doctest::Approx(ref.dCellPitchPx));

    // 一档都解不出来时要明确报错，而不是拿 0 个码硬推
    CalibCodedBoardSpec dead;
    dead.vecModuleWindows = {{2, 4}};
    const CalibBoardDetection bad = CalibCodedBoardDetector::detect(hoImage, dead);
    CHECK_FALSE(bad.bOk);
    CHECK(bad.nModuleWindowUsed == -1);
    CHECK(bad.strError.contains(QStringLiteral("至少要 2 个")));
}

// ============================================================================
// 20260913 ZJH 码内容自带单位时，格距填错必须**当场判失败**
// ============================================================================
// 这是与用例 ④ 刚好相反的一条，两条合起来才说清了两种内容格式的差别：
//   · 简式 `"80,10"`：数字是**格**，一格几毫米在图里没有答案（那是板的制造参数），
//     所以填错只能整体缩放，检测这一层拦不住 —— 用例 ④ 钉的就是这个行为；
//   · 全式 `"80,100 ... MM"`：码给的是毫米，于是「一格几毫米」**能从图上量出来**，
//     那就必须量、必须对，对不上就拒绝。
//
// **第一版我以为「MM 板上填错格距最多少收几个点，读数不会错」，动手一测发现是错的**：
// 拿这块 1 mm 的板填 2 mm，吸附网格变成 2 mm 一格，真实格点有一半落在半格上，
// 相位由圆均值定、落到哪边是随机的，于是 81 mm 处的角点被判成 82 mm ——
// **读数差整整 1 mm，而检测「成功」、点数看着也合理**。这一条就是那次实测的产物
TEST_CASE("编码板 ⑤: MM 板上格距填错当场判失败，并报出量到的真值") {
    const HImage hoImage = loadProdBoard();

    // 填对时：两个对照数都落在实测区间里，检测正常
    const CalibBoardDetection ok = CalibCodedBoardDetector::detect(hoImage, CalibCodedBoardSpec());
    REQUIRE_MESSAGE(ok.bOk, ok.strError.toStdString());
    INFO("整格 ", ok.nSnapAtFullPeriod, " 个、半格 ", ok.nSnapAtHalfPeriod,
         " 个、双格 ", ok.nSnapAtDoublePeriod, " 个");
    CHECK(ok.dMeasuredPitchMm == 0.0);             // 没判错，就不该给「该填多少」
    REQUIRE(ok.nSnapAtFullPeriod > 0);
    // 实测：填对时加密一倍只多收三成（1.34 倍），远够不着 2.0 的门槛
    CHECK(static_cast<double>(ok.nSnapAtHalfPeriod) / ok.nSnapAtFullPeriod < 2.0);
    // 实测：填对时放粗一倍只剩四分之一（0.23 倍），远够不着 0.5 的门槛
    CHECK(static_cast<double>(ok.nSnapAtDoublePeriod) / ok.nSnapAtFullPeriod < 0.5);

    // 填成两倍：真格点有一半落在半格上，读数会整体偏半格 —— 必须当场拦住，
    // 并把该填的 1 mm 说出来
    CalibCodedBoardSpec p2;
    p2.dCellPitchMm = 2.0;
    const CalibBoardDetection bad2 = CalibCodedBoardDetector::detect(hoImage, p2);
    CHECK_FALSE(bad2.bOk);
    CHECK(bad2.strError.contains(QStringLiteral("大了一倍")));
    CHECK(bad2.dMeasuredPitchMm == doctest::Approx(1.0));
    CHECK(bad2.vecCorners.isEmpty());              // 不留半套结果：那些角点的物理坐标是错的

    // 填成一半：读数本身不错，但会把噪声当格点收进来（实测 99 个真点外多出 34 个）。
    // 两个方向都要拦，只拦一头等于没拦
    CalibCodedBoardSpec p05;
    p05.dCellPitchMm = 0.5;
    const CalibBoardDetection bad05 = CalibCodedBoardDetector::detect(hoImage, p05);
    CHECK_FALSE(bad05.bOk);
    CHECK(bad05.strError.contains(QStringLiteral("小了一倍")));
    CHECK(bad05.dMeasuredPitchMm == doctest::Approx(1.0));
    CHECK(bad05.vecCorners.isEmpty());

    // 简式板上量不出来，所以这个字段留空、也不会因为格距填错而失败（信息量的边界）
    const HImage hoSample = loadBoard();
    CalibCodedBoardSpec s2;
    s2.dCellPitchMm = 2.0;
    const CalibBoardDetection simple = CalibCodedBoardDetector::detect(hoSample, s2);
    CHECK(simple.bOk);
    CHECK(simple.dMeasuredPitchMm == 0.0);
    CHECK(simple.nSnapAtFullPeriod == 0);          // 自检压根没跑
}

// ============================================================================
// 20261029 ZJH 全仓审核 A2-17：码文带 MM 单位、格距是小数毫米时，码坐标不能先按整毫米取整
// ============================================================================
// 0.5 mm 格距的板，码文「2.5,5 V1 P2 MM」= 板上 (2.5 mm, 5 mm) = 第 (5, 10) 格。原来解析时先 lround 成整毫米（2.5 → 3），
// 除以格距得 6 格——起步映射整片错一格，或被吸附滤光而检测失败。现有实测板都是 1 mm 整数坐标，碰不到，只能直接钉解析与折算
TEST_CASE("A2-17 审核 编码板：MM 码文的小数毫米先除格距，格坐标不被整毫米取整带偏；简式与整数毫米照旧") {
    CalibBoardCode code;   // 20261029 ZJH 解析结果
    REQUIRE(calibParseBoardCode(QStringLiteral("2.5,5 V1 P2 MM"), QStringLiteral(","), &code));   // 20261029 ZJH 全式码文解得出
    CHECK(code.bUnitFromCode);   // 20261029 ZJH 单位字段认得出
    double dCellX = -1.0;        // 20261029 ZJH 折出来的格坐标 X
    double dCellY = -1.0;        // 20261029 ZJH 折出来的格坐标 Y
    calibBoardCodeCell(code, 0.5, &dCellX, &dCellY);   // 20261029 ZJH 0.5 mm 格距
    CHECK(dCellX == doctest::Approx(5.0));    // 20261029 ZJH 2.5 mm / 0.5 = 第 5 格（修前 lround(2.5)=3 → 6 格）
    CHECK(dCellY == doctest::Approx(10.0));   // 20261029 ZJH 5 mm / 0.5 = 第 10 格
    CalibBoardCode codeQuarter;   // 20261029 ZJH 每个码文一个新对象（同检测器：每个码新建一个）
    REQUIRE(calibParseBoardCode(QStringLiteral("0.75,1.25 V1 P2 MM"), QStringLiteral(","), &codeQuarter));   // 20261029 ZJH 0.25 mm 格距的板
    calibBoardCodeCell(codeQuarter, 0.25, &dCellX, &dCellY);   // 20261029 ZJH 0.25 mm 格距
    CHECK(dCellX == doctest::Approx(3.0));   // 20261029 ZJH 0.75 / 0.25 = 3（修前 lround(0.75)=1 → 4）
    CHECK(dCellY == doctest::Approx(5.0));   // 20261029 ZJH 1.25 / 0.25 = 5（修前 lround(1.25)=1 → 4）
    // 20261029 ZJH 对照：整数毫米（实测生产板）与简式（格）照旧
    CalibBoardCode codeProd;   // 20261029 ZJH 生产板的码
    REQUIRE(calibParseBoardCode(QStringLiteral("85,105 V1 P2 MM"), QStringLiteral(","), &codeProd));   // 20261029 ZJH 生产板的码文
    CHECK(codeProd.nCellX == 85);    // 20261029 ZJH 原值仍按整数给界面显示
    CHECK(codeProd.nCellY == 105);   // 20261029 ZJH 同上
    calibBoardCodeCell(codeProd, 1.0, &dCellX, &dCellY);   // 20261029 ZJH 1 mm 格距
    CHECK(dCellX == doctest::Approx(85.0));    // 20261029 ZJH 格号即毫米
    CHECK(dCellY == doctest::Approx(105.0));   // 20261029 ZJH 同上
    CalibBoardCode codeSimple;   // 20261029 ZJH 简式码
    REQUIRE(calibParseBoardCode(QStringLiteral("80,10"), QStringLiteral(","), &codeSimple));   // 20261029 ZJH 简式：数字就是格
    CHECK_FALSE(codeSimple.bUnitFromCode);   // 20261029 ZJH 没有单位字段
    calibBoardCodeCell(codeSimple, 0.5, &dCellX, &dCellY);   // 20261029 ZJH 格距不参与折算
    CHECK(dCellX == doctest::Approx(80.0));   // 20261029 ZJH 原样
    CHECK(dCellY == doctest::Approx(10.0));   // 20261029 ZJH 原样
}

// 20261029 ZJH 审核 P3b1（P2a3 相邻报告，先红后绿）：parseCodeText 只在认出单位字段时把 bUnitFromCode 置真、从不复位——
// 同一个出参对象先解一个「… MM」全式码、再解一个简式码，单位标志与单位串还留着上一次的，简式码的格号被当成毫米再除格距
// （0.5 mm 格距下 80 格变成 160 格）。检测器每个码新建一个对象碰不到，但 calibParseBoardCode 是公开接口。入口先复位全部解析出参
TEST_CASE("P3b1 审核 编码板：复用出参对象时 parseCodeText 先复位单位标志——简式码不沿用上一个全式码的 MM") {
    CalibBoardCode code;   // 20261029 ZJH 同一个出参对象连解两次
    REQUIRE(calibParseBoardCode(QStringLiteral("2.5,5 V1 P2 MM"), QStringLiteral(","), &code));   // 20261029 ZJH 先解一个带 MM 的全式码
    REQUIRE(code.bUnitFromCode);   // 20261029 ZJH 前提：单位认出来了
    REQUIRE(calibParseBoardCode(QStringLiteral("80,10"), QStringLiteral(","), &code));   // 20261029 ZJH 再解一个简式码（同一对象）
    // 20261029 ZJH 关键判据：单位标志与单位串都复位（修前仍为真 / "MM"）
    CHECK_FALSE(code.bUnitFromCode);   // 20261029 ZJH 简式码没有单位字段
    CHECK(code.strUnit.isEmpty());     // 20261029 ZJH 单位串也清空
    double dCellX = -1.0;   // 20261029 ZJH 折出来的格坐标 X
    double dCellY = -1.0;   // 20261029 ZJH 折出来的格坐标 Y
    calibBoardCodeCell(code, 0.5, &dCellX, &dCellY);   // 20261029 ZJH 0.5 mm 格距
    CHECK(dCellX == doctest::Approx(80.0));   // 20261029 ZJH 简式就是格号（修前按毫米除格距得 160）
    CHECK(dCellY == doctest::Approx(10.0));   // 20261029 ZJH 同上（修前 20）
    // 20261029 ZJH 解析失败也不留上一次的解析结果：再解一个全式码后喂一段对不上约定的文本
    REQUIRE(calibParseBoardCode(QStringLiteral("75,95 V1 P2 MM"), QStringLiteral(","), &code));   // 20261029 ZJH 又带上 MM
    CHECK_FALSE(calibParseBoardCode(QStringLiteral("garbage"), QStringLiteral(","), &code));     // 20261029 ZJH 对不上约定：返回假
    CHECK_FALSE(code.bUnitFromCode);   // 20261029 ZJH 不留上一次的单位标志
    CHECK(code.strUnit.isEmpty());     // 20261029 ZJH 不留上一次的单位串
    CHECK(code.nCellX == 0);           // 20261029 ZJH 格号回到缺省
    CHECK(code.nCellY == 0);           // 20261029 ZJH 同上
}
