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
#include "FakePlc.h"
#include "HalconEngine.h"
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

// 20261006 ZJH 一份键齐全的 101 Model.xml：区域方式、训练框 = 块外扩 2 像素、参考点 = 指定点（TrainResult 与界面点相同）、整幅搜索
QByteArray modelXml(const Block& b, double dModelX, double dModelY) {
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
    return f.arg(kSceneH).arg(kSceneW).arg(dX, 0, 'f', 6).arg(dY, 0, 'f', 6).arg(dW, 0, 'f', 6).arg(dH, 0, 'f', 6)
        .arg(dModelX, 0, 'f', 6).arg(dModelY, 0, 'f', 6).toUtf8();
}

// 20261006 ZJH 三个标记的参考点（训练图坐标）
constexpr double kAx = 190.25, kAy = 160.5;   // 20261006 ZJH A
constexpr double kBx = 445.0, kBy = 355.0;    // 20261006 ZJH B
constexpr double kCx = 480.0, kCy = 110.0;    // 20261006 ZJH C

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

}  // namespace

// ============================================================================
// 20261006 ZJH 导入生成的东西
// ============================================================================

TEST_CASE("P1-5b S-TL-04 导入到可运行：位置工位 / 节点 / 参数 / 资产 / 位置映射 / 运行数据都对；重训失败与 301 只是警告；别的品种模板登记；重导不重复") {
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
    CHECK(pObj1->params.value(QStringLiteral("gamma")).toDouble() == doctest::Approx(0.9));   // 20261006 ZJH CamDisp1 开了 Gamma 0.9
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
    // ---- 20261006 ZJH 运行数据落盘；当前品种 2 没有模板 → 来源品种 1；品种 2、3（补齐的）登记「模板没装进位置工位」----
    AlignDataStore store(AlignDataStore::dirFor(root.recipes(), QStringLiteral("WS0")), cfg.vecWorkstations[0].storeShape());
    REQUIRE_MESSAGE(store.load(&strErr), s8(strErr));
    const std::shared_ptr<const AlignProductTable> pTable = store.products();
    REQUIRE(pTable);
    REQUIRE(pTable->vecProducts.size() == 3);
    int nSource = -9;
    CHECK_FALSE(alignTemplatesNotLoaded(pTable->vecProducts[0], kAlignTplKindTarget, 0, &nSource));
    CHECK(alignTemplatesNotLoaded(pTable->vecProducts[1], kAlignTplKindTarget, 0, &nSource));
    CHECK(nSource == 0);
    CHECK(alignTemplatesNotLoaded(pTable->vecProducts[1], kAlignTplKindObject, 1, nullptr));
    CHECK(alignTemplatesNotLoaded(pTable->vecProducts[1], kAlignTplKindCalib, 0, nullptr));
    CHECK_FALSE(alignTemplatesNotLoaded(pTable->vecProducts[1], kAlignTplKindObject, 0, nullptr));   // 20261006 ZJH 两边都没有 = 相同
    CHECK(alignTemplatesNotLoaded(pTable->vecProducts[2], kAlignTplKindTarget, 0, nullptr));
    // ---- 20261006 ZJH 警告（不算失败）：标定模板 1×1 重训失败、301 不可用、当前品种没模板、别的品种登记 ----
    CHECK(warnHas(out, QStringLiteral("重训失败")));
    CHECK(warnHas(out, QStringLiteral("301")));
    CHECK(warnHas(out, QStringLiteral("当前品种 2 没有定位模板")));
    CHECK(warnHas(out, QStringLiteral("品种 2, 3 的定位模板")));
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

TEST_CASE("P1-5b 评审 m11 导入后加大品种数：新加的品种按「模板没装进位置工位」登记（来源品种有模板的位置、类别），来源品种不变") {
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
    // 20261006 ZJH 结构页把品种数调大 → AlignWiring::ensureProductCounts / 引擎 start 都走 AlignDataStore::ensureProductCount
    AlignDataStore store(AlignDataStore::dirFor(root.recipes(), QStringLiteral("WS0")), cfg.vecWorkstations[0].storeShape());
    REQUIRE_MESSAGE(store.load(&strErr), s8(strErr));
    REQUIRE(store.productCount() == 3);
    REQUIRE_MESSAGE(store.ensureProductCount(5, &strErr), s8(strErr));
    const std::shared_ptr<const AlignProductTable> pTable = store.products();
    REQUIRE(pTable);
    REQUIRE(pTable->vecProducts.size() == 5);
    // 20261006 ZJH 新品种 4、5：来源品种（品种 1）有模板的（位置, 类别）都登记——引擎拍它们报定位工具无效，不拿品种 1 的模板去搜
    for (int p = 3; p < 5; ++p) {
        INFO("品种下标 ", p);
        int nSource = -9;
        CHECK(alignTemplatesNotLoaded(pTable->vecProducts[p], kAlignTplKindTarget, 0, &nSource));
        CHECK(nSource == 0);
        CHECK(alignTemplatesNotLoaded(pTable->vecProducts[p], kAlignTplKindObject, 1, nullptr));
        CHECK(alignTemplatesNotLoaded(pTable->vecProducts[p], kAlignTplKindCalib, 0, nullptr));
        CHECK_FALSE(alignTemplatesNotLoaded(pTable->vecProducts[p], kAlignTplKindObject, 0, nullptr));   // 20261006 ZJH 来源品种这里也没有 = 相同
    }
    CHECK_FALSE(alignTemplatesNotLoaded(pTable->vecProducts[0], kAlignTplKindTarget, 0, nullptr));   // 20261006 ZJH 来源品种自己不登记
}

// ============================================================================
// 20261006 ZJH 端到端：位置端口 ↔ 导入生成的位置工位 ↔ BV 粗定位节点
// ============================================================================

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
    // ---- 20261006 ZJH ⓪ 夹具品种 1 用 2v2 方式 7：导入只警告；装配期点名拒绝（BV 粗定位只出 aux0，D-058 文案）----
    const AlignImportOutcome out78 = fnImport();
    CHECK(warnHas(out78, QStringLiteral("2v2 方式 7/8")));
    REQUIRE_MESSAGE(assembler.build(sol, camTemplate, &strErr), s8(strErr));
    CHECK_FALSE(alignAsm.build(sol, assembler, &strErr));
    INFO("装配拒绝：", s8(strErr));
    CHECK(strErr.contains(QStringLiteral("2v2 方式 7/8")));
    CHECK(strErr.contains(QStringLiteral("aux1")));
    CHECK(strErr.contains(QString::fromUtf8(quartz::app::kAlignImportTargetNode)));   // 20261006 ZJH 点名定位节点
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
    int nReassembleAtSave = -1; // 20261006 ZJH 评审 m8：存盘那一刻全量重装已经调过几次（要在重装之前存）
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
        CHECK_FALSE(wiring.importDir(root.tmp.path() + QStringLiteral("/nope"), false, &outBad));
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
        CHECK_FALSE(wiring.importDir(fx.strRoot, false, &outCancel));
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
    REQUIRE_MESSAGE(wiring.importDir(fx.strRoot, false, &out), s8(out.strError + QStringLiteral("\n") + out.report.toText()));
    INFO("告警：", s8(out.lstWarnings.join(QLatin1Char('\n'))));
    CHECK(out.bOk);
    CHECK(out.lstStations == QStringList{QString::fromUtf8(kStation0), QString::fromUtf8(kStation1)});
    CHECK(nReassemble == 1);
    CHECK(bLastLine);
    CHECK_FALSE(bLastAlign);
    CHECK(nAfterImport == 1);
    CHECK(bLastRebuilt);           // 20261006 ZJH 评审 m9：重装成功 → 组合根据此让编辑器作废欠着的那次重装
    CHECK(nSave == 1);             // 20261006 ZJH 评审 m8：导入成功立即存盘
    CHECK(nReassembleAtSave == 0); // 20261006 ZJH 评审 m8：先存后装（装配崩了盘上的方案也已与运行数据一致）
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
    REQUIRE_MESSAGE(wiring.importDir(fx.strRoot, false, &out2), s8(out2.strError));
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
    REQUIRE_MESSAGE(wiring.importDir(fx.strRoot, true, &out3), s8(out3.strError));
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
// 20261006 ZJH 引擎侧：模板没装进位置工位的品种报定位工具无效
// ============================================================================

TEST_CASE("P1-5b 品种的模板没装进位置工位：拍这一侧报定位工具无效（不拿别的品种的模板去搜），另一侧照常") {
    AlignEngineRig rig;
    rig.plcCurrentAxis(1.0, 2.0, 0.0);
    // 20261006 ZJH 品种 1：目标位置 2 与标定位置 1 的模板不是位置工位里装的那份（来源品种 2）
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        QJsonObject o;
        o.insert(QStringLiteral("source"), 1);
        o.insert(QLatin1String(kAlignTplKindTarget), QJsonArray{1});
        o.insert(QLatin1String(kAlignTplKindCalib), QJsonArray{0});
        p.extra.insert(QLatin1String(kAlignTplNotLoadedKey), o);
    }));
    QString strErr;
    REQUIRE_MESSAGE(rig.start(&strErr), s8(strErr));
    const int nCallsBefore = static_cast<int>(rig.port.calls().size());
    const PlcReply tgt = rig.runCommand(20, {5});   // 20261006 ZJH FTGT 全部位置
    REQUIRE(tgt.bDone);
    CHECK(tgt.nR != 0);                             // 20261006 ZJH 回失败
    const AlignEngineStatus st = rig.engine->status();
    CHECK(st.eLastError == AlignErrCode::TargetSearchToolInvalid);
    CHECK(st.vecLastErrorPositions == QVector<int>{1});
    CHECK(st.strLastError.contains(QStringLiteral("没装进位置工位")));
    CHECK(static_cast<int>(rig.port.calls().size()) == nCallsBefore);   // 20261006 ZJH 没去拍
    const PlcReply obj = rig.runCommand(25, {5});   // 20261006 ZJH FOBJ：对象侧没登记，照常
    REQUIRE(obj.bDone);
    CHECK(obj.nR == 0);
    rig.engine->stop(true);
}

// ============================================================================
// 20261006 ZJH 可选：本机 BV 样例整套导入后可装配
// ============================================================================

TEST_CASE("P1-5b BV 样例（本机有 VSConfig 才跑）：整套导入成可装配的方案——位置工位数 = 位置数、101 模板全部装进节点" * doctest::skip(sampleMissing())) {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    RootGuard root;
    // 20261006 ZJH 先只读导入一遍，把每个（工位, 相机号）都映射到同一台模拟相机（样例三个工位共用一台海康相机）
    BvImportOptions io;
    io.bAllowUnsupported = true;   // 20261006 ZJH 样例 WS0 开了虚拟对象（P1 不支持），迁移预演放行
    BvImportResult res;
    QString strErr;
    REQUIRE_MESSAGE(BvConfigImporter::importDir(sampleRoot(), io, &res, &strErr), s8(strErr));
    AlignImportOptions opt;
    opt.bAllowUnsupported = true;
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
    int nBvNodes = 0;   // 20261006 ZJH BV 粗定位节点数
    for (const StationDef& st : sol.stations) {
        for (const FlowNode& n : st.flow.nodes) {
            if (n.strType == QStringLiteral("BvRoughLocate")) ++nBvNodes;
        }
    }
    CHECK(nBvNodes == 14);   // 20261006 ZJH 16 份 101 里目标 / 对象 / 标定 14 份（WS0 的 2 份虚拟对象归 P2 不装）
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
