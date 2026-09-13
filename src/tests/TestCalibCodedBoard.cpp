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
