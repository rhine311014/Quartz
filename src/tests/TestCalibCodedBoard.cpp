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
#include "CalibBoardSynth.h"   // 20261107 ZJH T2：AlignSim 画法的 DM 码棋盘格合成图（真投影 + 畸变 + 噪声）
#include "CalibSolver.h"       // 20261107 ZJH T2：DM 码棋盘格多姿态求解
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

// ============================================================================
// 20261107 ZJH T2：DM 码棋盘格两种口径（用户 11-07「要支持 AlignSim 所有的标定板」）。
// 现场真板（上面几条）："75,95 V1 P2 MM" 的 X,Y 是毫米、P2 = 码跨 2 格；AlignSim："10,10 V1 P2.5 MM" 的 X,Y 是角点格坐标、P = 格距。
// 判据是几何：码值差 / 实测格数 ≈ 1 → 格坐标，≈ 格距 → 毫米。格距 1 mm 时两种读法一样（判不出、按现有口径）
// ============================================================================

TEST_CASE("T2 DM 口径判定: 格坐标板 / 毫米板 / 格距 = 1 两义 / 只有一个码 / 矛盾拒 / P 核对 / P2 与真板同形") {
    // 20261107 ZJH 简式码（不带单位）：格坐标、不判
    CalibCodeUnitsJudgement j = calibJudgeCodeUnits(false, 4, 1.0, 2.5, false, 0.0);
    CHECK(j.eUnits == CalibCodeUnits::Cells);
    CHECK_FALSE(j.bJudged);
    CHECK_FALSE(j.bReject);
    // 20261107 ZJH AlignSim 板（格距 2.5、码里 P2.5）：比值 1 → 格坐标、判出来了、P 与格距一致不说话
    j = calibJudgeCodeUnits(true, 4, 1.003, 2.5, true, 2.5);
    CHECK(j.eUnits == CalibCodeUnits::Cells);
    CHECK(j.bJudged);
    CHECK_FALSE(j.bReject);
    CHECK(j.strNote.isEmpty());
    // 20261107 ZJH 毫米板（格距 2.5、码值是毫米）：比值 2.5 → 毫米、判出来了
    j = calibJudgeCodeUnits(true, 3, 2.49, 2.5, true, 2.0);
    CHECK(j.eUnits == CalibCodeUnits::Millimeters);
    CHECK(j.bJudged);
    CHECK_FALSE(j.bReject);
    // 20261107 ZJH 格距 = 1：两种读法一样，判不出、按现有口径（毫米）
    j = calibJudgeCodeUnits(true, 4, 1.0, 1.0, true, 2.0);
    CHECK(j.eUnits == CalibCodeUnits::Millimeters);
    CHECK_FALSE(j.bJudged);
    CHECK_FALSE(j.bReject);
    // 20261107 ZJH 只有一个码 / 比值量不出：判不出、按现有口径
    j = calibJudgeCodeUnits(true, 1, 0.0, 2.5, true, 2.5);
    CHECK(j.eUnits == CalibCodeUnits::Millimeters);
    CHECK_FALSE(j.bJudged);
    CHECK_FALSE(j.strReason.isEmpty());
    j = calibJudgeCodeUnits(true, 4, 0.0, 2.5, true, 2.5);
    CHECK_FALSE(j.bJudged);
    CHECK_FALSE(j.bReject);
    j = calibJudgeCodeUnits(true, 1, 1.0, 2.5, true, 2.5);   // 20261107 ZJH 只有一个码时即使给了比值也不信（一个码量不出码值差）
    CHECK_FALSE(j.bJudged);
    CHECK(j.eUnits == CalibCodeUnits::Millimeters);
    // 20261107 ZJH 矛盾：比值 2.5（码值是毫米、格距 2.5），填的 2 → 拒，说该填 2.5
    j = calibJudgeCodeUnits(true, 4, 2.5, 2.0, true, 2.0);
    CHECK(j.bReject);
    CHECK(j.dMeasuredPitchMm == doctest::Approx(2.5));
    INFO(j.strReason.toStdString());
    CHECK(j.strReason.contains(QStringLiteral("约 2.5 mm")));
    CHECK(j.strReason.contains(QStringLiteral("标称")));
    // 20261107 ZJH 比值 2.5、填 1（格距 1 ≈ 比值 1？不 ≈）：同样拒
    CHECK(calibJudgeCodeUnits(true, 4, 2.5, 1.0, true, 2.0).bReject);
    // 20261107 ZJH P 核对：AlignSim 板比值 1、码里 P2.5、填的 3 → 照格坐标读（不拒），说一句 P2.5 与填的 3 不一致
    j = calibJudgeCodeUnits(true, 4, 1.0, 3.0, true, 2.5);
    CHECK(j.eUnits == CalibCodeUnits::Cells);
    CHECK(j.bJudged);
    CHECK_FALSE(j.bReject);
    INFO(j.strNote.toStdString());
    CHECK(j.strNote.contains(QStringLiteral("P2.5")));
    CHECK(j.strNote.contains(QStringLiteral("3")));
    // 20261107 ZJH 比值 1、格距 ≠ 1、没有 P：判不出，按现有口径（毫米）——现有格距自检照旧拦
    j = calibJudgeCodeUnits(true, 4, 1.0, 2.5, false, 0.0);
    CHECK(j.eUnits == CalibCodeUnits::Millimeters);
    CHECK_FALSE(j.bJudged);
    CHECK_FALSE(j.bReject);
    // 20261107 ZJH 比值 1、码里 P2、填 2：真板「码跨 2 格」与 AlignSim「格距 2」同形 → 判不出、按现有口径，并标出两义
    j = calibJudgeCodeUnits(true, 4, 1.0, 2.0, true, 2.0);
    CHECK(j.eUnits == CalibCodeUnits::Millimeters);
    CHECK_FALSE(j.bJudged);
    CHECK(j.bAmbiguousP2);
    // 20261107 ZJH 比值 1、码里 P2、填 0.5（真板实测那块填错）：P2 ≠ 0.5 也不是两义，按现有口径（格距自检报「小了一倍」）
    j = calibJudgeCodeUnits(true, 4, 1.0, 0.5, true, 2.0);
    CHECK(j.eUnits == CalibCodeUnits::Millimeters);
    CHECK_FALSE(j.bAmbiguousP2);
    CHECK_FALSE(j.bReject);
}

// 20261107 ZJH 真板（1 mm、码里 P2）填成 2 mm：比值 ≈ 1、P2 正好等于填的格距——与 AlignSim 的 2 mm 格坐标板在图上分不出，按现有口径（毫米）走，
// 原有格距自检照旧拦（「大了一倍」，见上面 ⑤），并补一句「P2 也可能是 AlignSim 口径的格距 2 mm」
TEST_CASE("T2 DM 真板填 2 mm: 照旧判失败（大了一倍），并补一句 P2 也可能是 AlignSim 的格距 2 mm") {
    const HImage hoImage = loadProdBoard();
    CalibCodedBoardSpec p2;
    p2.dCellPitchMm = 2.0;
    const CalibBoardDetection det = CalibCodedBoardDetector::detect(hoImage, p2);
    INFO(det.strError.toStdString());
    CHECK_FALSE(det.bOk);
    CHECK(det.strError.contains(QStringLiteral("大了一倍")));
    CHECK(det.strError.contains(QStringLiteral("AlignSim")));
    CHECK(det.dCodeRatio == doctest::Approx(1.0).epsilon(0.04));   // 20261107 ZJH 真板码值是毫米、格距 1 mm：比值 1
    CHECK(det.eCodeUnits == CalibCodeUnits::Millimeters);
    CHECK_FALSE(det.bCodeUnitsJudged);
}

TEST_CASE("T2 DM 码文: P 字段解得出（P2 / P2.5），没有 P 或 P 后面不是数都不算；复用出参对象时复位") {
    CalibBoardCode code;   // 20261107 ZJH 同一个出参对象连解
    REQUIRE(calibParseBoardCode(QStringLiteral("10,10 V1 P2.5 MM"), QStringLiteral(","), &code));   // 20261107 ZJH AlignSim 口径
    CHECK(code.bHasP);
    CHECK(code.dCodeP == doctest::Approx(2.5));
    CHECK(code.dCodeX == doctest::Approx(10.0));
    CHECK(code.bUnitFromCode);
    REQUIRE(calibParseBoardCode(QStringLiteral("85,105 V1 P2 MM"), QStringLiteral(","), &code));    // 20261107 ZJH 真板
    CHECK(code.bHasP);
    CHECK(code.dCodeP == doctest::Approx(2.0));
    REQUIRE(calibParseBoardCode(QStringLiteral("80,10"), QStringLiteral(","), &code));              // 20261107 ZJH 简式：没有 P
    CHECK_FALSE(code.bHasP);
    CHECK(code.dCodeP == 0.0);
    REQUIRE(calibParseBoardCode(QStringLiteral("5,5 V1 PX MM"), QStringLiteral(","), &code));       // 20261107 ZJH P 后面不是数
    CHECK_FALSE(code.bHasP);
}

namespace {

// 20261107 ZJH DM 码棋盘格检测用的相机：1280×960、12 mm、4.8 µm、轻度桶形、主点偏开图心
quartz::test::SynthCamera dmCamera() {
    quartz::test::SynthCamera cam;   // 20261107 ZJH 交回值
    cam.dFocusM = 0.012;
    cam.dKappa = -1500.0;
    cam.dSx = cam.dSy = 4.8e-6;
    cam.dCx = 652.0;
    cam.dCy = 471.0;
    cam.nWidth = 1280;
    cam.nHeight = 960;
    return cam;
}

// 20261107 ZJH 姿态：板中心离镜头 Z 米、转角（度）
quartz::test::SynthPose dmPose(double dTz, double dA, double dB, double dG, double dTx = 0.0, double dTy = 0.0) {
    quartz::test::SynthPose p;   // 20261107 ZJH 交回值
    p.dTx = dTx; p.dTy = dTy; p.dTz = dTz; p.dAlpha = dA; p.dBeta = dB; p.dGamma = dG;
    return p;
}

// 20261107 ZJH 检测结果按格坐标对真值：每个检出角点都要在真值里、像素误差不超过 dTolPx、物理坐标 = 格坐标 × 格距；交回最大像素误差（对不上交回 1e9）
double dmCompare(const CalibBoardDetection& det, const QVector<quartz::test::SynthDmCorner>& vecTruth, double dPitch, int* pnMatched) {
    QHash<qint64, QPointF> mapTruth;   // 20261107 ZJH 格坐标 → 真值像素
    for (const auto& t : vecTruth) mapTruth.insert((static_cast<qint64>(t.nX) << 32) ^ static_cast<quint32>(t.nY), t.ptPx);
    double dMax = 0.0;   // 20261107 ZJH 最大像素误差
    int nMatched = 0;    // 20261107 ZJH 对上的角点数
    for (const CalibBoardCorner& c : det.vecCorners) {
        const qint64 nKey = (static_cast<qint64>(c.nCellX) << 32) ^ static_cast<quint32>(c.nCellY);
        if (!mapTruth.contains(nKey)) return 1e9;   // 20261107 ZJH 格坐标不在板上：身份错
        const QPointF p = mapTruth.value(nKey);
        dMax = std::max(dMax, std::hypot(c.dCol - p.x(), c.dRow - p.y()));   // 20261107 ZJH 像素误差
        if (std::fabs(c.dXMm - c.nCellX * dPitch) > 1e-9 || std::fabs(c.dYMm - c.nCellY * dPitch) > 1e-9) return 1e9;   // 20261107 ZJH 物理坐标 ≠ 格坐标 × 格距
        ++nMatched;
    }
    if (pnMatched) *pnMatched = nMatched;
    return dMax;
}

}   // namespace

// 20261107 ZJH 实测（σ2 噪声，严格档：鞍点核验 + 梯度正交细化后按格坐标对真值的单点最大像素误差）：近正对 0.078 px、28° 透视 0.111 px，
// 比值 0.996 / 0.999，吸附残差 27 / 33 µm。门槛 0.25 px 留约 2 倍余量；身份错一格就是 50 px 量级，不细化（points_sojka 原样）中位 0.7 px、最大 4.7 px。
// 关键判据是身份：角点格坐标都在板上、物理坐标 = 格坐标 × 2.5 mm、码值差 / 格数 ≈ 1
TEST_CASE("T2 DM 合成图: AlignSim 口径（格距 2.5 mm、码值是格坐标）→ 判成格坐标，角点身份与物理坐标对；透视 + 噪声照样对") {
    quartz::test::SynthDmBoard board;   // 20261107 ZJH AlignSim 缺省口径，16 × 12 格、格距 2.5、码间距 6
    quartz::test::SynthScene scene;
    scene.dNoiseSigma = 2.0;
    CalibCodedBoardSpec spec;           // 20261107 ZJH 现场照板填格距 2.5
    spec.dCellPitchMm = 2.5;
    for (const quartz::test::SynthPose& pose : {dmPose(0.11, 4.0, -3.0, 2.0), dmPose(0.12, 28.0, -18.0, 12.0)}) {   // 20261107 ZJH 近正对 / 明显透视
        QVector<quartz::test::SynthDmCorner> vecTruth;
        const HImage ho = quartz::test::renderSynthDmBoard(board, dmCamera(), pose, scene, &vecTruth);
        const CalibBoardDetection det = CalibCodedBoardDetector::detect(ho, spec);
        INFO("姿态 α=", pose.dAlpha, " ", det.strHint.toStdString(), " | ", det.strError.toStdString());
        REQUIRE(det.bOk);
        CHECK(det.vecCodes.size() >= 3);
        CHECK(det.eCodeUnits == CalibCodeUnits::Cells);
        CHECK(det.bCodeUnitsJudged);
        CHECK(det.dCodeRatio == doctest::Approx(1.0).epsilon(0.02));
        int nMatched = 0;
        const double dMax = dmCompare(det, vecTruth, 2.5, &nMatched);
        INFO("对上 ", nMatched, " 个角点，最大误差 ", dMax, " px");
        // 20261107 ZJH 16 × 12 格的内角点 15 × 11 = 165 个，8 个码各占周围 3×3 格点（严格档不要，见检测器 bStrict 的注释；右沿两个码各有 3 个落在板外）→ 最多 99 个
        CHECK(nMatched >= 95);
        CHECK(dMax < 0.25);
        CHECK(det.dSnapRmsCell < 0.03);   // 20261107 ZJH 吸附残差（实测 0.011–0.013 格）：格点相位只按码块外的点量，被码里的模块角点拉偏时是 0.18 格
        // 20261107 ZJH 码中心落在它标的那个内角点上（符号轮廓的多边形面积重心；点平均会偏向轮廓首尾重复的那个角）
        double dCodeMax = 0.0;   // 20261107 ZJH 码中心离真值角点最远多少（px）
        for (const CalibBoardCode& c : det.vecCodes) {
            for (const auto& t : vecTruth) if (t.nX == c.nCellX && t.nY == c.nCellY) dCodeMax = std::max(dCodeMax, std::hypot(c.dCol - t.ptPx.x(), c.dRow - t.ptPx.y()));
        }
        INFO("码中心离真值最远 ", dCodeMax, " px");
        CHECK(dCodeMax < 1.0);
        CHECK(det.strNote.contains(QStringLiteral("格坐标")));
    }
}

// 20261107 ZJH 强畸变大板（22 × 16 格、板几乎占满 1280×960、κ 到 −6000 即视场角上约 7% 桶形）：贴图边那一圈外推出来的格点取样出图、核验不了，
// 不能按「是」收（变异后实测 κ −3500 时收进一个板外的 (−1,−1)）；照样全认对身份、细化后亚像素。
// AlignSim 允许的最小码间距 4：码块几乎铺满板，码块外的角点彼此隔两格——比值照样量得出、口径照样判对（按角点最近邻起步时实测 0.295、整块拒掉）；
// 角点要么认对（亚像素），要么因吸附残差超限明确拒绝、说码太密——不许静默认错格（加吸附残差门槛之前实测格坐标板认错一格、最大偏 21.6 px）。
// 实测：格坐标板吸附残差 0.097 格 → 拒；毫米板 0.010 格 → 认对 27 个、最大 0.09 px
TEST_CASE("T2 DM 合成图: 强畸变大板贴图边的格点核验不了就不收；最小码间距 4 照样判成格坐标") {
    for (double dK : {-1500.0, -3500.0, -6000.0}) {   // 20261107 ZJH 三档畸变
        quartz::test::SynthCamera cam = dmCamera();
        cam.dKappa = dK;
        quartz::test::SynthDmBoard board;   // 20261107 ZJH 22 × 16 格的大板
        board.nCols = 22;
        board.nRows = 16;
        quartz::test::SynthScene scene;
        scene.dNoiseSigma = 1.0;
        QVector<quartz::test::SynthDmCorner> vecTruth;
        const HImage ho = quartz::test::renderSynthDmBoard(board, cam, dmPose(0.125, 8.0, -6.0, 2.0), scene, &vecTruth);
        CalibCodedBoardSpec spec;
        spec.dCellPitchMm = 2.5;
        const CalibBoardDetection det = CalibCodedBoardDetector::detect(ho, spec);
        int nMatched = 0;
        const double dMax = dmCompare(det, vecTruth, 2.5, &nMatched);
        INFO("κ ", dK, "：对上 ", nMatched, " 个，最大误差 ", dMax, " px | ", det.strHint.toStdString(), det.strError.toStdString());
        REQUIRE(det.bOk);
        CHECK(det.eCodeUnits == CalibCodeUnits::Cells);
        CHECK(dMax < 0.25);           // 20261107 ZJH 身份全在板上（板外的身份这里就是 1e9）、亚像素
        CHECK(nMatched >= 160);       // 20261107 ZJH 21 × 15 = 315 个内角点去掉 18 个码周围 3×3（板边的码有几格在板外）：实测 172–173
    }
    for (bool bMm : {false, true}) {   // 20261107 ZJH 最小码间距 4：格坐标板与毫米板
        quartz::test::SynthDmBoard board;
        board.nCodeSpacing = 4;
        board.bCodeInMm = bMm;
        quartz::test::SynthScene scene;
        scene.dNoiseSigma = 1.0;
        QVector<quartz::test::SynthDmCorner> vecTruth;
        const HImage ho = quartz::test::renderSynthDmBoard(board, dmCamera(), dmPose(0.11, 8.0, -6.0, 2.0), scene, &vecTruth);
        CalibCodedBoardSpec spec;
        spec.dCellPitchMm = 2.5;
        const CalibBoardDetection det = CalibCodedBoardDetector::detect(ho, spec);
        int nMatched = 0;
        const double dMax = dmCompare(det, vecTruth, 2.5, &nMatched);
        INFO(std::string(bMm ? "毫米板" : "格坐标板"), "：对上 ", nMatched, " 个，最大误差 ", dMax, " px | ", det.strHint.toStdString(), det.strError.toStdString());
        CHECK(det.eCodeUnits == (bMm ? CalibCodeUnits::Millimeters : CalibCodeUnits::Cells));
        CHECK(det.bCodeUnitsJudged);
        CHECK(det.dCodeRatio == doctest::Approx(bMm ? 2.5 : 1.0).epsilon(0.02));
        if (det.bOk) {                // 20261107 ZJH 交了结果：必须全对
            CHECK(dMax < 0.25);
            CHECK(nMatched >= 20);    // 20261107 ZJH 码周围 3×3 不要之后只剩隔两格的那些（最多 27 个）
        } else {                      // 20261107 ZJH 不交：说清码太密
            CHECK(det.vecCorners.isEmpty());
            CHECK(det.strError.contains(QStringLiteral("码间距")));
        }
    }
}

TEST_CASE("T2 DM 合成图: 真板口径（码值是毫米、格距 2.5）→ 判成毫米；填错格距（2）→ 拒并说该填 2.5；AlignSim 板填的格距与 P 不一致 → 照读并说一句") {
    quartz::test::SynthScene scene;
    scene.dNoiseSigma = 1.0;
    const quartz::test::SynthPose pose = dmPose(0.11, 10.0, -8.0, 4.0);
    // 20261107 ZJH ① 毫米板（码 "12.5,12.5 V1 P2 MM" 之类）填对 2.5：判成毫米，身份与物理坐标对
    quartz::test::SynthDmBoard mm;
    mm.bCodeInMm = true;
    QVector<quartz::test::SynthDmCorner> vecTruth;
    const HImage hoMm = quartz::test::renderSynthDmBoard(mm, dmCamera(), pose, scene, &vecTruth);
    CalibCodedBoardSpec spec;
    spec.dCellPitchMm = 2.5;
    const CalibBoardDetection detMm = CalibCodedBoardDetector::detect(hoMm, spec);
    INFO(detMm.strHint.toStdString(), " | ", detMm.strError.toStdString());
    REQUIRE(detMm.bOk);
    CHECK(detMm.eCodeUnits == CalibCodeUnits::Millimeters);
    CHECK(detMm.bCodeUnitsJudged);
    CHECK(detMm.dCodeRatio == doctest::Approx(2.5).epsilon(0.02));
    int nMatched = 0;
    const double dMaxMm = dmCompare(detMm, vecTruth, 2.5, &nMatched);
    INFO("毫米板 对上 ", nMatched, " 个，最大误差 ", dMaxMm, " px");
    CHECK(dMaxMm < 0.25);
    CHECK(nMatched >= 95);   // 20261107 ZJH 同上一条：最多 99 个
    // 20261107 ZJH ② 同一块毫米板填 2：比值 2.5 既不是 1 也不是 2 → 拒，说该填 2.5，不留角点
    CalibCodedBoardSpec wrong;
    wrong.dCellPitchMm = 2.0;
    const CalibBoardDetection detWrong = CalibCodedBoardDetector::detect(hoMm, wrong);
    INFO(detWrong.strError.toStdString());
    CHECK_FALSE(detWrong.bOk);
    CHECK(detWrong.vecCorners.isEmpty());
    CHECK(detWrong.dMeasuredPitchMm == doctest::Approx(2.5).epsilon(0.02));
    CHECK(detWrong.strError.contains(QStringLiteral("约 %1 mm").arg(detWrong.dMeasuredPitchMm, 0, 'g', 3)));   // 20261107 ZJH 给约数
    CHECK(detWrong.strError.contains(QStringLiteral("标称")));                                                // 20261107 ZJH 让照板上的标称填
    // 20261107 ZJH ③ AlignSim 板（码里 P2.5）填成 3：比值 1 → 照格坐标读、物理坐标按填的 3 mm，并说一句 P2.5 与 3 不一致
    quartz::test::SynthDmBoard cells;
    QVector<quartz::test::SynthDmCorner> vecTruth2;
    const HImage hoCells = quartz::test::renderSynthDmBoard(cells, dmCamera(), pose, scene, &vecTruth2);
    CalibCodedBoardSpec typed3;
    typed3.dCellPitchMm = 3.0;
    const CalibBoardDetection det3 = CalibCodedBoardDetector::detect(hoCells, typed3);
    INFO(det3.strHint.toStdString(), " | ", det3.strError.toStdString());
    REQUIRE(det3.bOk);
    CHECK(det3.eCodeUnits == CalibCodeUnits::Cells);
    CHECK(dmCompare(det3, vecTruth2, 3.0, &nMatched) < 0.25);
    CHECK(det3.strNote.contains(QStringLiteral("P2.5")));
    // 20261107 ZJH ④ 单张找板把那一句带出来（向导缩略图悬停看得到）
    const CalibBoardFindResult r = CalibSolver::findCodedBoardOne(typed3, hoCells);
    REQUIRE(r.bOk);
    CHECK(r.strNote == det3.strNote);
}

// 20261107 ZJH 求解门槛理由（σ1 噪声、起始焦距偏 8%）：实测 焦距 +0.034%、κ +1.7%、主点 (−1.7, −0.3) px、HALCON 重投影 0.091 px、回算 RMS 0.099 px。
// 门槛 焦距 0.2% / κ 3% / 主点 3 px / 重投影 0.15 px（各 1.6–6 倍余量；DM 板角点比圆心噪、每张只有约 100 点，κ 与主点比圆点板那条松）。
// 对照：物理坐标若按毫米口径误读（码值 / 2.5）或不做鞍点核验与细化，实测重投影 2–3 px、主点偏 10–60 px——差一个数量级以上
TEST_CASE("T2 DM 求解: AlignSim 口径 DM 码棋盘格 10 姿态合成图 → 焦距 / 主点 / 畸变与真值相符") {
    const quartz::test::SynthCamera cam = dmCamera();
    quartz::test::SynthDmBoard board;   // 20261107 ZJH 16 × 12、格距 2.5、AlignSim 口径
    quartz::test::SynthScene scene;
    scene.dNoiseSigma = 1.0;
    const QVector<quartz::test::SynthPose> vecPoses = {
        dmPose(0.110, 0, 0, 0), dmPose(0.120, 20, 10, 0, 0.008, 0.005), dmPose(0.120, -20, 10, 5, -0.008, 0.005),
        dmPose(0.120, 15, -20, -5, 0.008, -0.005), dmPose(0.120, -15, -20, 10, -0.008, -0.005), dmPose(0.115, 30, 0, 0),
        dmPose(0.115, 0, 30, 0), dmPose(0.110, -25, 15, 20, 0.004, -0.002), dmPose(0.110, 10, -25, -20, -0.004, 0.002),
        dmPose(0.125, 0, 0, 90)};
    CalibCodedBoardInput in;
    in.board.dCellPitchMm = 2.5;
    in.setup.strCameraType = QStringLiteral("area_scan_division");
    in.setup.dFocusMm = 13.0;
    in.setup.dPixelSizeUm = 4.8;
    for (const quartz::test::SynthPose& p : vecPoses) in.vecImages.push_back(quartz::test::renderSynthDmBoard(board, cam, p, scene, nullptr));
    CalibTable calib;
    const CalibSolveReport rep = CalibSolver::solveCodedBoard(in, &calib);
    INFO(rep.strError.toStdString(), " ", rep.lstFailedReasons.join(QStringLiteral(" / ")).toStdString());
    REQUIRE(rep.bOk);
    CHECK(rep.nUsedPoses == 10);
    const QVector<double>& vec = calib.plate().vecCamPar;   // 20261107 ZJH [f, κ, sx, sy, cx, cy, w, h]
    REQUIRE(vec.size() == 8);
    INFO("f ", vec[0], " κ ", vec[1], " cx ", vec[4], " cy ", vec[5], " HALCON 重投影 ", rep.dHalconErrorPx, " 回算 RMS ", rep.residual.dRmsPx);
    CHECK(std::fabs(vec[0] - cam.dFocusM) / cam.dFocusM < 0.002);
    CHECK(std::fabs(vec[1] - cam.dKappa) / std::fabs(cam.dKappa) < 0.03);
    CHECK(std::fabs(vec[4] - cam.dCx) < 3.0);
    CHECK(std::fabs(vec[5] - cam.dCy) < 3.0);
    CHECK(rep.dHalconErrorPx < 0.15);
    // 20261107 ZJH 物点按格坐标 × 2.5 mm：每张检测都判成格坐标
    for (const CalibBoardDetection& d : rep.vecBoardDetections) CHECK(d.eCodeUnits == CalibCodeUnits::Cells);
}
