// 20261006 ZJH BetterVision 对位复刻 P1-5b：BV 配置导入到可运行（组合根 importBvAlign）与位置接入（位置端口 ↔ BV 粗定位节点）。
// 夹具：tests_data/bv_import/ok 拷进临时目录（手写的最小 VSConfig，Model.bmp 是 1×1）；可训练的模板在用例里用合成纹理现做
// （Model.bmp + 一份键齐全的 101 Model.xml），不拷任何 BV 文件进仓库。
// 场景（640×520）：A = 目标位置 0 的模板 0、B = 目标位置 0 的候补 1、C = 对象位置 1 的模板 0；标定位置 0 用夹具原来的 1×1 图（重训必失败 = 警告）。
// 端到端：真 SolutionAssembler + 模拟相机回放「只有 B（平移过）与 C」的合成图 + 导入生成的位置工位 + 对位接线的位置端口：
//   区间 [0,1] → 模板 0 失败、候补 1 成功（同一帧上），坐标 ≤0.1 px；[0,0] → 失败、Err:-11；同工位没被请求的标定节点（未训练）待命不跑。
// 用例名以规格编号开头；过滤用 ASCII 文件名：build/Debug/quartz_tests.exe -sf="*TestAlignImport*"。
// 可选：本机有 E:/DevelopmentTools/参考软件/BetterVision/Bin/x64/VSConfig 时整套导入并装配（没有就 skip）
#include <doctest/doctest.h>
#include "AlignAssembler.h"
#include "AlignEngineTestSupport.h"   // AlignEngineRig / FakePositionPort（模板没装进位置工位的引擎侧用例）
#include "AlignImport.h"
#include "AlignBridge.h"              // 20261006 ZJH P1-6b：引擎状态桥（fnImport 端到端看状态钩子）
#include "AlignWiring.h"              // 20261006 ZJH P1-6b：对位界面钩子的组合根实现（fnImport）
#include "AssemblerPositionPort.h"
#include "BvConfigImporter.h"
#include "BvRoughModel.h"             // bv::kBvCandIdle：与端口的待命值对账
#include "BvImageTransfer.h"          // 20261007 ZJH P2-4b 评审：转 90° 的训练图（applyRotateMirror）、旋转取值表
#include "FakePlc.h"
#include "HalconEngine.h"
#include "ITool.h"                    // 20261006 ZJH P1-7 样例：直接跑节点量首次切品种的训练耗时
#include "ResultTable.h"              // 20261006 ZJH 同上
#include "Logger.h"                   // 20261006 ZJH 评审 m7：抓审计行（组合根不重复记审计）
#include "Paths.h"
#include "PluginHost.h"
#include "SimCamera.h"
#include "Solution.h"
#include "SolutionAssembler.h"
#include "StationRunner.h"
#include "ToolRegistry.h"
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>   // 20261006 ZJH P1-6b：推进事件循环的等待上限
#include <QThread>         // 20261006 ZJH P1-6b：msleep
#include <functional>      // 20261006 ZJH P1-6b：条件函数
#include <QFile>
#include <QFileInfo>
#include <QHash>                      // 20261006 ZJH P1-7 样例：工位 → 有模板的品种
#include <QSet>                       // 20261006 ZJH 同上
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QCryptographicHash>         // 20261006 ZJH 评审 m8：资产名里的内容摘要
#include <QMutex>                     // 20261006 ZJH 评审 m7：审计收集器的锁
#include <QRegularExpression>         // 20261006 ZJH 评审 m8：资产名格式
#include <QTemporaryDir>
#include <QUuid>                      // 20261006 ZJH 评审 m7：日志目录的随机名
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>                    // 20261006 ZJH P1-7 PLC 双字
#include <limits>                     // 20261006 ZJH P1-7 「没回复」的结果码
#include <memory>                     // 20261006 ZJH 评审 m7：shared_ptr 收集器
#include <vector>

using namespace quartz::align;
using quartz::app::AlignAssembler;
using quartz::app::AlignImportOptions;
using quartz::app::AssemblerPositionPort;
using quartz::app::SolutionAssembler;
using quartz::app::importBvAlign;
using quartz::test::AlignEngineRig;
using quartz::test::FakePlc;
using quartz::test::PlcReply;
using quartz::ui::AlignImportOutcome;
namespace bv = quartz::tools::bv;   // 20261007 ZJH P2-4a：BV 粗定位模板与精定位配置
using quartz::vision::FlowNode;
using quartz::vision::Solution;
using quartz::vision::StationDef;

namespace {

constexpr double kPosTol = 0.1;               // 20261006 ZJH QU-11：位置容差（像素）
std::atomic<bool> g_bNoStop{false};           // 20261006 ZJH 端口接口带停止标志：用例线程扮引擎，传一个永不置位的
const char* const kStation0 = "WS0-位置1";    // 20261006 ZJH 生成的位置工位名  // i18n: skip
const char* const kStation1 = "WS0-位置2";    // 20261006 ZJH  // i18n: skip

std::string s8(const QString& s) { return s.toStdString(); }   // 20261006 ZJH doctest 打印用

// 20261006 ZJH 插件注册表（进程内只加载一次）
quartz::vision::ToolRegistry& registry() {
    static quartz::vision::ToolRegistry s_registry;   // 20261006 ZJH 注册表
    static bool s_bLoaded = false;                    // 20261006 ZJH 加载过没有
    if (!s_bLoaded) {
        quartz::vision::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261006 ZJH 运行根改到临时目录（节点按 Paths::recipes() 解资产的相对路径），析构恢复缺省
struct RootGuard {
    QTemporaryDir tmp;   // 20261006 ZJH 根
    RootGuard() {
        REQUIRE(tmp.isValid());
        quartz::foundation::Paths::setRoot(tmp.path());   // 20261006 ZJH 改根
        QDir().mkpath(quartz::foundation::Paths::recipes());
    }
    ~RootGuard() { quartz::foundation::Paths::setRoot(QString()); }   // 20261006 ZJH 恢复
    QString recipes() const { return quartz::foundation::Paths::recipes(); }
};

// 20261006 ZJH 手写夹具：从可执行文件目录往上找 tests_data/bv_import/ok
QString fixtureRoot() {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 8; ++i) {
        const QString strTry = dir.absoluteFilePath(QStringLiteral("tests_data/bv_import/ok"));
        if (QFileInfo::exists(strTry + QStringLiteral("/Config.xml"))) return strTry;
        if (!dir.cdUp()) break;
    }
    return QString();
}

// 20261006 ZJH 递归拷贝目录（去掉只读）
void copyTree(const QString& strSrc, const QString& strDst) {
    QDirIterator it(strSrc, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString strFile = it.next();
        const QString strTo = strDst + QLatin1Char('/') + QDir(strSrc).relativeFilePath(strFile);
        QDir().mkpath(QFileInfo(strTo).absolutePath());
        REQUIRE(QFile::copy(strFile, strTo));
        QFile::setPermissions(strTo, QFile::ReadOwner | QFile::WriteOwner);
    }
}

// 20261006 ZJH 读 / 写文件
QByteArray fileBytes(const QString& strPath) {
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) return QByteArray();
    return f.readAll();
}
void writeBytes(const QString& strPath, const QByteArray& ba) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(ba);
}
// 20261006 ZJH 文件里第一处 strFrom 换成 strTo（必须找得到，免得改了个寂寞）
void replaceFirst(const QString& strPath, const QString& strFrom, const QString& strTo) {
    QString strText = QString::fromUtf8(fileBytes(strPath));
    const qsizetype nPos = strText.indexOf(strFrom);
    INFO("文件 ", s8(strPath), " 里找不到「", s8(strFrom), "」");
    REQUIRE(nPos >= 0);
    strText.replace(nPos, strFrom.size(), strTo);
    writeBytes(strPath, strText.toUtf8());
}

// 20261006 ZJH 固定种子的线性同余发生器（结果逐次相同）
struct Lcg {
    quint32 nState;
    quint32 next() { nState = nState * 1664525u + 1013904223u; return nState; }
    int noise(int nAmp) { return static_cast<int>((next() >> 8) % static_cast<quint32>(2 * nAmp + 1)) - nAmp; }
};

// 20261006 ZJH 一块伪随机纹理：行、列、高、宽、种子（同种子同尺寸 = 同一块纹理，放到哪儿都一样）
struct Block { int nRow, nCol, nH, nW; quint32 nSeed; };
constexpr int kSceneW = 640, kSceneH = 520;   // 20261006 ZJH 场景尺寸

// 20261006 ZJH 背景 90 上铺几块纹理，再两遍高斯平滑（带限、角度约束强）
HalconCpp::HImage scene(const std::vector<Block>& vecBlocks) {
    std::vector<unsigned char> vec(static_cast<size_t>(kSceneW) * kSceneH, 90);
    for (const Block& b : vecBlocks) {
        Lcg g{b.nSeed};
        for (int r = b.nRow; r < b.nRow + b.nH; ++r) {
            for (int c = b.nCol; c < b.nCol + b.nW; ++c) {
                vec[static_cast<size_t>(r) * kSceneW + static_cast<size_t>(c)] = static_cast<unsigned char>(std::clamp(128 + g.noise(120), 0, 255));
            }
        }
    }
    HalconCpp::HImage img;
    img.GenImage1("byte", kSceneW, kSceneH, vec.data());
    return img.GaussFilter(7).GaussFilter(5);
}

// 20261006 ZJH 三个标记：A（目标位置 0 模板 0）、B（目标位置 0 候补 1）、C（对象位置 1 模板 0）
const Block kA{100, 120, 120, 140, 11};
const Block kB{300, 380, 110, 130, 23};
const Block kC{60, 420, 100, 120, 37};
constexpr int kShiftRow = 8, kShiftCol = 15;   // 20261006 ZJH 搜索图里 B 的平移（整像素：期望值精确）

// 20261006 ZJH 一份键齐全的 101 Model.xml：区域方式、训练框 = 块外扩 2 像素、参考点 = 指定点（TrainResult 与界面点相同）、整幅搜索。
// 20261007 ZJH P2-4b 评审：图幅可指定（转 90° 的位置训练图是 kSceneH × kSceneW）
QByteArray modelXmlSized(const Block& b, double dModelX, double dModelY, int nImgW, int nImgH) {
    const double dX = b.nCol - 2, dY = b.nRow - 2, dW = b.nW + 4, dH = b.nH + 4;   // 20261006 ZJH 训练框
    const QString f = QStringLiteral(
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<Config>\n<ToolType>101</ToolType>\n"
        "<CamParam><CamHeight>%1</CamHeight><CamWidth>%2</CamWidth></CamParam>\n"
        "<TrainDataParam><ImageChannel>0</ImageChannel><BaseRoughSearchToolIndex>1</BaseRoughSearchToolIndex><CoarseScale>4</CoarseScale>"
        "<Accuracy>2</Accuracy><AngleLow>-5.000000</AngleLow><AngleHigh>5.000000</AngleHigh><CycleNumber>1</CycleNumber><Grau>4.000000</Grau>"
        "<NoiseThre>10</NoiseThre><LengthThre>20</LengthThre><MaskEnable>0</MaskEnable></TrainDataParam>\n"
        "<TrainGuiParam><PatternTrainRect><OriginX>%3</OriginX><OriginY>%4</OriginY><SizeX>%5</SizeX><SizeY>%6</SizeY></PatternTrainRect>"
        "<QuickTrainAffineRect><CenterX>100.000000</CenterX><CenterY>100.000000</CenterY><XLength>50.000000</XLength><YLength>50.000000</YLength>"
        "<XRotation>0.000000</XRotation><Skew>0.000000</Skew></QuickTrainAffineRect>"
        "<SearchRect><OriginX>0.000000</OriginX><OriginY>0.000000</OriginY><SizeX>%2</SizeX><SizeY>%1</SizeY></SearchRect>"
        "<ModelPoint><CenterX>%7</CenterX><CenterY>%8</CenterY><ModelPointVisible>1</ModelPointVisible></ModelPoint>"
        "<SecondModelPoint><CenterX>0.000000</CenterX><CenterY>0.000000</CenterY><SecondModelPointVisible>0</SecondModelPointVisible></SecondModelPoint>"
        "<FixedPosMode>1</FixedPosMode><FixedPosMode2>1</FixedPosMode2></TrainGuiParam>\n"
        "<SearchDataParam><SearchNum>1</SearchNum><EnableSharpScore>0</EnableSharpScore><SharpThre>0.500000</SharpThre><AcceptScore>0.800000</AcceptScore>"
        "<AngleLow>-5.000000</AngleLow><AngleHigh>5.000000</AngleHigh><SizeLow>1.000000</SizeLow><SizeHigh>1.000000</SizeHigh>"
        "<CoordSortEnable>0</CoordSortEnable><CoordSortMethod>0</CoordSortMethod><CoordSortOrderX>0</CoordSortOrderX><CoordSortOrderY>0</CoordSortOrderY>"
        "<CoordSortGap>64.000000</CoordSortGap></SearchDataParam>\n<SearchGuiParam></SearchGuiParam>\n"
        "<TrainResult><ModelX>%7</ModelX><ModelY>%8</ModelY><SecondModelX>0.000000</SecondModelX><SecondModelY>0.000000</SecondModelY>"
        "<Sharpness>500.000000</Sharpness></TrainResult>\n</Config>\n");
    return f.arg(nImgH).arg(nImgW).arg(dX, 0, 'f', 6).arg(dY, 0, 'f', 6).arg(dW, 0, 'f', 6).arg(dH, 0, 'f', 6)
        .arg(dModelX, 0, 'f', 6).arg(dModelY, 0, 'f', 6).toUtf8();
}
// 20261007 ZJH 场景图幅的那一份（原来的签名）
QByteArray modelXml(const Block& b, double dModelX, double dModelY) { return modelXmlSized(b, dModelX, dModelY, kSceneW, kSceneH); }

// 20261006 ZJH 三个标记的参考点（训练图坐标）
constexpr double kAx = 190.25, kAy = 160.5;   // 20261006 ZJH A
constexpr double kBx = 445.0, kBy = 355.0;    // 20261006 ZJH B
constexpr double kCx = 480.0, kCy = 110.0;    // 20261006 ZJH C
// 20261006 ZJH P1-7 品种 2 的两个标记：D（目标位置 0 模板 0）、E（对象位置 1 模板 0）——与 A、C 互不重叠，四个可同在一张搜索图上
const Block kD{300, 40, 110, 120, 41};
const Block kE{380, 250, 100, 110, 53};
constexpr double kDx = 100.0, kDy = 355.5;    // 20261006 ZJH D 的参考点
constexpr double kEx = 300.5, kEy = 430.0;    // 20261006 ZJH E 的参考点

// 20261006 ZJH 夹具副本 + 合成模板。目录里：
//   TargetModels/Pos0_M0 = A、TargetModels/Pos0_M1 = B（新加）、ObjectModels/Pos1_M0 = C、
//   CalibModels/Pos0_M0 = 键齐全的 Model.xml + 夹具原来的 1×1 Model.bmp（重训失败）、TargetModels/Pos1_M2 = 夹具原样（301、没有 bmp）
struct Fixture {
    QTemporaryDir tmp;   // 20261006 ZJH 临时目录
    QString strRoot;     // 20261006 ZJH VSConfig 副本根
    QString strScene;    // 20261006 ZJH 相机回放目录（只有 B（平移）与 C 的搜索图）
    Fixture() {
        REQUIRE(tmp.isValid());
        const QString strSrc = fixtureRoot();
        REQUIRE_MESSAGE(!strSrc.isEmpty(), "找不到 tests_data/bv_import/ok");
        strRoot = tmp.path() + QStringLiteral("/VSConfig");
        copyTree(strSrc, strRoot);
        writeTemplate(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M0"), kA, kAx, kAy);
        writeTemplate(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M1"), kB, kBx, kBy);
        writeTemplate(QStringLiteral("WS0/Jobs/001/ObjectModels/Pos1_M0"), kC, kCx, kCy);
        writeBytes(p(QStringLiteral("WS0/JobCalibs/001/CalibModels/Pos0_M0/Model.xml")), modelXml(kA, kAx, kAy));   // 20261006 ZJH bmp 仍是 1×1
        // 20261007 ZJH P2-4b：导入起真做取图变换。夹具原样的 CamDisp1 开着水平镜像（原为 D-087 告警用例而设），位置 2 的对象模板 C 是不镜像训的——
        // 这里的端到端用例验的是候补 / 品种 / Gamma，不验镜像：位置 2 改成不镜像（取图变换另有用例「P2-4b 导入 CamDisp」）
        replaceFirst(p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<CamDisp1>\n<MH>1</MH>"), QStringLiteral("<CamDisp1>\n<MH>0</MH>"));
        // 20261006 ZJH 位置 2 开软件 Gamma 0.9（节点参数 gamma 取它）
        replaceFirst(p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<CamDisp1>"),
                     QStringLiteral("<CamDisp1>\n<GammaCorrectionEnable>1</GammaCorrectionEnable>"));
        replaceFirst(p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<Gamma>1.000000</Gamma>\n</CamDisp1>"),
                     QStringLiteral("<Gamma>0.900000</Gamma>\n</CamDisp1>"));
        // 20261006 ZJH 搜索图：B 平移 (kShiftRow, kShiftCol)、C 原位，没有 A
        strScene = tmp.path() + QStringLiteral("/scene");
        QDir().mkpath(strScene);
        Block b = kB;
        b.nRow += kShiftRow;
        b.nCol += kShiftCol;
        scene({b, kC}).WriteImage("png", 0, (strScene + QStringLiteral("/frame.png")).toUtf8().constData());
    }
    QString p(const QString& strRel) const { return strRoot + QLatin1Char('/') + strRel; }
    // 20261006 ZJH 一个模板目录：训练图 = 只有这一块的场景、Model.xml 键齐全
    void writeTemplate(const QString& strRel, const Block& b, double dX, double dY) {
        QDir().mkpath(p(strRel));
        scene({b}).WriteImage("bmp", 0, (p(strRel) + QStringLiteral("/Model.bmp")).toUtf8().constData());
        writeBytes(p(strRel + QStringLiteral("/Model.xml")), modelXml(b, dX, dY));
    }
};

// 20261006 ZJH 一个工位里某个节点（没有给空指针）
const FlowNode* nodeOf(const Solution& sol, const char* szStation, const QString& strNode) {
    const StationDef* pSt = sol.station(QString::fromUtf8(szStation));
    return pSt ? pSt->flow.node(strNode) : nullptr;
}

// 20261006 ZJH P1-7 定位节点的品种模板（参数 products 解析成对象；没有 / 写坏了给空对象）
QJsonObject productsOf(const FlowNode& node) {
    return QJsonDocument::fromJson(node.params.value(QStringLiteral("products")).toString().toUtf8()).object();
}

// 20261006 ZJH 警告里有没有含某段文字的
bool warnHas(const AlignImportOutcome& out, const QString& strPart) {
    return std::any_of(out.lstWarnings.cbegin(), out.lstWarnings.cend(), [&](const QString& s) { return s.contains(strPart); });
}

// 20261006 ZJH 目录树里所有文件与目录的「相对路径 → 内容」（失败不动的比对用）。
// 评审 m12：目录也比（键以 / 结尾、值是 <dir>）——失败回滚留下 mkpath 建出的空目录也算「动了」
QMap<QString, QByteArray> treeOf(const QString& strDir) {
    QMap<QString, QByteArray> map;   // 20261006 ZJH 结果
    QDirIterator it(strDir, QDir::Files | QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    // 20261006 ZJH 逐项：目录记占位，文件记内容
    while (it.hasNext()) {
        const QString strPath = it.next();      // 20261006 ZJH 绝对路径
        const QFileInfo fi(strPath);            // 20261006 ZJH 是文件还是目录
        const QString strRel = QDir(strDir).relativeFilePath(strPath);   // 20261006 ZJH 相对路径
        if (fi.isDir()) map.insert(strRel + QLatin1Char('/'), QByteArrayLiteral("<dir>"));   // 20261006 ZJH 目录
        else map.insert(strRel, fileBytes(strPath));                                         // 20261006 ZJH 文件
    }
    return map;   // 20261006 ZJH 返回
}

// 20261006 ZJH 评审 m8：文件内容摘要的前 12 位十六进制（资产名里的那一段）
QString md5Hex12(const QString& strPath) {
    return QString::fromLatin1(QCryptographicHash::hash(fileBytes(strPath), QCryptographicHash::Md5).toHex().left(12));   // 20261006 ZJH 前 12 位
}

// 20261006 ZJH 评审 m7：把日志接到内存里收审计行（同 TestSolutionReplaceFlow 的做法；结束时复位日志单例并删目录）
struct AuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {   // 20261006 ZJH 写线程送来的行收进列表
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;   // 20261006 ZJH 护 lines
        QStringList lines;      // 20261006 ZJH 收到的行
    };
    AuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_alignimport_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);                                        // 20261006 ZJH 日志目录
        quartz::foundation::Logger::instance().resetForTests();       // 20261006 ZJH 从干净的单例起
        pMem = std::make_shared<MemorySink>();                        // 20261006 ZJH 收集器
        quartz::foundation::Logger::instance().addSink(pMem);         // 20261006 ZJH 接上
        quartz::foundation::LoggerConfig c;                           // 20261006 ZJH 配置
        c.strDir = strDir;                                            // 20261006 ZJH 写临时目录（不碰真 audit.log）
        REQUIRE(quartz::foundation::Logger::instance().start(c));     // 20261006 ZJH 启动
    }
    ~AuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();       // 20261006 ZJH 复位
        QDir(strDir).removeRecursively();                             // 20261006 ZJH 删目录
    }
    // 20261006 ZJH 审计行里提到 strWhat 的条数
    int auditLinesAbout(const QString& strWhat) {
        REQUIRE(quartz::foundation::Logger::instance().flush());      // 20261006 ZJH 等写线程排空
        int n = 0;                                                    // 20261006 ZJH 计数
        for (const QString& s : pMem->snapshot()) n += (s.contains(QStringLiteral("audit")) && s.contains(strWhat)) ? 1 : 0;
        return n;                                                     // 20261006 ZJH 返回
    }
    QString strDir;                       // 20261006 ZJH 日志目录
    std::shared_ptr<MemorySink> pMem;     // 20261006 ZJH 收集器
};

// 20261006 ZJH 一个最小的「别的」方案：一个检测工位（模拟相机 CamX）
Solution baseSolution() {
    Solution sol = Solution::makeEmpty(QStringLiteral("P1-5b"));
    StationDef st;
    st.strName = QStringLiteral("检测1");   // i18n: skip
    st.lstCameras << QStringLiteral("CamX");
    FlowNode n;
    n.strName = QStringLiteral("模板");     // i18n: skip
    n.strType = QStringLiteral("Template");
    st.flow.nodes.push_back(n);
    sol.stations.push_back(st);
    return sol;
}

// 20261006 ZJH 一个定位请求
PosRequest req(int nPos, const char* szStation, const char* szNode, int nStart, int nEnd, std::array<bool, kPosCandidateSlots> arrEn = {true, true, true, true, true}) {
    PosRequest r;
    r.nPosition = nPos;
    r.strStation = QString::fromUtf8(szStation);
    r.strMarkNode = QString::fromUtf8(szNode);
    r.nCandStart = nStart;
    r.nCandEnd = nEnd;
    r.arrCandEnabled = arrEn;
    return r;
}

// 20261006 ZJH 本机 BV 样例目录（可选用例）
const QString& sampleRoot() {
    static const QString s_str = QStringLiteral("E:/DevelopmentTools/参考软件/BetterVision/Bin/x64/VSConfig");   // 20261006 ZJH 只读，不拷进仓库
    return s_str;
}
bool sampleMissing() { return !QDir(sampleRoot()).exists(); }

// 20261006 ZJH P1-7 端到端：夹具 PLC 的寄存器基址（WorkStationConfig.xml 的 RegAddress）
constexpr int kFixtureB = 500;

// 20261006 ZJH PLC 一侧：双字（低字在前）写
void pokeDwords(FakePlc& plc, int nAddr, const std::vector<std::int32_t>& vec) {
    QVector<quint16> w;   // 20261006 ZJH 字
    for (std::int32_t v : vec) {
        const auto u = static_cast<std::uint32_t>(v);
        w << static_cast<quint16>(u & 0xFFFFu) << static_cast<quint16>(u >> 16);
    }
    plc.poke(nAddr, w);
}
// 20261006 ZJH PLC 一侧：双字读
std::int32_t peekDword(const FakePlc& plc, int nAddr) {
    const QVector<quint16> w = plc.peek(nAddr, 2);
    REQUIRE(w.size() == 2);
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(w[0]) | (static_cast<std::uint32_t>(w[1]) << 16));
}
// 20261006 ZJH PLC 发一条指令并等视觉回复：清视觉触发与结果区 → 写 [1, 码, P1..P5] → 等 B+50 = 1。返回 B+54 的结果码；等不到给 INT32_MIN
std::int32_t plcCommand(FakePlc& plc, int nCode, std::array<int, 5> anP, int nMaxMs = 8000) {
    pokeDwords(plc, kFixtureB + 50, {0, 0, 0, 0, 0});
    pokeDwords(plc, kFixtureB, {1, nCode, anP[0], anP[1], anP[2], anP[3], anP[4]});
    QElapsedTimer t;
    t.start();
    // 20261006 ZJH 等视觉触发
    while (t.elapsed() < nMaxMs && peekDword(plc, kFixtureB + 50) != 1) {
        QThread::msleep(5);
    }
    if (peekDword(plc, kFixtureB + 50) != 1) return std::numeric_limits<std::int32_t>::min();   // 20261006 ZJH 没回
    CHECK(peekDword(plc, kFixtureB + 52) == nCode);   // 20261006 ZJH 回显码
    return peekDword(plc, kFixtureB + 54);             // 20261006 ZJH 结果码
}

}  // namespace

// ============================================================================
// 20261006 ZJH 导入生成的东西
// ============================================================================

TEST_CASE("P1-5b S-TL-04 导入到可运行：位置工位 / 节点 / 参数 / 资产 / 位置映射 / 运行数据都对；重训失败与 301 只是警告；品种模板（P1-7）；重导不重复") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;
    Solution sol = baseSolution();
    sol.clearDirty();
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    // 20261006 ZJH 评审 m8：上一次导入崩在半路留下的旁路目录（进程没了，DirGuard 没来得及删）——这一次导入顺手清掉
    const QString strStale = root.recipes() + QStringLiteral("/assets/.bvimport-assets-stale");
    writeBytes(strStale + QStringLiteral("/WS0-位置1/目标Mark_M0.ref.bmp"), QByteArrayLiteral("half copied"));   // i18n: skip
    AlignImportOutcome out;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError + QStringLiteral("\n") + out.report.toText()));
    INFO("告警：", s8(out.lstWarnings.join(QLatin1Char('\n'))));
    CHECK(out.bOk);
    CHECK_FALSE(QFileInfo::exists(strStale));   // 20261006 ZJH 评审 m8：残留旁路清掉了
    CHECK(sol.isDirty());
    CHECK(out.lstWorkstations == QStringList{QStringLiteral("WS0")});
    CHECK(out.lstStations == QStringList{QString::fromUtf8(kStation0), QString::fromUtf8(kStation1)});
    // ---- 20261006 ZJH 工位：软触发、等帧 1000 ms、相机按映射、别的工位原样 ----
    REQUIRE(sol.station(QStringLiteral("检测1")) != nullptr);
    const StationDef* p0 = sol.station(QString::fromUtf8(kStation0));
    const StationDef* p1 = sol.station(QString::fromUtf8(kStation1));
    REQUIRE(p0 != nullptr);
    REQUIRE(p1 != nullptr);
    CHECK(p0->trigger == quartz::vision::TriggerMode::Software);
    CHECK(p0->nTriggerTimeoutMs == 1000);
    CHECK(p0->lstCameras == QStringList{QStringLiteral("SimA")});
    CHECK(p1->lstCameras == QStringList{QStringLiteral("SimA")});   // 20261006 ZJH 夹具两个位置都是相机 0
    // ---- 20261006 ZJH 流程：图像源（不转灰）→ 目标 / 标定（位置 1）；→ 对象（位置 2：目标模板是 301，不装）----
    const FlowNode* pSrc = nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportSourceNode));
    REQUIRE(pSrc != nullptr);
    CHECK(pSrc->strType == QStringLiteral("ImageSource"));
    CHECK_FALSE(pSrc->params.value(QStringLiteral("toGray")).toBool());
    const FlowNode* pTgt = nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportTargetNode));
    const FlowNode* pCal = nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportCalibNode));
    const FlowNode* pObj1 = nodeOf(sol, kStation1, QString::fromUtf8(quartz::app::kAlignImportObjectNode));
    REQUIRE(pTgt != nullptr);
    REQUIRE(pCal != nullptr);
    REQUIRE(pObj1 != nullptr);
    CHECK(nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportObjectNode)) == nullptr);
    CHECK(nodeOf(sol, kStation1, QString::fromUtf8(quartz::app::kAlignImportTargetNode)) == nullptr);
    CHECK(pTgt->strType == QStringLiteral("BvRoughLocate"));
    CHECK(p0->flow.edges.size() == 2);
    // ---- 20261006 ZJH 节点参数：模板 0 顶层、候补 1 进 candidates；训练图 = 资产相对路径；参考点 = Model.xml 的；Gamma 按位置 ----
    // 20261006 ZJH 评审 m8：资产名带内容摘要（<节点>_M<j>_<MD5 前 12 位>.ref.bmp）——重导入不覆盖旧文件，崩在哪一步旧方案的资产都还在
    const QString strRef0 = QStringLiteral("assets/WS0-位置1/目标Mark_M0_%1.ref.bmp").arg(md5Hex12(fx.p(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M0/Model.bmp"))));   // i18n: skip
    const QString strRef1 = QStringLiteral("assets/WS0-位置1/目标Mark_M1_%1.ref.bmp").arg(md5Hex12(fx.p(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M1/Model.bmp"))));   // i18n: skip
    CHECK(pTgt->params.value(QStringLiteral("refImage")).toString() == strRef0);
    CHECK(pTgt->params.value(QStringLiteral("modelPointMode")).toString() == QStringLiteral("custom"));
    CHECK(pTgt->params.value(QStringLiteral("modelPointX")).toDouble() == doctest::Approx(kAx));
    CHECK(pTgt->params.value(QStringLiteral("modelPointY")).toDouble() == doctest::Approx(kAy));
    const QJsonArray arrCand = QJsonDocument::fromJson(pTgt->params.value(QStringLiteral("candidates")).toString().toUtf8()).array();
    REQUIRE(arrCand.size() == 4);
    CHECK(arrCand.at(0).toObject().value(QStringLiteral("refImage")).toString() == strRef1);
    CHECK(arrCand.at(0).toObject().value(QStringLiteral("modelPointX")).toDouble() == doctest::Approx(kBx));
    CHECK(arrCand.at(1).isNull());
    CHECK(pTgt->params.value(QStringLiteral("gamma")).toDouble() == doctest::Approx(1.0));
    // 20261006 ZJH CamDisp1 开了 Gamma 0.9。20261007 ZJH P2-4b 评审 M2（D-183 订正）：夹具两个位置共用相机 0、没开「搜索切曝光」——BV 里位置 2
    // 直接拿位置 1 变换好的图，位置 2 自己的 Gamma 不起作用：按位置 1 的（关 = 1）导入并点名（各位置用自己的 Gamma 见 M2 的用例与修正开关）
    CHECK(pObj1->params.value(QStringLiteral("gamma")).toDouble() == doctest::Approx(1.0));
    CHECK(warnHas(out, QStringLiteral("Gamma 0.9")));
    // ---- 20261006 ZJH 资产：拷进 <recipes>/assets/<工位>/，与 BV 的 Model.bmp 逐字节相同；旁路目录不留 ----
    CHECK(fileBytes(root.recipes() + QLatin1Char('/') + strRef0) == fileBytes(fx.p(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M0/Model.bmp"))));
    CHECK(fileBytes(root.recipes() + QLatin1Char('/') + strRef1) == fileBytes(fx.p(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M1/Model.bmp"))));
    CHECK(QDir(root.recipes() + QStringLiteral("/assets")).entryList({QStringLiteral(".bvimport-assets-*")}, QDir::Dirs | QDir::Hidden).isEmpty());
    // ---- 20261006 ZJH align 段：位置映射写回 ----
    AlignConfig cfg;
    QString strErr;
    REQUIRE_MESSAGE(AlignConfig::fromJson(sol.align, &cfg, &strErr), s8(strErr));
    REQUIRE(cfg.vecWorkstations.size() == 1);
    const AlignPositionConfig* pPos0 = cfg.vecWorkstations[0].position(0);
    const AlignPositionConfig* pPos1 = cfg.vecWorkstations[0].position(1);
    REQUIRE(pPos0 != nullptr);
    REQUIRE(pPos1 != nullptr);
    CHECK(pPos0->strStation == QString::fromUtf8(kStation0));
    CHECK(pPos0->target.strNode == QString::fromUtf8(quartz::app::kAlignImportTargetNode));
    CHECK(pPos0->object.strNode.isEmpty());
    CHECK(pPos0->calib.strNode == QString::fromUtf8(quartz::app::kAlignImportCalibNode));
    CHECK(pPos1->strStation == QString::fromUtf8(kStation1));
    CHECK(pPos1->object.strNode == QString::fromUtf8(quartz::app::kAlignImportObjectNode));
    CHECK(pPos1->target.strNode.isEmpty());
    CHECK(sol.comm.value(QStringLiteral("channels")).toArray().size() == 1);   // 20261006 ZJH 一条 PLC 通道
    // ---- 20261006 ZJH P1-7 品种模板：夹具只有品种 1 有模板 → 三个节点的品种模板都只有键 "0"，内容与顶层同（顶层取有模板的最小品种）----
    for (const FlowNode* pNode : {pTgt, pCal, pObj1}) {
        const QJsonObject oProducts = productsOf(*pNode);
        CHECK(oProducts.keys() == QStringList{QStringLiteral("0")});
        CHECK(oProducts.value(QStringLiteral("0")).toObject().value(QStringLiteral("refImage")).toString() == pNode->params.value(QStringLiteral("refImage")).toString());
    }
    CHECK(productsOf(*pTgt).value(QStringLiteral("0")).toObject().value(QStringLiteral("candidates")).toArray().at(0).toObject().value(QStringLiteral("refImage")).toString() == strRef1);
    // ---- 20261006 ZJH 运行数据落盘；P1-7 起品种表里不再有「模板没装进位置工位」的登记（D-084 / D-098 撤销）----
    AlignDataStore store(AlignDataStore::dirFor(root.recipes(), QStringLiteral("WS0")), cfg.vecWorkstations[0].storeShape());
    REQUIRE_MESSAGE(store.load(&strErr), s8(strErr));
    const std::shared_ptr<const AlignProductTable> pTable = store.products();
    REQUIRE(pTable);
    REQUIRE(pTable->vecProducts.size() == 3);
    for (const AlignProduct& product : pTable->vecProducts) CHECK_FALSE(product.extra.contains(QLatin1String(kAlignLegacyTplNotLoadedKey)));
    CHECK_FALSE(pTable->extra.contains(QLatin1String(kAlignLegacyTplNotLoadedDefaultKey)));
    // ---- 20261006 ZJH 警告（不算失败）：标定模板 1×1 重训失败、301 不可用；P1-7 起不再有「与来源品种不同」「当前品种没模板」的告警 ----
    CHECK(warnHas(out, QStringLiteral("重训失败")));
    CHECK(warnHas(out, QStringLiteral("301")));
    CHECK_FALSE(warnHas(out, QStringLiteral("不同或没有")));
    CHECK_FALSE(warnHas(out, QStringLiteral("没有定位模板")));
    CHECK(out.nTemplates == 4);   // 20261006 ZJH A、B、C、标定（1×1 照装）
    // ---- 20261006 ZJH 重导一次：工位不重复、同名工位整个换掉（记一条），资产照旧 ----
    const QMap<QString, QByteArray> assetsBefore = treeOf(root.recipes() + QStringLiteral("/assets"));   // 20261006 ZJH 评审 m8：内容相同 = 名字相同，一个文件都不该多
    AlignImportOutcome out2;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out2), s8(out2.strError));
    CHECK(treeOf(root.recipes() + QStringLiteral("/assets")) == assetsBefore);
    int nPosStations = 0;
    for (const StationDef& st : sol.stations) {
        if (st.strName.startsWith(QStringLiteral("WS0-"))) ++nPosStations;
    }
    CHECK(nPosStations == 2);
    CHECK(sol.stations.size() == 3);
    CHECK(warnHas(out2, QStringLiteral("同名工位")));
    CHECK(fileBytes(root.recipes() + QLatin1Char('/') + strRef0) == fileBytes(fx.p(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M0/Model.bmp"))));
    CHECK_FALSE(out2.lstReplaced.isEmpty());   // 20261006 ZJH 运行数据目录被替换（旧的进备份）
}

// ============================================================================
// 20261007 ZJH P2-4b：CamDisp 的取图变换导入成定位节点的节点级参数；端口的图像尺寸是变换后的
// ============================================================================

TEST_CASE("P2-4b S-RT-03 D-087 导入 CamDisp：R / MH / MV / 预处理映射到位置工位里每个定位节点（镜像旋转与预处理不再告警）；R 越界、预处理类型越界照 BV 告警；"
          "共用相机而没开搜索切曝光：后一位置整套沿用第一个位置的变换并点名被忽略的值（D-183 订正）；端口的图像尺寸是变换后的") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;
    const QString strWs = fx.p(QStringLiteral("WS0/WorkStationConfig.xml"));
    // 20261007 ZJH 位置 1（CamDisp0）：90° + 水平镜像 + 预处理闭运算 / 菱形（自定义核宽高也写上：不是自定义结构元时只是原样带着）
    replaceFirst(strWs, QStringLiteral("<CamDisp0>\n<MH>0</MH>\n<MV>0</MV>\n<R>0</R>"),
                 QStringLiteral("<CamDisp0>\n<MH>1</MH>\n<MV>0</MV>\n<R>1</R>\n<UsePreProcessParam>1</UsePreProcessParam>\n<MorphType>3</MorphType>\n"
                                "<MorphStructType>4</MorphStructType>\n<CustomCoreWidth>3</CustomCoreWidth>\n<CustomCoreHeight>5</CustomCoreHeight>"));
    // 20261007 ZJH 位置 2（CamDisp1）：R = 7（BV 按 0°）、垂直镜像、预处理开但类型 9（BV switch 无此分支 = 不做）、结构元 8（BV ≥6 退横线）
    replaceFirst(strWs, QStringLiteral("<MV>0</MV>\n<R>0</R>\n<Gamma>0.900000</Gamma>\n</CamDisp1>"),
                 QStringLiteral("<MV>1</MV>\n<R>7</R>\n<UsePreProcessParam>1</UsePreProcessParam>\n<MorphType>9</MorphType>\n<MorphStructType>8</MorphStructType>\n"
                                "<Gamma>0.900000</Gamma>\n</CamDisp1>"));
    Solution sol = Solution::makeEmpty(QStringLiteral("P2-4b"));
    QJsonObject camA;
    camA.insert(QStringLiteral("folder"), fx.strScene);
    camA.insert(QStringLiteral("loop"), true);
    sol.cameras.insert(QStringLiteral("SimA"), camA);
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    AlignImportOutcome out;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError));
    INFO("告警：", s8(out.lstWarnings.join(QLatin1Char('\n'))));
    // ---- 20261007 ZJH 位置 1 的两个定位节点（目标 / 标定）都带同一组变换参数 ----
    for (const char* szNode : {quartz::app::kAlignImportTargetNode, quartz::app::kAlignImportCalibNode}) {
        const FlowNode* pNode = nodeOf(sol, kStation0, QString::fromUtf8(szNode));
        REQUIRE(pNode != nullptr);
        CHECK(pNode->params.value(QStringLiteral("rotation")).toString() == QStringLiteral("90"));
        CHECK(pNode->params.value(QStringLiteral("mirror")).toString() == QStringLiteral("h"));
        CHECK(pNode->params.value(QStringLiteral("preProcess")).toBool());
        CHECK(pNode->params.value(QStringLiteral("morphType")).toString() == QStringLiteral("close"));
        CHECK(pNode->params.value(QStringLiteral("morphStruct")).toString() == QStringLiteral("diamond"));
        CHECK(pNode->params.value(QStringLiteral("customCoreWidth")).toInt() == 3);
        CHECK(pNode->params.value(QStringLiteral("customCoreHeight")).toInt() == 5);
        CHECK(pNode->params.value(QStringLiteral("bayer")).toString() == QStringLiteral("none"));   // 20261007 ZJH BV 的 Bayer 按相机像素格式定、配置里没有
    }
    // ---- 20261007 ZJH 位置 2：与位置 1 共用相机 0、夹具没开「搜索切曝光」——BV 里位置 2 直接拿位置 1 变换好的图（B:35173-35175 / 35401-35404），
    // 它自己的 R = 7、垂直镜像、预处理类型 9 / 结构元 8、Gamma 0.9 一概不起作用：节点整套带位置 1 的变换（P2-4b 评审 M2，D-183 订正）----
    const FlowNode* pObj1 = nodeOf(sol, kStation1, QString::fromUtf8(quartz::app::kAlignImportObjectNode));
    REQUIRE(pObj1 != nullptr);
    CHECK(pObj1->params.value(QStringLiteral("rotation")).toString() == QStringLiteral("90"));
    CHECK(pObj1->params.value(QStringLiteral("mirror")).toString() == QStringLiteral("h"));
    CHECK(pObj1->params.value(QStringLiteral("preProcess")).toBool());
    CHECK(pObj1->params.value(QStringLiteral("morphType")).toString() == QStringLiteral("close"));
    CHECK(pObj1->params.value(QStringLiteral("morphStruct")).toString() == QStringLiteral("diamond"));
    CHECK(pObj1->params.value(QStringLiteral("customCoreWidth")).toInt() == 3);
    CHECK(pObj1->params.value(QStringLiteral("customCoreHeight")).toInt() == 5);
    CHECK(pObj1->params.value(QStringLiteral("gamma")).toDouble() == doctest::Approx(1.0));
    // ---- 20261007 ZJH 告警：D-087 的两条（镜像旋转「须由工位 / 引擎实现」、预处理「P1 位置工位不做」）没了；越界值照 BV 各一条；
    // 共用相机一条，点名位置 2 被忽略的值与原因 ----
    CHECK_FALSE(out.report.toText().contains(QStringLiteral("须由工位 / 引擎实现")));   // 20261007 ZJH 导入器那条进的是报告（不进单列告警）
    CHECK_FALSE(warnHas(out, QStringLiteral("P1 位置工位不做")));
    CHECK(warnHas(out, QStringLiteral("R「7」")));
    CHECK(warnHas(out, QStringLiteral("MorphType「9」")));
    CHECK_FALSE(warnHas(out, QStringLiteral("MorphStructType「8」")));   // 20261007 ZJH 结构元 ≥7 按横线与 BV 等价，不告警（D-187）
    const auto itShare = std::find_if(out.lstWarnings.cbegin(), out.lstWarnings.cend(), [](const QString& s) { return s.contains(QStringLiteral("共用相机")); });
    REQUIRE(itShare != out.lstWarnings.cend());
    CHECK(itShare->contains(QStringLiteral("位置 2")));
    CHECK(itShare->contains(QStringLiteral("被忽略")));
    CHECK(itShare->contains(QStringLiteral("搜索切曝光")));
    CHECK(itShare->contains(QStringLiteral("D-183")));
    // ---- 20261007 ZJH 修正开关打开：位置 2 用自己的 CamDisp——R = 7 按 0°、垂直镜像、预处理类型 9 按不做、结构元 8 按横线、Gamma 0.9 ----
    {
        Solution solOwn = Solution::makeEmpty(QStringLiteral("P2-4b own"));
        solOwn.cameras.insert(QStringLiteral("SimA"), camA);
        AlignImportOptions optOwn = opt;
        optOwn.bOwnPosTransfer = true;                                    // 20261007 ZJH 修正开关
        AlignImportOutcome outOwn;
        REQUIRE_MESSAGE(importBvAlign(fx.strRoot, optOwn, registry(), &solOwn, nullptr, &outOwn), s8(outOwn.strError));
        const FlowNode* pOwn = nodeOf(solOwn, kStation1, QString::fromUtf8(quartz::app::kAlignImportObjectNode));
        REQUIRE(pOwn != nullptr);
        CHECK(pOwn->params.value(QStringLiteral("rotation")).toString() == QStringLiteral("0"));
        CHECK(pOwn->params.value(QStringLiteral("mirror")).toString() == QStringLiteral("v"));
        CHECK_FALSE(pOwn->params.value(QStringLiteral("preProcess")).toBool());
        CHECK(pOwn->params.value(QStringLiteral("morphStruct")).toString() == QStringLiteral("hline"));
        CHECK(pOwn->params.value(QStringLiteral("gamma")).toDouble() == doctest::Approx(0.9));
        CHECK(warnHas(outOwn, QStringLiteral("重做标定")));
        const FlowNode* pOwnTgt = nodeOf(solOwn, kStation0, QString::fromUtf8(quartz::app::kAlignImportTargetNode));   // 20261007 ZJH 位置 1 不受影响
        REQUIRE(pOwnTgt != nullptr);
        CHECK(pOwnTgt->params.value(QStringLiteral("rotation")).toString() == QStringLiteral("90"));
    }
    // 20261007 ZJH 往返：位置 extra 里的 bvCamDisp 原文一字不改（BV 的值原样留着）；结构配置存读恒等
    AlignConfig cfg;
    QString strErr;
    REQUIRE_MESSAGE(AlignConfig::fromJson(sol.align, &cfg, &strErr), s8(strErr));
    const QJsonObject oDisp0 = cfg.vecWorkstations[0].position(0)->extra.value(QStringLiteral("bvCamDisp")).toObject();
    CHECK(oDisp0.value(QStringLiteral("R")).toString() == QStringLiteral("1"));
    CHECK(oDisp0.value(QStringLiteral("MorphType")).toString() == QStringLiteral("3"));
    AlignConfig cfg2;
    REQUIRE(AlignConfig::fromJson(cfg.toJson(), &cfg2, &strErr));
    CHECK(cfg2.toJson() == cfg.toJson());
    // ---- 20261007 ZJH 端口：拍过取节点报的变换后图幅（位置 1 转了 90°：宽高互换；位置 2 沿用位置 1 的变换：同样互换）----
    FakePlc plc{FakePlc::Dialect::PcLink, 1024};
    REQUIRE_MESSAGE(plc.listen(&strErr), s8(strErr));
    replaceFirst(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<Aligner2Vs2Type>7"), QStringLiteral("<Aligner2Vs2Type>0"));   // 20261007 ZJH 方式 7 要 aux1，装配期会拒
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError));
    QJsonArray arr = sol.comm.value(QStringLiteral("channels")).toArray();   // 20261007 ZJH PLC 通道改接本机 FakePlc（装配期要连得上）
    REQUIRE(arr.size() == 1);
    QJsonObject ch = arr.at(0).toObject();
    QJsonObject tr = ch.value(QStringLiteral("transport")).toObject();
    tr.insert(QStringLiteral("host"), QStringLiteral("127.0.0.1"));
    tr.insert(QStringLiteral("port"), static_cast<int>(plc.port()));
    ch.insert(QStringLiteral("transport"), tr);
    arr[0] = ch;
    sol.comm.insert(QStringLiteral("channels"), arr);
    quartz::vision::SimCameraConfig camTemplate;
    camTemplate.nPoolBlocks = 16;
    SolutionAssembler assembler{registry()};
    AlignAssembler alignAsm;   // 20261007 ZJH 声明在装配器之后：先析构（摘钩子）
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), s8(strErr));
    REQUIRE_MESSAGE(alignAsm.build(sol, assembler, &strErr), s8(strErr));
    REQUIRE_MESSAGE(assembler.startAll(&strErr), s8(strErr));
    AssemblerPositionPort& port = alignAsm.port();
    QVector<PosResult> vecRes;
    REQUIRE_MESSAGE(port.snapAndSearch({req(0, kStation0, quartz::app::kAlignImportTargetNode, 0, 0), req(1, kStation1, quartz::app::kAlignImportObjectNode, 0, 0)},
                                       &vecRes, g_bNoStop, 3000, &strErr), s8(strErr));
    REQUIRE(vecRes.size() == 2);
    CHECK(vecRes[0].eSnap == PosSnapStatus::Ok);
    CHECK(vecRes[0].nImageWidth == kSceneH);    // 20261007 ZJH 位置 1 转了 90°：宽高互换
    CHECK(vecRes[0].nImageHeight == kSceneW);
    CHECK(vecRes[1].nImageWidth == kSceneH);    // 20261007 ZJH 位置 2 沿用位置 1 的 90°（D-183 订正）：同样互换
    CHECK(vecRes[1].nImageHeight == kSceneW);
    int nW = 0, nH = 0;
    REQUIRE(port.imageSize(QString::fromUtf8(kStation0), &nW, &nH, g_bNoStop, &strErr));
    CHECK(nW == kSceneH);
    CHECK(nH == kSceneW);
    alignAsm.stop();
    assembler.stopAll();
}

// 20261007 ZJH P2-4b 评审 M2：共用相机的几个位置——导入按 BV 的实际规则算每个位置的有效变换（缺省照 BV），修正开关打开时各用各的。
// 夹具两个位置共用相机 0。位置 1（CamDisp0）：90° + 水平镜像，没开预处理与 Gamma；位置 2（CamDisp1）：270°、Gamma 0.9（夹具），各情形再改
namespace {

// 20261007 ZJH 一个 M2 情形：在夹具上改 CamDisp / 平台选项，导入，交回位置 2 的对象节点参数与告警
struct ShareCase {
    QVariantMap params;      // 20261007 ZJH 位置 2 对象节点的参数
    QStringList lstWarn;     // 20261007 ZJH 告警
};
ShareCase importShareCase(bool bSearchShutter, const QString& strDisp1Extra, bool bGamma2On, bool bOwnSwitch) {
    ShareCase sc;                                                                         // 20261007 ZJH 输出
    Fixture fx;
    const QString strWs = fx.p(QStringLiteral("WS0/WorkStationConfig.xml"));
    replaceFirst(strWs, QStringLiteral("<CamDisp0>\n<MH>0</MH>\n<MV>0</MV>\n<R>0</R>"), QStringLiteral("<CamDisp0>\n<MH>1</MH>\n<MV>0</MV>\n<R>1</R>"));   // 20261007 ZJH 位置 1：90° + 水平镜像
    replaceFirst(strWs, QStringLiteral("<MV>0</MV>\n<R>0</R>\n<Gamma>0.900000</Gamma>\n</CamDisp1>"),
                 QStringLiteral("<MV>0</MV>\n<R>3</R>\n") + strDisp1Extra + QStringLiteral("<Gamma>0.900000</Gamma>\n</CamDisp1>"));   // 20261007 ZJH 位置 2：270° + 附加键
    // 20261007 ZJH 位置 2 的 Gamma：夹具开着 0.9；要「相同」时关掉
    if (!bGamma2On) replaceFirst(strWs, QStringLiteral("<GammaCorrectionEnable>1</GammaCorrectionEnable>"), QStringLiteral("<GammaCorrectionEnable>0</GammaCorrectionEnable>"));
    // 20261007 ZJH 平台选项「搜索切曝光」（EnableSearchShutter）
    if (bSearchShutter) replaceFirst(strWs, QStringLiteral("<PlatformOptionInfo>"), QStringLiteral("<PlatformOptionInfo>\n<EnableSearchShutter>1</EnableSearchShutter>"));
    Solution sol = baseSolution();
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    opt.bOwnPosTransfer = bOwnSwitch;                                                     // 20261007 ZJH 修正开关
    AlignImportOutcome out;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError));
    const FlowNode* pObj = nodeOf(sol, kStation1, QString::fromUtf8(quartz::app::kAlignImportObjectNode));
    REQUIRE(pObj != nullptr);
    sc.params = pObj->params.toMap();                                                     // 20261007 ZJH 参数
    sc.lstWarn = out.lstWarnings;                                                         // 20261007 ZJH 告警
    return sc;                                                                            // 20261007 ZJH 交回
}
// 20261007 ZJH 告警里有没有「共用相机」那一条
bool shareWarned(const ShareCase& sc) {
    return std::any_of(sc.lstWarn.cbegin(), sc.lstWarn.cend(), [](const QString& s) { return s.contains(QStringLiteral("共用相机")); });
}

}  // namespace

TEST_CASE("P2-4b 评审 M2 D-183 共用相机（搜索切曝光关）：后一位置整套用第一个位置的变换（旋转 / 镜像 / 预处理 / Gamma），告警点名被忽略的值与原因") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    // 20261007 ZJH 位置 2 自己还开了预处理（白顶帽）：BV 不比、直接拷位置 1 的图
    const ShareCase sc = importShareCase(false, QStringLiteral("<UsePreProcessParam>1</UsePreProcessParam>\n<MorphType>4</MorphType>\n"), true, false);
    INFO("告警：", s8(sc.lstWarn.join(QLatin1Char('\n'))));
    CHECK(sc.params.value(QStringLiteral("rotation")).toString() == QStringLiteral("90"));
    CHECK(sc.params.value(QStringLiteral("mirror")).toString() == QStringLiteral("h"));
    CHECK_FALSE(sc.params.value(QStringLiteral("preProcess")).toBool());
    CHECK(sc.params.value(QStringLiteral("gamma")).toDouble() == doctest::Approx(1.0));
    const auto it = std::find_if(sc.lstWarn.cbegin(), sc.lstWarn.cend(), [](const QString& s) { return s.contains(QStringLiteral("共用相机")); });
    REQUIRE(it != sc.lstWarn.cend());
    CHECK(it->contains(QStringLiteral("位置 2")));
    CHECK(it->contains(QStringLiteral("位置 1")));
    CHECK(it->contains(QStringLiteral("270")));           // 20261007 ZJH 被忽略的值点名
    CHECK(it->contains(QStringLiteral("Gamma 0.9")));
    CHECK(it->contains(QStringLiteral("搜索切曝光")));    // 20261007 ZJH 原因
}

TEST_CASE("P2-4b 评审 M2 D-183 共用相机（搜索切曝光开）：Gamma 与预处理都与第一个位置相同 → 用第一个位置的变换（含旋转镜像）并告警；"
          "Gamma 不同、或预处理原值不同（哪怕只是没开时的处理方式）→ 各用各的、不告警") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    {
        // 20261007 ZJH 相同：位置 2 的 Gamma 关掉、不写预处理（与位置 1 一样都是结构缺省）→ 拿位置 1 的图（BV IsCamTransferSame 不比旋转镜像）
        const ShareCase sc = importShareCase(true, QString(), false, false);
        INFO("告警：", s8(sc.lstWarn.join(QLatin1Char('\n'))));
        CHECK(sc.params.value(QStringLiteral("rotation")).toString() == QStringLiteral("90"));
        CHECK(sc.params.value(QStringLiteral("mirror")).toString() == QStringLiteral("h"));
        CHECK(shareWarned(sc));
    }
    {
        // 20261007 ZJH Gamma 不同（位置 2 开着 0.9）→ 自己变换（270°、Gamma 0.9），BV 同样各用各的：不告警
        const ShareCase sc = importShareCase(true, QString(), true, false);
        INFO("告警：", s8(sc.lstWarn.join(QLatin1Char('\n'))));
        CHECK(sc.params.value(QStringLiteral("rotation")).toString() == QStringLiteral("270"));
        CHECK(sc.params.value(QStringLiteral("mirror")).toString() == QStringLiteral("none"));
        CHECK(sc.params.value(QStringLiteral("gamma")).toDouble() == doctest::Approx(0.9));
        CHECK_FALSE(shareWarned(sc));
    }
    {
        // 20261007 ZJH 预处理原值不同：两边都没开预处理，只是位置 2 的处理方式写了 5——BV 的 ImgPreProcessParam != 逐项比原值，判不同 → 自己变换
        const ShareCase sc = importShareCase(true, QStringLiteral("<MorphType>5</MorphType>\n"), false, false);
        INFO("告警：", s8(sc.lstWarn.join(QLatin1Char('\n'))));
        CHECK(sc.params.value(QStringLiteral("rotation")).toString() == QStringLiteral("270"));
        CHECK_FALSE(shareWarned(sc));
    }
}

TEST_CASE("P2-4b 评审 M2 D-183 修正开关（导入选项 bOwnPosTransfer，缺省关 = 照 BV）：打开时共用相机的各位置用自己 CamDisp 的变换，并告警须重训模板、重做标定") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    CHECK_FALSE(AlignImportOptions().bOwnPosTransfer);                    // 20261007 ZJH 缺省关
    // 20261007 ZJH 没开搜索切曝光（照 BV 会整套沿用位置 1 的）：开关打开 → 位置 2 用自己的 270°、Gamma 0.9
    const ShareCase sc = importShareCase(false, QString(), true, true);
    INFO("告警：", s8(sc.lstWarn.join(QLatin1Char('\n'))));
    CHECK(sc.params.value(QStringLiteral("rotation")).toString() == QStringLiteral("270"));
    CHECK(sc.params.value(QStringLiteral("mirror")).toString() == QStringLiteral("none"));
    CHECK(sc.params.value(QStringLiteral("gamma")).toDouble() == doctest::Approx(0.9));
    const auto it = std::find_if(sc.lstWarn.cbegin(), sc.lstWarn.cend(), [](const QString& s) { return s.contains(QStringLiteral("共用相机")); });
    REQUIRE(it != sc.lstWarn.cend());
    CHECK(it->contains(QStringLiteral("修正开关打开")));
    CHECK(it->contains(QStringLiteral("重训")));
    CHECK(it->contains(QStringLiteral("重做标定")));
    CHECK_FALSE(it->contains(QStringLiteral("被忽略")));
    // 20261007 ZJH 开着切曝光且 Gamma 不同（BV 本来就各用各的）：开关打开也不告警
    const ShareCase sc2 = importShareCase(true, QString(), true, true);
    CHECK(sc2.params.value(QStringLiteral("rotation")).toString() == QStringLiteral("270"));
    CHECK_FALSE(shareWarned(sc2));
}

TEST_CASE("P2-4b 导入 CamDisp 越界拒绝：自定义核开着（腐蚀 + 结构元 6）而宽 0 —— 点名位置与键、方案不动；MH 不是整数同样拒") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    {
        Fixture fx;
        replaceFirst(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<CamDisp0>\n<MH>0</MH>"),
                     QStringLiteral("<CamDisp0>\n<UsePreProcessParam>1</UsePreProcessParam>\n<MorphType>0</MorphType>\n<MorphStructType>6</MorphStructType>\n"
                                    "<CustomCoreWidth>0</CustomCoreWidth>\n<CustomCoreHeight>3</CustomCoreHeight>\n<MH>0</MH>"));
        Solution sol = baseSolution();
        const QJsonObject before = sol.toJson();
        AlignImportOptions opt;
        opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
        AlignImportOutcome out;
        CHECK_FALSE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out));
        INFO("原因：", s8(out.strError));
        CHECK(out.strError.contains(QStringLiteral("CustomCoreWidth")));
        CHECK(out.strError.contains(QStringLiteral("位置 1")));
        CHECK(sol.toJson() == before);
    }
    {
        Fixture fx;
        replaceFirst(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<CamDisp0>\n<MH>0</MH>"), QStringLiteral("<CamDisp0>\n<MH>yes</MH>"));
        Solution sol = baseSolution();
        AlignImportOptions opt;
        opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
        AlignImportOutcome out;
        CHECK_FALSE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out));
        INFO("原因：", s8(out.strError));
        CHECK(out.strError.contains(QStringLiteral("MH")));
    }
}

TEST_CASE("P2-4b 评审 Minor 4 导入 CamDisp 的几条 BV 口径：GammaCorrectionEnable = 2 按开（BOOL 非 0 即真）；预处理开着而结构元是负数按横线并告警（没开不告警）；"
          "自定义核用不到时越界的宽高钳进范围、不拒；处理方式合法而结构元 >=7 按横线、不告警（D-187）") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    // 20261007 ZJH 在位置 1 的 CamDisp0 开头插入几个键（再可选地把它的 Gamma 改成 0.8），导入，交回目标节点参数与告警
    const auto fnImport = [](const QString& strHead, bool bGamma08, QVariantMap* pParams, QStringList* pWarn) {
        Fixture fx;
        const QString strWs = fx.p(QStringLiteral("WS0/WorkStationConfig.xml"));
        replaceFirst(strWs, QStringLiteral("<CamDisp0>\n<MH>0</MH>"), QStringLiteral("<CamDisp0>\n") + strHead + QStringLiteral("<MH>0</MH>"));
        // 20261007 ZJH 第一处 Gamma 1.0 就是 CamDisp0 的（CamDisp1 的夹具已改成 0.9）
        if (bGamma08) replaceFirst(strWs, QStringLiteral("<Gamma>1.000000</Gamma>"), QStringLiteral("<Gamma>0.800000</Gamma>"));
        Solution sol = baseSolution();
        AlignImportOptions opt;
        opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
        AlignImportOutcome out;
        REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError));
        const FlowNode* pTgt = nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportTargetNode));
        REQUIRE(pTgt != nullptr);
        *pParams = pTgt->params.toMap();
        *pWarn = out.lstWarnings;
    };
    QVariantMap p;
    QStringList lstWarn;
    const auto fnWarned = [&lstWarn](const QString& s) { return std::any_of(lstWarn.cbegin(), lstWarn.cend(), [&](const QString& w) { return w.contains(s); }); };
    // ---- 20261007 ZJH GammaCorrectionEnable = 2：BV 读成 BOOL，非 0 即开 ----
    fnImport(QStringLiteral("<GammaCorrectionEnable>2</GammaCorrectionEnable>\n"), true, &p, &lstWarn);
    CHECK(p.value(QStringLiteral("gamma")).toDouble() == doctest::Approx(0.8));
    // ---- 20261007 ZJH 预处理开着（腐蚀）而结构元 −2：BV 把非法枚举传进闭源库（未定义）→ 按横线并告警 ----
    fnImport(QStringLiteral("<UsePreProcessParam>1</UsePreProcessParam>\n<MorphType>0</MorphType>\n<MorphStructType>-2</MorphStructType>\n"), false, &p, &lstWarn);
    CHECK(p.value(QStringLiteral("preProcess")).toBool());
    CHECK(p.value(QStringLiteral("morphStruct")).toString() == QStringLiteral("hline"));
    CHECK(fnWarned(QStringLiteral("MorphStructType「-2」")));
    // ---- 20261007 ZJH 预处理没开：负结构元用不到，不告警 ----
    fnImport(QStringLiteral("<MorphStructType>-1</MorphStructType>\n"), false, &p, &lstWarn);
    CHECK_FALSE(p.value(QStringLiteral("preProcess")).toBool());
    CHECK_FALSE(fnWarned(QStringLiteral("MorphStructType")));
    // ---- 20261007 ZJH 自定义核用不到（开运算 + 结构元 6 → BV 退横线）：宽 0、高 5000 钳进 [1, 999]，不拒 ----
    fnImport(QStringLiteral("<UsePreProcessParam>1</UsePreProcessParam>\n<MorphType>2</MorphType>\n<MorphStructType>6</MorphStructType>\n"
                            "<CustomCoreWidth>0</CustomCoreWidth>\n<CustomCoreHeight>5000</CustomCoreHeight>\n"), false, &p, &lstWarn);
    CHECK(p.value(QStringLiteral("morphType")).toString() == QStringLiteral("open"));
    CHECK(p.value(QStringLiteral("morphStruct")).toString() == QStringLiteral("custom"));   // 20261007 ZJH 原值照带（运行时按 BV 规则退横线）
    CHECK(p.value(QStringLiteral("customCoreWidth")).toInt() == 1);
    CHECK(p.value(QStringLiteral("customCoreHeight")).toInt() == 999);
    // ---- 20261007 ZJH 处理方式合法（开运算）而结构元 8：BV ≥6 非自定义退横线——与 BV 等价，不告警 ----
    fnImport(QStringLiteral("<UsePreProcessParam>1</UsePreProcessParam>\n<MorphType>2</MorphType>\n<MorphStructType>8</MorphStructType>\n"), false, &p, &lstWarn);
    CHECK(p.value(QStringLiteral("preProcess")).toBool());
    CHECK(p.value(QStringLiteral("morphType")).toString() == QStringLiteral("open"));
    CHECK(p.value(QStringLiteral("morphStruct")).toString() == QStringLiteral("hline"));
    CHECK_FALSE(fnWarned(QStringLiteral("MorphStructType")));
}

TEST_CASE("P2-4b 评审 M1 S-RT-03 节点在取图变换之前收场（这个品种在位置 1 没有模板）：端口按变换后的图幅报 PosResult 并记缓存；"
          "引擎记下的图幅随之正确——FTGG 回读一个转 90 度后才在图内的像点（y 在原图高之外、转后图高之内）成功") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;
    const QString strWs = fx.p(QStringLiteral("WS0/WorkStationConfig.xml"));
    // 20261007 ZJH 位置 1（CamDisp0）转 90°；位置 2 共用相机，按 BV 沿用（D-183），本例不请求它
    replaceFirst(strWs, QStringLiteral("<CamDisp0>\n<MH>0</MH>\n<MV>0</MV>\n<R>0</R>"), QStringLiteral("<CamDisp0>\n<MH>0</MH>\n<MV>0</MV>\n<R>1</R>"));
    // 20261007 ZJH 品种 1 位置 1 的目标模板 = 转 90° 之后的 D（训练图是变换后的图，BV Model.bmp 口径）：D 的参考点 (100, 355.5)
    // 转后在 (355.5, 539)——y = 539 在原图高 520 之外、转后图高 640 之内。位置 1 的对象模板只给品种 2：品种 1 拍位置 1 的对象时节点在变换之前
    // 就报「这个品种没有模板」（同一品种里制造「变换前失败」，不切品种——切品种会按该品种的 SearchData 重载结果槽）
    HalconCpp::HImage hoRotD;
    QString strErr;
    REQUIRE(bv::applyRotateMirror(scene({kD}), bv::BvRotation::R90, bv::BvMirror::None, &hoRotD, &strErr));
    const Block kRotD{kSceneW - (kD.nCol + kD.nW), kD.nRow, kD.nW, kD.nH, kD.nSeed};   // 20261007 ZJH 转后的块（行 = W−1−原列末、列 = 原行；宽高互换）
    const double dRotX = kDy;                                                         // 20261007 ZJH 转后参考点 x = 原 y
    const double dRotY = (kSceneW - 1) - kDx;                                         // 20261007 ZJH 转后参考点 y = W−1−原 x
    for (const char* szDir : {"WS0/Jobs/001/TargetModels/Pos0_M0", "WS0/Jobs/002/ObjectModels/Pos0_M0"}) {
        const QString strDir = fx.p(QString::fromUtf8(szDir));
        QDir().mkpath(strDir);
        hoRotD.WriteImage("bmp", 0, (strDir + QStringLiteral("/Model.bmp")).toUtf8().constData());
        writeBytes(strDir + QStringLiteral("/Model.xml"), modelXmlSized(kRotD, dRotX, dRotY, kSceneH, kSceneW));
    }
    // 20261007 ZJH 位置 2 的目标模板（只为让「目标工具有效」：FTGG 预检要每个目标位置都映射了目标节点；本例不拍它）
    fx.writeTemplate(QStringLiteral("WS0/Jobs/001/TargetModels/Pos1_M0"), kC, kCx, kCy);
    // 20261007 ZJH 同 P1-7 端到端：方式 7 装配期会拒、尺寸复核会按合成图拒——关掉
    replaceFirst(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<Aligner2Vs2Type>7"), QStringLiteral("<Aligner2Vs2Type>0"));
    replaceFirst(fx.p(QStringLiteral("Config.xml")), QStringLiteral("<CheckModeOnly>0</CheckModeOnly>"), QString());
    replaceFirst(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<CheckTargetAndObjectDis>1"), QStringLiteral("<CheckTargetAndObjectDis>0"));
    replaceFirst(fx.p(QStringLiteral("WS0/Jobs/002/Job.xml")), QStringLiteral("<CheckTargetAndObjectDis>1"), QStringLiteral("<CheckTargetAndObjectDis>0"));
    const QString strScene = fx.tmp.path() + QStringLiteral("/scene_m1");
    QDir().mkpath(strScene);
    scene({kD, kC}).WriteImage("png", 0, (strScene + QStringLiteral("/frame.png")).toUtf8().constData());   // 20261007 ZJH 相机原图 640×520
    Solution sol = Solution::makeEmpty(QStringLiteral("P2-4b M1"));
    QJsonObject camA;
    camA.insert(QStringLiteral("folder"), strScene);
    camA.insert(QStringLiteral("loop"), true);
    sol.cameras.insert(QStringLiteral("SimA"), camA);
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    AlignImportOutcome out;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError));
    FakePlc plc{FakePlc::Dialect::PcLink, 1024};
    REQUIRE_MESSAGE(plc.listen(&strErr), s8(strErr));
    {
        QJsonArray arr = sol.comm.value(QStringLiteral("channels")).toArray();   // 20261007 ZJH PLC 通道改接本机 FakePlc
        REQUIRE(arr.size() == 1);
        QJsonObject ch = arr.at(0).toObject();
        QJsonObject tr = ch.value(QStringLiteral("transport")).toObject();
        tr.insert(QStringLiteral("host"), QStringLiteral("127.0.0.1"));
        tr.insert(QStringLiteral("port"), static_cast<int>(plc.port()));
        ch.insert(QStringLiteral("transport"), tr);
        arr[0] = ch;
        sol.comm.insert(QStringLiteral("channels"), arr);
    }
    quartz::vision::SimCameraConfig camTemplate;
    camTemplate.nPoolBlocks = 16;
    SolutionAssembler assembler{registry()};
    AlignAssembler alignAsm;                       // 20261007 ZJH 声明在装配器之后：先析构（摘钩子）
    AlignEngineOptions eo;                         // 20261007 ZJH 节拍调短（生产不改）
    eo.nStartupDelayMs = 0;
    eo.nPollIdleMs = 5;
    eo.nAfterCommandMs = 1;
    eo.nWatchdogPeriodMs = 0;
    alignAsm.setEngineOptions(eo);
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), s8(strErr));
    REQUIRE_MESSAGE(alignAsm.build(sol, assembler, &strErr), s8(strErr));
    REQUIRE_MESSAGE(assembler.startAll(&strErr), s8(strErr));
    // ---- 20261007 ZJH ① 端口：请求品种 2（下标 1，位置 1 没有它的模板）——节点在变换之前就报未训练，图幅仍是变换后的 ----
    AssemblerPositionPort& port = alignAsm.port();
    {
        PosRequest rq = req(0, kStation0, quartz::app::kAlignImportTargetNode, 0, 0);
        rq.nProduct = 1;                                                          // 20261007 ZJH 品种 2：没有模板
        QVector<PosResult> vecRes;
        port.snapAndSearch({rq}, &vecRes, g_bNoStop, 3000, &strErr);              // 20261007 ZJH 定位失败（返回值看拿没拿到帧）
        REQUIRE(vecRes.size() == 1);
        CHECK(vecRes[0].eSnap == PosSnapStatus::Ok);
        CHECK_FALSE(vecRes[0].bOk);
        CHECK(vecRes[0].nImageWidth == kSceneH);                                  // 20261007 ZJH 转 90°：宽高互换
        CHECK(vecRes[0].nImageHeight == kSceneW);
        int nW = 0, nH = 0;
        REQUIRE(port.imageSize(QString::fromUtf8(kStation0), &nW, &nH, g_bNoStop, &strErr));
        CHECK(nW == kSceneH);                                                     // 20261007 ZJH 缓存记的也是互换后的
        CHECK(nH == kSceneW);
        // 20261007 ZJH 端口兜底：节点不报图幅（这里把图幅键名关掉 = 端口不看节点报的）时，按定位节点的旋转参数对帧宽高互换后再用、再记缓存
        const quartz::app::AlignPortOptions optsBefore = port.options();                       // 20261007 ZJH 原选项（用完恢复）
        quartz::app::AlignPortOptions optsNoSize = optsBefore;
        optsNoSize.keys.strImageWidth.clear();                                    // 20261007 ZJH 不看节点报的宽
        optsNoSize.keys.strImageHeight.clear();                                   // 20261007 ZJH 不看节点报的高
        port.setOptions(optsNoSize);
        QVector<PosResult> vecRes2;
        port.snapAndSearch({rq}, &vecRes2, g_bNoStop, 3000, &strErr);
        REQUIRE(vecRes2.size() == 1);
        CHECK(vecRes2[0].eSnap == PosSnapStatus::Ok);
        CHECK(vecRes2[0].nImageWidth == kSceneH);                                 // 20261007 ZJH 帧是 640×520，转 90°：互换
        CHECK(vecRes2[0].nImageHeight == kSceneW);
        port.setOptions(optsBefore);                                              // 20261007 ZJH 恢复
    }
    // ---- 20261007 ZJH ② 引擎：品种 1 拍目标找到转后的 D → 同一品种拍位置 1 的对象（节点变换前失败）→ FTGG 回读目标像点 ----
    REQUIRE_MESSAGE(alignAsm.start(&strErr), s8(strErr));
    quartz::align::AlignEngine* pEngine = alignAsm.engine(QStringLiteral("WS0"));
    REQUIRE(pEngine != nullptr);
    const auto fnCommand = [&](int nCode, std::array<int, 5> anP) {
        const quint64 nBefore = pEngine->status().nCommandCount;   // 20261007 ZJH 发之前的指令数
        const std::int32_t nR = plcCommand(plc, nCode, anP);        // 20261007 ZJH 发并等回复
        QElapsedTimer tw;
        tw.start();
        // 20261007 ZJH 等快照跟上（最多 2 s）
        while (pEngine->status().nCommandCount <= nBefore && tw.elapsed() < 2000) QThread::msleep(2);
        return nR;
    };
    REQUIRE(fnCommand(5, {1, 0, 0, 0, 0}) == 0);                   // 20261007 ZJH FSPC 切到品种 1
    {
        const std::int32_t nR = fnCommand(20, {1, 0, 0, 0, 0});     // 20261007 ZJH FTGT 位置 1
        INFO("FTGT：", s8(pEngine->status().strLastError));
        REQUIRE(nR == 0);
    }
    AlignEngineStatus st = pEngine->status();
    REQUIRE(st.vecTarget.size() == 2);
    CHECK(std::abs(st.vecTarget[0].dX - dRotX) <= kPosTol);         // 20261007 ZJH 转后坐标
    CHECK(std::abs(st.vecTarget[0].dY - dRotY) <= kPosTol);
    CHECK(fnCommand(25, {1, 0, 0, 0, 0}) != 0);                    // 20261007 ZJH FOBJ 位置 1：品种 1 没有对象模板，节点变换前报未训练（拿到了帧，引擎记下这一帧的图幅）
    CHECK(pEngine->status().eLastError == AlignErrCode::ObjectSearchToolInvalid);
    // 20261007 ZJH FTGG 位置 1：像点 y = 539 > 原图高 520——引擎记的若是原图图幅就判「超出图像」；变换后的图幅 520×640 则在图内
    {
        const std::int32_t nR = fnCommand(23, {1, 0, 0, 0, 0});
        st = pEngine->status();
        INFO("FTGG：", s8(st.strLastError));
        CHECK(nR == 0);
        CHECK(st.eLastError != AlignErrCode::TargetImageSizeWarn);
    }
    alignAsm.stop();
    assembler.stopAll();
}

TEST_CASE("P2-4b 评审 Minor 3 位置端口还没拍过：图像尺寸问相机的 Width / Height（假相机插件 96×72），登记的定位节点转了 90 度就互换；"
          "quarterTurned 认的 90 / 270 与 BV 粗定位节点的取值表一致") {
    // 20261007 ZJH 端口按字面 "90" / "270" 认（10应用 不依赖插件的取值表），这里钉住两边一致
    CHECK(bv::rotationParamValues().at(1) == QStringLiteral("90"));
    CHECK(bv::rotationParamValues().at(3) == QStringLiteral("270"));
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;
    replaceFirst(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<CamDisp0>\n<MH>0</MH>\n<MV>0</MV>\n<R>0</R>"),
                 QStringLiteral("<CamDisp0>\n<MH>0</MH>\n<MV>0</MV>\n<R>1</R>"));   // 20261007 ZJH 位置 1 转 90°（位置 2 共用相机，按 BV 沿用）
    replaceFirst(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<Aligner2Vs2Type>7"), QStringLiteral("<Aligner2Vs2Type>0"));   // 20261007 ZJH 方式 7 装配期会拒
    quartz::vision::CameraPluginHost camHost;                                       // 20261007 ZJH 假相机插件（答得出 Width / Height）
    REQUIRE(camHost.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/cameras")) >= 1);
    REQUIRE(camHost.brands().contains(QStringLiteral("Fake")));
    Solution sol = Solution::makeEmpty(QStringLiteral("P2-4b Minor 3"));
    QJsonObject feat;
    feat.insert(QStringLiteral("Width"), 96);                                        // 20261007 ZJH 非方图
    feat.insert(QStringLiteral("Height"), 72);
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), QStringLiteral("Fake"));
    cam.insert(QStringLiteral("features"), feat);
    sol.cameras.insert(QStringLiteral("FakeA"), cam);
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("FakeA"));
    AlignImportOutcome out;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError));
    QString strErr;
    FakePlc plc{FakePlc::Dialect::PcLink, 1024};
    REQUIRE_MESSAGE(plc.listen(&strErr), s8(strErr));
    {
        QJsonArray arr = sol.comm.value(QStringLiteral("channels")).toArray();   // 20261007 ZJH PLC 通道改接本机 FakePlc（装配期要连得上）
        REQUIRE(arr.size() == 1);
        QJsonObject ch = arr.at(0).toObject();
        QJsonObject tr = ch.value(QStringLiteral("transport")).toObject();
        tr.insert(QStringLiteral("host"), QStringLiteral("127.0.0.1"));
        tr.insert(QStringLiteral("port"), static_cast<int>(plc.port()));
        ch.insert(QStringLiteral("transport"), tr);
        arr[0] = ch;
        sol.comm.insert(QStringLiteral("channels"), arr);
    }
    quartz::vision::SimCameraConfig camTemplate;                                    // 20261007 ZJH 插件相机用不到，满足签名
    SolutionAssembler assembler(registry(), &camHost);
    AlignAssembler alignAsm;                                                        // 20261007 ZJH 声明在装配器之后：先析构
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), s8(strErr));
    REQUIRE_MESSAGE(alignAsm.build(sol, assembler, &strErr), s8(strErr));
    REQUIRE_MESSAGE(assembler.startAll(&strErr), s8(strErr));
    AssemblerPositionPort& port = alignAsm.port();
    for (const char* szStation : {kStation0, kStation1}) {
        CAPTURE(szStation);
        int nW = 0, nH = 0;
        REQUIRE_MESSAGE(port.imageSize(QString::fromUtf8(szStation), &nW, &nH, g_bNoStop, &strErr), s8(strErr));   // 20261007 ZJH 没拍过：问相机
        CHECK(nW == 72);                                                            // 20261007 ZJH 互换
        CHECK(nH == 96);
    }
    alignAsm.stop();
    assembler.stopAll();
}

TEST_CASE("P1-5b 失败什么都不动：位置的模板全不可用、运行数据落盘失败、目录不对——方案、运行数据、资产都与导入前一样") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    // ---- 20261006 ZJH ① 位置 2 的模板一个都不可用（301 + 坏掉的 Model.xml）：整次导入失败 ----
    {
        Fixture fx;
        writeBytes(fx.p(QStringLiteral("WS0/Jobs/001/ObjectModels/Pos1_M0/Model.xml")), QByteArrayLiteral("<Config><ToolType>101</ToolType></Config>"));
        Solution sol = baseSolution();
        sol.clearDirty();
        const QJsonObject before = sol.toJson();
        const QMap<QString, QByteArray> treeBefore = treeOf(root.recipes());   // 20261006 ZJH 评审 m12：连目录一起比
        AlignImportOutcome out;
        CHECK_FALSE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out));
        INFO("原因：", s8(out.strError));
        CHECK_FALSE(out.bOk);
        CHECK(out.strError.contains(QStringLiteral("位置 2")));
        CHECK(sol.toJson() == before);
        CHECK_FALSE(sol.isDirty());
        CHECK_FALSE(QFileInfo::exists(root.recipes() + QStringLiteral("/align")));
        CHECK(treeOf(root.recipes()) == treeBefore);   // 20261006 ZJH 评审 m12：旁路建出来的 assets 空目录也不留
    }
    // ---- 20261006 ZJH ② 运行数据落盘失败（recipes/align 是个文件）：已放好的资产退回、原来的资产原样 ----
    {
        Fixture fx;
        const QString strAsset = root.recipes() + QStringLiteral("/assets/WS0-位置1/目标Mark_M0.ref.bmp");   // i18n: skip
        writeBytes(strAsset, QByteArrayLiteral("old asset"));          // 20261006 ZJH 上一次导入留下的旧资产（旧命名）
        writeBytes(root.recipes() + QStringLiteral("/align"), QByteArrayLiteral("not a dir"));   // 20261006 ZJH 让 commit 建不了目录
        const QMap<QString, QByteArray> treeBefore = treeOf(root.recipes());   // 20261006 ZJH 评审 m12：整个 recipes 连目录一起比
        Solution sol = baseSolution();
        sol.clearDirty();
        const QJsonObject before = sol.toJson();
        AlignImportOutcome out;
        CHECK_FALSE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out));
        INFO("原因：", s8(out.strError));
        CHECK(out.strError.contains(QStringLiteral("运行数据落盘失败")));
        CHECK(sol.toJson() == before);
        CHECK_FALSE(sol.isDirty());
        CHECK(treeOf(root.recipes()) == treeBefore);   // 20261006 ZJH 旧资产原样、新资产没留下、旁路没留下、为新资产建的 WS0-位置2 目录也删了
        CHECK(fileBytes(strAsset) == QByteArrayLiteral("old asset"));
        QFile::remove(root.recipes() + QStringLiteral("/align"));
    }
    // ---- 20261006 ZJH ⑤ 评审 m8：正式位置上已有同名资产、内容却与名字里的摘要不符（被手工改过）：不覆盖、整次失败、什么都不动 ----
    {
        Fixture fx;
        const QString strAsset = root.recipes() + QStringLiteral("/assets/WS0-位置1/目标Mark_M0_%1.ref.bmp")
                                     .arg(md5Hex12(fx.p(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M0/Model.bmp"))));   // i18n: skip
        writeBytes(strAsset, QByteArrayLiteral("tampered"));          // 20261006 ZJH 名字对、内容不对
        const QMap<QString, QByteArray> treeBefore = treeOf(root.recipes());
        Solution sol = baseSolution();
        const QJsonObject before = sol.toJson();
        AlignImportOutcome out;
        CHECK_FALSE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out));
        INFO("原因：", s8(out.strError));
        CHECK(out.strError.contains(QStringLiteral("摘要")));
        CHECK(sol.toJson() == before);
        CHECK(treeOf(root.recipes()) == treeBefore);
        QDir(root.recipes() + QStringLiteral("/assets")).removeRecursively();   // 20261006 ZJH 收拾
    }
    // ---- 20261006 ZJH ③ 目录不对：导入器报错，报告里有原因 ----
    {
        Solution sol = baseSolution();
        const QJsonObject before = sol.toJson();
        AlignImportOutcome out;
        CHECK_FALSE(importBvAlign(root.tmp.path() + QStringLiteral("/nope"), opt, registry(), &sol, nullptr, &out));
        CHECK_FALSE(out.strError.isEmpty());
        CHECK(sol.toJson() == before);
    }
    // ---- 20261006 ZJH ④ 指定的相机已经喂给别的（非位置）工位：拒（R-019 补，装配期同一条规则），什么都不动 ----
    {
        Fixture fx;
        AlignImportOptions optShared;
        optShared.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("CamX"));   // 20261006 ZJH 检测1 用着它
        Solution sol = baseSolution();
        const QJsonObject before = sol.toJson();
        AlignImportOutcome out;
        CHECK_FALSE(importBvAlign(fx.strRoot, optShared, registry(), &sol, nullptr, &out));
        CHECK(out.strError.contains(QStringLiteral("CamX")));
        CHECK(sol.toJson() == before);
        CHECK_FALSE(QFileInfo::exists(root.recipes() + QStringLiteral("/align/WS0")));
    }
}

TEST_CASE("P1-5b 相机：没给映射时按 BV DeviceID 的序列号建海康相机，序列号相同的复用方案里已有的相机") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;   // 20261006 ZJH 夹具 CamParam0 的 DeviceID = FIXTURE-CAM(SN000)
    {
        Solution sol = Solution::makeEmpty(QStringLiteral("P1-5b"));
        AlignImportOutcome out;
        REQUIRE_MESSAGE(importBvAlign(fx.strRoot, AlignImportOptions(), registry(), &sol, nullptr, &out), s8(out.strError));
        const QJsonObject cam = sol.cameras.value(QStringLiteral("BvCam_SN000")).toObject();
        CHECK(cam.value(QStringLiteral("brand")).toString() == QStringLiteral("Hik"));
        CHECK(cam.value(QStringLiteral("serial")).toString() == QStringLiteral("SN000"));
        CHECK(sol.station(QString::fromUtf8(kStation0))->lstCameras == QStringList{QStringLiteral("BvCam_SN000")});
        CHECK(warnHas(out, QStringLiteral("MV-")));   // 20261006 ZJH 型号不是海康前缀：提示核对
    }
    {
        Solution sol = Solution::makeEmpty(QStringLiteral("P1-5b"));
        QJsonObject mine;
        mine.insert(QStringLiteral("brand"), QStringLiteral("Hik"));
        mine.insert(QStringLiteral("serial"), QStringLiteral("SN000"));
        sol.cameras.insert(QStringLiteral("Cam1"), mine);   // 20261006 ZJH 方案里已经有这台相机
        AlignImportOutcome out;
        REQUIRE_MESSAGE(importBvAlign(fx.strRoot, AlignImportOptions(), registry(), &sol, nullptr, &out), s8(out.strError));
        CHECK(sol.station(QString::fromUtf8(kStation0))->lstCameras == QStringList{QStringLiteral("Cam1")});
        CHECK_FALSE(sol.cameras.contains(QStringLiteral("BvCam_SN000")));
    }
}

// ============================================================================
// 20261006 ZJH P1-5b / P1-6b 评审修正
// ============================================================================

TEST_CASE("P1-5b 评审 M2 重导入只删导入生成的位置工位：用户自建、被旧 align 段引用的工位保留并点名；生成的工位带 bvGenerated；组合根不记审计（m7）") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    AuditCapture audit;   // 20261006 ZJH 评审 m7：抓审计行
    Fixture fx;
    Solution sol = baseSolution();
    // 20261006 ZJH 用户自建的工位「我的位置」（不带 bvGenerated），旧 align 段的位置 1 引用它
    StationDef mine;
    mine.strName = QStringLiteral("我的位置");   // i18n: skip
    mine.lstCameras << QStringLiteral("CamU");
    FlowNode nodeLoc;
    nodeLoc.strName = QStringLiteral("定位");   // i18n: skip
    nodeLoc.strType = QStringLiteral("Template");
    mine.flow.nodes.push_back(nodeLoc);
    sol.stations.push_back(mine);
    // 20261006 ZJH 上一次导入生成、这次不再生成的位置工位（带 bvGenerated），旧 align 段的位置 2 引用它
    StationDef oldGen = mine;
    oldGen.strName = QStringLiteral("WS0-位置9");   // i18n: skip
    oldGen.lstCameras = QStringList{QStringLiteral("CamOld")};
    oldGen.extra.insert(QStringLiteral("bvGenerated"), true);
    sol.stations.push_back(oldGen);
    AlignConfig cfgOld;   // 20261006 ZJH 旧 align 段
    AlignWorkstationConfig wsOld;
    wsOld.strName = QStringLiteral("WS0");
    wsOld.nPositionNum = 2;
    wsOld.comm.strChannel = QStringLiteral("bv_plc1");
    AlignPositionConfig p0;
    p0.nIndex = 0;
    p0.strStation = mine.strName;
    p0.target.strNode = nodeLoc.strName;
    AlignPositionConfig p1;
    p1.nIndex = 1;
    p1.strStation = oldGen.strName;
    p1.object.strNode = nodeLoc.strName;
    wsOld.vecPositions = {p0, p1};
    cfgOld.vecWorkstations.push_back(wsOld);
    sol.align = cfgOld.toJson();
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    AlignImportOutcome out;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError + QStringLiteral("\n") + out.report.toText()));
    INFO("告警：", s8(out.lstWarnings.join(QLatin1Char('\n'))));
    CHECK(sol.station(QStringLiteral("我的位置")) != nullptr);   // 20261006 ZJH 用户自建的工位保留（只是对位不再用它）
    CHECK(warnHas(out, QStringLiteral("我的位置")));               // 20261006 ZJH 并点名
    CHECK(sol.station(QStringLiteral("WS0-位置9")) == nullptr);   // 20261006 ZJH 导入生成、这次不再生成的：删
    CHECK(sol.station(QStringLiteral("检测1")) != nullptr);       // 20261006 ZJH 与对位无关的工位原样
    // 20261006 ZJH 生成的位置工位带标记（下一次重导入据此判断能不能删）
    for (const char* sz : {kStation0, kStation1}) {
        const StationDef* pSt = sol.station(QString::fromUtf8(sz));
        REQUIRE(pSt != nullptr);
        CHECK(pSt->extra.value(QStringLiteral("bvGenerated")).toBool());
    }
    // 20261006 ZJH 标记随方案往返（存盘再读回还在）
    Solution probe;
    QString strErr;
    REQUIRE_MESSAGE(probe.fromJson(sol.toJson(), &strErr), s8(strErr));
    REQUIRE(probe.station(QString::fromUtf8(kStation0)) != nullptr);
    CHECK(probe.station(QString::fromUtf8(kStation0))->extra.value(QStringLiteral("bvGenerated")).toBool());
    // 20261006 ZJH 评审 m7：导入的审计由界面模型记一条（「导入 BetterVision」），组合根 importBvAlign 不再另记
    CHECK(audit.auditLinesAbout(QStringLiteral("导入 BV 对位配置")) == 0);
}

TEST_CASE("P1-5b 评审 m4 标定模板 0 不可用：标定类整类按不可用（FCLB 只用模板 0，候补帮不上）——不建标定节点、点名；位置只剩标定候补可用时整次导入失败") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    const QByteArray baBroken = QByteArrayLiteral("<Config><ToolType>101</ToolType></Config>");   // 20261006 ZJH 缺键的 Model.xml（读不了 = 不可用）
    // ---- 20261006 ZJH ① 位置 1：标定模板 0 坏、候补 1 好，目标模板照常 → 导入成功；位置 1 不建标定节点、标定映射留空、告警点名 ----
    {
        Fixture fx;
        writeBytes(fx.p(QStringLiteral("WS0/JobCalibs/001/CalibModels/Pos0_M0/Model.xml")), baBroken);
        fx.writeTemplate(QStringLiteral("WS0/JobCalibs/001/CalibModels/Pos0_M1"), kA, kAx, kAy);   // 20261006 ZJH 候补 1 可用
        Solution sol = baseSolution();
        AlignImportOutcome out;
        REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError + QStringLiteral("\n") + out.report.toText()));
        INFO("告警：", s8(out.lstWarnings.join(QLatin1Char('\n'))));
        CHECK(nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportCalibNode)) == nullptr);   // 20261006 ZJH 不建（建了 FCLB 永远失败）
        CHECK(nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportTargetNode)) != nullptr);  // 20261006 ZJH 目标照常
        AlignConfig cfg;
        QString strErr;
        REQUIRE_MESSAGE(AlignConfig::fromJson(sol.align, &cfg, &strErr), s8(strErr));
        REQUIRE(cfg.vecWorkstations.size() == 1);
        const AlignPositionConfig* pPos0 = cfg.vecWorkstations[0].position(0);
        REQUIRE(pPos0 != nullptr);
        CHECK(pPos0->calib.strNode.isEmpty());
        CHECK(warnHas(out, QStringLiteral("标定模板 0")));
        CHECK(warnHas(out, QStringLiteral("FCLB")));
    }
    // ---- 20261006 ZJH ② 位置 2 只剩标定模板（0 坏、1 好）：目标模板 301 不可用、对象模板删掉 → 这个位置什么都拍不了，整次失败、点名位置 2 ----
    {
        Fixture fx;
        QDir(fx.p(QStringLiteral("WS0/Jobs/001/ObjectModels/Pos1_M0"))).removeRecursively();
        writeBytes(fx.p(QStringLiteral("WS0/JobCalibs/001/CalibModels/Pos1_M0/Model.xml")), baBroken);
        fx.writeTemplate(QStringLiteral("WS0/JobCalibs/001/CalibModels/Pos1_M1"), kC, kCx, kCy);
        Solution sol = baseSolution();
        const QJsonObject before = sol.toJson();
        const QMap<QString, QByteArray> treeBefore = treeOf(root.recipes());
        AlignImportOutcome out;
        CHECK_FALSE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out));
        INFO("原因：", s8(out.strError));
        CHECK(out.strError.contains(QStringLiteral("位置 2")));
        CHECK(sol.toJson() == before);
        CHECK(treeOf(root.recipes()) == treeBefore);
    }
}

TEST_CASE("P2-3 评审 m8 虚拟对象模板 0 缺失而候补可用：按标定类口径整类不收（虚拟对象示教只用模板 0，候补帮不上）——不建虚拟对象节点、"
          "位置映射留空、报告点名；模板 0 在时照建") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));   // 20261007 ZJH 训练模板要 HALCON
    RootGuard root;                                          // 20261007 ZJH 临时 recipes 根
    AlignImportOptions opt;                                  // 20261007 ZJH 导入选项
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));   // 20261007 ZJH 位置 1 用模拟相机
    const QString strVirtNode = QString::fromUtf8(quartz::app::kAlignImportVirtualObjectNode);   // 20261007 ZJH 虚拟对象节点名
    // 20261007 ZJH 模板 0 缺 / 在两种
    for (bool bHaveM0 : {false, true}) {
        INFO("模板 0 在：", bHaveM0);
        Fixture fx;                                          // 20261007 ZJH 夹具副本
        // 20261007 ZJH 位置 1 的虚拟对象模板：只有候补 1（或模板 0 + 候补 1）
        fx.writeTemplate(QStringLiteral("WS0/Jobs/001/VirtualObjectModels/Pos0_M1"), kB, kBx, kBy);
        // 20261007 ZJH 模板 0 在的那一轮再写模板 0
        if (bHaveM0) {
            fx.writeTemplate(QStringLiteral("WS0/Jobs/001/VirtualObjectModels/Pos0_M0"), kA, kAx, kAy);
        }
        Solution sol = baseSolution();                       // 20261007 ZJH 导入前的方案
        AlignImportOutcome out;                              // 20261007 ZJH 导入结果
        REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError + QStringLiteral("\n") + out.report.toText()));
        INFO("告警：", s8(out.lstWarnings.join(QLatin1Char('\n'))));
        AlignConfig cfg;                                     // 20261007 ZJH 导入后的 align 段
        QString strErr;                                      // 20261007 ZJH 解析失败原因
        REQUIRE_MESSAGE(AlignConfig::fromJson(sol.align, &cfg, &strErr), s8(strErr));
        REQUIRE(cfg.vecWorkstations.size() == 1);
        const AlignPositionConfig* pPos0 = cfg.vecWorkstations[0].position(0);   // 20261007 ZJH 位置 1 的映射
        REQUIRE(pPos0 != nullptr);
        // 20261007 ZJH 按模板 0 在不在分别核
        if (bHaveM0) {
            CHECK(nodeOf(sol, kStation0, strVirtNode) != nullptr);   // 20261007 ZJH 模板 0 在：照建
            CHECK(pPos0->virtualObject.strNode == strVirtNode);
        } else {
            CHECK(nodeOf(sol, kStation0, strVirtNode) == nullptr);   // 20261007 ZJH 不建（建了示教永远拍不成，修前留空槽靠候补）
            CHECK(pPos0->virtualObject.strNode.isEmpty());
            CHECK(warnHas(out, QStringLiteral("虚拟对象模板 0")));   // 20261007 ZJH 点名
            CHECK(nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportTargetNode)) != nullptr);   // 20261007 ZJH 目标照常
        }
    }
}

TEST_CASE("P1-7 旧数据迁移：品种 extra 的 bvTemplatesNotLoaded 与品种表顶层的 bvTemplatesNotLoadedDefault 读到即丢、存盘不再写；"
          "导入后加大品种数，新品种不带任何登记（D-098 撤销）") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;
    Solution sol = baseSolution();
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    AlignImportOutcome out;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError));
    AlignConfig cfg;
    QString strErr;
    REQUIRE_MESSAGE(AlignConfig::fromJson(sol.align, &cfg, &strErr), s8(strErr));
    REQUIRE(cfg.vecWorkstations.size() == 1);
    const QString strDir = AlignDataStore::dirFor(root.recipes(), QStringLiteral("WS0"));   // 20261006 ZJH 运行数据目录
    // ---- 20261006 ZJH ① 旧数据：把 P1-5b 写的两种登记塞进品种表（模拟老版本导入过的现场数据）----
    {
        AlignProductTable t;                                             // 20261006 ZJH 读盘上的品种表
        {
            AlignDataStore store(strDir, cfg.vecWorkstations[0].storeShape());
            REQUIRE_MESSAGE(store.load(&strErr), s8(strErr));
            REQUIRE(store.products());
            t = *store.products();
        }
        QJsonObject oLegacy = t.toJson();                                // 20261006 ZJH 整份 JSON
        QJsonArray arrProducts = oLegacy.value(QStringLiteral("products")).toArray();
        REQUIRE(arrProducts.size() == 3);
        QJsonObject p1 = arrProducts.at(1).toObject();
        p1.insert(QLatin1String(kAlignLegacyTplNotLoadedKey), QJsonObject{{QStringLiteral("source"), 0}, {QStringLiteral("target"), QJsonArray{0}}});
        arrProducts[1] = p1;
        oLegacy.insert(QStringLiteral("products"), arrProducts);
        oLegacy.insert(QLatin1String(kAlignLegacyTplNotLoadedDefaultKey), QJsonObject{{QStringLiteral("source"), 0}, {QStringLiteral("calib"), QJsonArray{0}}});
        // 20261006 ZJH 读回：两个键都被丢掉
        AlignProductTable tRead;
        REQUIRE_MESSAGE(AlignProductTable::fromJson(oLegacy, &tRead, &strErr), s8(strErr));
        CHECK_FALSE(tRead.vecProducts[1].extra.contains(QLatin1String(kAlignLegacyTplNotLoadedKey)));
        CHECK_FALSE(tRead.extra.contains(QLatin1String(kAlignLegacyTplNotLoadedDefaultKey)));
        // 20261006 ZJH 写出：也就不再有
        const QJsonObject oWritten = tRead.toJson();
        CHECK_FALSE(oWritten.contains(QLatin1String(kAlignLegacyTplNotLoadedDefaultKey)));
        CHECK_FALSE(oWritten.value(QStringLiteral("products")).toArray().at(1).toObject().contains(QLatin1String(kAlignLegacyTplNotLoadedKey)));
    }
    // ---- 20261006 ZJH ② 导入后结构页把品种数调大（AlignWiring::ensureProductCounts / 引擎 start 都走 ensureProductCount）：新品种不带登记 ----
    AlignDataStore store(strDir, cfg.vecWorkstations[0].storeShape());
    REQUIRE_MESSAGE(store.load(&strErr), s8(strErr));
    REQUIRE(store.productCount() == 3);
    REQUIRE_MESSAGE(store.ensureProductCount(5, &strErr), s8(strErr));
    const std::shared_ptr<const AlignProductTable> pTable = store.products();
    REQUIRE(pTable);
    REQUIRE(pTable->vecProducts.size() == 5);
    for (const AlignProduct& product : pTable->vecProducts) CHECK_FALSE(product.extra.contains(QLatin1String(kAlignLegacyTplNotLoadedKey)));
}

// ============================================================================
// 20261006 ZJH 端到端：位置端口 ↔ 导入生成的位置工位 ↔ BV 粗定位节点
// ============================================================================

namespace {

// 20261007 ZJH P2-4a 卡尺精定位工具的手写 Model.xml（tests_data/bv_import/tools/<类型>/Model.xml）
QByteArray toolModelXml(int nToolType) {
    QDir dir(QCoreApplication::applicationDirPath());                                   // 20261007 ZJH 从可执行文件目录往上找
    for (int i = 0; i < 8; ++i) {
        const QString strTry = dir.absoluteFilePath(QStringLiteral("tests_data/bv_import/tools/%1/Model.xml").arg(nToolType));   // 20261007 ZJH 候选
        if (QFileInfo::exists(strTry)) return fileBytes(strTry);                        // 20261007 ZJH 找到
        if (!dir.cdUp()) break;                                                         // 20261007 ZJH 到顶
    }
    FAIL("找不到 tests_data/bv_import/tools");
    return QByteArray();
}

// 20261007 ZJH 矩形产品场景（tools 夹具的几何）：640×480、背景 40、产品 (200,150)-(440,330) 亮 200、内部离边 22 px 起是纹理（检查模板训练框在纹理里）
HalconCpp::HImage toolScene() {
    constexpr int kW = 640, kH = 480;                                                   // 20261007 ZJH 图幅
    std::vector<unsigned char> vec(static_cast<size_t>(kW) * kH, 40);                  // 20261007 ZJH 背景
    Lcg g{77u};                                                                         // 20261007 ZJH 纹理种子
    for (int r = 150; r < 330; ++r) {
        for (int c = 200; c < 440; ++c) {
            const bool bTex = r >= 172 && r < 308 && c >= 222 && c < 418;               // 20261007 ZJH 纹理区
            vec[static_cast<size_t>(r) * kW + static_cast<size_t>(c)] = static_cast<unsigned char>(bTex ? std::clamp(150 + g.noise(80), 0, 255) : 200);
        }
    }
    HalconCpp::HImage img;                                                              // 20261007 ZJH 图
    img.GenImage1("byte", kW, kH, vec.data());                                          // 20261007 ZJH 拷贝缓冲
    return img;                                                                         // 20261007 ZJH 交回（不平滑：边缘像素对齐，导入只训练不搜）
}

// 20261007 ZJH 把夹具里一个模板目录换成 tools 夹具的某种工具（Model.xml 原样、Model.bmp 合成）
void writeToolTemplate(const Fixture& fx, const QString& strRel, int nToolType) {
    QDir().mkpath(fx.p(strRel));
    toolScene().WriteImage("bmp", 0, (fx.p(strRel) + QStringLiteral("/Model.bmp")).toUtf8().constData());
    writeBytes(fx.p(strRel + QStringLiteral("/Model.xml")), toolModelXml(nToolType));
    // 20261007 ZJH P2-4a 评审 A5：夹具 105 开着区域检查模板——BV 存盘时另有 Model1.pts（sv 私有格式，Quartz 不读、照样由 Model.bmp 重训，但要求它在）
    if (nToolType == 105) writeBytes(fx.p(strRel + QStringLiteral("/Model1.pts")), QByteArrayLiteral("sv"));
}

}  // namespace

TEST_CASE("P2-4a S-TL-03 导入 103 / 102 / 105：工具类型与精定位段进节点参数（顶层、候补、品种模板），训练图同 101 拷成资产并重训；"
          "方式 7 的品种用 103 / 105 时不再告警、装配放行；位置换回 101 时告警并点名；301 仍不导入") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;
    // ---- 20261007 ZJH 目标位置 1：模板 0 = 103、候补 1 = 102；对象位置 2：模板 0 = 105（模式 1：四角 aux0..aux3）----
    writeToolTemplate(fx, QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M0"), 103);
    writeToolTemplate(fx, QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M1"), 102);
    writeToolTemplate(fx, QStringLiteral("WS0/Jobs/001/ObjectModels/Pos1_M0"), 105);
    Solution sol = Solution::makeEmpty(QStringLiteral("P2-4a"));
    QJsonObject camA;                                                                   // 20261007 ZJH 模拟相机（只为装配期有相机）
    camA.insert(QStringLiteral("folder"), fx.strScene);
    sol.cameras.insert(QStringLiteral("SimA"), camA);
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    AlignImportOutcome out;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError));
    for (const QString& s : out.lstWarnings) INFO(s8(s));
    CHECK_FALSE(warnHas(out, QStringLiteral("aux0..aux1")));                            // 20261007 ZJH 方式 7 要的 aux0 / aux1 这两种工具都出：不告警
    CHECK_FALSE(warnHas(out, QStringLiteral("工具类型 103")));                          // 20261007 ZJH 不再按「只复刻 101」拒
    CHECK(warnHas(out, QStringLiteral("工具类型 301")));                                // 20261007 ZJH 301 仍不导入（P3 以后）
    // ---- 20261007 ZJH 节点参数：顶层 / 候补 / 品种模板都带工具类型与精定位段（与直接读 Model.xml 的结果逐字相同）----
    const auto fnFine = [](int nType) {                                                 // 20261007 ZJH 夹具读出来的精定位文本
        bv::BvRoughTemplate t;
        QString strErr;
        REQUIRE_MESSAGE(bv::parseModelXml(toolModelXml(nType), &t, nullptr, nullptr, &strErr), s8(strErr));
        return t.strFine;
    };
    const FlowNode* pTgt = nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportTargetNode));
    const FlowNode* pObj = nodeOf(sol, kStation1, QString::fromUtf8(quartz::app::kAlignImportObjectNode));
    REQUIRE(pTgt != nullptr);
    REQUIRE(pObj != nullptr);
    CHECK(pTgt->params.value(QStringLiteral("toolType")).toString() == QStringLiteral("103"));
    CHECK(pTgt->params.value(QStringLiteral("fine")).toString() == fnFine(103));
    const QJsonArray arrCand = QJsonDocument::fromJson(pTgt->params.value(QStringLiteral("candidates")).toString().toUtf8()).array();
    REQUIRE(!arrCand.isEmpty());
    CHECK(arrCand.at(0).toObject().value(QStringLiteral("toolType")).toString() == QStringLiteral("102"));
    CHECK(arrCand.at(0).toObject().value(QStringLiteral("fine")).toString() == fnFine(102));
    const QJsonObject oProd0 = productsOf(*pTgt).value(QStringLiteral("0")).toObject();    // 20261007 ZJH 品种 1 的模板集
    CHECK(oProd0.value(QStringLiteral("toolType")).toString() == QStringLiteral("103"));
    CHECK(oProd0.value(QStringLiteral("fine")).toString() == fnFine(103));
    CHECK(pObj->params.value(QStringLiteral("toolType")).toString() == QStringLiteral("105"));
    CHECK(pObj->params.value(QStringLiteral("fine")).toString() == fnFine(105));
    CHECK(pTgt->params.value(QStringLiteral("refImage")).toString().endsWith(QStringLiteral(".ref.bmp")));   // 20261007 ZJH 训练图同 101 拷成资产
    // 20261007 ZJH 能力（装配期口径）：目标 = 103 ∩ 102 = aux0 | aux1；对象 = 105 模式 1 = aux0..aux3
    //（20261007 ZJH P2-4a 评审 M1：候补按夹具品种 1 的设置给——目标候补开着、候补 1 / 2 有效；对象候补关着）
    int nMask = -1;
    QString strDesc;
    REQUIRE(bv::auxCapabilityOfNodeParams(pTgt->params.toMap(), 0, (1 << 1) | (1 << 2), &nMask, &strDesc));
    CHECK(nMask == 0x3);
    CHECK(strDesc.contains(QStringLiteral("102")));                                     // 20261007 ZJH 候补 1 进了交集
    REQUIRE(bv::auxCapabilityOfNodeParams(pObj->params.toMap(), 0, 0, &nMask, &strDesc));
    CHECK(nMask == 0xF);
    // ---- 20261007 ZJH 装配：夹具品种 1 是 2v2 方式 7——103 / 105 出得了 aux0 / aux1，放行（101 时这里点名拒绝，见下一条用例）----
    FakePlc plc{FakePlc::Dialect::PcLink, 1024};                                        // 20261007 ZJH 只为通道连得上
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), s8(strErr));
    QJsonArray arr = sol.comm.value(QStringLiteral("channels")).toArray();
    REQUIRE(arr.size() == 1);
    QJsonObject ch = arr.at(0).toObject();
    QJsonObject tr = ch.value(QStringLiteral("transport")).toObject();
    tr.insert(QStringLiteral("host"), QStringLiteral("127.0.0.1"));
    tr.insert(QStringLiteral("port"), static_cast<int>(plc.port()));
    ch.insert(QStringLiteral("transport"), tr);
    arr[0] = ch;
    sol.comm.insert(QStringLiteral("channels"), arr);
    quartz::vision::SimCameraConfig camTemplate;
    camTemplate.nPoolBlocks = 16;
    SolutionAssembler assembler{registry()};
    AlignAssembler alignAsm;                                                            // 20261007 ZJH 声明在装配器之后：先析构
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), s8(strErr));
    CHECK_MESSAGE(alignAsm.build(sol, assembler, &strErr), s8(strErr));
    alignAsm.discard();
    // ---- 20261007 ZJH 目标位置 1 换回 101（候补 1 仍 102）：交集只剩 aux0——导入告警并点名位置、节点、工具类型 ----
    fx.writeTemplate(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M0"), kA, kAx, kAy);
    AlignImportOutcome out2;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out2), s8(out2.strError));
    CHECK(warnHas(out2, QStringLiteral("aux0..aux1")));
    CHECK(warnHas(out2, QStringLiteral("101")));
    CHECK(warnHas(out2, QString::fromUtf8(quartz::app::kAlignImportTargetNode)));
}

TEST_CASE("P2-4a 评审 M1 导入的辅助点告警与装配期同口径（只算引擎可能试到的模板）：目标位置 1 M0 = 103、M1 = 101——品种目标候补开着（夹具）告警并点名 101、"
          "关着不告警；M0 不可用（导入补占位）、M1 = 103、候补开着不告警；评审 A5：105 检查模板开着而缺 Model1.pts——模板不可用并点名") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;
    writeToolTemplate(fx, QStringLiteral("WS0/Jobs/001/ObjectModels/Pos1_M0"), 103);          // 20261007 ZJH 对象位置 2 = 103（只看目标侧的告警）
    writeToolTemplate(fx, QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M0"), 103);          // 20261007 ZJH 目标 M0 = 103；M1 = 夹具的 B（101）
    Solution sol = Solution::makeEmpty(QStringLiteral("P2-4a M1"));
    QJsonObject camA;                                                                         // 20261007 ZJH 模拟相机（导入只要映射）
    camA.insert(QStringLiteral("folder"), fx.strScene);
    sol.cameras.insert(QStringLiteral("SimA"), camA);
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    const QString strJob = fx.p(QStringLiteral("WS0/Jobs/001/Job.xml"));                      // 20261007 ZJH 品种 1 的 Job.xml
    // ---- 20261007 ZJH ① 夹具品种 1：目标候补开着、候补 1 有效——101 可能是成功的那个：告警并点名（同装配期）----
    AlignImportOutcome out1;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out1), s8(out1.strError));
    CHECK(warnHas(out1, QStringLiteral("aux0..aux1")));
    CHECK(warnHas(out1, QStringLiteral("101")));
    // ---- 20261007 ZJH ② 目标候补关着：引擎只用模板 0（103）——不告警（修前把装进节点的候补 1 也算进交集）----
    replaceFirst(strJob, QStringLiteral("<TargetCandidateEnable>1</TargetCandidateEnable>"), QStringLiteral("<TargetCandidateEnable>0</TargetCandidateEnable>"));
    AlignImportOutcome out2;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out2), s8(out2.strError));
    for (const QString& s : out2.lstWarnings) INFO(s8(s));
    CHECK_FALSE(warnHas(out2, QStringLiteral("aux0..aux1")));
    // ---- 20261007 ZJH ③ 候补开着，M0 不可用（缺 Model.bmp：导入补占位 101、无训练图）、M1 = 103——占位不进交集：不告警（修前拉成 aux0、误报）----
    replaceFirst(strJob, QStringLiteral("<TargetCandidateEnable>0</TargetCandidateEnable>"), QStringLiteral("<TargetCandidateEnable>1</TargetCandidateEnable>"));
    REQUIRE(QFile::remove(fx.p(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M0/Model.bmp"))));
    writeToolTemplate(fx, QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M1"), 103);
    AlignImportOutcome out3;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out3), s8(out3.strError));
    for (const QString& s : out3.lstWarnings) INFO(s8(s));
    CHECK(warnHas(out3, QStringLiteral("只能靠候补模板定位")));                               // 20261007 ZJH 确实补了占位
    CHECK_FALSE(warnHas(out3, QStringLiteral("aux0..aux1")));
    // ---- 20261007 ZJH ④ 评审 A5：对象位置 2 换成 105（区域检查开着）而缺 Model1.pts——BV 整份模板加载失败；这里位置 2 只有它，整次导入失败并点名 ----
    writeToolTemplate(fx, QStringLiteral("WS0/Jobs/001/ObjectModels/Pos1_M0"), 105);
    REQUIRE(QFile::remove(fx.p(QStringLiteral("WS0/Jobs/001/ObjectModels/Pos1_M0/Model1.pts"))));
    AlignImportOutcome out4;
    CHECK_FALSE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out4));
    CHECK(out4.strError.contains(QStringLiteral("Model1.pts")));
}

TEST_CASE("P1-5b S-TL-13 S-SNP-04 S-RT-09 端到端：真装配器 + 模拟相机 + 导入生成的位置工位；候补 0 失败、候补 1 成功（同一帧）；Mark ≤0.1 px；同工位没请求的节点待命") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    CHECK(quartz::app::kAlignPortCandIdle == quartz::tools::bv::kBvCandIdle);   // 20261006 ZJH 端口与节点两处写死的待命值对得上
    RootGuard root;
    Fixture fx;
    Solution sol = Solution::makeEmpty(QStringLiteral("P1-5b"));
    QJsonObject camA;
    camA.insert(QStringLiteral("folder"), fx.strScene);   // 20261006 ZJH 模拟相机回放搜索图（软触发一次出一帧）
    camA.insert(QStringLiteral("loop"), true);
    sol.cameras.insert(QStringLiteral("SimA"), camA);
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    FakePlc plc{FakePlc::Dialect::PcLink, 1024};   // 20261006 ZJH PLC 通道改接本机 FakePlc（引擎不起、不收发，只为装配期通道在池里且连得上）
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), s8(strErr));
    // 20261006 ZJH 导入一次并把 PLC 通道改接 FakePlc
    const auto fnImport = [&]() {
        AlignImportOutcome out;
        REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError));
        QJsonArray arr = sol.comm.value(QStringLiteral("channels")).toArray();
        REQUIRE(arr.size() == 1);
        QJsonObject ch = arr.at(0).toObject();
        QJsonObject tr = ch.value(QStringLiteral("transport")).toObject();
        tr.insert(QStringLiteral("host"), QStringLiteral("127.0.0.1"));
        tr.insert(QStringLiteral("port"), static_cast<int>(plc.port()));
        ch.insert(QStringLiteral("transport"), tr);
        arr[0] = ch;
        sol.comm.insert(QStringLiteral("channels"), arr);
        return out;
    };
    quartz::vision::SimCameraConfig camTemplate;   // 20261006 ZJH 模拟相机模板（回放目录决定图幅）
    camTemplate.nPoolBlocks = 16;
    SolutionAssembler assembler{registry()};
    AlignAssembler alignAsm;   // 20261006 ZJH 声明在装配器之后：先析构（摘钩子）
    // ---- 20261006 ZJH ⓪ 夹具品种 1 用 2v2 方式 7：导入只警告；装配期点名（BV 粗定位只出 aux0，D-058 文案）。
    // 20261007 ZJH P2 收口 M3：BV 粗定位节点不足降级为装配告警（运行期该位置回失败 3003），装配照常 ----
    const AlignImportOutcome out78 = fnImport();
    CHECK(warnHas(out78, QStringLiteral("要辅助点 aux0..aux1")));   // 20261006 ZJH P2-2a 文案推广；20261007 ZJH P2-4a 改按位置、按品种模板的能力告警（101 只出 aux0）
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), s8(strErr));
    CHECK_MESSAGE(alignAsm.build(sol, assembler, &strErr), s8(strErr));
    strErr = alignAsm.warnings().join(QLatin1Char('\n'));   // 20261007 ZJH 装配告警
    INFO("装配告警：", s8(strErr));
    CHECK(strErr.contains(QStringLiteral("aux0..aux1")));   // 20261006 ZJH P2-2a 点名要几个辅助点（2v2 方式 7 要 2 个）
    CHECK(strErr.contains(QStringLiteral("aux1")));
    CHECK(strErr.contains(QString::fromUtf8(quartz::app::kAlignImportTargetNode)));   // 20261006 ZJH 点名定位节点
    CHECK(strErr.contains(QStringLiteral("3003")));         // 20261007 ZJH 如实后果
    alignAsm.discard();                                     // 20261007 ZJH 放开运行数据目录（下面重导要整套替换）
    // 20261006 ZJH 换成方式 0 重导（同名位置工位整个换掉、运行数据整套替换），再装配
    replaceFirst(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<Aligner2Vs2Type>7"), QStringLiteral("<Aligner2Vs2Type>0"));
    fnImport();
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), s8(strErr));
    REQUIRE_MESSAGE(alignAsm.build(sol, assembler, &strErr), s8(strErr));   // 20261006 ZJH 导入的方案装得起来（引用、软触发、相机独占都过）
    REQUIRE_MESSAGE(assembler.startAll(&strErr), s8(strErr));
    AssemblerPositionPort& port = alignAsm.port();
    REQUIRE(port.isOpen());
    // 20261006 ZJH 端口登记了每个位置工位的定位节点（待命用）
    const QStringList lstMarks0 = port.stationMarkNodes().value(QString::fromUtf8(kStation0));
    CHECK(lstMarks0.contains(QString::fromUtf8(quartz::app::kAlignImportTargetNode)));
    CHECK(lstMarks0.contains(QString::fromUtf8(quartz::app::kAlignImportCalibNode)));
    quartz::vision::StationRunner* pRun0 = assembler.runner(QString::fromUtf8(kStation0));
    REQUIRE(pRun0 != nullptr);
    const quint64 nNotOkBefore = pRun0->stats().nNotOk;   // 20261006 ZJH 引擎口径的失败轮次（节点报 ConfigError 等会让它涨）
    const char* szT = quartz::app::kAlignImportTargetNode;
    const char* szO = quartz::app::kAlignImportObjectNode;
    // ---- 20261006 ZJH ① 目标位置 0、区间 [0,1]：模板 0（A）不在图里、候补 1（B）在 → 成功、候补号 1、坐标 = B 的参考点 + 平移 ----
    {
        QVector<PosResult> vecRes;
        PosRequest r = req(0, kStation0, szT, 0, 1);
        r.optGamma = 1.0;   // 20261006 ZJH 顺带：软件 Gamma 经临时参数下发（1 = 不变换）
        REQUIRE_MESSAGE(port.snapAndSearch({r}, &vecRes, g_bNoStop, 3000, &strErr), s8(strErr));
        REQUIRE(vecRes.size() == 1);
        INFO("原因：", s8(vecRes[0].strErr));
        CHECK(vecRes[0].eSnap == PosSnapStatus::Ok);
        CHECK(vecRes[0].bOk);
        CHECK(vecRes[0].nCandidate == 1);
        CHECK(std::abs(vecRes[0].dX - (kBx + kShiftCol)) <= kPosTol);
        CHECK(std::abs(vecRes[0].dY - (kBy + kShiftRow)) <= kPosTol);
        CHECK(std::abs(vecRes[0].dAngleDeg) <= 0.05);
        CHECK(vecRes[0].dScore > 0.9);
        CHECK(vecRes[0].nImageWidth == kSceneW);
        CHECK(vecRes[0].nImageHeight == kSceneH);
    }
    // ---- 20261006 ZJH ② 区间 [0,0]：只用模板 0 → 失败、Err:-11、候补号 = 起点 0 ----
    {
        QVector<PosResult> vecRes;
        REQUIRE(port.snapAndSearch({req(0, kStation0, szT, 0, 0)}, &vecRes, g_bNoStop, 3000, &strErr));
        REQUIRE(vecRes.size() == 1);
        CHECK(vecRes[0].eSnap == PosSnapStatus::Ok);
        CHECK_FALSE(vecRes[0].bOk);
        CHECK(vecRes[0].strErr == QStringLiteral("Err:-11"));
        CHECK(vecRes[0].nCandidate == 0);
    }
    // ---- 20261006 ZJH ③ 区间 [0,4] 但候补 1 没启用：跳过它 → 失败 ----
    {
        QVector<PosResult> vecRes;
        REQUIRE(port.snapAndSearch({req(0, kStation0, szT, 0, 4, {true, false, true, true, true})}, &vecRes, g_bNoStop, 3000, &strErr));
        REQUIRE(vecRes.size() == 1);
        CHECK_FALSE(vecRes[0].bOk);
        CHECK(vecRes[0].nCandidate == 0);
    }
    // ---- 20261006 ZJH ④ 两个位置一次拍（共用 SimA：戳一次、两站同一帧，S-RT-09）：目标位置 0 [0,4]、对象位置 1 [0,0] ----
    {
        QVector<PosResult> vecRes;
        REQUIRE_MESSAGE(port.snapAndSearch({req(0, kStation0, szT, 0, 4), req(1, kStation1, szO, 0, 0)}, &vecRes, g_bNoStop, 3000, &strErr), s8(strErr));
        REQUIRE(vecRes.size() == 2);
        CHECK(vecRes[0].bOk);
        CHECK(vecRes[0].nCandidate == 1);
        CHECK(vecRes[1].bOk);
        CHECK(vecRes[1].nCandidate == 0);
        CHECK(std::abs(vecRes[1].dX - kCx) <= kPosTol);
        CHECK(std::abs(vecRes[1].dY - kCy) <= kPosTol);
        CHECK(vecRes[0].nFrameTsUs == vecRes[1].nFrameTsUs);   // 20261006 ZJH 同一帧
    }
    // ---- 20261006 ZJH ⑤ 位置工位 1 里没训成的标定节点每拍都待命：工位的引擎口径失败轮次一次没涨（不待命它会报 ConfigError）----
    CHECK(pRun0->stats().nNotOk == nNotOkBefore);
    CHECK(pRun0->stats().nOk >= 4);
    alignAsm.stop();
    assembler.stopAll();
}

// ============================================================================
// 20261006 ZJH P1-6b：对位界面的导入钩子（AlignWiring::importDir）端到端
// ============================================================================

TEST_CASE("P1-6b fnImport 端到端：导入 → 全量重装 → 运行画面通知；对位原来停着导入后不起、原来在跑导入后照起；状态钩子拿到工位；失败什么都不动") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;
    // 20261006 ZJH 夹具品种 1 用 2v2 方式 7（BV 粗定位只出 aux0，装配期点名拒）：换成方式 0，导入的方案才装得起来
    replaceFirst(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<Aligner2Vs2Type>7"), QStringLiteral("<Aligner2Vs2Type>0"));
    Solution sol = Solution::makeEmpty(QStringLiteral("P1-6b"));   // 20261006 ZJH 空方案（导入往里加位置工位）
    QJsonObject camA;
    camA.insert(QStringLiteral("folder"), fx.strScene);   // 20261006 ZJH 模拟相机回放合成图
    camA.insert(QStringLiteral("loop"), true);
    sol.cameras.insert(QStringLiteral("SimA"), camA);
    FakePlc plc{FakePlc::Dialect::PcLink, 1024};          // 20261006 ZJH PLC（导入生成的通道改接它）
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), s8(strErr));
    quartz::vision::SimCameraConfig camTemplate;          // 20261006 ZJH 模拟相机模板
    camTemplate.nPoolBlocks = 16;
    SolutionAssembler assembler{registry()};              // 20261006 ZJH 装配器
    quartz::ui::AlignBridge bridge;                       // 20261006 ZJH 桥：声明在对位接线之前（引擎监听裸持它）
    AlignAssembler alignAsm;                              // 20261006 ZJH 对位接线
    AlignEngineOptions eo;                                // 20261006 ZJH 节拍调短（生产不改）
    eo.nStartupDelayMs = 0;
    eo.nPollIdleMs = 5;
    eo.nAfterCommandMs = 1;
    eo.nWatchdogPeriodMs = 0;
    alignAsm.setEngineOptions(eo);
    quartz::app::AlignWiring wiring(sol, registry(), assembler, alignAsm, bridge);   // 20261006 ZJH 被测
    wiring.attachStatusListener();
    AlignImportOptions opt;                               // 20261006 ZJH 相机号 0 → SimA
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    wiring.setImportOptions(opt);
    int nReassemble = 0;        // 20261006 ZJH 全量重装被调几次
    bool bLastLine = false;     // 20261006 ZJH 最近一次要不要起产线
    bool bLastAlign = false;    // 20261006 ZJH 最近一次要不要起对位
    int nAfterImport = 0;       // 20261006 ZJH 导入后通知几次
    bool bLastRebuilt = false;  // 20261006 ZJH 评审 m9：最近一次通知带的「按新方案重装成功了没有」
    int nSave = 0;              // 20261006 ZJH 评审 m8：导入后立即存盘被调几次
    int nReassembleAtSave = -1;  // 20261006 ZJH 评审 m8：存盘那一刻全量重装已经调过几次（要在重装之前存）
    int nBeforeImport = 0;      // 20261006 ZJH 评审 m9：导入前的编辑器草稿了断被调几次
    QString strRefuseImport;    // 20261006 ZJH 评审 m9：非空 = 编辑器那边选了「取消」（原因）
    // 20261006 ZJH 全量重装（组合根的 assembleOnly / assembleAndStart 的用例版，逐步照抄：bRunAlign 时起对位，起不来整条产线回滚）：
    // 先把导入按 BV 配置生成的现场 PLC 地址改接本机 FakePlc
    wiring.setReassembleFn([&](bool bRunLine, bool bRunAlign, QString* pErr) {
        ++nReassemble;
        bLastLine = bRunLine;
        bLastAlign = bRunAlign;
        QJsonArray arr = sol.comm.value(QStringLiteral("channels")).toArray();
        for (int i = 0; i < arr.size(); ++i) {
            QJsonObject ch = arr.at(i).toObject();
            QJsonObject tr = ch.value(QStringLiteral("transport")).toObject();
            tr.insert(QStringLiteral("host"), QStringLiteral("127.0.0.1"));
            tr.insert(QStringLiteral("port"), static_cast<int>(plc.port()));
            ch.insert(QStringLiteral("transport"), tr);
            arr[i] = ch;
        }
        sol.comm.insert(QStringLiteral("channels"), arr);
        assembler.stopAll();   // 20261006 ZJH 拆工位钩子先停对位
        if (!assembler.build(sol, camTemplate, pErr)) return false;
        if (!alignAsm.build(sol, assembler, pErr)) return false;
        if (!bRunLine) return true;
        if (!assembler.startAll(pErr)) return false;
        if (!bRunAlign) return true;
        if (alignAsm.start(pErr)) return true;
        assembler.stopAll();   // 20261006 ZJH 同 main 的 assembleAndStart：对位起不来整条回滚（产线不能带着「以为在对位」跑）
        return false;
    });
    wiring.setAfterImportFn([&](bool bRebuilt) {
        ++nAfterImport;
        bLastRebuilt = bRebuilt;
    });
    wiring.setSaveFn([&](QString*) {
        ++nSave;
        nReassembleAtSave = nReassemble;   // 20261006 ZJH 记下此刻重装过几次
        return true;
    });
    wiring.setBeforeImportFn([&](QString* pWhy) {
        ++nBeforeImport;
        // 20261006 ZJH 编辑器那边选了「取消」：不导入
        if (!strRefuseImport.isEmpty()) {
            *pWhy = strRefuseImport;
            return false;
        }
        return true;
    });
    // ---- 20261006 ZJH ⓪ 起点：空方案的产线在跑（没有工位也算起来了）、没有对位 ----
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), s8(strErr));
    REQUIRE_MESSAGE(alignAsm.build(sol, assembler, &strErr), s8(strErr));
    REQUIRE_MESSAGE(assembler.startAll(&strErr), s8(strErr));
    REQUIRE(assembler.started());
    // ---- 20261006 ZJH ① 失败：目录不对 → 返回假、原因带回、方案一个字不动、不重装、不通知 ----
    {
        AlignImportOutcome outBad;
        CHECK_FALSE(wiring.importDir(root.tmp.path() + QStringLiteral("/nope"), quartz::ui::AlignImportChoice{}, &outBad));
        CHECK_FALSE(outBad.bOk);
        CHECK_FALSE(outBad.strError.isEmpty());
        CHECK(sol.stations.isEmpty());
        CHECK(sol.align.isEmpty());
        CHECK(nReassemble == 0);
        CHECK(nAfterImport == 0);
        CHECK(nSave == 0);   // 20261006 ZJH 评审 m8：失败不存盘
    }
    // ---- 20261006 ZJH ①' 评审 m9：编辑器有没生效的草稿、用户在三选一里选了「取消」→ 不导入、什么都不动 ----
    {
        strRefuseImport = QStringLiteral("编辑区的改动还没了断");   // i18n: skip
        const int nBeforeCalls = nBeforeImport;   // 20261006 ZJH 之前调过几次
        AlignImportOutcome outCancel;
        CHECK_FALSE(wiring.importDir(fx.strRoot, quartz::ui::AlignImportChoice{}, &outCancel));
        CHECK(nBeforeImport == nBeforeCalls + 1);
        CHECK(outCancel.strError.contains(strRefuseImport));
        CHECK(sol.stations.isEmpty());
        CHECK(sol.align.isEmpty());
        CHECK(nReassemble == 0);
        CHECK(nAfterImport == 0);
        CHECK_FALSE(QFileInfo::exists(root.recipes() + QStringLiteral("/align")));   // 20261006 ZJH 运行数据也没落盘
        strRefuseImport.clear();
    }
    // ---- 20261006 ZJH ② 成功：对位原来停着 → 全量重装起产线、不起对位；运行画面得到通知 ----
    AlignImportOutcome out;
    REQUIRE_MESSAGE(wiring.importDir(fx.strRoot, quartz::ui::AlignImportChoice{}, &out), s8(out.strError + QStringLiteral("\n") + out.report.toText()));
    INFO("告警：", s8(out.lstWarnings.join(QLatin1Char('\n'))));
    CHECK(out.bOk);
    CHECK(out.lstStations == QStringList{QString::fromUtf8(kStation0), QString::fromUtf8(kStation1)});
    CHECK(nReassemble == 1);
    CHECK(bLastLine);
    CHECK_FALSE(bLastAlign);
    CHECK(nAfterImport == 1);
    CHECK(bLastRebuilt);           // 20261006 ZJH 评审 m9：重装成功 → 组合根据此让编辑器作废欠着的那次重装
    CHECK(nSave == 1);             // 20261006 ZJH 评审 m8：导入成功立即存盘
    CHECK(nReassembleAtSave == 0);  // 20261006 ZJH 评审 m8：先存后装（装配崩了盘上的方案也已与运行数据一致）
    CHECK_FALSE(warnHas(out, QStringLiteral("重装失败")));
    REQUIRE(assembler.runner(QString::fromUtf8(kStation0)) != nullptr);
    CHECK(assembler.runner(QString::fromUtf8(kStation0))->isRunning());   // 20261006 ZJH 新位置工位在跑
    CHECK(alignAsm.isActive());
    CHECK_FALSE(wiring.running());                        // 20261006 ZJH 原来停着：不替人起
    CHECK(wiring.store(QStringLiteral("WS0")) != nullptr);   // 20261006 ZJH 界面拿得到运行数据
    // ---- 20261006 ZJH ③ 起对位 → 状态钩子拿到工位、引擎在跑、链路连上 ----
    REQUIRE_MESSAGE(wiring.startStop(true, &strErr), s8(strErr));
    CHECK(wiring.running());
    const auto fnPump = [](const std::function<bool()>& fn, int nMaxMs) {   // 20261006 ZJH 推进事件循环（桥的 drain 在这里执行）
        QElapsedTimer t;
        t.start();
        while (!fn() && t.elapsed() < nMaxMs) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(2);
        }
        return fn();
    };
    REQUIRE(fnPump([&] { return bridge.find(QStringLiteral("WS0")) != nullptr; }, 3000));
    QVector<quartz::ui::AlignStationStatus> vec = wiring.status();
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].strWorkstation == QStringLiteral("WS0"));
    CHECK(vec[0].bEngineRunning);
    CHECK(vec[0].nProduct >= 0);
    CHECK(fnPump([&] {
        const QVector<quartz::ui::AlignStationStatus> v = wiring.status();
        return !v.isEmpty() && v[0].eLink == quartz::ui::AlignLinkState::Online;
    }, 5000));
    // ---- 20261006 ZJH ④ 再导一次：对位原来在跑 → 导入后照起；工位不重复 ----
    AlignImportOutcome out2;
    REQUIRE_MESSAGE(wiring.importDir(fx.strRoot, quartz::ui::AlignImportChoice{}, &out2), s8(out2.strError));
    CHECK(nReassemble == 2);
    CHECK(bLastLine);
    CHECK_FALSE(bLastAlign);   // 20261006 ZJH 评审 m2：全量重装不起对位，导入路径在产线起来之后自己起（起不来只告警、不回滚产线）
    CHECK(nAfterImport == 2);
    CHECK(nSave == 2);
    CHECK_FALSE(warnHas(out2, QStringLiteral("重装失败")));
    CHECK(wiring.running());
    CHECK(sol.stations.size() == 2);
    REQUIRE(wiring.status().size() == 1);
    CHECK(wiring.status()[0].bEngineRunning);
    // ---- 20261006 ZJH ⑤ 评审 m2：「不支持的项只标记」导入（CIM 上传开着 → 工位带 bvUnsupported）、导入前对位在跑：
    // 引擎按标记拒起——只告警、产线照跑，导入照样算成功（原来是整条产线回滚停掉、导入却报成功）----
    replaceFirst(fx.p(QStringLiteral("WS0/WorkStationConfig.xml")), QStringLiteral("<EnableCimDataSend>0</EnableCimDataSend>"),
                 QStringLiteral("<EnableCimDataSend>1</EnableCimDataSend>"));
    REQUIRE(wiring.running());
    AlignImportOutcome out3;
    REQUIRE_MESSAGE(wiring.importDir(fx.strRoot, quartz::ui::AlignImportChoice{true, false}, &out3), s8(out3.strError));
    INFO("告警：", s8(out3.lstWarnings.join(QLatin1Char('\n'))));
    CHECK(out3.bOk);
    CHECK(nReassemble == 3);
    CHECK_FALSE(bLastAlign);                                 // 20261006 ZJH 全量重装只起产线，对位由导入路径自己起
    CHECK(assembler.started());                              // 20261006 ZJH 产线没被对位拖垮
    REQUIRE(assembler.runner(QString::fromUtf8(kStation0)) != nullptr);
    CHECK(assembler.runner(QString::fromUtf8(kStation0))->isRunning());
    CHECK_FALSE(wiring.running());                           // 20261006 ZJH 对位按标记起不来
    CHECK(warnHas(out3, QStringLiteral("对位引擎没能起来")));   // 20261006 ZJH 说清楚
    CHECK(warnHas(out3, QStringLiteral("CimData")));         // 20261006 ZJH 引擎的原因原样带上（点名标记）
    CHECK_FALSE(warnHas(out3, QStringLiteral("重装失败")));
    CHECK(bLastRebuilt);                                     // 20261006 ZJH 按新方案重装是成功的（只是对位没起）
    alignAsm.stop();
    assembler.stopAll();
}

// ============================================================================
// 20261006 ZJH 引擎侧：P1-5b 的「模板没装进位置工位」登记已撤销（P1-7，D-084）
// ============================================================================

TEST_CASE("P1-7 旧数据里的 bvTemplatesNotLoaded 登记被忽略：引擎照常拍（请求带当前品种号），不再按登记报定位工具无效") {
    AlignEngineRig rig;
    rig.plcCurrentAxis(1.0, 2.0, 0.0);
    // 20261006 ZJH 品种 1 带一份 P1-5b 写的登记（目标位置 2、标定位置 1「没装进位置工位」）
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        QJsonObject o;
        o.insert(QStringLiteral("source"), 1);
        o.insert(QStringLiteral("target"), QJsonArray{1});
        o.insert(QStringLiteral("calib"), QJsonArray{0});
        p.extra.insert(QLatin1String(kAlignLegacyTplNotLoadedKey), o);
    }));
    QString strErr;
    REQUIRE_MESSAGE(rig.start(&strErr), s8(strErr));
    const int nCallsBefore = static_cast<int>(rig.port.calls().size());
    const PlcReply tgt = rig.runCommand(20, {5});   // 20261006 ZJH FTGT 全部位置
    REQUIRE(tgt.bDone);
    CHECK(tgt.nR == 0);                             // 20261006 ZJH 照常成功
    const QVector<quartz::test::FakePositionPort::Call> vecCalls = rig.port.calls();
    REQUIRE(static_cast<int>(vecCalls.size()) == nCallsBefore + 1);   // 20261006 ZJH 去拍了
    for (const PosRequest& r : vecCalls.last().vecReq) CHECK(r.nProduct == 0);
    CHECK(rig.engine->status().eLastError == AlignErrCode::Ok);
    rig.engine->stop(true);
}

// ============================================================================
// 20261006 ZJH P1-7 按品种切模板：多品种导入与端到端（用户 10-06 裁定，差异登记表 D-102）
// ============================================================================

TEST_CASE("P1-7 多品种导入：品种 1 / 2 各一套模板 → 节点的品种模板含两个品种（各自的训练图资产、参考点），顶层 = 当前品种的；"
          "内容相同的模板图只存一份；某品种某类模板不可用只告警，不再报「与来源品种不同」") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;
    // 20261006 ZJH 品种 2：目标位置 0 = D（与品种 1 不同）；对象位置 1 = 与品种 1 逐字节相同（BV「复制品种」的样子）；标定位置 0 的 Model.xml 坏了（不可用）
    fx.writeTemplate(QStringLiteral("WS0/Jobs/002/TargetModels/Pos0_M0"), kD, kDx, kDy);
    copyTree(fx.p(QStringLiteral("WS0/Jobs/001/ObjectModels/Pos1_M0")), fx.p(QStringLiteral("WS0/Jobs/002/ObjectModels/Pos1_M0")));
    writeBytes(fx.p(QStringLiteral("WS0/JobCalibs/002/CalibModels/Pos0_M0/Model.xml")), QByteArrayLiteral("<Config><ToolType>101</ToolType></Config>"));
    writeBytes(fx.p(QStringLiteral("WS0/JobCalibs/002/CalibModels/Pos0_M0/Model.bmp")), fileBytes(fx.p(QStringLiteral("WS0/JobCalibs/001/CalibModels/Pos0_M0/Model.bmp"))));
    Solution sol = baseSolution();
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    AlignImportOutcome out;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError + QStringLiteral("\n") + out.report.toText()));
    INFO("告警：", s8(out.lstWarnings.join(QLatin1Char('\n'))));
    const FlowNode* pTgt = nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportTargetNode));
    const FlowNode* pCal = nodeOf(sol, kStation0, QString::fromUtf8(quartz::app::kAlignImportCalibNode));
    const FlowNode* pObj = nodeOf(sol, kStation1, QString::fromUtf8(quartz::app::kAlignImportObjectNode));
    REQUIRE(pTgt != nullptr);
    REQUIRE(pCal != nullptr);
    REQUIRE(pObj != nullptr);
    const QString strRefA = QStringLiteral("assets/WS0-位置1/目标Mark_M0_%1.ref.bmp").arg(md5Hex12(fx.p(QStringLiteral("WS0/Jobs/001/TargetModels/Pos0_M0/Model.bmp"))));   // i18n: skip
    const QString strRefD = QStringLiteral("assets/WS0-位置1/目标Mark_M0_%1.ref.bmp").arg(md5Hex12(fx.p(QStringLiteral("WS0/Jobs/002/TargetModels/Pos0_M0/Model.bmp"))));   // i18n: skip
    // ---- 20261006 ZJH 目标：品种模板有品种 1（A + 候补 B）与品种 2（D）；顶层 = 当前品种（夹具当前品种是 2）的 D ----
    const QJsonObject oTgt = productsOf(*pTgt);
    CHECK(oTgt.keys() == QStringList{QStringLiteral("0"), QStringLiteral("1")});
    CHECK(oTgt.value(QStringLiteral("0")).toObject().value(QStringLiteral("refImage")).toString() == strRefA);
    CHECK(oTgt.value(QStringLiteral("0")).toObject().value(QStringLiteral("modelPointX")).toDouble() == doctest::Approx(kAx));
    CHECK(oTgt.value(QStringLiteral("1")).toObject().value(QStringLiteral("refImage")).toString() == strRefD);
    CHECK(oTgt.value(QStringLiteral("1")).toObject().value(QStringLiteral("modelPointX")).toDouble() == doctest::Approx(kDx));
    CHECK(oTgt.value(QStringLiteral("1")).toObject().value(QStringLiteral("candidates")).toArray().at(0).isNull());
    CHECK(pTgt->params.value(QStringLiteral("refImage")).toString() == strRefD);
    CHECK(fileBytes(root.recipes() + QLatin1Char('/') + strRefD) == fileBytes(fx.p(QStringLiteral("WS0/Jobs/002/TargetModels/Pos0_M0/Model.bmp"))));
    // ---- 20261006 ZJH 对象：两个品种内容相同 → 同一个资产名，盘上只有一份 ----
    const QJsonObject oObj = productsOf(*pObj);
    CHECK(oObj.keys() == QStringList{QStringLiteral("0"), QStringLiteral("1")});
    CHECK(oObj.value(QStringLiteral("0")).toObject().value(QStringLiteral("refImage")).toString()
          == oObj.value(QStringLiteral("1")).toObject().value(QStringLiteral("refImage")).toString());
    CHECK(QDir(root.recipes() + QStringLiteral("/assets/WS0-位置2")).entryList({QStringLiteral("对象Mark_M0_*.ref.bmp")}, QDir::Files).size() == 1);   // i18n: skip
    // ---- 20261006 ZJH 标定：品种 2 的标定模板不可用 → 只告警、品种模板里只有品种 1 ----
    CHECK(productsOf(*pCal).keys() == QStringList{QStringLiteral("0")});
    CHECK(warnHas(out, QStringLiteral("JobCalibs/002")));
    CHECK(warnHas(out, QStringLiteral("模板不可用")));
    // ---- 20261006 ZJH 不再有「与来源品种不同」「当前品种没有模板」一类的告警；模板份数是全部品种合计 ----
    CHECK_FALSE(warnHas(out, QStringLiteral("不同或没有")));
    CHECK_FALSE(warnHas(out, QStringLiteral("没有定位模板")));
    CHECK(out.nTemplates == 6);   // 20261006 ZJH 品种 1：A、B、C、标定；品种 2：D、C'
    // ---- 20261006 ZJH 生成的参数新节点收得下（装配时同一条路；顶层训练图是资产相对路径，按运行根解）----
    std::unique_ptr<quartz::abi::ITool> pTool = registry().create(QStringLiteral("BvRoughLocate"));
    REQUIRE(pTool);
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(pTgt->params, &strErr), s8(strErr));
}

TEST_CASE("P1-7 S-CFG-13 端到端：真装配器 + 模拟相机出合成图 + 导入的位置工位 + 对位引擎经 PLC：当前品种 2 的 FTGT / FOBJ 用品种 2 的模板找到 D / E；"
          "FSPC 切到品种 1 后用品种 1 的模板找到 A / C；切到没有模板的品种 3：FTGT 报目标模板无效 2011，FCLB 照 BV 走第 1 点、到位后拍完报 2015") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    Fixture fx;
    fx.writeTemplate(QStringLiteral("WS0/Jobs/002/TargetModels/Pos0_M0"), kD, kDx, kDy);   // 20261006 ZJH 品种 2 的目标
    fx.writeTemplate(QStringLiteral("WS0/Jobs/002/ObjectModels/Pos1_M0"), kE, kEx, kEy);   // 20261006 ZJH 品种 2 的对象
    // 20261006 ZJH 夹具品种 1 用 2v2 方式 7（BV 粗定位只出 aux0，装配期点名拒）：换成方式 0，导入的方案才装得起来
    replaceFirst(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<Aligner2Vs2Type>7"), QStringLiteral("<Aligner2Vs2Type>0"));
    // 20261006 ZJH P2-2b：引擎起执行尺寸复核（S-IN-04）——夹具 Config.xml 有 CheckModeOnly 键（导入即强制检查，C-10），两个品种的检查组
    // 也开着目标 / 对象距离检查（标准 30 / 40 mm、阈值 0.5 / 0.4），本例的合成图不按这个尺寸摆，切到品种 1 后两个目标点到齐就会按超差回失败。
    // 本例只验按品种切模板：去掉这个键、关掉两个品种的检查组（尺寸复核的端到端在 TestAlignEngineP2b）
    replaceFirst(fx.p(QStringLiteral("Config.xml")), QStringLiteral("<CheckModeOnly>0</CheckModeOnly>"), QString());
    replaceFirst(fx.p(QStringLiteral("WS0/Jobs/001/Job.xml")), QStringLiteral("<CheckTargetAndObjectDis>1"), QStringLiteral("<CheckTargetAndObjectDis>0"));
    replaceFirst(fx.p(QStringLiteral("WS0/Jobs/002/Job.xml")), QStringLiteral("<CheckTargetAndObjectDis>1"), QStringLiteral("<CheckTargetAndObjectDis>0"));
    // 20261006 ZJH 搜索图：A、C（品种 1）与 D、E（品种 2）都在原位
    const QString strScene = fx.tmp.path() + QStringLiteral("/scene_products");
    QDir().mkpath(strScene);
    scene({kA, kC, kD, kE}).WriteImage("png", 0, (strScene + QStringLiteral("/frame.png")).toUtf8().constData());
    Solution sol = Solution::makeEmpty(QStringLiteral("P1-7"));
    QJsonObject camA;
    camA.insert(QStringLiteral("folder"), strScene);   // 20261006 ZJH 模拟相机回放搜索图（软触发一次出一帧）
    camA.insert(QStringLiteral("loop"), true);
    sol.cameras.insert(QStringLiteral("SimA"), camA);
    AlignImportOptions opt;
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimA"));
    AlignImportOutcome out;
    REQUIRE_MESSAGE(importBvAlign(fx.strRoot, opt, registry(), &sol, nullptr, &out), s8(out.strError));
    FakePlc plc{FakePlc::Dialect::PcLink, 1024};   // 20261006 ZJH PLC：导入生成的通道改接它
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), s8(strErr));
    {
        QJsonArray arr = sol.comm.value(QStringLiteral("channels")).toArray();
        REQUIRE(arr.size() == 1);
        QJsonObject ch = arr.at(0).toObject();
        QJsonObject tr = ch.value(QStringLiteral("transport")).toObject();
        tr.insert(QStringLiteral("host"), QStringLiteral("127.0.0.1"));
        tr.insert(QStringLiteral("port"), static_cast<int>(plc.port()));
        ch.insert(QStringLiteral("transport"), tr);
        arr[0] = ch;
        sol.comm.insert(QStringLiteral("channels"), arr);
    }
    quartz::vision::SimCameraConfig camTemplate;   // 20261006 ZJH 模拟相机模板（回放目录决定图幅）
    camTemplate.nPoolBlocks = 16;
    SolutionAssembler assembler{registry()};
    AlignAssembler alignAsm;                       // 20261006 ZJH 声明在装配器之后：先析构（摘钩子）
    AlignEngineOptions eo;                         // 20261006 ZJH 节拍调短（生产不改）
    eo.nStartupDelayMs = 0;
    eo.nPollIdleMs = 5;
    eo.nAfterCommandMs = 1;
    eo.nWatchdogPeriodMs = 0;
    alignAsm.setEngineOptions(eo);
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), s8(strErr));
    REQUIRE_MESSAGE(alignAsm.build(sol, assembler, &strErr), s8(strErr));
    REQUIRE_MESSAGE(assembler.startAll(&strErr), s8(strErr));
    REQUIRE_MESSAGE(alignAsm.start(&strErr), s8(strErr));
    quartz::align::AlignEngine* pEngine = alignAsm.engine(QStringLiteral("WS0"));
    REQUIRE(pEngine != nullptr);
    REQUIRE(pEngine->status().nCurrentProduct == 1);   // 20261006 ZJH 夹具当前品种 = 2
    // 20261006 ZJH 发一条指令，等引擎把这条指令之后的状态快照发布出来（回复先写给 PLC、快照随后发布：直接读会读到上一条的）
    QElapsedTimer tm;
    const auto fnCommand = [&](int nCode, std::array<int, 5> anP) {
        const quint64 nBefore = pEngine->status().nCommandCount;   // 20261006 ZJH 发之前的指令数
        const std::int32_t nR = plcCommand(plc, nCode, anP);        // 20261006 ZJH 发并等回复
        QElapsedTimer tw;
        tw.start();
        // 20261006 ZJH 等快照跟上（最多 2 s）
        while (pEngine->status().nCommandCount <= nBefore && tw.elapsed() < 2000) QThread::msleep(2);
        return nR;
    };
    // 20261006 ZJH 拍一次目标（位置 1）/ 对象（位置 2），交回结果码（与耗时）
    const auto fnFtgt = [&](qint64* pMs) {
        tm.restart();
        const std::int32_t nR = fnCommand(20, {1, 0, 0, 0, 0});
        if (pMs != nullptr) *pMs = tm.elapsed();
        INFO("FTGT：", s8(pEngine->status().strLastError));
        return nR;
    };
    const auto fnFobj = [&]() {
        const std::int32_t nR = fnCommand(25, {2, 0, 0, 0, 0});
        INFO("FOBJ：", s8(pEngine->status().strLastError));
        return nR;
    };
    // ---- 20261006 ZJH ① 当前品种 2：第一次拍目标在那一帧里训练 D，找到 D；对象找到 E ----
    qint64 nFirstMs = 0;
    REQUIRE(fnFtgt(&nFirstMs) == 0);
    AlignEngineStatus st = pEngine->status();
    REQUIRE(st.vecTarget.size() == 2);
    CHECK(st.vecTarget[0].bValid);
    CHECK(std::abs(st.vecTarget[0].dX - kDx) <= kPosTol);
    CHECK(std::abs(st.vecTarget[0].dY - kDy) <= kPosTol);
    REQUIRE(fnFobj() == 0);
    st = pEngine->status();
    REQUIRE(st.vecObject.size() == 2);
    CHECK(std::abs(st.vecObject[1].dX - kEx) <= kPosTol);
    CHECK(std::abs(st.vecObject[1].dY - kEy) <= kPosTol);
    qint64 nAgainMs = 0;
    REQUIRE(fnFtgt(&nAgainMs) == 0);   // 20261006 ZJH 再拍一次：命中缓存
    MESSAGE("品种 2 首次 FTGT（含训练 D）" << nFirstMs << " ms，再次 " << nAgainMs << " ms");
    // ---- 20261006 ZJH ② FSPC 切到品种 1：目标用 A、对象用 C ----
    REQUIRE(fnCommand(5, {1, 0, 0, 0, 0}) == 0);
    REQUIRE(pEngine->status().nCurrentProduct == 0);
    qint64 nSwitchMs = 0;
    REQUIRE(fnFtgt(&nSwitchMs) == 0);
    MESSAGE("切到品种 1 后首次 FTGT（含训练 A）" << nSwitchMs << " ms");
    st = pEngine->status();
    CHECK(std::abs(st.vecTarget[0].dX - kAx) <= kPosTol);
    CHECK(std::abs(st.vecTarget[0].dY - kAy) <= kPosTol);
    CHECK(st.vecTarget[0].nCandidate == 0);
    REQUIRE(fnFobj() == 0);
    st = pEngine->status();
    CHECK(std::abs(st.vecObject[1].dX - kCx) <= kPosTol);
    CHECK(std::abs(st.vecObject[1].dY - kCy) <= kPosTol);
    // ---- 20261006 ZJH ③ 切回品种 2：不重训（缓存），照样找到 D ----
    REQUIRE(fnCommand(5, {2, 0, 0, 0, 0}) == 0);
    REQUIRE(fnFtgt(nullptr) == 0);
    CHECK(std::abs(pEngine->status().vecTarget[0].dX - kDx) <= kPosTol);
    // ---- 20261006 ZJH ④ 切到品种 3（没有模板）：FTGT 节点报未训练 → 目标模板无效 2011、回失败 ----
    REQUIRE(fnCommand(5, {3, 0, 0, 0, 0}) == 0);
    CHECK(fnFtgt(nullptr) != 0);
    st = pEngine->status();
    CHECK(st.eLastError == AlignErrCode::TargetSearchToolInvalid);
    CHECK(st.vecLastErrorPositions == QVector<int>{0});
    // ---- 20261006 ZJH ⑤ 品种 3 标定（FCLB 对象、标定号 1）：照 BV 不预查（D-103 / R-037，主会话 10-06 裁定）——发第 1 点 MMVA，
    // PLC 回到位后拍标定 Mark，标定节点报未训练 → 内部码 2015、回失败。原先钉的是「走位前问端口、不走位直接报 2015」，已去掉 ----
    // 20261006 ZJH 端口本身仍认得「标定节点没有品种 3 的模板」（接口与实现保留），只是引擎不再问它
    CHECK_FALSE(alignAsm.port().hasProductTemplate(QString::fromUtf8(kStation0), QString::fromUtf8(quartz::app::kAlignImportCalibNode), 2, g_bNoStop, nullptr));
    const quint64 nReqBefore = alignAsm.port().requestCount();     // 20261006 ZJH FCLB 之前端口收过几次拍照请求
    const quint64 nMmvaBefore = pEngine->status().nMmvaCount;       // 20261006 ZJH FCLB 之前下发过几次 MMVA
    const quint64 nCmdBefore = pEngine->status().nCommandCount;     // 20261006 ZJH FCLB 之前处理过几条指令
    // 20261006 ZJH 等视觉触发 B+50 = 1（最多 8 s）；返回等没等到
    const auto fnWaitVisionTrigger = [&plc]() {
        QElapsedTimer tw;                                            // 20261006 ZJH 计时
        tw.start();
        // 20261006 ZJH 每 5 ms 看一次视觉触发
        while (tw.elapsed() < 8000 && peekDword(plc, kFixtureB + 50) != 1) QThread::msleep(5);
        return peekDword(plc, kFixtureB + 50) == 1;                 // 20261006 ZJH 等到了
    };
    pokeDwords(plc, kFixtureB + 50, {0, 0, 0, 0, 0});               // 20261006 ZJH PLC 清视觉触发与上次的结果
    pokeDwords(plc, kFixtureB, {1, 10, 1, 1, 0, 0, 0});             // 20261006 ZJH PLC 发 FCLB（对象、标定号 1）
    REQUIRE(fnWaitVisionTrigger());                                  // 20261006 ZJH 视觉有动作（第 1 点 MMVA 的触发）
    CHECK(peekDword(plc, kFixtureB + 52) == 3);                      // 20261006 ZJH B+52 = MMVA 码 3：照 BV 先走第 1 点，不在走位前拦
    pokeDwords(plc, kFixtureB + 50, {0, 0, 0, 0, 0});               // 20261006 ZJH PLC 收下走位请求、清视觉触发（好认出随后的指令回复）
    pokeDwords(plc, kFixtureB, {1, 3, 0});                          // 20261006 ZJH PLC 回到位：[触发, MMVA 码, 成功 0]
    REQUIRE(fnWaitVisionTrigger());                                  // 20261006 ZJH 等 FCLB 的回复
    CHECK(peekDword(plc, kFixtureB + 52) == 10);                     // 20261006 ZJH 回显 FCLB
    CHECK(peekDword(plc, kFixtureB + 54) != 0);                      // 20261006 ZJH 回失败（与 BV 相同）
    QElapsedTimer tSnap;                                             // 20261006 ZJH 等快照跟上（回复先写给 PLC、快照随后发布）
    tSnap.start();
    // 20261006 ZJH 每 2 ms 看一次指令数，最多 2 s
    while (pEngine->status().nCommandCount <= nCmdBefore && tSnap.elapsed() < 2000) QThread::msleep(2);
    st = pEngine->status();
    INFO("FCLB：", s8(st.strLastError));                              // 20261006 ZJH 失败时看得到原因
    CHECK(st.eLastError == AlignErrCode::CalibSearchToolInvalid);    // 20261006 ZJH 2015：标定节点报未训练（noteUntrained 映射）
    CHECK(st.vecLastErrorPositions == QVector<int>{0});              // 20261006 ZJH 点名位置 1
    CHECK(st.strLastError.contains(QStringLiteral("品种 3")));       // 20261006 ZJH 点名品种 3
    CHECK(st.nMmvaCount == nMmvaBefore + 1);                         // 20261006 ZJH 只走了第 1 点
    CHECK(alignAsm.port().requestCount() == nReqBefore + 1);         // 20261006 ZJH 到位后拍了一次
    CHECK(alignAsm.port().hasProductTemplate(QString::fromUtf8(kStation0), QString::fromUtf8(quartz::app::kAlignImportCalibNode), 0, g_bNoStop, nullptr));
    CHECK(alignAsm.port().hasProductTemplate(QString::fromUtf8(kStation0), QString::fromUtf8(quartz::app::kAlignImportTargetNode), 1, g_bNoStop, nullptr));
    alignAsm.stop();
    assembler.stopAll();
}

// ============================================================================
// 20261006 ZJH 可选：本机 BV 样例整套导入后可装配
// ============================================================================

TEST_CASE("P1-5b BV 样例（本机有 VSConfig 才跑）：整套导入成可装配的方案——位置工位数 = 位置数、101 模板全部装进节点" * doctest::skip(sampleMissing())) {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    // 20261006 ZJH 先只读导入一遍，把每个（工位, 相机号）都映射到同一台模拟相机（样例三个工位共用一台海康相机）
    BvImportOptions io;            // 20261006 ZJH P2-3：样例 WS0 开着虚拟对象 Mark，不再需要放行不支持项
    BvImportResult res;
    QString strErr;
    REQUIRE_MESSAGE(BvConfigImporter::importDir(sampleRoot(), io, &res, &strErr), s8(strErr));
    AlignImportOptions opt;        // 20261006 ZJH P2-3：同上，缺省（不放行）即可导入并装配
    int nPositions = 0;
    for (const AlignWorkstationConfig& ws : res.config.vecWorkstations) {
        for (const AlignPositionConfig& pos : ws.vecPositions) {
            opt.mapCameras.insert(quartz::app::alignImportCameraKey(ws.strName, pos.nCamIndex), QStringLiteral("SimS"));
            ++nPositions;
        }
    }
    Solution sol = Solution::makeEmpty(QStringLiteral("BV sample"));
    AlignImportOutcome out;
    QElapsedTimer tmImport;   // 20261006 ZJH 评审 m6：导入耗时（首次 / 重导入各记一次，报告用）
    tmImport.start();
    REQUIRE_MESSAGE(importBvAlign(sampleRoot(), opt, registry(), &sol, nullptr, &out), s8(out.strError + QStringLiteral("\n") + out.report.toText()));
    const qint64 nFirstMs = tmImport.elapsed();   // 20261006 ZJH 首次导入
    MESSAGE("告警 ", out.lstWarnings.size(), " 条：\n", s8(out.lstWarnings.join(QLatin1Char('\n'))));
    // 20261006 ZJH 评审 m6：原样再导一次（资产已在正式位置）——校参的新节点不该再读正式位置的资产重训一遍
    AlignImportOutcome outAgain;
    tmImport.restart();
    REQUIRE_MESSAGE(importBvAlign(sampleRoot(), opt, registry(), &sol, nullptr, &outAgain), s8(outAgain.strError));
    const qint64 nAgainMs = tmImport.elapsed();   // 20261006 ZJH 重导入
    MESSAGE("BV 样例导入耗时：首次 ", nFirstMs, " ms，重导入 ", nAgainMs, " ms");
    CHECK(out.lstStations.size() == nPositions);
    CHECK(sol.stations.size() == nPositions);
    // 20261006 ZJH P1-7 不再有「品种 2…10 的模板与位置工位里的不同」一类告警（D-084 撤销）
    CHECK_FALSE(warnHas(out, QStringLiteral("不同或没有")));
    CHECK_FALSE(warnHas(out, QStringLiteral("没有定位模板")));
    // 20261006 ZJH P1-7 有模板的品种：样例每个工位只有品种 1（Jobs/001、JobCalibs/001）有模板——逐工位从导入结果里数
    QHash<QString, QSet<QString>> mapTplProducts;   // 20261006 ZJH BV 工位 → 有 P1 模板（目标 / 对象 / 标定）的品种键
    for (const BvTemplateRef& ref : res.vecTemplates) {
        if (ref.strKind == QLatin1String("Target") || ref.strKind == QLatin1String("Object") || ref.strKind == QLatin1String("Calib")
            || ref.strKind == QLatin1String("VirtualObject")) {   // 20261006 ZJH P2-3 虚拟对象模板同样装进位置工位
            mapTplProducts[ref.strWorkstation].insert(QString::number(ref.nProduct));
        }
    }
    int nBvNodes = 0;   // 20261006 ZJH BV 粗定位节点数
    for (const StationDef& st : sol.stations) {
        const QString strWs = st.strName.section(QLatin1Char('-'), 0, 0);   // 20261006 ZJH 「WS0-位置1」→ WS0
        for (const FlowNode& n : st.flow.nodes) {
            if (n.strType != QStringLiteral("BvRoughLocate")) continue;
            ++nBvNodes;
            // 20261006 ZJH 节点的品种模板只含有模板的品种（都能被选用），且至少有一个
            const QStringList lstKeys = productsOf(n).keys();
            CAPTURE(s8(st.strName + QLatin1Char('/') + n.strName));
            CHECK_FALSE(lstKeys.isEmpty());
            for (const QString& strKey : lstKeys) CHECK(mapTplProducts.value(strWs).contains(strKey));
        }
    }
    CHECK(nBvNodes == 16);   // 20261006 ZJH 16 份 101 全部装进节点（P2-3 起 WS0 的 2 份虚拟对象也装）
    CHECK_FALSE(warnHas(out, QStringLiteral("没装进位置工位")));   // 20261006 ZJH P2-3：不再有「VirtualObject 模板没装进位置工位」
    // 20261006 ZJH WS0 的两个位置映射了虚拟对象节点（虚拟对象示教拍它）
    for (const AlignWorkstationConfig& ws : res.config.vecWorkstations) {
        if (ws.strName != QStringLiteral("WS0")) continue;
        const AlignConfig cfgNow = [&] { AlignConfig c; QString e; REQUIRE(AlignConfig::fromJson(sol.align, &c, &e)); return c; }();
        const AlignWorkstationConfig* pWs = cfgNow.workstation(QStringLiteral("WS0"));
        REQUIRE(pWs != nullptr);
        REQUIRE(pWs->vecPositions.size() == 2);
        CHECK(pWs->vecPositions.at(0).virtualObject.strNode == QString::fromUtf8(quartz::app::kAlignImportVirtualObjectNode));
        CHECK(pWs->vecPositions.at(1).virtualObject.strNode == QString::fromUtf8(quartz::app::kAlignImportVirtualObjectNode));
    }
    // 20261006 ZJH P1-7 首次切品种的训练耗时（现场模板）：顶层模板清空（不让它在装配时先训好、被品种共用），product = 0 第一次跑 = 在这一帧里训练，
    // 再跑一次 = 命中缓存；没有模板的品种（下标 1）报 −12。图用该品种模板 0 的训练图本身（参考点应回到训练时的位置）
    {
        qint64 nFirstMax = 0, nAgainMax = 0;   // 20261006 ZJH 各节点里最长的一次
        for (const StationDef& st : sol.stations) {
            for (const FlowNode& n : st.flow.nodes) {
                if (n.strType != QStringLiteral("BvRoughLocate")) continue;
                CAPTURE(s8(st.strName + QLatin1Char('/') + n.strName));
                std::unique_ptr<quartz::abi::ITool> pTool = registry().create(QStringLiteral("BvRoughLocate"));
                REQUIRE(pTool);
                quartz::abi::ParamSet ps = n.params;            // 20261006 ZJH 生成的参数
                ps.set(QStringLiteral("refImage"), QString());  // 20261006 ZJH 顶层不训
                ps.set(QStringLiteral("candidates"), QString());
                ps.set(QStringLiteral("product"), 0);           // 20261006 ZJH 用品种 1 的模板集
                REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), s8(strErr));
                const QString strRef = root.recipes() + QLatin1Char('/') + productsOf(n).value(QStringLiteral("0")).toObject().value(QStringLiteral("refImage")).toString();
                HalconCpp::HImage img;                          // 20261006 ZJH 训练图本身当搜索图
                img.ReadImage(strRef.toUtf8().constData());
                quartz::abi::ResultTable table;                 // 20261006 ZJH 结果表
                table.setImage(QString::fromUtf8(quartz::app::kAlignImportSourceNode), QStringLiteral("image"), img);
                std::atomic_bool bStop{false};                  // 20261006 ZJH 急停旗
                quartz::abi::RunContext rc;                     // 20261006 ZJH 运行上下文
                auto pFrame = std::make_shared<quartz::abi::Frame>();
                pFrame->hoImage = img;
                rc.frame = pFrame;
                rc.pTable = &table;
                rc.pStop = &bStop;
                quartz::abi::ToolContext ctx(rc);               // 20261006 ZJH 节点上下文
                ctx.strNode = n.strName;
                QElapsedTimer tmRun;
                tmRun.start();
                REQUIRE_MESSAGE(pTool->run(ctx) == quartz::abi::ToolStatus::Ok, s8(ctx.strError));   // 20261006 ZJH 首次：训练 + 找
                const qint64 nRunFirstMs = tmRun.elapsed();
                CHECK(table.scalar(n.strName + QStringLiteral(".found")).value(0).toBool());
                tmRun.restart();
                REQUIRE(pTool->run(ctx) == quartz::abi::ToolStatus::Ok);                              // 20261006 ZJH 再次：命中缓存
                const qint64 nRunAgainMs = tmRun.elapsed();
                nFirstMax = std::max(nFirstMax, nRunFirstMs);
                nAgainMax = std::max(nAgainMax, nRunAgainMs);
                ps.set(QStringLiteral("product"), 1);           // 20261006 ZJH 品种 2：样例里没有模板
                REQUIRE(pTool->applyParams(ps, &strErr));
                CHECK(pTool->run(ctx) == quartz::abi::ToolStatus::ConfigError);
                CHECK(table.scalar(n.strName + QStringLiteral(".err")).value(0).toInt() == -12);
            }
        }
        MESSAGE("BV 样例模板首次切品种（这一帧里训练 + 找）最长 " << nFirstMax << " ms，命中缓存后最长 " << nAgainMax << " ms");
    }
    // 20261006 ZJH 装配：PLC 通道改接本机 FakePlc，相机是模拟相机
    FakePlc plc{FakePlc::Dialect::PcLink, 1024};
    REQUIRE_MESSAGE(plc.listen(&strErr), s8(strErr));
    QJsonArray arr = sol.comm.value(QStringLiteral("channels")).toArray();
    for (int i = 0; i < arr.size(); ++i) {
        QJsonObject ch = arr.at(i).toObject();
        QJsonObject tr = ch.value(QStringLiteral("transport")).toObject();
        tr.insert(QStringLiteral("type"), QStringLiteral("tcpClient"));
        tr.insert(QStringLiteral("host"), QStringLiteral("127.0.0.1"));
        tr.insert(QStringLiteral("port"), static_cast<int>(plc.port()));
        ch.insert(QStringLiteral("transport"), tr);
        arr[i] = ch;
    }
    sol.comm.insert(QStringLiteral("channels"), arr);
    quartz::vision::SimCameraConfig camTemplate;
    camTemplate.nPoolBlocks = 32;
    SolutionAssembler assembler{registry()};
    AlignAssembler alignAsm;
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), s8(strErr));
    REQUIRE_MESSAGE(alignAsm.build(sol, assembler, &strErr), s8(strErr));
    CHECK(alignAsm.positionStations().size() == nPositions);
    alignAsm.stop();
    assembler.stopAll();
}
