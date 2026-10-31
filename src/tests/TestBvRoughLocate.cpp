// 20261005 ZJH 对位 P1-5a：「BV 粗定位」节点（BetterVision 101 基础粗定位工具复刻）的用例。脚手架 scripts/new_tool.ps1 生成后改写为验算法。
// 规格：docs/reference/bettervision/06-搜索工具.md §1、§2.3、§10；10-复刻规格与缺陷清单.md §3.15（S-TL）、S-NUM-04、S-NUM-08、S-NUM-09。
// 用例名以规格编号开头；过滤只用 ASCII 文件名：build/Debug/quartz_tests.exe -sf="*TestBvRoughLocate*"。
//
// 合成图的做法：块内逐像素伪随机灰度（固定种子的线性同余，结果逐次相同）再两遍高斯平滑——纹理带限、角度约束强，
// 平移 / 旋转用 affine_trans_image（像素口径：建矩阵时坐标 +0.5，于是点 p 精确映到 R(θ)(p−C)+C+t）。
// 精度验收按 QU-11 建议值：主点与第二点 ≤0.1 px、角度 ≤0.05°。
// BV 样例模板那条是可选用例：本机有 E:/DevelopmentTools/参考软件/BetterVision/Bin/x64/VSConfig 才跑，不拷任何 BV 文件进仓库
#include <doctest/doctest.h>
#include "BaseTransform.h"     // 20261005 ZJH transformBasePoint / homFromTuple
#include "BvRoughImage.h"      // 20261005 ZJH 彩色转灰、清晰度量（06检测工具/00公共）
#include "BvRoughModel.h"      // 20261005 ZJH 模板模型、Model.xml、坐标排序、刚体跟随（06检测工具/00公共）
#include "CheckItem.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUuid>
#include <QVariantMap>
#include <HalconCpp.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>      // 20261006 ZJH 评审 m5：最短耗时的初值
#include <thread>
#include <vector>

using namespace quartz::vision;
using namespace quartz::abi;
namespace bv = quartz::tools::bv;

namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261005 ZJH 圆周率
constexpr double kPosTol = 0.1;                  // 20261005 ZJH QU-11：位置容差（像素）
constexpr double kAngTol = 0.05;                 // 20261005 ZJH QU-11：角度容差（度）

// 20261005 ZJH 装全部算子插件（exe 旁的 plugins/tools）
void loadPlugins(ToolRegistry& registry) {
    PluginHost host;                                                                     // 20261005 ZJH 插件宿主
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);   // 20261005 ZJH 装
}

// 20261005 ZJH 临时目录守卫：用例结束删掉
struct DirGuard {
    QString strDir;                                                                      // 20261005 ZJH 目录
    ~DirGuard() { QDir(strDir).removeRecursively(); }                                    // 20261005 ZJH 析构即删
};

// 20261005 ZJH 新建一个唯一的临时目录
QString tempDir(const char* szTag) {
    const QString strDir = QDir::tempPath() + QStringLiteral("/quartz_bvrough_") + QLatin1String(szTag) + QLatin1Char('_')
                         + QUuid::createUuid().toString(QUuid::WithoutBraces);           // 20261005 ZJH 路径
    QDir().mkpath(strDir);                                                               // 20261005 ZJH 建
    return strDir;                                                                       // 20261005 ZJH 交回
}

// 20261005 ZJH 固定种子的线性同余发生器（结果逐次相同，用例可复现）
struct Lcg {
    quint32 nState;                                                                      // 20261005 ZJH 状态
    quint32 next() { nState = nState * 1664525u + 1013904223u; return nState; }          // 20261005 ZJH 下一个
    int noise(int nAmp) { return static_cast<int>((next() >> 8) % static_cast<quint32>(2 * nAmp + 1)) - nAmp; }   // 20261005 ZJH [−amp, amp]
};

// 20261005 ZJH 在背景 90 的图上，把若干个块（行、列、高、宽、种子）铺成伪随机纹理，再两遍高斯平滑（7、5）
struct Block { int nRow, nCol, nH, nW; quint32 nSeed; };
HalconCpp::HImage textureScene(int nW, int nH, const std::vector<Block>& vecBlocks) {
    std::vector<unsigned char> vec(static_cast<size_t>(nW) * static_cast<size_t>(nH), 90);   // 20261005 ZJH 背景 90
    // 20261005 ZJH 逐块逐像素填伪随机灰度
    for (const Block& b : vecBlocks) {
        Lcg g{b.nSeed};                                                                  // 20261005 ZJH 每块自己的种子
        for (int r = b.nRow; r < b.nRow + b.nH; ++r) {
            for (int c = b.nCol; c < b.nCol + b.nW; ++c) {
                const int v = std::clamp(128 + g.noise(120), 0, 255);                   // 20261005 ZJH 8..248
                vec[static_cast<size_t>(r) * static_cast<size_t>(nW) + static_cast<size_t>(c)] = static_cast<unsigned char>(v);
            }
        }
    }
    HalconCpp::HImage img;                                                               // 20261005 ZJH 图
    img.GenImage1("byte", nW, nH, vec.data());                                           // 20261005 ZJH 拷贝缓冲
    return img.GaussFilter(7).GaussFilter(5);                                            // 20261005 ZJH 带限
}

// 20261005 ZJH 主用例的场景：640×520，纹理块 行 140..339、列 200..419（200×220），种子 7
constexpr int kSceneW = 640, kSceneH = 520;
constexpr int kBlkRow = 140, kBlkCol = 200, kBlkH = 200, kBlkW = 220;
HalconCpp::HImage mainScene(quint32 nSeed = 7) { return textureScene(kSceneW, kSceneH, {{kBlkRow, kBlkCol, kBlkH, kBlkW, nSeed}}); }

// 20261005 ZJH 绕 C 屏幕顺时针转 θ（BV 正向）再平移 t 的图；像素口径（坐标 +0.5 建矩阵），于是点 p → R(θ)(p−C)+C+t 精确成立
HalconCpp::HImage moved(const HalconCpp::HImage& src, QPointF ptC, double dThetaDeg, double dDx, double dDy) {
    HalconCpp::HHomMat2D h;                                                              // 20261005 ZJH 变换
    h.VectorAngleToRigid(ptC.y() + 0.5, ptC.x() + 0.5, 0.0, ptC.y() + dDy + 0.5, ptC.x() + dDx + 0.5, -dThetaDeg * kPi / 180.0);   // 20261005 ZJH HALCON 逆时针 = −θ
    return src.AffineTransImage(h, "bicubic", "false");                                  // 20261005 ZJH 双三次插值
}

// 20261005 ZJH 同一个变换下点的期望位置
QPointF movedPoint(QPointF ptC, double dThetaDeg, double dDx, double dDy, QPointF pt) {
    return bv::followPoint(QPointF(ptC.x() + dDx, ptC.y() + dDy), dThetaDeg, ptC, pt);  // 20261005 ZJH R(θ)(p−C)+C+t
}

// 20261005 ZJH 写一张图到 PNG
QString writePng(const HalconCpp::HImage& img, const QString& strDir, const char* szName) {
    const QString strPath = strDir + QLatin1Char('/') + QLatin1String(szName);          // 20261005 ZJH 路径
    img.WriteImage("png", 0, strPath.toUtf8().constData());                             // 20261005 ZJH 写盘
    return strPath;                                                                      // 20261005 ZJH 交回
}

// 20261005 ZJH rect1 ROI
QVariantMap roi1(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }

// 20261005 ZJH 一次运行的上下文（结果表、帧、节点名）
struct Rig {
    ResultTable table;                                                                   // 20261005 ZJH 结果表
    std::shared_ptr<Frame> pFrame = std::make_shared<Frame>();                           // 20261005 ZJH 帧
    std::atomic_bool bStop{false};                                                       // 20261005 ZJH 急停旗
    RunContext rc;                                                                       // 20261005 ZJH 运行上下文
    ToolContext ctx;                                                                     // 20261005 ZJH 节点上下文
    QString strNode;                                                                     // 20261005 ZJH 节点名
    Rig(const HalconCpp::HImage& img, const char* szNode) : ctx(rc), strNode(QString::fromUtf8(szNode)) {
        pFrame->hoImage = img;                                                           // 20261005 ZJH 帧图
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);          // 20261005 ZJH 输入图键 图像源.image
        rc.frame = pFrame; rc.pTable = &table; rc.pStop = &bStop;                        // 20261005 ZJH 接线
        ctx.strNode = strNode;                                                           // 20261005 ZJH 节点名
    }
    void setImage(const HalconCpp::HImage& img) { table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img); }   // 20261005 ZJH 换图
    QVariantList lst(const char* szField) const { return table.scalar(strNode + QLatin1Char('.') + QLatin1String(szField)); }   // 20261005 ZJH 取字段
    double d(const char* szField) const { const QVariantList l = lst(szField); return l.isEmpty() ? std::nan("") : l[0].toDouble(); }   // 20261005 ZJH 浮点
    int n(const char* szField) const { const QVariantList l = lst(szField); return l.isEmpty() ? -999 : l[0].toInt(); }   // 20261005 ZJH 整数
    bool b(const char* szField) const { const QVariantList l = lst(szField); return !l.isEmpty() && l[0].toBool(); }   // 20261005 ZJH 布尔
    QString s(const char* szField) const { const QVariantList l = lst(szField); return l.isEmpty() ? QString() : l[0].toString(); }   // 20261005 ZJH 文本
    qlonglong seq() const { const QVariantList l = lst("trainSeq"); return l.isEmpty() ? -1 : l[0].toLongLong(); }   // 20261005 ZJH 训练序号
};

std::string s8(const QString& s) { return s.toStdString(); }   // 20261005 ZJH doctest 打印用

// 20261005 ZJH 主用例的区域模板参数：训练框 = 纹理块外扩 2 像素、参考点 (300.3, 241.7)、第二点 (380.0, 320.5)、训练角 ±10
ParamSet regionParams(const QString& strRef) {
    ParamSet ps;                                                                         // 20261005 ZJH 参数
    ps.set("mode", QStringLiteral("region"));                                            // 20261005 ZJH 区域
    ps.set("refImage", strRef);                                                          // 20261005 ZJH 训练图
    ps.set("modelRoi", roi1(kBlkRow - 2, kBlkCol - 2, kBlkRow + kBlkH + 2, kBlkCol + kBlkW + 2));   // 20261005 ZJH 训练框
    ps.set("modelPointMode", QStringLiteral("custom"));                                  // 20261005 ZJH 指定参考点
    ps.set("modelPointX", 300.3); ps.set("modelPointY", 241.7);                          // 20261005 ZJH 参考点
    ps.set("secondPoint", true);                                                         // 20261005 ZJH 第二点开
    ps.set("secondPointX", 380.0); ps.set("secondPointY", 320.5);                        // 20261005 ZJH 第二点
    ps.set("trainAngleLow", -10.0); ps.set("trainAngleHigh", 10.0);                      // 20261005 ZJH 训练角
    ps.set("acceptScore", 0.6);                                                          // 20261005 ZJH 相似度
    return ps;                                                                           // 20261005 ZJH 交回
}

// 20261005 ZJH 本机 BV 样例目录（可选用例用）
const QString& sampleRoot() {
    static const QString s_str = QStringLiteral("E:/DevelopmentTools/参考软件/BetterVision/Bin/x64/VSConfig");   // 20261005 ZJH 只读，不拷进仓库
    return s_str;
}
bool sampleMissing() { return !QDir(sampleRoot()).exists(); }   // 20261005 ZJH 没有就 skip

}   // namespace

// ============================================================================
// 20261005 ZJH 纯函数：灰度公式、像素化、刚体跟随、坐标排序
// ============================================================================

TEST_CASE("S-NUM-08 彩色转灰 floor((R+2G+B)/4)：(10,20,31)->20、(255,0,1)->64；通道 1/2/3 单取 R/G/B；单通道原样；2 通道失败") {
    CHECK(bv::grayOf(10, 20, 31) == 20);                                                 // 20261005 ZJH 81/4 = 20
    CHECK(bv::grayOf(255, 0, 1) == 64);                                                  // 20261005 ZJH 256/4 = 64
    // 20261005 ZJH 造一张 3 通道常值图
    auto rgb = [](double dR, double dG, double dB) {
        HalconCpp::HImage r, g, b;                                                       // 20261005 ZJH 三个通道
        r.GenImageConst("byte", 8, 6); r = r.ScaleImage(0.0, dR);                        // 20261005 ZJH R
        g.GenImageConst("byte", 8, 6); g = g.ScaleImage(0.0, dG);                        // 20261005 ZJH G
        b.GenImageConst("byte", 8, 6); b = b.ScaleImage(0.0, dB);                        // 20261005 ZJH B
        return r.Compose3(g, b);                                                         // 20261005 ZJH 合成
    };
    // 20261005 ZJH 取 (0,0) 处灰度
    auto px = [](const HalconCpp::HImage& img) { return img.GetGrayval(0, 0)[0].I(); };
    HalconCpp::HImage out;                                                               // 20261005 ZJH 输出
    QString strErr;                                                                      // 20261005 ZJH 错误
    REQUIRE(bv::toProcessImage(rgb(10, 20, 31), bv::BvImageChannel::Gray, &out, &strErr));
    CHECK(out.CountChannels()[0].I() == 1);                                              // 20261005 ZJH 单通道
    CHECK(px(out) == 20);                                                                // 20261005 ZJH 公式
    REQUIRE(bv::toProcessImage(rgb(255, 0, 1), bv::BvImageChannel::Gray, &out, &strErr));
    CHECK(px(out) == 64);                                                                // 20261005 ZJH 公式
    REQUIRE(bv::toProcessImage(rgb(10, 20, 31), bv::BvImageChannel::Red, &out, &strErr));
    CHECK(px(out) == 10);                                                                // 20261005 ZJH R
    REQUIRE(bv::toProcessImage(rgb(10, 20, 31), bv::BvImageChannel::Green, &out, &strErr));
    CHECK(px(out) == 20);                                                                // 20261005 ZJH G
    REQUIRE(bv::toProcessImage(rgb(10, 20, 31), bv::BvImageChannel::Blue, &out, &strErr));
    CHECK(px(out) == 31);                                                                // 20261005 ZJH B
    // 20261005 ZJH 单通道（含 16 位）原样，不看通道参数（BV：PixelSize==1 直接用原图）
    HalconCpp::HImage mono;                                                              // 20261005 ZJH 16 位单通道
    mono.GenImageConst("uint2", 8, 6); mono = mono.ScaleImage(0.0, 1234.0);
    REQUIRE(bv::toProcessImage(mono, bv::BvImageChannel::Red, &out, &strErr));
    CHECK(px(out) == 1234);                                                              // 20261005 ZJH 原样
    // 20261005 ZJH 2 通道：失败（调用方记「定位失败」码）
    HalconCpp::HImage two = rgb(1, 2, 3).AccessChannel(1).Compose2(rgb(1, 2, 3).AccessChannel(2));
    CHECK_FALSE(bv::toProcessImage(two, bv::BvImageChannel::Gray, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("2")));                                         // 20261005 ZJH 说出通道数
}

TEST_CASE("S-NUM-09 / S-TL-11 scRect 像素化与刚体跟随：x=10.5,w=3.2 -> 11,14,3；O=(100,100) x=(150,100) P=(300,200) θ=90 -> (300,250)") {
    const bv::BvPixelRect p = bv::pixelize(bv::BvRect{10.5, 2.4, 3.2, 5.0});            // 20261005 ZJH 用例值
    CHECK(p.nLeft == 11);                                                                // 20261005 ZJH ⌊11.0⌋
    CHECK(p.nRight == 14);                                                               // 20261005 ZJH ⌊14.2⌋
    CHECK(p.width() == 3);                                                               // 20261005 ZJH 两端各自取整后相减
    CHECK(p.nTop == 2);                                                                  // 20261005 ZJH ⌊2.9⌋
    CHECK(p.nBottom == 7);                                                               // 20261005 ZJH ⌊7.9⌋
    const QPointF pt = bv::followPoint(QPointF(300, 200), 90.0, QPointF(100, 100), QPointF(150, 100));   // 20261005 ZJH S-TL-11
    CHECK(pt.x() == doctest::Approx(300.0));
    CHECK(pt.y() == doctest::Approx(250.0));                                             // 20261005 ZJH 屏幕顺时针 90°：右边的点转到下面
    // 20261005 ZJH 错误号与文本（BV 原样，Err:%d 直接拼说明）
    CHECK(bv::errorInfoOf(-12) == QStringLiteral("Err:-12区域工具训练未成功"));
    CHECK(bv::errorInfoOf(-1) == QStringLiteral("Err:-1几何工具定位失败"));
    CHECK(bv::errorInfoOf(-22) == QStringLiteral("Err:-22固定位置工具训练未成功"));
    CHECK(bv::errorInfoOf(-99) == QStringLiteral("Err:-99 "));                           // 20261005 ZJH 未知码拼空格
}

TEST_CASE("S-TL-18 坐标排序（P1-5a 提前）：仅 X / 仅 Y / 先 Y 后 X 按行聚类（与行首 |dy|<gap 同行）、升降序") {
    // 20261005 ZJH 2 行 × 3 列，行内 y 抖动 5 像素、原序打乱
    const QVector<QPointF> pts = {QPointF(300, 103), QPointF(100, 200), QPointF(100, 100), QPointF(200, 198), QPointF(200, 97), QPointF(300, 205)};
    // 20261005 ZJH 先 Y 后 X、都升序、gap 30：第一行 (100,100)(200,97)(300,103)，第二行 (100,200)(200,198)(300,205)
    QVector<int> v = bv::sortByCoord(pts, bv::BvSortMethod::YThenX, bv::BvSortOrder::Ascending, bv::BvSortOrder::Ascending, 30.0);
    CHECK(v == QVector<int>{2, 4, 0, 1, 3, 5});
    // 20261005 ZJH 仅 X 降序：x 300 的两个在前（同值保持原序 0、5）
    v = bv::sortByCoord(pts, bv::BvSortMethod::XOnly, bv::BvSortOrder::Descending, bv::BvSortOrder::Ascending, 64.0);
    CHECK(v == QVector<int>{0, 5, 3, 4, 1, 2});
    // 20261005 ZJH 仅 Y 升序
    v = bv::sortByCoord(pts, bv::BvSortMethod::YOnly, bv::BvSortOrder::Descending, bv::BvSortOrder::Ascending, 64.0);
    CHECK(v == QVector<int>{4, 2, 0, 3, 1, 5});
    // 20261005 ZJH 先 X 后 Y：X 降序聚列、列内 Y 升序
    v = bv::sortByCoord(pts, bv::BvSortMethod::XThenY, bv::BvSortOrder::Descending, bv::BvSortOrder::Ascending, 30.0);
    CHECK(v == QVector<int>{0, 5, 4, 3, 2, 1});
}

// ============================================================================
// 20261005 ZJH Model.xml 读取
// ============================================================================

namespace {
// 20261005 ZJH 手写的最小 101 Model.xml（我们自己的值，按 BV 的键表与层级；不是 BV 文件的拷贝）。%1..%3 留给用例改值
QString modelXml(const QString& strToolType = QStringLiteral("101"), const QString& strAccept = QStringLiteral("0.750000"),
                 const QString& strMask = QStringLiteral("0")) {
    return QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\" ?>\n<Config>\n<ToolType>%1</ToolType>\n"
        "<CamParam><CamHeight>480</CamHeight><CamWidth>640</CamWidth></CamParam>\n"
        "<TrainDataParam><ImageChannel>2</ImageChannel><BaseRoughSearchToolIndex>1</BaseRoughSearchToolIndex>"
        "<CoarseScale>4</CoarseScale><Accuracy>1</Accuracy><AngleLow>-12.500000</AngleLow><AngleHigh>7.000000</AngleHigh>"
        "<CycleNumber>1</CycleNumber><Grau>4.000000</Grau><NoiseThre>12</NoiseThre><LengthThre>25</LengthThre><MaskEnable>%3</MaskEnable></TrainDataParam>\n"
        "<TrainGuiParam><PatternTrainRect><OriginX>100.250000</OriginX><OriginY>80.500000</OriginY><SizeX>60.000000</SizeX><SizeY>50.000000</SizeY></PatternTrainRect>"
        "<QuickTrainAffineRect><CenterX>130.000000</CenterX><CenterY>105.000000</CenterY><XLength>70.000000</XLength><YLength>60.000000</YLength>"
        "<XRotation>0.100000</XRotation><Skew>0.000000</Skew></QuickTrainAffineRect>"
        "<SearchRect><OriginX>0.000000</OriginX><OriginY>0.000000</OriginY><SizeX>640.000000</SizeX><SizeY>480.000000</SizeY></SearchRect>"
        "<ModelPoint><CenterX>131.000000</CenterX><CenterY>104.000000</CenterY><ModelPointVisible>1</ModelPointVisible></ModelPoint>"
        "<SecondModelPoint><CenterX>200.000000</CenterX><CenterY>240.000000</CenterY><SecondModelPointVisible>1</SecondModelPointVisible></SecondModelPoint>"
        "<FixedPosMode>1</FixedPosMode><FixedPosMode2>0</FixedPosMode2></TrainGuiParam>\n"
        "<SearchDataParam><SearchNum>3</SearchNum><EnableSharpScore>0</EnableSharpScore><SharpThre>0.500000</SharpThre>"
        "<AcceptScore>%2</AcceptScore><AngleLow>-5.000000</AngleLow><AngleHigh>5.000000</AngleHigh><SizeLow>1.000000</SizeLow>"
        "<SizeHigh>1.000000</SizeHigh><CoordSortEnable>1</CoordSortEnable><CoordSortMethod>3</CoordSortMethod>"
        "<CoordSortOrderX>1</CoordSortOrderX><CoordSortOrderY>0</CoordSortOrderY><CoordSortGap>64.000000</CoordSortGap></SearchDataParam>\n"
        "<SearchGuiParam/>\n"
        "<TrainResult><ModelX>131.000000</ModelX><ModelY>104.000000</ModelY><SecondModelX>201.000000</SecondModelX>"
        "<SecondModelY>241.000000</SecondModelY><Sharpness>55.500000</Sharpness></TrainResult>\n</Config>\n")
        .arg(strToolType, strAccept, strMask);
}
}   // namespace

TEST_CASE("S-TL-03 / S-TL-04 Model.xml：按名读全键（与顺序无关）、匹配方式取训练结果的参考点与第二点、缺键点名、107 拒绝、越界报错、掩模模板不收") {
    bv::BvRoughTemplate t;                                                               // 20261005 ZJH 输出
    bv::BvModelXmlInfo info;                                                             // 20261005 ZJH 附带信息
    QStringList lstNotes;                                                                // 20261005 ZJH 提示
    QString strErr;                                                                      // 20261005 ZJH 错误
    REQUIRE_MESSAGE(bv::parseModelXml(modelXml().toUtf8(), &t, &info, &lstNotes, &strErr), s8(strErr));
    CHECK(info.nToolType == 101);
    CHECK(info.nCamWidth == 640);
    CHECK(info.nCamHeight == 480);
    CHECK(info.dBvSharpness == doctest::Approx(55.5));
    CHECK(t.mode == bv::BvRoughMode::Region);                                            // 20261005 ZJH BaseRoughSearchToolIndex 1
    CHECK(t.channel == bv::BvImageChannel::Green);                                       // 20261005 ZJH ImageChannel 2
    CHECK(t.nCoarseScale == 4);
    CHECK(t.nAccuracy == 1);
    CHECK(t.dTrainAngleLow == doctest::Approx(-12.5));
    CHECK(t.dTrainAngleHigh == doctest::Approx(7.0));
    CHECK(t.patternRect.dX == doctest::Approx(100.25));
    CHECK(t.patternRect.dH == doctest::Approx(50.0));
    CHECK(t.quickRect.dXRotation == doctest::Approx(0.1));
    CHECK(t.bSearchFull);                                                                // 20261005 ZJH 搜索框 = 整幅相机图
    CHECK(t.bModelPointCustom);
    CHECK(t.dModelX == doctest::Approx(131.0));                                          // 20261005 ZJH 训练结果 ModelX
    CHECK(t.dSecondX == doctest::Approx(201.0));                                         // 20261005 ZJH 匹配方式取训练结果 SecondModelX（不是界面的 200）
    CHECK(t.dSecondY == doctest::Approx(241.0));
    CHECK(t.bSecondVisible);
    CHECK(t.fixedPosMode == bv::BvFixedPosMode::AnyPoint);
    CHECK(t.fixedPosMode2 == bv::BvFixedPosMode::ImageCenter);
    CHECK(t.nSearchNum == 3);
    CHECK(t.dAcceptScore == doctest::Approx(0.75));
    CHECK(t.bSortEnable);
    CHECK(t.sortMethod == bv::BvSortMethod::YThenX);
    CHECK(t.sortOrderX == bv::BvSortOrder::Ascending);
    CHECK(t.sortOrderY == bv::BvSortOrder::Descending);
    CHECK(lstNotes.join(QLatin1Char('|')).contains(QStringLiteral("不一致")));           // 20261005 ZJH 界面第二点 ≠ 训练结果：提示
    // 20261005 ZJH C-01：元素顺序打乱（把 SearchDataParam 挪到最前），结果不变
    {
        QString strXml = modelXml();                                                     // 20261005 ZJH 原文
        const qsizetype nA = strXml.indexOf(QStringLiteral("<SearchDataParam>"));        // 20261005 ZJH 段起
        const qsizetype nB = strXml.indexOf(QStringLiteral("</SearchDataParam>")) + 18;  // 20261005 ZJH 段止
        const QString strSeg = strXml.mid(nA, nB - nA);                                  // 20261005 ZJH 段
        strXml.remove(nA, nB - nA);                                                      // 20261005 ZJH 摘掉
        strXml.insert(strXml.indexOf(QStringLiteral("<ToolType>")), strSeg);             // 20261005 ZJH 插到最前
        bv::BvRoughTemplate t2;                                                          // 20261005 ZJH 输出
        REQUIRE_MESSAGE(bv::parseModelXml(strXml.toUtf8(), &t2, nullptr, nullptr, &strErr), s8(strErr));
        CHECK(t2.nSearchNum == 3);
        CHECK(t2.dAcceptScore == doctest::Approx(0.75));
    }
    // 20261005 ZJH 缺键：点名完整路径
    {
        QString strXml = modelXml();                                                     // 20261005 ZJH 原文
        strXml.replace(QStringLiteral("<CenterX>131.000000</CenterX>"), QString());       // 20261005 ZJH 删 ModelPoint/CenterX
        bv::BvRoughTemplate t2;                                                          // 20261005 ZJH 输出
        CHECK_FALSE(bv::parseModelXml(strXml.toUtf8(), &t2, nullptr, nullptr, &strErr));
        CHECK_MESSAGE(strErr.contains(QStringLiteral("Config/TrainGuiParam/ModelPoint/CenterX")), s8(strErr));
    }
    // 20261005 ZJH ToolType 107：拒绝（QZ-05）；301：拒绝（本节点只复刻 101）
    CHECK_FALSE(bv::parseModelXml(modelXml(QStringLiteral("107")).toUtf8(), &t, nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("107")));
    CHECK_FALSE(bv::parseModelXml(modelXml(QStringLiteral("301")).toUtf8(), &t, nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("301")));
    // 20261005 ZJH 越界：不静默钳位，报「BV 配置值越界」并点名
    CHECK_FALSE(bv::parseModelXml(modelXml(QStringLiteral("101"), QStringLiteral("1.500000")).toUtf8(), &t, nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("AcceptScore")));
    // 20261005 ZJH 非数值：BV 的 _tcstod 得 0，Quartz 报错
    CHECK_FALSE(bv::parseModelXml(modelXml(QStringLiteral("101"), QStringLiteral("abc")).toUtf8(), &t, nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("AcceptScore")));
    // 20261005 ZJH 掩模模板：不收（D-066）
    CHECK_FALSE(bv::parseModelXml(modelXml(QStringLiteral("101"), QStringLiteral("0.8"), QStringLiteral("1")).toUtf8(), &t, nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("MaskEnable")));
    // 20261005 ZJH 模板 → 节点参数 → 模板：往返不丢字段
    bv::BvRoughTemplate t3;                                                              // 20261005 ZJH 再读一遍原文
    REQUIRE(bv::parseModelXml(modelXml().toUtf8(), &t3, nullptr, nullptr, &strErr));
    bv::BvRoughTemplate t4;                                                              // 20261005 ZJH 往返结果
    REQUIRE_MESSAGE(bv::templateFromParams(bv::templateToParams(t3), &t4, &strErr), s8(strErr));
    CHECK(t4.patternRect.dX == doctest::Approx(t3.patternRect.dX));
    CHECK(t4.patternRect.dW == doctest::Approx(t3.patternRect.dW));
    CHECK(t4.quickRect.dXRotation == doctest::Approx(t3.quickRect.dXRotation));          // 20261005 ZJH 经 HALCON phi 取反再取反
    CHECK(t4.quickRect.dXLength == doctest::Approx(t3.quickRect.dXLength));
    CHECK(t4.nAccuracy == 1);
    CHECK(t4.sortMethod == bv::BvSortMethod::YThenX);
    CHECK(t4.fixedPosMode2 == bv::BvFixedPosMode::ImageCenter);
    CHECK(t4.channel == bv::BvImageChannel::Green);
}

// ============================================================================
// 20261005 ZJH 节点：区域方式
// ============================================================================

TEST_CASE("S-TL-07 / S-NUM-04 区域：平移旋转后自搜，主点与第二点 <=0.1 px、角度 <=0.05 度、屏幕顺时针为正；base 把参考点映到主点") {
    ToolRegistry registry;                                                               // 20261005 ZJH 注册表
    loadPlugins(registry);                                                               // 20261005 ZJH 装插件
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));     // 20261005 ZJH 建节点
    REQUIRE(pTool);
    CHECK(pTool->displayName() == QStringLiteral("BV 粗定位"));
    CHECK(pTool->category() == QStringLiteral("定位"));
    const QString strDir = tempDir("region");                                            // 20261005 ZJH 临时目录
    DirGuard guard{strDir};                                                              // 20261005 ZJH 用完删
    const HalconCpp::HImage ref = mainScene();                                           // 20261005 ZJH 训练图
    const QString strRef = writePng(ref, strDir, "ref.png");                             // 20261005 ZJH 落盘
    QString strErr;                                                                      // 20261005 ZJH 错误
    REQUIRE_MESSAGE(pTool->applyParams(regionParams(strRef), &strErr), s8(strErr));
    Rig rig(ref, "BV粗定位");                                                            // 20261005 ZJH 运行上下文
    const QPointF ptO(300.3, 241.7), ptA(380.0, 320.5);                                  // 20261005 ZJH 参考点、第二点
    const QPointF ptC(310.0, 240.0);                                                     // 20261005 ZJH 旋转中心（块中心）
    struct Pose { double dTheta, dDx, dDy; };                                            // 20261005 ZJH 一个位姿
    const Pose poses[] = {{0.0, 0.0, 0.0}, {0.0, 13.25, -21.6}, {5.0, 7.5, 3.2}, {-3.7, -10.4, 8.8}, {2.2, 25.1, -12.3}, {-7.5, 4.0, 4.0}};
    double dMaxPos = 0.0, dMaxAng = 0.0;                                                 // 20261005 ZJH 实测最大误差（报告用）
    // 20261005 ZJH 逐个位姿：期望值由同一变换算
    for (const Pose& p : poses) {
        CAPTURE(p.dTheta); CAPTURE(p.dDx); CAPTURE(p.dDy);
        rig.setImage(moved(ref, ptC, p.dTheta, p.dDx, p.dDy));                          // 20261005 ZJH 换图
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
        REQUIRE(rig.b("found"));
        const QPointF ptE = movedPoint(ptC, p.dTheta, p.dDx, p.dDy, ptO);                // 20261005 ZJH 主点期望
        const QPointF ptEA = movedPoint(ptC, p.dTheta, p.dDx, p.dDy, ptA);               // 20261005 ZJH 第二点期望
        CHECK(std::abs(rig.d("x") - ptE.x()) <= kPosTol);
        CHECK(std::abs(rig.d("y") - ptE.y()) <= kPosTol);
        CHECK(std::abs(rig.d("angle") - p.dTheta) <= kAngTol);                           // 20261005 ZJH 屏幕顺时针 5° → +5
        CHECK(std::abs(rig.d("aux0x") - ptEA.x()) <= kPosTol);
        CHECK(std::abs(rig.d("aux0y") - ptEA.y()) <= kPosTol);
        dMaxPos = std::max({dMaxPos, std::abs(rig.d("x") - ptE.x()), std::abs(rig.d("y") - ptE.y()),
                            std::abs(rig.d("aux0x") - ptEA.x()), std::abs(rig.d("aux0y") - ptEA.y())});   // 20261005 ZJH 逐轴最大误差（与断言同口径）
        dMaxAng = std::max(dMaxAng, std::abs(rig.d("angle") - p.dTheta));               // 20261005 ZJH 角度误差
        CHECK(rig.d("aux0angle") == 0.0);                                                // 20261005 ZJH 101 辅助角恒 0
        CHECK(rig.d("score") > 0.9);
        CHECK(rig.n("err") == 0);
        CHECK(rig.s("errText").isEmpty());
        CHECK(rig.n("count") == 1);
        CHECK(rig.n("candidate") == 0);
        CHECK(rig.b("ok"));
        // 20261005 ZJH base（像素口径）：参考图上的参考点 O 落到主点、第二点落到 aux0
        REQUIRE(rig.table.hasFrameMat(QStringLiteral("BV粗定位.base")));
        const HalconCpp::HHomMat2D base = rig.table.frameMat(QStringLiteral("BV粗定位.base"));
        const BasePoint bpO = transformBasePoint(base, ptO.y(), ptO.x());              // 20261005 ZJH 行、列
        CHECK(bpO.dCol == doctest::Approx(rig.d("x")).epsilon(1e-6));
        CHECK(bpO.dRow == doctest::Approx(rig.d("y")).epsilon(1e-6));
        const BasePoint bpA = transformBasePoint(base, ptA.y(), ptA.x());              // 20261005 ZJH 第二点
        CHECK(bpA.dCol == doctest::Approx(rig.d("aux0x")).epsilon(1e-6));
        CHECK(bpA.dRow == doctest::Approx(rig.d("aux0y")).epsilon(1e-6));
        CHECK(rig.lst("xs").size() == 1);
        CHECK(rig.lst("bases").size() == 1);
        CHECK_FALSE(overlaysFromList(rig.lst("overlay")).isEmpty());
    }
    MESSAGE("区域：主点 / 第二点逐轴最大误差 " << dMaxPos << " px，角度最大误差 " << dMaxAng << "°");
    // 20261005 ZJH 第二点关掉：aux0 输出 0（与 BV 一致），改它不用重训（训练序号不变）
    const qlonglong nSeq = rig.seq();                                                    // 20261005 ZJH 现在的训练序号
    ParamSet ps = regionParams(strRef);                                                  // 20261005 ZJH 参数
    ps.set("secondPoint", false);                                                        // 20261005 ZJH 关第二点
    ps.set("modelPointX", 250.0);                                                        // 20261005 ZJH 参考点也换一个（不是模型输入）
    REQUIRE(pTool->applyParams(ps, &strErr));
    rig.setImage(moved(ref, ptC, 5.0, 7.5, 3.2));                                        // 20261005 ZJH 一个位姿
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.seq() == nSeq);                                                            // 20261005 ZJH 没重训
    CHECK(rig.d("aux0x") == 0.0);
    CHECK(rig.d("aux0y") == 0.0);
    const QPointF ptE2 = movedPoint(ptC, 5.0, 7.5, 3.2, QPointF(250.0, 241.7));          // 20261005 ZJH 新参考点的期望
    CHECK(std::abs(rig.d("x") - ptE2.x()) <= kPosTol);
    CHECK(std::abs(rig.d("y") - ptE2.y()) <= kPosTol);
}

TEST_CASE("S-TL-06 区域：角度在训练时固化（搜索角对区域无效）；最低分 = 0.9 x 相似度") {
    ToolRegistry registry;                                                               // 20261005 ZJH 注册表
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("score");                                             // 20261005 ZJH 临时目录
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = mainScene();                                           // 20261005 ZJH 训练图
    const QString strRef = writePng(ref, strDir, "ref.png");
    const QPointF ptC(310.0, 240.0);                                                     // 20261005 ZJH 旋转中心
    QString strErr;
    Rig rig(ref, "粗定位");
    // 20261005 ZJH ① 件转了 20°：训练角 ±10 时，把搜索角放到 ±30 也找不到（区域不下发搜索角）
    ParamSet ps = regionParams(strRef);                                                  // 20261005 ZJH 训练角 ±10
    ps.set("searchAngleLow", -30.0); ps.set("searchAngleHigh", 30.0);                    // 20261005 ZJH 搜索角（对区域无效）
    REQUIRE(pTool->applyParams(ps, &strErr));
    rig.setImage(moved(ref, ptC, 20.0, 0.0, 0.0));                                       // 20261005 ZJH 转 20°
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -11);
    // 20261005 ZJH 训练角放到 ±25：找到，角度 ≈ 20（训练输入变了自动重训）
    ps.set("trainAngleLow", -25.0); ps.set("trainAngleHigh", 25.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.b("found"));
    CHECK(std::abs(rig.d("angle") - 20.0) <= kAngTol);
    // 20261005 ZJH ② 0.9 系数：把件与另一块纹理按 0.55 / 0.45 混合（相关系数理论值 0.55/√(0.55²+0.45²) ≈ 0.77），先量出分数 S，
    // 再按 s = S/0.95（门槛 0.947S）与 s = S/0.85（门槛 1.059S）各搜一次
    ps.set("trainAngleLow", -10.0); ps.set("trainAngleHigh", 10.0);
    ps.set("acceptScore", 0.3);                                                          // 20261005 ZJH 先放低门槛量 S
    REQUIRE(pTool->applyParams(ps, &strErr));
    const HalconCpp::HImage hoP = moved(ref, ptC, 2.0, 5.0, -4.0).ConvertImageType("real").ScaleImage(0.55, 0.0);   // 20261005 ZJH 件 ×0.55
    const HalconCpp::HImage hoQ = mainScene(99).ConvertImageType("real").ScaleImage(0.45, 0.0);                   // 20261005 ZJH 另一块纹理 ×0.45
    rig.setImage(hoP.AddImage(hoQ, 1.0, 0.0).ConvertImageType("byte"));                 // 20261005 ZJH 混合
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.b("found"));
    const double dS = rig.d("score");                                                    // 20261005 ZJH 实测分数
    INFO("混合图分数 S = " << dS);
    REQUIRE(dS < 0.84);                                                                  // 20261005 ZJH S/0.85 要 ≤ 1 才能下发
    REQUIRE(dS > 0.5);
    ps.set("acceptScore", dS / 0.95);                                                    // 20261005 ZJH 门槛 0.9·s = 0.947S < S：找得到
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    ps.set("acceptScore", dS / 0.85);                                                    // 20261005 ZJH 门槛 1.059S > S：找不到
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -11);
    // 20261005 ZJH 检查项的下限就是实际门槛 0.9·s
    ps.set("acceptScore", 0.5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const QVector<CheckItem> items = checkItemsFromList(rig.lst("items"));               // 20261005 ZJH 检查项
    REQUIRE(items.size() == 1);
    CHECK(items[0].dMin == doctest::Approx(0.45));
}

TEST_CASE("S-TL-06 未训练与找不到：区域 -12 / 几何 -2 / 固定点 -22，文本 Err:%d+说明；找不到 -11；失败时输出确定（NaN、found 假、无 base）") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    QString strErr;
    Rig rig(mainScene(), "粗定位");
    // 20261005 ZJH 三种方式都没有训练图 → 未训练（ConfigError），错误号与文本按方式
    struct Case { const char* szMode; int nErr; const char* szText; };
    const Case cases[] = {{"region", -12, "Err:-12区域工具训练未成功"}, {"geometry", -2, "Err:-2几何工具训练未成功"},
                          {"fixed", -22, "Err:-22固定位置工具训练未成功"}};
    for (const Case& c : cases) {
        CAPTURE(c.szMode);
        ParamSet ps;                                                                     // 20261005 ZJH 只给方式
        ps.set("mode", QString::fromLatin1(c.szMode));
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
        CHECK(rig.n("err") == c.nErr);
        CHECK(rig.s("errText") == QString::fromUtf8(c.szText));
        CHECK(rig.ctx.strError.startsWith(QString::fromUtf8(c.szText)));
        CHECK_FALSE(rig.b("found"));
        CHECK(std::isnan(rig.d("x")));
        CHECK(std::isnan(rig.d("y")));
        CHECK(std::isnan(rig.d("angle")));
        CHECK(rig.n("count") == 0);
        CHECK_FALSE(rig.b("ok"));
    }
    // 20261005 ZJH 训好后在别的纹理上找：找不到（Ok 状态的业务结果）、−11
    const QString strDir = tempDir("nf");
    DirGuard guard{strDir};
    const QString strRef = writePng(mainScene(), strDir, "ref.png");
    REQUIRE(pTool->applyParams(regionParams(strRef), &strErr));
    rig.setImage(mainScene(4321));                                                       // 20261005 ZJH 另一块纹理
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -11);
    CHECK(rig.s("errText") == QStringLiteral("Err:-11区域工具定位失败"));
    CHECK(std::isnan(rig.d("aux0x")));
    CHECK(rig.lst("xs").isEmpty());
    CHECK_FALSE(rig.b("ok"));
    // 20261005 ZJH 再在原图上找：成功，上一轮的错误号被清掉
    rig.setImage(mainScene());
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.n("err") == 0);
    CHECK(rig.s("errText").isEmpty());
    // 20261005 ZJH 没有输入图：BadInput、定位失败码
    ResultTable tableEmpty;                                                              // 20261005 ZJH 空表
    RunContext rcEmpty; rcEmpty.pTable = &tableEmpty;                                    // 20261005 ZJH 接线
    ToolContext ctxEmpty(rcEmpty); ctxEmpty.strNode = QStringLiteral("粗定位");          // 20261005 ZJH 节点
    CHECK(pTool->run(ctxEmpty) == ToolStatus::BadInput);
    CHECK(tableEmpty.scalar(QStringLiteral("粗定位.err")).value(0).toInt() == -11);
}

TEST_CASE("S-TL-10 / 06-B7 固定点：图像中心 (floor(W/2), floor(H/2))、任意点取参考点；角 0 分 1 恒 1 个；第二点按 FixedPosMode2；base 单位阵") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("fixed");
    DirGuard guard{strDir};
    const QString strRef = writePng(mainScene(), strDir, "ref.png");                     // 20261005 ZJH 训练图（固定点也要，BV 同）
    HalconCpp::HImage odd;                                                               // 20261005 ZJH 奇数宽高的搜索图 641×481
    odd.GenImageConst("byte", 641, 481);
    Rig rig(odd, "固定");
    QString strErr;
    ParamSet ps;                                                                         // 20261005 ZJH 参数
    ps.set("mode", QStringLiteral("fixed"));
    ps.set("refImage", strRef);
    ps.set("fixedPosMode", QStringLiteral("center"));                                    // 20261005 ZJH 主点 = 图像中心
    ps.set("secondPoint", true);
    ps.set("secondPointX", 12.5); ps.set("secondPointY", 34.25);
    ps.set("fixedPosMode2", QStringLiteral("point"));                                    // 20261005 ZJH 第二点 = 第二点
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.d("x") == 320.0);                                                          // 20261005 ZJH ⌊641/2⌋
    CHECK(rig.d("y") == 240.0);                                                          // 20261005 ZJH ⌊481/2⌋
    CHECK(rig.d("angle") == 0.0);
    CHECK(rig.d("score") == 1.0);
    CHECK(rig.n("count") == 1);
    CHECK(rig.d("aux0x") == 12.5);
    CHECK(rig.d("aux0y") == 34.25);
    // 20261005 ZJH base = 单位阵（子工具停在训练时画的位置）
    const BasePoint bp = transformBasePoint(rig.table.frameMat(QStringLiteral("固定.base")), 100.0, 200.0);
    CHECK(bp.dRow == doctest::Approx(100.0));
    CHECK(bp.dCol == doctest::Approx(200.0));
    // 20261005 ZJH 任意点：主点 = 参考点（指定点）；第二点按图像中心
    ps.set("fixedPosMode", QStringLiteral("point"));
    ps.set("modelPointMode", QStringLiteral("custom"));
    ps.set("modelPointX", 123.5); ps.set("modelPointY", 77.25);
    ps.set("fixedPosMode2", QStringLiteral("center"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.d("x") == 123.5);
    CHECK(rig.d("y") == 77.25);
    CHECK(rig.d("aux0x") == 320.0);
    CHECK(rig.d("aux0y") == 240.0);
    // 20261005 ZJH 第二点关：aux 为 0
    ps.set("secondPoint", false);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.d("aux0x") == 0.0);
    CHECK(rig.d("aux0y") == 0.0);
    // 20261005 ZJH 彩色图也按通道转（转灰只为失败语义）：2 通道图 → −21
    HalconCpp::HImage two = odd.Compose2(odd);                                           // 20261005 ZJH 2 通道
    rig.setImage(two);
    CHECK(pTool->run(rig.ctx) == ToolStatus::BadInput);
    CHECK(rig.n("err") == -21);
    CHECK(rig.s("errText") == QStringLiteral("Err:-21固定位置工具定位失败"));
}

TEST_CASE("S-TL-13 候补 0..4：应用参数时全部训好，切换只选下标不重训（训练序号不变、切换耗时远小于训练）；模板 0 恒在；未配置候补 -12") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("cand");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = mainScene();                                           // 20261005 ZJH 模板 0 的训练图
    const QString strRef = writePng(ref, strDir, "ref.png");
    const HalconCpp::HImage ref1 = textureScene(kSceneW, kSceneH, {{60, 60, 120, 140, 555}});   // 20261005 ZJH 候补 1：另一块纹理、另一个位置
    const QString strRef1 = writePng(ref1, strDir, "ref1.png");
    // 20261005 ZJH 候补 1 = 区域（参考点 = 训练框中心 (130,120)）；候补 2 = 空；候补 3 = 固定点（图像中心）；候补 4 缺省
    QJsonObject c1;                                                                      // 20261005 ZJH 候补 1
    c1.insert("mode", "region"); c1.insert("refImage", strRef1);
    c1.insert("modelRoi", QJsonObject{{"r1", 58.0}, {"c1", 58.0}, {"r2", 182.0}, {"c2", 202.0}});
    QJsonObject c3;                                                                      // 20261005 ZJH 候补 3
    c3.insert("mode", "fixed"); c3.insert("refImage", strRef); c3.insert("fixedPosMode", "center");
    const QJsonArray arr{c1, QJsonValue(), c3};                                          // 20261005 ZJH 候补 1..3（4 不给 = 没配置）
    ParamSet ps = regionParams(strRef);                                                  // 20261005 ZJH 模板 0
    ps.set("candidates", QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact)));
    QString strErr;
    QElapsedTimer tmTrain; tmTrain.start();                                              // 20261005 ZJH 计时：首次应用（训练两个模型）
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    const qint64 nTrainNs = tmTrain.nsecsElapsed();                                      // 20261005 ZJH 训练耗时
    Rig rig(ref, "粗定位");
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.n("candidate") == 0);
    const qlonglong nSeq0 = rig.seq();                                                   // 20261005 ZJH 模板 0 的训练序号
    CHECK(nSeq0 > 0);
    // 20261005 ZJH 切到候补 1：只改下标，计时
    ps.set("candidate", 1);
    QElapsedTimer tmSwitch; tmSwitch.start();                                            // 20261005 ZJH 计时：切换
    REQUIRE(pTool->applyParams(ps, &strErr));
    const qint64 nSwitchNs = tmSwitch.nsecsElapsed();                                    // 20261005 ZJH 切换耗时
    INFO("首次应用 " << nTrainNs / 1000 << " us，切换 " << nSwitchNs / 1000 << " us");
    CHECK(nSwitchNs * 5 < nTrainNs);                                                     // 20261005 ZJH 切换远快于训练（计时证明，宽松 5 倍）
    rig.setImage(ref1);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.n("candidate") == 1);
    const qlonglong nSeq1 = rig.seq();                                                   // 20261005 ZJH 候补 1 的训练序号
    CHECK(nSeq1 > 0);
    CHECK(nSeq1 != nSeq0);
    CHECK(std::abs(rig.d("x") - 130.0) <= kPosTol);                                      // 20261005 ZJH 训练框中心 (58+202)/2
    CHECK(std::abs(rig.d("y") - 120.0) <= kPosTol);                                      // 20261005 ZJH (58+182)/2
    // 20261005 ZJH 候补 2（null）与候补 4（没给）：未配置 → −12
    for (int j : {2, 4}) {
        CAPTURE(j);
        ps.set("candidate", j);
        REQUIRE(pTool->applyParams(ps, &strErr));
        CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
        CHECK(rig.n("err") == -12);
        CHECK(rig.n("candidate") == j);
        CHECK(rig.ctx.strError.contains(QStringLiteral("没有配置")));
    }
    // 20261005 ZJH 候补 3：固定点
    ps.set("candidate", 3);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.d("x") == 320.0);
    CHECK(rig.d("y") == 260.0);
    // 20261005 ZJH 切回 0、再切 1：训练序号都不变（没重训）
    ps.set("candidate", 0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    rig.setImage(ref);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.seq() == nSeq0);
    ps.set("candidate", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    rig.setImage(ref1);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.seq() == nSeq1);
    // 20261005 ZJH 改模板 0 的训练框：模板 0 重训（序号变），候补 1 不动
    ps.set("modelRoi", roi1(kBlkRow - 3, kBlkCol - 3, kBlkRow + kBlkH + 3, kBlkCol + kBlkW + 3));
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.seq() == nSeq1);                                                           // 20261005 ZJH 候补 1 没动
    ps.set("candidate", 0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    rig.setImage(ref);
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.seq() > nSeq1);                                                            // 20261005 ZJH 模板 0 重训了
    // 20261005 ZJH 候补 JSON 写错：拒绝并点名候补号
    ps.set("candidates", QStringLiteral("[{\"mode\":\"bogus\"}]"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    CHECK(strErr.contains(QStringLiteral("候补 1")));
    ps.set("candidates", QStringLiteral("{}"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
    ps.set("candidates", QStringLiteral("[null,null,null,null,null]"));
    CHECK_FALSE(pTool->applyParams(ps, &strErr));
}

TEST_CASE("S-TL-07 最多 50 个结果：60 个同样的件、个数 100 只出 50 个；个数 7 出 7 个；坐标排序先 Y 后 X 升序时第 1 个是左上角") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("many");
    DirGuard guard{strDir};
    // 20261005 ZJH 10 列 × 6 行，每块 36×36、间距 60，同一种子 = 同一个件
    std::vector<Block> vecBlocks;                                                        // 20261005 ZJH 块表
    for (int r = 0; r < 6; ++r) {
        for (int c = 0; c < 10; ++c) vecBlocks.push_back({20 + r * 60, 20 + c * 60, 36, 36, 31});
    }
    const HalconCpp::HImage img = textureScene(620, 380, vecBlocks);                     // 20261005 ZJH 60 个件
    const QString strRef = writePng(img, strDir, "grid.png");
    ParamSet ps;                                                                         // 20261005 ZJH 参数
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi1(16, 16, 60, 60));                                            // 20261005 ZJH 左上角那一个（外扩 4）
    ps.set("trainAngleLow", 0.0); ps.set("trainAngleHigh", 0.0);                         // 20261005 ZJH 单角度（= SetDofNominalRotate）
    ps.set("searchNum", 100);
    ps.set("acceptScore", 0.8);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    Rig rig(img, "多个");
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 50);                                                         // 20261005 ZJH MAXRESNUM
    CHECK(rig.lst("xs").size() == 50);
    CHECK(rig.lst("scores").size() == 50);
    CHECK(rig.lst("aux0xs").size() == 50);
    CHECK(rig.lst("bases").size() == 50);
    ps.set("searchNum", 7);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("count") == 7);
    // 20261005 ZJH 坐标排序：先 Y 后 X、都升序、间隔 30 → 第 1 个是左上角 (38,38)，前 10 个是第一行、x 递增。
    // 60 个件分数全相同，前 50 个是谁由 HALCON 定——限在上三行（30 个，≤50 个全出）里排才有确定的第 1 个
    ps.set("searchNum", 100);
    ps.set("searchMode", QStringLiteral("roi"));
    ps.set("searchRoi", roi1(0, 0, 200, 620));                                           // 20261005 ZJH 上三行的重心（38 / 98 / 158）
    ps.set("sortEnable", true);
    ps.set("sortMethod", QStringLiteral("yx"));
    ps.set("sortOrderX", QStringLiteral("asc"));
    ps.set("sortOrderY", QStringLiteral("asc"));
    ps.set("sortGap", 30.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.n("count") == 30);
    CHECK(std::abs(rig.d("x") - 38.0) <= kPosTol);                                       // 20261005 ZJH 训练框中心 (16+60)/2
    CHECK(std::abs(rig.d("y") - 38.0) <= kPosTol);
    const QVariantList xs = rig.lst("xs"), ys = rig.lst("ys");                           // 20261005 ZJH 全部
    for (int i = 1; i < 10; ++i) {
        CHECK(xs[i].toDouble() > xs[i - 1].toDouble());                                  // 20261005 ZJH 行内 x 递增
        CHECK(std::abs(ys[i].toDouble() - 38.0) <= 1.0);                                 // 20261005 ZJH 同一行
    }
    CHECK(std::abs(ys[10].toDouble() - 98.0) <= 1.0);                                    // 20261005 ZJH 第 11 个是第二行
}

TEST_CASE("S-TL-08 清晰度复核：糊图上候选的清晰度比值 < 阈值被丢，全部被丢给 -11（X-76 修，BV 是 0）；关开关照常找到") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("sharp");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = mainScene();
    const QString strRef = writePng(ref, strDir, "ref.png");
    ParamSet ps = regionParams(strRef);                                                  // 20261005 ZJH 区域
    ps.set("acceptScore", 0.3);                                                          // 20261005 ZJH 糊图也要找得到
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    const HalconCpp::HImage blurred = ref.MeanImage(9, 9).MeanImage(9, 9);               // 20261005 ZJH 糊图
    // 20261005 ZJH 清晰度量单调：糊图的值明显小
    double dSharp0 = 0.0, dSharp1 = 0.0;
    const bv::BvPixelRect pr = bv::pixelize(bv::BvRect{kBlkCol, kBlkRow, kBlkW, kBlkH});  // 20261005 ZJH 纹理块
    REQUIRE(bv::sharpnessOf(ref, pr, &dSharp0));
    REQUIRE(bv::sharpnessOf(blurred, pr, &dSharp1));
    INFO("清晰度 原图 " << dSharp0 << "，糊图 " << dSharp1);
    CHECK(dSharp1 < 0.5 * dSharp0);
    Rig rig(blurred, "粗定位");
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));                                                               // 20261005 ZJH 开关关：照常找到
    ps.set("sharpEnable", true);
    ps.set("sharpThre", 0.5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -11);
    CHECK(rig.ctx.strError.contains(QStringLiteral("清晰度")));
    rig.setImage(ref);                                                                   // 20261005 ZJH 清楚的图：比值 ≈ 1，过
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.b("found"));
}

TEST_CASE("S-TL-06 / S-NUM-04 几何（HShapeModel 近似）：平移旋转自搜，主点与第二点 <=0.1 px、角度 <=0.05 度；搜索角每次下发") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("geo");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = mainScene();
    const QString strRef = writePng(ref, strDir, "ref.png");
    ParamSet ps;                                                                         // 20261005 ZJH 几何参数
    ps.set("mode", QStringLiteral("geometry"));
    ps.set("refImage", strRef);
    ps.set("geoRoi", QVariantMap{{"row", kBlkRow + kBlkH / 2.0}, {"col", kBlkCol + kBlkW / 2.0}, {"phi", 0.0},
                                 {"len1", kBlkW / 2.0 + 4.0}, {"len2", kBlkH / 2.0 + 4.0}});   // 20261005 ZJH 块外扩 4
    ps.set("modelPointMode", QStringLiteral("custom"));
    ps.set("modelPointX", 300.3); ps.set("modelPointY", 241.7);
    ps.set("secondPoint", true);
    ps.set("secondPointX", 380.0); ps.set("secondPointY", 320.5);
    ps.set("searchAngleLow", -10.0); ps.set("searchAngleHigh", 10.0);
    ps.set("acceptScore", 0.6);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    Rig rig(ref, "几何");
    const QPointF ptO(300.3, 241.7), ptA(380.0, 320.5), ptC(310.0, 240.0);               // 20261005 ZJH 参考点、第二点、旋转中心
    struct Pose { double dTheta, dDx, dDy; };
    const Pose poses[] = {{0.0, 0.0, 0.0}, {5.0, 7.5, 3.2}, {-3.7, -10.4, 8.8}, {8.0, -6.0, 11.0}};
    double dMaxPos = 0.0, dMaxAng = 0.0;                                                 // 20261005 ZJH 实测最大误差（报告用）
    for (const Pose& p : poses) {
        CAPTURE(p.dTheta);
        rig.setImage(moved(ref, ptC, p.dTheta, p.dDx, p.dDy));
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
        REQUIRE(rig.b("found"));
        const QPointF ptE = movedPoint(ptC, p.dTheta, p.dDx, p.dDy, ptO);                // 20261005 ZJH 期望主点
        const QPointF ptEA = movedPoint(ptC, p.dTheta, p.dDx, p.dDy, ptA);               // 20261005 ZJH 期望第二点
        CHECK(std::abs(rig.d("x") - ptE.x()) <= kPosTol);
        CHECK(std::abs(rig.d("y") - ptE.y()) <= kPosTol);
        CHECK(std::abs(rig.d("angle") - p.dTheta) <= kAngTol);
        CHECK(std::abs(rig.d("aux0x") - ptEA.x()) <= kPosTol);
        CHECK(std::abs(rig.d("aux0y") - ptEA.y()) <= kPosTol);
        dMaxPos = std::max({dMaxPos, std::abs(rig.d("x") - ptE.x()), std::abs(rig.d("y") - ptE.y()),
                            std::abs(rig.d("aux0x") - ptEA.x()), std::abs(rig.d("aux0y") - ptEA.y())});   // 20261005 ZJH 逐轴最大误差（与断言同口径）
        dMaxAng = std::max(dMaxAng, std::abs(rig.d("angle") - p.dTheta));               // 20261005 ZJH 角度误差
    }
    MESSAGE("几何：主点 / 第二点逐轴最大误差 " << dMaxPos << " px，角度最大误差 " << dMaxAng << "°");
    // 20261005 ZJH 搜索角每次下发、不重训：收到 ±5，转 8° 的件找不到（−1）；训练序号不变
    const qlonglong nSeq = rig.seq();
    ps.set("searchAngleLow", -5.0); ps.set("searchAngleHigh", 5.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    rig.setImage(moved(ref, ptC, 8.0, -6.0, 11.0));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -1);
    CHECK(rig.s("errText") == QStringLiteral("Err:-1几何工具定位失败"));
    CHECK(rig.seq() == nSeq);
}

TEST_CASE("S-NUM-08 彩色图搜索：三通道相同的彩色图按 (R+2G+B)/4 转灰后与灰度图同结果；单取 G 通道") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("color");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = mainScene();
    const QString strRef = writePng(ref, strDir, "ref.png");
    QString strErr;
    REQUIRE(pTool->applyParams(regionParams(strRef), &strErr));
    const HalconCpp::HImage mv = moved(ref, QPointF(310, 240), 3.0, 6.0, -5.0);          // 20261005 ZJH 动过的灰度图
    Rig rig(mv, "彩色");
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const double dX = rig.d("x"), dY = rig.d("y"), dA = rig.d("angle");                 // 20261005 ZJH 灰度图结果
    rig.setImage(mv.Compose3(mv, mv));                                                   // 20261005 ZJH R=G=B：公式灰度 = 原灰度
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.d("x") == doctest::Approx(dX).epsilon(1e-9));
    CHECK(rig.d("y") == doctest::Approx(dY).epsilon(1e-9));
    CHECK(rig.d("angle") == doctest::Approx(dA).epsilon(1e-9));
    // 20261005 ZJH 只有 G 通道有件、R / B 是平的：选 G 通道找得到同一位置
    HalconCpp::HImage flat;                                                              // 20261005 ZJH 平图
    flat.GenImageConst("byte", kSceneW, kSceneH);
    ParamSet ps = regionParams(strRef);
    ps.set("imageChannel", QStringLiteral("g"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    rig.setImage(flat.Compose3(mv, flat));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.d("x") == doctest::Approx(dX).epsilon(1e-9));
}

TEST_CASE("急停：已置停止旗直接 Aborted；慢搜索中途急停 3 秒内返回 Aborted；单帧上限到了按定位失败（-11）") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("stop");
    DirGuard guard{strDir};
    // 20261005 ZJH 慢场景：3000×2400 整幅纹理；模板 64×64、全周 ±180、只 1 层金字塔——一帧要找很久
    const HalconCpp::HImage big = textureScene(3000, 2400, {{0, 0, 2400, 3000, 77}});   // 20261005 ZJH 大图
    const QString strRef = writePng(big, strDir, "big.png");
    ParamSet ps;                                                                         // 20261005 ZJH 参数
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi1(1000, 1000, 1064, 1064));
    ps.set("coarseScale", 1);
    ps.set("trainAngleLow", -180.0); ps.set("trainAngleHigh", 180.0);
    ps.set("acceptScore", 0.99);
    ps.set("timeoutMs", 2000);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    Rig rig(big, "慢");
    // 20261005 ZJH ① 跑之前就停了：不匹配，直接 Aborted
    rig.bStop = true;
    CHECK(pTool->run(rig.ctx) == ToolStatus::Aborted);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -11);
    // 20261005 ZJH ② 跑起来 100 ms 后急停：最迟一个单帧上限（2 s）内返回，计 3 秒以内
    rig.bStop = false;
    std::thread th([&rig] { std::this_thread::sleep_for(std::chrono::milliseconds(100)); rig.bStop = true; });   // 20261005 ZJH 急停线程
    QElapsedTimer tm; tm.start();                                                        // 20261005 ZJH 计时
    const ToolStatus st = pTool->run(rig.ctx);                                           // 20261005 ZJH 跑
    const qint64 nMs = tm.elapsed();                                                     // 20261005 ZJH 用时
    th.join();
    INFO("急停后返回用时 " << nMs << " ms");
    CHECK(st == ToolStatus::Aborted);
    CHECK(nMs < 3000);
    // 20261005 ZJH ③ 不急停、单帧上限 300 ms：超时按定位失败（Ok 状态、−11、说明里有「超时」）
    rig.bStop = false;
    ps.set("timeoutMs", 300);
    REQUIRE(pTool->applyParams(ps, &strErr));
    tm.restart();
    CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);
    const qint64 nMs2 = tm.elapsed();                                                    // 20261005 ZJH 用时
    INFO("单帧上限 300 ms 实际 " << nMs2 << " ms");
    CHECK(nMs2 < 3000);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -11);
    CHECK(rig.ctx.strError.contains(QStringLiteral("超时")));
}

TEST_CASE("S-TL-13 S-SNP-04 P1-5b 候补区间：同一帧上逐个试、首个成功即停；未启用与空槽跳过、模板 0 恒参与；全失败按末模板报、候补号 = 起点；终点小于起点只试起点；待命不搜") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("range");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref0 = mainScene();                                          // 20261006 ZJH 模板 0 的训练图（主纹理块）
    const QString strRef0 = writePng(ref0, strDir, "ref0.png");
    const HalconCpp::HImage ref1 = textureScene(kSceneW, kSceneH, {{60, 60, 120, 140, 555}});   // 20261006 ZJH 候补 1 / 2 的训练图（另一块纹理）
    const QString strRef1 = writePng(ref1, strDir, "ref1.png");
    // 20261006 ZJH 候补 1 = 区域（参考点 = 训练框中心 (130,120)）；候补 2 = 同一块纹理、参考点指定 (100,100)（用来认出是谁找到的）；候补 3 / 4 没配置
    QJsonObject c1;
    c1.insert("mode", "region"); c1.insert("refImage", strRef1);
    c1.insert("modelRoi", QJsonObject{{"r1", 58.0}, {"c1", 58.0}, {"r2", 182.0}, {"c2", 202.0}});
    QJsonObject c2 = c1;
    c2.insert("modelPointMode", "custom"); c2.insert("modelPointX", 100.0); c2.insert("modelPointY", 100.0);
    ParamSet ps = regionParams(strRef0);                                                 // 20261006 ZJH 模板 0
    ps.set("candidates", QString::fromUtf8(QJsonDocument(QJsonArray{c1, c2}).toJson(QJsonDocument::Compact)));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    Rig rig(ref1, "粗定位");                                                             // 20261006 ZJH 搜索图：只有候补 1 / 2 的纹理
    // 20261006 ZJH 设区间并跑一次（参数改了不重训：只改节点级键）
    auto runRange = [&](int nStart, int nEnd, int nMask) {
        ps.set("candStart", nStart); ps.set("candEnd", nEnd); ps.set("candMask", nMask);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        return pTool->run(rig.ctx);
    };
    // 20261006 ZJH ① [0,4] 全启用：模板 0 找不到 → 候补 1 找到即停（候补号 1、主点 = 候补 1 的参考点）
    REQUIRE(runRange(0, 4, 31) == ToolStatus::Ok);
    CHECK(rig.b("found"));
    CHECK(rig.b("ok"));
    CHECK(rig.n("candidate") == 1);
    CHECK(rig.n("err") == 0);
    CHECK(std::abs(rig.d("x") - 130.0) <= kPosTol);
    CHECK(std::abs(rig.d("y") - 120.0) <= kPosTol);
    const qlonglong nSeq1 = rig.seq();                                                   // 20261006 ZJH 候补 1 的训练序号
    // 20261006 ZJH ② 候补 1 没启用（位 1 清掉）：跳过它，候补 2 找到（主点 = 指定的 (100,100)）
    REQUIRE(runRange(0, 4, 31 & ~(1 << 1)) == ToolStatus::Ok);
    CHECK(rig.n("candidate") == 2);
    CHECK(std::abs(rig.d("x") - 100.0) <= kPosTol);
    // 20261006 ZJH ③ 位 0 清掉也照样试模板 0（模板 0 恒参与）：在主纹理图上模板 0 先找到
    rig.setImage(ref0);
    REQUIRE(runRange(0, 4, 31 & ~1) == ToolStatus::Ok);
    CHECK(rig.n("candidate") == 0);
    CHECK(rig.b("found"));
    rig.setImage(ref1);
    // 20261006 ZJH ④ [0,0]：只用模板 0 → 定位失败（Ok 状态的业务结果）、−11、候补号 = 起点 0
    CHECK(runRange(0, 0, 31) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK_FALSE(rig.b("ok"));
    CHECK(rig.n("err") == -11);
    CHECK(rig.n("candidate") == 0);
    // 20261006 ZJH ⑤ [3,4]：两个都是空槽 → 跳过（BV 候补循环跳过空槽，D-070），一个可试的都没有 → 定位失败、候补号 = 起点 3
    CHECK(runRange(3, 4, 31) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -11);
    CHECK(rig.n("candidate") == 3);
    CHECK(rig.ctx.strError.contains(QStringLiteral("没有可试的模板")));
    // 20261006 ZJH ⑤' [0,4] 在主纹理也没有、候补纹理也没有的图上：模板 0、候补 1、候补 2 依次失败，按末模板报（−11），原因里三个都列出
    rig.setImage(textureScene(kSceneW, kSceneH, {{200, 300, 100, 100, 9999}}));
    CHECK(runRange(0, 4, 31) == ToolStatus::Ok);
    CHECK(rig.n("err") == -11);
    CHECK(rig.n("candidate") == 0);
    CHECK(rig.ctx.strError.contains(QStringLiteral("模板 0")));
    CHECK(rig.ctx.strError.contains(QStringLiteral("模板 1")));
    CHECK(rig.ctx.strError.contains(QStringLiteral("模板 2")));
    CHECK_FALSE(rig.ctx.strError.contains(QStringLiteral("模板 3")));
    rig.setImage(ref1);
    // 20261006 ZJH ⑥ 终点小于起点 [2,1]：只试起点 2 → 找到
    REQUIRE(runRange(2, 1, 31) == ToolStatus::Ok);
    CHECK(rig.n("candidate") == 2);
    // 20261006 ZJH ⑦ [1,4] 但只启用了位 0：区间里一个可试的都没有（模板 0 不在区间里）→ 失败、候补号 = 起点 1
    CHECK(runRange(1, 4, 1) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("candidate") == 1);
    CHECK(rig.n("err") == -11);
    CHECK(rig.ctx.strError.contains(QStringLiteral("没有可试的模板")));
    // 20261006 ZJH ⑧ 待命（−2）：不搜、判通过、候补号 −1、坐标 NaN
    REQUIRE(runRange(bv::kBvCandIdle, -1, 31) == ToolStatus::Ok);
    CHECK(rig.b("ok"));
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("candidate") == -1);
    CHECK(std::isnan(rig.d("x")));
    // 20261006 ZJH ⑨ 回到手动单选（−1）：按 candidate 只用那一个（老行为不变）
    ps.set("candidate", 1);
    REQUIRE(runRange(bv::kBvCandRangeOff, -1, 31) == ToolStatus::Ok);
    CHECK(rig.n("candidate") == 1);
    CHECK(rig.b("found"));
    CHECK(rig.seq() == nSeq1);                                                           // 20261006 ZJH 区间切来切去从没重训
}

TEST_CASE("P1-5b 评审 m5 候补循环两次尝试之间看节拍与急停：模板 0 找完时节拍预算已过 → 不再试候补、按超时收场，叠加留着模板 0 的搜索框；"
          "单帧上限在模板 0 上用完 → 同样留着模板 0 的搜索框") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("m5");
    DirGuard guard{strDir};
    // 20261006 ZJH 慢场景（同急停用例）：3000×2400 整幅纹理；模板 0 = (1000,1000) 处 64×64、全周、最低分 0.99，搜索框避开它——找不到，
    // 找一遍的耗时由搜索框大小与金字塔层数定（本机 Debug 实测：800×800 框、粗化 2 ≈ 190 ms，逐次稳定；1 层金字塔大半幅 > 3 s）
    const HalconCpp::HImage big = textureScene(3000, 2400, {{0, 0, 2400, 3000, 77}});
    const QString strRef = writePng(big, strDir, "m5_big.png");
    QJsonObject c1;                                                                       // 20261006 ZJH 候补 1：同一张图上 (200,200) 那块（搜索图里有，整幅搜）
    c1.insert("mode", "region"); c1.insert("refImage", strRef);
    c1.insert("modelRoi", QJsonObject{{"r1", 200.0}, {"c1", 200.0}, {"r2", 264.0}, {"c2", 264.0}});
    ParamSet ps;                                                                          // 20261006 ZJH 模板 0
    ps.set("refImage", strRef);
    ps.set("modelRoi", roi1(1000, 1000, 1064, 1064));
    ps.set("trainAngleLow", -180.0); ps.set("trainAngleHigh", 180.0);
    ps.set("acceptScore", 0.99);
    ps.set("searchMode", QStringLiteral("roi"));                                          // 20261006 ZJH 指定搜索框（找不到也画出来）
    ps.set("candidates", QString::fromUtf8(QJsonDocument(QJsonArray{c1}).toJson(QJsonDocument::Compact)));
    ps.set("candMask", 31);
    QString strErr;
    // ---- 20261006 ZJH ① 节拍预算：模板 0 找完（没找到）时截止已过 → 候补 1 不再试 ----
    {
        ps.set("coarseScale", 2);
        ps.set("timeoutMs", 3000);
        ps.set("searchRoi", roi1(1500, 1500, 2300, 2300));                                // 20261006 ZJH 800×800：找得完、要一会儿
        ps.set("candStart", 0); ps.set("candEnd", 0);                                     // 20261006 ZJH 先只用模板 0：量它找一遍要多久
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        Rig rig(big, "慢");
        QElapsedTimer tm;
        qint64 nT0Us = std::numeric_limits<qint64>::max();                               // 20261006 ZJH 模板 0 找一遍的耗时（微秒，取几次里最短的）
        // 20261006 ZJH 头一次有一次性开销（HALCON 首次分配），量 3 次取最短：截止按「热」的耗时设，才不会被头一次的慢骗过去
        for (int i = 0; i < 3; ++i) {
            tm.start();
            REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
            nT0Us = std::min(nT0Us, tm.nsecsElapsed() / 1000);
        }
        INFO("模板 0 找一遍 ", nT0Us, " us");
        REQUIRE_FALSE(rig.b("found"));                                                    // 20261006 ZJH 搜索框里没有模板 0
        REQUIRE_FALSE(rig.ctx.strError.contains(QStringLiteral("超时")));                 // 20261006 ZJH 是找完了，不是单帧上限截断
        REQUIRE_FALSE(rig.lst(kFieldOverlay).isEmpty());                                  // 20261006 ZJH 搜索框画出来了
        REQUIRE(nT0Us >= 30000);                                                          // 20261006 ZJH 够长：下面按它的三分之一设截止，进门检查与找完之间隔得开
        // 20261006 ZJH 区间 [0,1]：节拍截止设在模板 0 找到三分之一处——② 进门检查时还没过，模板 0 找完时已过
        ps.set("candEnd", 1);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        rig.rc.nDeadlineUs = quartz::foundation::nowUs() + nT0Us / 3;
        tm.restart();
        const ToolStatus st = pTool->run(rig.ctx);
        INFO("区间 [0,1] 用时 ", tm.nsecsElapsed() / 1000, " us");
        INFO("原因：", s8(rig.ctx.strError));
        CHECK(st == ToolStatus::Timeout);                                                 // 20261006 ZJH 按节拍预算收场（原来接着试候补 1、把它找到了）
        CHECK_FALSE(rig.b("found"));
        CHECK(rig.n("err") == -11);
        CHECK(rig.n("candidate") == 0);                                                   // 20261006 ZJH 候补号 = 区间起点
        CHECK(rig.ctx.strError.contains(QStringLiteral("节拍预算")));
        CHECK_FALSE(rig.lst(kFieldOverlay).isEmpty());                                    // 20261006 ZJH 模板 0 那次真实尝试的搜索框还在
    }
    // ---- 20261006 ZJH ② 单帧上限：1 层金字塔、大半幅搜索框，模板 0 用光 300 ms 的单帧上限，候补 1 轮不到 ----
    {
        ps.set("coarseScale", 1);
        ps.set("timeoutMs", 300);                                                         // 20261006 ZJH 单帧上限 300 ms
        ps.set("searchRoi", roi1(0, 0, 2000, 2800));                                      // 20261006 ZJH 大半幅：照样找不完
        ps.set("candStart", 0); ps.set("candEnd", 1);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        Rig rig(big, "慢");
        CHECK(pTool->run(rig.ctx) == ToolStatus::Ok);                                     // 20261006 ZJH 超时 = 定位失败（业务结果）
        INFO("原因：", s8(rig.ctx.strError));
        CHECK_FALSE(rig.b("found"));
        CHECK(rig.n("err") == -11);
        CHECK(rig.ctx.strError.contains(QStringLiteral("超时")));
        CHECK_FALSE(rig.lst(kFieldOverlay).isEmpty());                                    // 20261006 ZJH 模板 0 的搜索框还在（原来被预算分支清掉）
    }
}

TEST_CASE("S-RT-03 S-RT-05 P1-5b 软件 Gamma：查表 out=round(255·(in/255)^γ)；γ=1 / ≤0 不变换；非 8 位失败；节点在转灰前做（预失真图经 γ 还原后分数更高）") {
    // 20261006 ZJH ① 查表口径（BV 公式闭源，Quartz 近似：差异登记表 P1-5b）
    HalconCpp::HImage flat;
    flat.GenImageConst("byte", 4, 3);
    flat = flat.AddImage(flat, 1.0, 128.0);                                             // 20261006 ZJH 全 128
    HalconCpp::HImage out;
    QString strErr;
    REQUIRE(bv::applySoftGamma(flat, 0.5, &out, &strErr));
    CHECK(out.GetGrayval(1, 1)[0].I() == 181);                                             // 20261006 ZJH round(255·√(128/255)) = 181
    REQUIRE(bv::applySoftGamma(flat, 2.0, &out, &strErr));
    CHECK(out.GetGrayval(1, 1)[0].I() == 64);                                              // 20261006 ZJH round(255·(128/255)²) = 64
    REQUIRE(bv::applySoftGamma(flat, 1.0, &out, &strErr));
    CHECK(out.GetGrayval(1, 1)[0].I() == 128);                                             // 20261006 ZJH 不变换
    REQUIRE(bv::applySoftGamma(flat, 0.0, &out, &strErr));
    CHECK(out.GetGrayval(1, 1)[0].I() == 128);                                             // 20261006 ZJH ≤0 也不变换
    const HalconCpp::HImage wide = flat.ConvertImageType("uint2");                      // 20261006 ZJH 16 位
    CHECK_FALSE(bv::applySoftGamma(wide, 2.0, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("8 位")));
    // 20261006 ZJH ② 节点：训练图 = 主纹理；搜索图 = 先按 γ=0.3 提亮过的同一幅（非线性失真）。不开 Gamma 分数打折；开 γ=1/0.3 还原后接近 1
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("gamma");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref = mainScene();
    const QString strRef = writePng(ref, strDir, "ref.png");
    HalconCpp::HImage distorted;
    REQUIRE(bv::applySoftGamma(ref, 0.3, &distorted, &strErr));
    ParamSet ps = regionParams(strRef);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    Rig rig(distorted, "粗定位");
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.b("found"));
    const double dScorePlain = rig.d("score");                                          // 20261006 ZJH 不开 Gamma
    ps.set("gamma", 1.0 / 0.3);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    REQUIRE(rig.b("found"));
    const double dScoreGamma = rig.d("score");                                          // 20261006 ZJH 开 Gamma 还原
    INFO("不开 Gamma 分数 " << dScorePlain << "，开了 " << dScoreGamma);
    CHECK(dScoreGamma > dScorePlain);
    CHECK(dScoreGamma > 0.99);
    CHECK(std::abs(rig.d("x") - 300.3) <= kPosTol);                                     // 20261006 ZJH 主点照样准
    CHECK(std::abs(rig.d("y") - 241.7) <= kPosTol);
    // 20261006 ZJH ③ 16 位输入图开着 Gamma：定位失败码 + BadInput（说明里有「8 位」）
    rig.setImage(ref.ConvertImageType("uint2"));
    CHECK(pTool->run(rig.ctx) == ToolStatus::BadInput);
    CHECK(rig.n("err") == -11);
    CHECK(rig.ctx.strError.contains(QStringLiteral("8 位")));
}

// ============================================================================
// 20261006 ZJH 按品种切模板（用户 10-06 裁定：位置工位装全部品种的模板、按当前品种选用；差异登记表 D-102）
// ============================================================================

namespace {

// 20261006 ZJH 一个区域模板的参数对象（「品种模板」/ 候补里的一项）：训练图、训练框（rect1）；给了参考点就指定，没给取训练框中心
QJsonObject regionTpl(const QString& strRef, double r1, double c1, double r2, double c2, double dModelX = std::nan(""), double dModelY = std::nan("")) {
    QJsonObject o;                                                                       // 20261006 ZJH 输出
    o.insert("mode", "region");                                                          // 20261006 ZJH 区域方式
    o.insert("refImage", strRef);                                                        // 20261006 ZJH 训练图
    o.insert("modelRoi", QJsonObject{{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}});   // 20261006 ZJH 训练框
    o.insert("acceptScore", 0.6);                                                        // 20261006 ZJH 相似度
    // 20261006 ZJH 给了参考点：指定点
    if (!std::isnan(dModelX)) {
        o.insert("modelPointMode", "custom");
        o.insert("modelPointX", dModelX);
        o.insert("modelPointY", dModelY);
    }
    return o;                                                                            // 20261006 ZJH 交回
}

// 20261006 ZJH 「品种模板」参数的文本（紧凑 JSON）
QString productsText(const QJsonObject& o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }

}   // namespace

TEST_CASE("P1-7 S-CFG-13 按品种切模板：product 0 / 2 各用自己的模板找到各自的标记；首次请求才训练、再次命中缓存（训练序号不变）；"
          "与顶层同内容的品种共用已训好的模型；没有该品种的模板报 -12；product -1 与「品种模板为空」都用顶层") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("product");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref0 = mainScene();                                          // 20261006 ZJH 顶层与品种 2 的训练图（主纹理块）
    const QString strRef0 = writePng(ref0, strDir, "ref0.png");
    const HalconCpp::HImage ref1 = textureScene(kSceneW, kSceneH, {{60, 60, 120, 140, 555}});   // 20261006 ZJH 品种 0 的训练图（另一块纹理）
    const QString strRef1 = writePng(ref1, strDir, "ref1.png");
    ParamSet ps = regionParams(strRef0);                                                 // 20261006 ZJH 顶层：主纹理块、参考点 (300.3, 241.7)
    // 20261006 ZJH 品种 0 = 另一块纹理（参考点 = 训练框中心 (130,120)）；品种 2 = 与顶层逐键相同（应共用顶层训好的模型）；品种 1 没有模板
    QJsonObject oProducts;
    oProducts.insert("0", regionTpl(strRef1, 58, 58, 182, 202));
    oProducts.insert("2", QJsonObject::fromVariantMap(regionParams(strRef0).toMap()));
    ps.set("products", productsText(oProducts));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    Rig rig(ref0, "粗定位");
    // 20261006 ZJH ① product −1（缺省）：顶层模板（装配时已训好）
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    CHECK(rig.n("product") == -1);
    CHECK(std::abs(rig.d("x") - 300.3) <= kPosTol);
    const qlonglong nSeqTop = rig.seq();                                                 // 20261006 ZJH 顶层模板 0 的训练序号
    REQUIRE(nSeqTop > 0);
    // 20261006 ZJH ② product 0：第一次请求在这一帧里训练（训练序号是新分配的），找到品种 0 的标记
    ps.set("product", 0);
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    rig.setImage(ref1);
    QElapsedTimer tm;
    tm.start();
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    const qint64 nFirstUs = tm.nsecsElapsed() / 1000;                                    // 20261006 ZJH 首次请求（含训练）
    CHECK(rig.b("found"));
    CHECK(rig.n("product") == 0);
    CHECK(std::abs(rig.d("x") - 130.0) <= kPosTol);
    CHECK(std::abs(rig.d("y") - 120.0) <= kPosTol);
    const qlonglong nSeqP0 = rig.seq();                                                  // 20261006 ZJH 品种 0 模板 0 的训练序号
    CHECK(nSeqP0 > nSeqTop);
    // 20261006 ZJH ③ 再请求一次：命中缓存（训练序号不变）
    tm.restart();
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    const qint64 nAgainUs = tm.nsecsElapsed() / 1000;                                    // 20261006 ZJH 命中缓存
    CHECK(rig.seq() == nSeqP0);
    MESSAGE("品种 0 首次请求（含训练）" << nFirstUs << " us，再次 " << nAgainUs << " us");
    // 20261006 ZJH ④ 切走再切回（只改 product：对位引擎每拍临时下发的样子）——仍命中缓存
    ps.set("product", -1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    ps.set("product", 0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.seq() == nSeqP0);
    // 20261006 ZJH ⑤ product 2：与顶层逐键相同 → 共用顶层训好的模型，不另训（训练序号 = 顶层的）
    ps.set("product", 2);
    REQUIRE(pTool->applyParams(ps, &strErr));
    rig.setImage(ref0);
    REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
    CHECK(rig.n("product") == 2);
    CHECK(std::abs(rig.d("x") - 300.3) <= kPosTol);
    CHECK(rig.seq() == nSeqTop);
    // 20261006 ZJH ⑥ product 1：没有这个品种的模板 → 未训练（区域方式 −12）、ConfigError、点名品种（界面口径 1 起）
    ps.set("product", 1);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.n("err") == -12);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("product") == 1);
    CHECK(rig.ctx.strError.contains(QStringLiteral("品种 2")));
    // 20261006 ZJH ⑦ 「品种模板」为空：不分品种，各品种都用顶层（手工搭的位置工位照旧能用）
    ps.set("products", QString());
    ps.set("product", 5);
    REQUIRE(pTool->applyParams(ps, &strErr));
    REQUIRE(pTool->run(rig.ctx) == ToolStatus::Ok);
    CHECK(rig.n("product") == -1);
    CHECK(std::abs(rig.d("x") - 300.3) <= kPosTol);
    CHECK(rig.seq() == nSeqTop);                                                         // 20261006 ZJH 顶层没重训
}

TEST_CASE("P1-7 S-TL-13 候补区间作用于所选品种的模板集：品种 0 的模板 0 不在图里、候补 1 在 → 候补 1 找到；[0,0] 失败 -11；"
          "候补 1 没启用 → 失败；同一区间换成顶层（只有模板 0）按顶层走") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("prodcand");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref0 = mainScene();                                          // 20261006 ZJH 品种 0 模板 0 的训练图（不在搜索图里）
    const QString strRef0 = writePng(ref0, strDir, "ref0.png");
    const HalconCpp::HImage ref1 = textureScene(kSceneW, kSceneH, {{60, 60, 120, 140, 555}});   // 20261006 ZJH 搜索图 = 候补 1 / 顶层的纹理
    const QString strRef1 = writePng(ref1, strDir, "ref1.png");
    ParamSet ps;                                                                         // 20261006 ZJH 顶层：ref1 那块纹理、训练框中心 (130,120)、没有候补
    const QJsonObject oTop = regionTpl(strRef1, 58, 58, 182, 202);                       // 20261006 ZJH 顶层模板的键
    for (auto it = oTop.constBegin(); it != oTop.constEnd(); ++it) ps.set(it.key(), it.value().toVariant());
    QJsonObject oP0 = QJsonObject::fromVariantMap(regionParams(strRef0).toMap());       // 20261006 ZJH 品种 0 模板 0 = 主纹理块
    oP0.insert("candidates", QJsonArray{regionTpl(strRef1, 58, 58, 182, 202, 100.0, 100.0)});   // 20261006 ZJH 品种 0 候补 1 = ref1 那块、参考点 (100,100)
    ps.set("products", productsText(QJsonObject{{"0", oP0}}));
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    Rig rig(ref1, "粗定位");
    // 20261006 ZJH 设品种、区间并跑一次
    auto runWith = [&](int nProduct, int nStart, int nEnd, int nMask) {
        ps.set("product", nProduct); ps.set("candStart", nStart); ps.set("candEnd", nEnd); ps.set("candMask", nMask);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        return pTool->run(rig.ctx);
    };
    // 20261006 ZJH ① 品种 0、[0,4]：模板 0 找不到 → 候补 1 找到（主点 = 候补 1 的参考点）
    REQUIRE_MESSAGE(runWith(0, 0, 4, 31) == ToolStatus::Ok, s8(rig.ctx.strError));
    CHECK(rig.b("found"));
    CHECK(rig.n("candidate") == 1);
    CHECK(rig.n("product") == 0);
    CHECK(std::abs(rig.d("x") - 100.0) <= kPosTol);
    CHECK(std::abs(rig.d("y") - 100.0) <= kPosTol);
    // 20261006 ZJH ② 品种 0、[0,0]：只用模板 0 → 定位失败 −11、候补号 = 起点
    CHECK(runWith(0, 0, 0, 31) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -11);
    CHECK(rig.n("candidate") == 0);
    // 20261006 ZJH ③ 品种 0、[0,4] 但候补 1 没启用：跳过它（候补 2..4 是空槽也跳过）→ 失败
    CHECK(runWith(0, 0, 4, 31 & ~(1 << 1)) == ToolStatus::Ok);
    CHECK_FALSE(rig.b("found"));
    CHECK(rig.n("err") == -11);
    // 20261006 ZJH ④ 品种 0、[1,4]：从候补 1 起 → 找到
    REQUIRE(runWith(0, 1, 4, 31) == ToolStatus::Ok);
    CHECK(rig.n("candidate") == 1);
    // 20261006 ZJH ⑤ 顶层、[0,4]：顶层只有模板 0（就是搜索图上那块）→ 模板 0 找到、主点 = 训练框中心
    REQUIRE(runWith(-1, 0, 4, 31) == ToolStatus::Ok);
    CHECK(rig.n("candidate") == 0);
    CHECK(rig.n("product") == -1);
    CHECK(std::abs(rig.d("x") - 130.0) <= kPosTol);
    // 20261006 ZJH ⑥ 品种 0、不走区间、单选候补 1（画布试跑的口径）→ 找到
    ps.set("candidate", 1);
    REQUIRE(runWith(0, bv::kBvCandRangeOff, -1, 31) == ToolStatus::Ok);
    CHECK(rig.n("candidate") == 1);
    CHECK(std::abs(rig.d("x") - 100.0) <= kPosTol);
}

TEST_CASE("P1-7 已训练品种的缓存上限（productCacheMax，最近最少用的先淘汰）：上限 2 时请求 0、1、2 → 0 被淘汰；再请求 1 命中、"
          "再请求 0 重训且结果正确；上限调小立即淘汰到上限") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("prodlru");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref1 = textureScene(kSceneW, kSceneH, {{60, 60, 120, 140, 555}});   // 20261006 ZJH 三个品种同一张训练图、训练框各不同（模型不同）
    const QString strRef1 = writePng(ref1, strDir, "ref1.png");
    ParamSet ps = regionParams(writePng(mainScene(), strDir, "ref0.png"));               // 20261006 ZJH 顶层（不参与）
    QJsonObject oProducts;
    oProducts.insert("0", regionTpl(strRef1, 58, 58, 182, 202, 100.0, 100.0));           // 20261006 ZJH 品种 0：参考点 (100,100)
    oProducts.insert("1", regionTpl(strRef1, 62, 62, 178, 198, 110.0, 110.0));           // 20261006 ZJH 品种 1：参考点 (110,110)
    oProducts.insert("2", regionTpl(strRef1, 66, 66, 174, 194, 120.0, 120.0));           // 20261006 ZJH 品种 2：参考点 (120,120)
    ps.set("products", productsText(oProducts));
    ps.set("productCacheMax", 2);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    Rig rig(ref1, "粗定位");
    // 20261006 ZJH 请求一个品种，返回训练序号（并核主点 = 它的参考点）
    auto request = [&](int nProduct) {
        ps.set("product", nProduct);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
        CHECK(std::abs(rig.d("x") - (100.0 + 10.0 * nProduct)) <= kPosTol);
        CHECK(std::abs(rig.d("y") - (100.0 + 10.0 * nProduct)) <= kPosTol);
        return rig.seq();
    };
    const qlonglong nSeq0 = request(0);                                                  // 20261006 ZJH 训练
    const qlonglong nSeq1 = request(1);                                                  // 20261006 ZJH 训练
    const qlonglong nSeq2 = request(2);                                                  // 20261006 ZJH 训练；上限 2 → 淘汰最久没用的品种 0
    CHECK(nSeq1 > nSeq0);
    CHECK(nSeq2 > nSeq1);
    CHECK(request(1) == nSeq1);                                                          // 20261006 ZJH 品种 1 还在：命中
    const qlonglong nSeq0b = request(0);                                                 // 20261006 ZJH 品种 0 被淘汰过：重训（序号新）、结果照样对
    CHECK(nSeq0b > nSeq2);
    const qlonglong nSeq2b = request(2);                                                 // 20261006 ZJH 加回品种 0 时淘汰的是最久没用的品种 2 → 重训
    CHECK(nSeq2b > nSeq0b);
    CHECK(request(2) == nSeq2b);                                                         // 20261006 ZJH 刚训的命中
    // 20261006 ZJH 上限调成 1：立即淘汰到只剩最近用的（品种 2）→ 品种 0 再请求要重训
    ps.set("productCacheMax", 1);
    const qlonglong nSeq0c = request(0);
    CHECK(nSeq0c > nSeq2b);
    CHECK(request(0) == nSeq0c);
}

TEST_CASE("P1-7 品种模板改参数只让变了的模板失效：改搜索参数不重训、改候补 1 的训练框只重训候补 1；点「训练」不动训好的品种缓存（复审 Minor 5 订正：只重试 editSlot 那一份没训成的）；"
          "品种从模板集里删掉后报 -12") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    const QString strDir = tempDir("prodinv");
    DirGuard guard{strDir};
    const HalconCpp::HImage ref1 = textureScene(kSceneW, kSceneH, {{60, 60, 120, 140, 555}});   // 20261006 ZJH 搜索图兼训练图
    const QString strRef1 = writePng(ref1, strDir, "ref1.png");
    ParamSet ps = regionParams(writePng(mainScene(), strDir, "ref0.png"));               // 20261006 ZJH 顶层（点「训练」时要有训练图）
    QJsonObject oP0 = regionTpl(strRef1, 58, 58, 182, 202);                              // 20261006 ZJH 品种 0 模板 0：中心 (130,120)
    oP0.insert("candidates", QJsonArray{regionTpl(strRef1, 62, 62, 178, 198, 100.0, 100.0)});   // 20261006 ZJH 候补 1：参考点 (100,100)
    ps.set("products", productsText(QJsonObject{{"0", oP0}}));
    ps.set("product", 0);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    Rig rig(ref1, "粗定位");
    // 20261006 ZJH 用模板 j 单独找一次（区间 [j,j]），返回训练序号
    auto runSlot = [&](int j) {
        ps.set("candStart", j); ps.set("candEnd", j);
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
        CHECK(rig.b("found"));
        CHECK(rig.n("candidate") == j);
        return rig.seq();
    };
    const qlonglong nSeqT0 = runSlot(0);                                                 // 20261006 ZJH 模板 0 训练
    const qlonglong nSeqC1 = runSlot(1);                                                 // 20261006 ZJH 候补 1 训练
    CHECK(nSeqC1 > nSeqT0);
    // 20261006 ZJH ① 改模板 0 的相似度（搜索参数，不在训练输入里）：不重训
    oP0.insert("acceptScore", 0.7);
    ps.set("products", productsText(QJsonObject{{"0", oP0}}));
    CHECK(runSlot(0) == nSeqT0);
    CHECK(runSlot(1) == nSeqC1);
    // 20261006 ZJH ② 改候补 1 的训练框：只有候补 1 重训，模板 0 原样
    oP0.insert("candidates", QJsonArray{regionTpl(strRef1, 64, 64, 176, 196, 100.0, 100.0)});
    ps.set("products", productsText(QJsonObject{{"0", oP0}}));
    const qlonglong nSeqC1b = runSlot(1);
    CHECK(nSeqC1b > nSeqC1);
    CHECK(runSlot(0) == nSeqT0);
    // 20261006 ZJH ③ 点「训练」（训练计数 +1）：顶层当场重训，品种缓存全部作废 → 下次请求重训
    // 20261007 ZJH P2-5a 复审 Minor 5 订正（D-210）：有品种模板时「训练」只让 editSlot 记的那一份**没训成**的缓存作废重试——
    // 训好的模型原样留着（输入没变，重训也是同一个模型；原来全部品种作废、各自在产线帧里重训）。这里没记 editSlot、两份都训好了：一个都不重训
    ps.set("trainRequest", 1);
    const qlonglong nSeqT0b = runSlot(0);
    CHECK(nSeqT0b == nSeqT0);                                                            // 20261007 ZJH 模板 0 命中缓存（原来 > nSeqC1b：重训）
    CHECK(runSlot(1) == nSeqC1b);                                                        // 20261007 ZJH 候补 1 同样不动
    // 20261006 ZJH ④ 品种 0 从模板集里删掉（只剩品种 3）：品种 0 报未训练 −12
    ps.set("products", productsText(QJsonObject{{"3", regionTpl(strRef1, 58, 58, 182, 202)}}));
    ps.set("candStart", 0); ps.set("candEnd", 4);
    REQUIRE(pTool->applyParams(ps, &strErr));
    CHECK(pTool->run(rig.ctx) == ToolStatus::ConfigError);
    CHECK(rig.n("err") == -12);
}

TEST_CASE("P1-7 品种模板参数：JSON 必须是对象、键是规范的品种下标（0..9998）、值是对象、模板与候补逐项校验并点名品种；load(save()) 恒等；"
          "每拍只改 product 时不重新解析（对位临时参数）") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    QString strErr;
    // 20261006 ZJH 交一份「品种模板」文本，返回收不收
    auto accept = [&](const QString& strProducts) {
        ParamSet ps;
        ps.set("products", strProducts);
        return pTool->applyParams(ps, &strErr);
    };
    CHECK_FALSE(accept(QStringLiteral("[]")));                                           // 20261006 ZJH 不是对象
    CHECK(strErr.contains(QStringLiteral("品种模板")));
    CHECK_FALSE(accept(QStringLiteral("{\"a\":{}}")));                                   // 20261006 ZJH 键不是数
    CHECK_FALSE(accept(QStringLiteral("{\"-1\":{}}")));                                  // 20261006 ZJH 负数
    CHECK_FALSE(accept(QStringLiteral("{\"01\":{}}")));                                  // 20261006 ZJH 不规范（与 "1" 撞）
    CHECK_FALSE(accept(QStringLiteral("{\"9999\":{}}")));                                // 20261006 ZJH 超上限
    CHECK_FALSE(accept(QStringLiteral("{\"0\":3}")));                                    // 20261006 ZJH 值不是对象
    CHECK_FALSE(accept(QStringLiteral("{\"0\":{\"mode\":\"bogus\"}}")));                 // 20261006 ZJH 模板参数错
    CHECK(strErr.contains(QStringLiteral("品种 1")));
    CHECK_FALSE(accept(QStringLiteral("{\"0\":{\"candidates\":{}}}")));                  // 20261006 ZJH 候补不是数组
    CHECK_FALSE(accept(QStringLiteral("{\"1\":{\"candidates\":[{\"mode\":\"bogus\"}]}}")));   // 20261006 ZJH 候补参数错：点名品种与候补
    CHECK(strErr.contains(QStringLiteral("品种 2")));
    CHECK(strErr.contains(QStringLiteral("候补 1")));
    CHECK(accept(QStringLiteral("{\"0\":{},\"9998\":{\"candidates\":[null,{}]}}")));     // 20261006 ZJH 缺的键取缺省
    // 20261006 ZJH load(save()) 恒等（带品种模板）
    QJsonObject o1;
    pTool->save(o1);
    CHECK_FALSE(o1.value("products").toString().isEmpty());
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pOther);
    pOther->load(o1);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o1);
    // 20261006 ZJH 每拍只改 product（模板集文本不变）：复用解析结果。对照：文本每次都变（A / B 交替）要整份重新解析与校验
    QJsonObject oA;                                                                      // 20261006 ZJH 10 个品种、各带 4 个候补
    for (int p = 0; p < 10; ++p) {
        QJsonObject t = regionTpl(QString(), 10, 10, 60, 60);
        t.insert("candidates", QJsonArray{regionTpl(QString(), 10, 10, 60, 60), regionTpl(QString(), 10, 10, 60, 60),
                                          regionTpl(QString(), 10, 10, 60, 60), regionTpl(QString(), 10, 10, 60, 60)});
        oA.insert(QString::number(p), t);
    }
    QJsonObject oB = oA;                                                                 // 20261006 ZJH 与 A 只差品种 9 的相似度
    QJsonObject t9 = oB.value("9").toObject();
    t9.insert("acceptScore", 0.7);
    oB.insert("9", t9);
    ParamSet ps;
    ps.set("products", productsText(oA));
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    QElapsedTimer tm;
    tm.start();
    for (int i = 0; i < 40; ++i) {                                                       // 20261006 ZJH 只改 product
        ps.set("product", i % 10);
        REQUIRE(pTool->applyParams(ps, &strErr));
    }
    const qint64 nSameUs = tm.nsecsElapsed() / 1000;                                     // 20261006 ZJH 复用
    const QString strA = productsText(oA);
    const QString strB = productsText(oB);
    tm.restart();
    for (int i = 0; i < 40; ++i) {                                                       // 20261006 ZJH 文本交替变化
        ps.set("products", (i % 2) ? strA : strB);
        REQUIRE(pTool->applyParams(ps, &strErr));
    }
    const qint64 nParseUs = tm.nsecsElapsed() / 1000;                                    // 20261006 ZJH 每次重新解析
    MESSAGE("40 次 applyParams：只改 product " << nSameUs << " us，模板集文本交替 " << nParseUs << " us");
    CHECK(nSameUs * 3 < nParseUs);
}

TEST_CASE("S-TL-09 参数：缺省参数 = BV 新建缺省模板；load(save()) 恒等；规格逐键往返（specs / fromSet / toJson 三处同步）；跨键拒绝") {
    ToolRegistry registry;
    loadPlugins(registry);
    std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    QString strErr;
    REQUIRE(pTool->applyParams(ParamSet(), &strErr));                                    // 20261005 ZJH 全缺省
    QJsonObject o;                                                                       // 20261005 ZJH 存档
    pTool->save(o);
    // 20261005 ZJH 缺省参数里的模板级键 = 缺省模板换成的参数（规格缺省与 bv::BvRoughTemplate 初值一致）
    const QVariantMap mDef = bv::templateToParams(bv::BvRoughTemplate());               // 20261005 ZJH 缺省模板
    for (auto it = mDef.cbegin(); it != mDef.cend(); ++it) {
        CAPTURE(s8(it.key()));
        REQUIRE(o.contains(it.key()));
        CHECK(o.value(it.key()).toVariant() == it.value());
    }
    // 20261005 ZJH S-TL-09 的用例值：Grau 4、CoarseScale 5、Accuracy 2（fine）、训练角 ±5、AcceptScore 0.8、排序 关/X/降/降/64
    CHECK(o.value("grau").toDouble() == 4.0);
    CHECK(o.value("coarseScale").toInt() == 5);
    CHECK(o.value("accuracy").toString() == QStringLiteral("fine"));
    CHECK(o.value("trainAngleLow").toDouble() == -5.0);
    CHECK(o.value("trainAngleHigh").toDouble() == 5.0);
    CHECK(o.value("acceptScore").toDouble() == 0.8);
    CHECK_FALSE(o.value("sortEnable").toBool());
    CHECK(o.value("sortMethod").toString() == QStringLiteral("x"));
    CHECK(o.value("sortOrderX").toString() == QStringLiteral("desc"));
    CHECK(o.value("sortOrderY").toString() == QStringLiteral("desc"));
    CHECK(o.value("sortGap").toDouble() == 64.0);
    // 20261006 ZJH P1-5b 节点级四个新键的缺省：不走区间（−1）、终点 −1、全启用（31）、Gamma 1（不变换）
    CHECK(o.value("candStart").toInt() == -1);
    CHECK(o.value("candEnd").toInt() == -1);
    CHECK(o.value("candMask").toInt() == 31);
    CHECK(o.value("gamma").toDouble() == 1.0);
    // 20261006 ZJH P1-7 按品种切模板的三个键的缺省：用顶层（−1）、品种模板为空、缓存上限 16 个品种
    // 20261006 ZJH 评审（P1-7 复核）：缓存上限缺省改 8——原估算只算了一个节点，多位置 × 目标 / 对象 / 标定三个节点合计要翻 N×3 倍（差异登记表 R-036）
    CHECK(o.value("product").toInt() == -1);
    CHECK(o.value("products").toString().isEmpty());
    CHECK(o.value("productCacheMax").toInt() == 8);
    // 20261005 ZJH 逐键改成非缺省值，存档里都在、读回恒等
    ParamSet ps;                                                                         // 20261005 ZJH 非缺省参数
    for (const ParamSpec& s : pTool->paramSpecs()) {
        switch (s.type) {
        case ParamType::Int:    ps.set(s.strKey, s.varMax.isValid() ? s.varMax.toLongLong() : 1); break;   // 20261005 ZJH 取上界
        case ParamType::Double: ps.set(s.strKey, s.varMax.isValid() ? s.varMax.toDouble() : 1.5); break;   // 20261005 ZJH 取上界
        case ParamType::Bool:   ps.set(s.strKey, !s.varDefault.toBool()); break;                            // 20261005 ZJH 取反
        case ParamType::Enum:   ps.set(s.strKey, s.lstEnumValue.last()); break;                             // 20261005 ZJH 最后一个
        case ParamType::Text: case ParamType::File: case ParamType::Folder: case ParamType::Button: case ParamType::Roi: break;   // 20261005 ZJH 文本类留缺省
        }
    }
    ps.set("trainAngleLow", 1.0);                                                        // 20261005 ZJH 上界 180 > 上限 180 不行：下限给 1（跨键要 ≤ 上限）
    ps.set("searchAngleLow", 1.0);
    ps.set("sizeLow", 1.1);
    ps.set("candidate", 4);                                                              // 20261005 ZJH 选未配置的候补也允许（run 时 −12）
    ps.set("trainRequest", 0);                                                           // 20261005 ZJH 不点「训练」（没有训练图时点训练会被拒）
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
    QJsonObject o1;                                                                      // 20261005 ZJH 存档
    pTool->save(o1);
    for (const ParamSpec& s : pTool->paramSpecs()) CHECK_MESSAGE(o1.contains(s.strKey), s8(s.strKey));   // 20261005 ZJH 每个键都写出
    CHECK(o1.value("timeoutMs").toInt() == 3000);
    CHECK(o1.value("mode").toString() == QStringLiteral("fixed"));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("BvRoughLocate"));    // 20261005 ZJH 另一个实例
    REQUIRE(pOther);
    pOther->load(o1);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o1);                                                                     // 20261005 ZJH 恒等
    // 20261005 ZJH 跨键：训练角下限 > 上限、几何框太小，拒绝且点名
    ParamSet bad;
    bad.set("trainAngleLow", 6.0); bad.set("trainAngleHigh", 5.0);
    CHECK_FALSE(pTool->applyParams(bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("训练角")));
    ParamSet bad2;
    bad2.set("mode", QStringLiteral("geometry"));
    bad2.set("geoRoi", QVariantMap{{"row", 50.0}, {"col", 50.0}, {"phi", 0.0}, {"len1", 1.0}, {"len2", 1.0}});
    CHECK_FALSE(pTool->applyParams(bad2, &strErr));
    CHECK(strErr.contains(QStringLiteral("几何训练框")));
    // 20261005 ZJH 点了训练却没有训练图：拒绝
    ParamSet ps3;
    REQUIRE(pTool->applyParams(ps3, &strErr));
    ps3.set("trainRequest", 1);
    CHECK_FALSE(pTool->applyParams(ps3, &strErr));
}

TEST_CASE("S-TL-04 / S-TL-14 BV 样例模板（本机有 VSConfig 才跑）：16 份 101 由 Model.bmp + Model.xml 重训后在自身训练图上自搜，主点回到 ModelPoint" * doctest::skip(sampleMissing())) {
    ToolRegistry registry;
    loadPlugins(registry);
    int n101 = 0, nRejected = 0;                                                         // 20261005 ZJH 101 份数、拒绝份数
    QDirIterator it(sampleRoot(), {QStringLiteral("Model.xml")}, QDir::Files, QDirIterator::Subdirectories);   // 20261005 ZJH 全部模板
    while (it.hasNext()) {
        const QString strXml = it.next();                                                // 20261005 ZJH 一份 Model.xml
        const QString strDir = QFileInfo(strXml).absolutePath();                         // 20261005 ZJH 模板目录
        CAPTURE(s8(strDir));
        bv::BvRoughTemplate t;                                                           // 20261005 ZJH 模板
        bv::BvModelXmlInfo info;                                                         // 20261005 ZJH 附带信息
        QStringList lstNotes;                                                            // 20261005 ZJH 提示
        QString strErr;                                                                  // 20261005 ZJH 错误
        // 20261005 ZJH 301 的两份：拒绝（本节点只复刻 101）
        if (!bv::loadModelDir(strDir, &t, &info, &lstNotes, &strErr)) {
            CHECK_MESSAGE(strErr.contains(QStringLiteral("301")), s8(strErr));
            ++nRejected;
            continue;
        }
        ++n101;
        CHECK(lstNotes.join(QLatin1Char('|')).contains(QStringLiteral("Model.pts")));    // 20261005 ZJH 记了「已重训」
        std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));
        REQUIRE(pTool);
        const QVariantMap m = bv::templatesToNodeParams({t}, {true});                   // 20261005 ZJH 节点参数
        ParamSet ps;
        for (auto i = m.cbegin(); i != m.cend(); ++i) ps.set(i.key(), i.value());
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        HalconCpp::HImage img;                                                           // 20261005 ZJH 自身训练图
        img.ReadImage(t.strRefImage.toUtf8().constData());
        Rig rig(img, "样例");
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
        REQUIRE_MESSAGE(rig.b("found"), s8(rig.ctx.strError));
        CHECK(std::abs(rig.d("x") - t.dModelX) <= kPosTol);
        CHECK(std::abs(rig.d("y") - t.dModelY) <= kPosTol);
        CHECK(std::abs(rig.d("angle")) <= kAngTol);
        CHECK(rig.d("score") > 0.95);
        MESSAGE(s8(strDir) << "：(" << rig.d("x") << ", " << rig.d("y") << ") ∠" << rig.d("angle") << " 分 " << rig.d("score")
                           << "，ModelPoint (" << t.dModelX << ", " << t.dModelY << ")");
    }
    CHECK(n101 == 16);                                                                   // 20261005 ZJH 现场 16 份 101
    CHECK(nRejected == 2);                                                               // 20261005 ZJH 2 份 301
}

// 20261029 ZJH 全仓审核 P2d1 遗留核实：粗定位建 base 时把 HALCON 匹配给的行列 +0.5 再 VectorAngleToRigid（BvRoughLocateTool.cpp run 写结果段）。
// P2d1 实测灰度匹配：find_ncc_model 报的位姿本身就是「vector_angle_to_rigid(参考点, 0, 位姿) 再按像素口径变换」的口径，+0.5 反而在 180° 偏 1.41 px。
// 粗定位的坐标来源同类：区域方式 find_ncc_model、几何方式 find_scaled_shape_model，参考点 slot.dCogRow/Col 是训练域 area_center。
// 上面两条自搜用例只到 ±10°，(R(θ)−I)·(0.5, 0.5) 在 10° 内每轴不到 0.09 px，落在 0.1 px 容差里照不出口径差；这里用 178° 姿态
// （口径差约 1.41 px）照：当前图由像素口径的 affine_trans_image 生成（moved()：点 p 精确映到 R(θ)(p−C)+C+t），
// 主点 x/y 与 base 把参考点 O 映到的位置都必须落在真值 movedPoint(O) 上
TEST_CASE("A5 核实 粗定位 178° 姿态：区域（NCC）/ 几何（形状）两种方式的主点与 base 都按像素口径落到真值") {
    ToolRegistry registry;                                                               // 20261029 ZJH 本用例独占的注册表
    loadPlugins(registry);                                                               // 20261029 ZJH 装插件
    const QString strDir = tempDir("pixel");                                             // 20261029 ZJH 临时目录
    DirGuard guard{strDir};                                                              // 20261029 ZJH 用完删
    const HalconCpp::HImage ref = mainScene();                                           // 20261029 ZJH 训练图
    const QString strRef = writePng(ref, strDir, "ref.png");                             // 20261029 ZJH 落盘
    const QPointF ptO(300.3, 241.7), ptA(380.0, 320.5), ptC(310.0, 240.0);               // 20261029 ZJH 参考点、第二点、旋转中心（块中心）
    const double dTheta = 178.0, dDx = 6.5, dDy = -4.25;                                 // 20261029 ZJH 姿态：屏幕顺时针 178°、平移 (6.5, −4.25)
    const QPointF ptE = movedPoint(ptC, dTheta, dDx, dDy, ptO);                          // 20261029 ZJH 参考点的真值
    const QPointF ptEA = movedPoint(ptC, dTheta, dDx, dDy, ptA);                         // 20261029 ZJH 第二点的真值
    // 20261029 ZJH 两种方式各跑一遍：同一个姿态、同一组真值
    for (const char* szMode : {"region", "geometry"}) {
        const std::string strMode(szMode);                                               // 20261029 ZJH doctest 把 const char* 打成地址，转 string 再报
        CAPTURE(strMode);
        std::unique_ptr<ITool> pTool = registry.create(QStringLiteral("BvRoughLocate"));   // 20261029 ZJH 被测实例
        REQUIRE(pTool);
        ParamSet ps;                                                                     // 20261029 ZJH 参数
        if (QLatin1String(szMode) == QLatin1String("region")) {
            ps = regionParams(strRef);                                                   // 20261029 ZJH 主用例的区域模板
            ps.set("trainAngleLow", 170.0); ps.set("trainAngleHigh", 180.0);             // 20261029 ZJH 训练角罩住 178°
        } else {
            ps.set("mode", QStringLiteral("geometry"));                                  // 20261029 ZJH 几何（与几何自搜用例同一组）
            ps.set("refImage", strRef);
            ps.set("geoRoi", QVariantMap{{"row", kBlkRow + kBlkH / 2.0}, {"col", kBlkCol + kBlkW / 2.0}, {"phi", 0.0},
                                         {"len1", kBlkW / 2.0 + 4.0}, {"len2", kBlkH / 2.0 + 4.0}});
            ps.set("modelPointMode", QStringLiteral("custom"));
            ps.set("modelPointX", ptO.x()); ps.set("modelPointY", ptO.y());
            ps.set("secondPoint", true);
            ps.set("secondPointX", ptA.x()); ps.set("secondPointY", ptA.y());
            ps.set("searchAngleLow", 170.0); ps.set("searchAngleHigh", 180.0);           // 20261029 ZJH 搜索角罩住 178°
            ps.set("acceptScore", 0.6);
        }
        QString strErr;                                                                  // 20261029 ZJH 错误
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
        Rig rig(moved(ref, ptC, dTheta, dDx, dDy), "粗定位");                            // 20261029 ZJH 当前图 = 转 178° 再平移
        REQUIRE_MESSAGE(pTool->run(rig.ctx) == ToolStatus::Ok, s8(rig.ctx.strError));
        REQUIRE_MESSAGE(rig.b("found"), s8(rig.ctx.strError));
        CHECK(std::abs(rig.d("angle") - dTheta) <= 0.1);                                 // 20261029 ZJH 前提：角度找对了
        // 20261029 ZJH ① 主点 / 第二点（BV 输出 x / y、aux0）：由 HALCON 报的重心位置推出
        const double dDevMain = std::hypot(rig.d("x") - ptE.x(), rig.d("y") - ptE.y());          // 20261029 ZJH 主点偏差
        const double dDevAux = std::hypot(rig.d("aux0x") - ptEA.x(), rig.d("aux0y") - ptEA.y());  // 20261029 ZJH 第二点偏差
        // 20261029 ZJH ② base：参考图上的 O 按像素口径（transformBasePoint）映到哪
        REQUIRE(rig.table.hasFrameMat(QStringLiteral("粗定位.base")));
        const BasePoint bp = transformBasePoint(rig.table.frameMat(QStringLiteral("粗定位.base")), ptO.y(), ptO.x());
        const double dDevBase = std::hypot(bp.dCol - ptE.x(), bp.dRow - ptE.y());        // 20261029 ZJH base 偏差
        MESSAGE(strMode << "：主点 (" << rig.d("x") << ", " << rig.d("y") << ") 真值 (" << ptE.x() << ", " << ptE.y() << ") 偏 " << dDevMain
                       << " px；第二点偏 " << dDevAux << " px；base 映 O 到 (" << bp.dCol << ", " << bp.dRow << ") 偏 " << dDevBase << " px");
        CHECK(dDevMain < 0.3);                                                           // 20261029 ZJH 口径差就是 1.41 px
        CHECK(dDevAux < 0.3);
        CHECK(dDevBase < 0.3);
    }
}
