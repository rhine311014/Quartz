// 20261014 ZJH Q11a-T3 周期交换（现场总线 / 网关式）实轴驱动与编解码的规格用例（设计 docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md §3，
// 裁定 Q11a-R3 / R4 / R5）。执行机构是一条照 AsmCyclicMap.h 约定走的脚本线程（内存寄存器上，整分支评审 A-I5 后写全）：
// 上电回显取当前序号、不执行；序号 0 不算指令；序号 ≠ 回显 → 锁存目标、回显 = 序号、清到位（整个输入块一笔写出）；走够设定的时间
// 把实际位置写成锁存的目标（原样搬两个字：格式与字序和目标一样）、置到位；停止位 1 → 中止、不收新指令；故障按设定注入。
// 另有写钩子扮的「立刻到位」执行机构（不起线程、结果确定）与挑着失败的字读写（评审 A-I2 / A-I3 / A-I4 的时序与失败路径）
#include <doctest/doctest.h>
#include "AsmCyclicMap.h"      // 被测：映射、设置校验与写法
#include "AsmCyclicMotion.h"   // 被测：驱动
#include "AsmPlcCodec.h"       // 被测：32 位浮点与字序
#include "AsmTestSupport.h"    // 内存寄存器
#include <QElapsedTimer>
#include <QThread>
#include <atomic>
#include <cmath>
#include <functional>
#include <limits>
#include <thread>

using namespace quartz::assembly;
using quartz::test::AsmMemoryIo;
namespace qal = quartz::align;
namespace cm = quartz::assembly::cyclicmap;

namespace {

constexpr int kO = 200;   // 20261014 ZJH 用例的输出块基址
constexpr int kI = 220;   // 20261014 ZJH 用例的输入块基址
constexpr quint16 kReadyInPos = static_cast<quint16>(cm::kStReady | cm::kStInPos);   // 20261014 ZJH 就绪且到位（停在原地）

// 20261014 ZJH 实轴（1–4 根）
qal::AxisVec axes(std::initializer_list<double> lst) {
    qal::AxisVec v;                                   // 20261014 ZJH 新实轴
    v.nCount = static_cast<int>(lst.size());          // 20261014 ZJH 根数
    int i = 0;
    for (double d : lst) v.arrV[static_cast<std::size_t>(i++)] = d;
    return v;
}

// 20261014 ZJH 等条件成立（最多 nMs 毫秒，2 ms 一看）
bool waitFor(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        if (fn()) return true;   // 20261014 ZJH 成了
        QThread::msleep(2);
    }
    return fn();                 // 20261014 ZJH 最后再看一次
}

// 20261014 ZJH 设置（缺省 32 位浮点、低字在前）
AsmCyclicDef defOf(AsmWordFormat eFmt = AsmWordFormat::F32, AsmWordOrder eOrder = AsmWordOrder::LowFirst) {
    AsmCyclicDef d;
    d.nOutBase = kO;
    d.nInBase = kI;
    d.eFormat = eFmt;
    d.eOrder = eOrder;
    return d;
}

// 20261014 ZJH 输入块（状态字、回显、故障码 0、实际位置 nAxes 根 0）：一笔写进寄存器
void pokeIn(AsmMemoryIo& io, quint16 nStatus, quint16 nEcho, int nAxes = 3) {
    QVector<quint16> v{nStatus, nEcho, 0};   // 20261014 ZJH 状态字、回显、故障码
    v += QVector<quint16>(2 * nAxes, 0);     // 20261014 ZJH 实际位置
    io.poke(kI, v);
}

// 20261014 ZJH 执行机构扫一拍（写钩子里用，立刻到位）：停止位 0、序号 ≠ 0 且 ≠ 回显、就绪 → 按此刻的目标走到、回显 = 序号（整个输入块一笔写出）
void scanInstant(AsmMemoryIo& m, int nAxes) {
    const QVector<quint16> o = m.peek(kO, cm::outWords(nAxes));   // 20261014 ZJH 输出块
    const QVector<quint16> in = m.peek(kI, cm::kActual);          // 20261014 ZJH 输入块头
    const quint16 nSeq = o.at(cm::kSeq);                          // 20261014 ZJH 此刻的序号
    if ((o.at(cm::kCtrl) & cm::kCtrlHalt) || nSeq == 0 || nSeq == in.at(cm::kEcho) || !(in.at(cm::kStatus) & cm::kStReady)) return;
    QVector<quint16> v{kReadyInPos, nSeq, 0};                     // 20261014 ZJH 到位、回显 = 序号、无故障
    v += o.mid(cm::kTarget, 2 * nAxes);                           // 20261014 ZJH 实际位置 = 目标
    m.poke(kI, v);
}

// 20261014 ZJH 写钩子扮的「立刻到位」执行机构：每次写过输出块就扫一拍
void armInstant(AsmMemoryIo& io, int nAxes) {
    io.setHook([nAxes](AsmMemoryIo& m, int nAddr, const QVector<quint16>& vec) {
        if (nAddr + vec.size() <= kO || nAddr >= kO + cm::outWords(nAxes)) return;   // 20261014 ZJH 不是输出块
        scanInstant(m, nAxes);
    });
}

// 20261014 ZJH 挑着失败的字读写：包一块内存寄存器，条件为真的那笔读 / 写失败（失败的写不落到寄存器上、不触发写钩子）
class FlakyIo final : public quartz::vision::IWordIo {
public:
    explicit FlakyIo(AsmMemoryIo& io) : m_io(io) {}
    std::function<bool(int nAddr, const QVector<quint16>& vec)> failWrite;   // 20261014 ZJH 真 = 这一笔写失败
    std::function<bool(int nAddr, int nCount)> failRead;                     // 20261014 ZJH 真 = 这一笔读失败

    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, quartz::vision::WordIoError* pError, QString* pMsg) override {
        if (failRead && failRead(nAddr, nCount)) {
            if (pError) *pError = quartz::vision::WordIoError::Timeout;
            if (pMsg) *pMsg = QStringLiteral("挑着失败的读");
            return false;
        }
        return m_io.readWords(nAddr, nCount, pOut, pError, pMsg);
    }
    bool writeWords(int nAddr, const QVector<quint16>& vec, quartz::vision::WordIoError* pError, QString* pMsg) override {
        if (failWrite && failWrite(nAddr, vec)) {
            if (pError) *pError = quartz::vision::WordIoError::Timeout;   // 20261014 ZJH 应答超时：可能送到了也可能没有
            if (pMsg) *pMsg = QStringLiteral("挑着失败的写");
            return false;
        }
        return m_io.writeWords(nAddr, vec, pError, pMsg);
    }

private:
    AsmMemoryIo& m_io;   // 20261014 ZJH 真寄存器
};

// 20261014 ZJH 照约定走的执行机构（脚本线程，1 ms 一拍）。用例改它的设定（原子量）造各种情形；析构时停线程。
// bDropReadyOnHalt：停止位为 1 时掉就绪、清 0 后 nReadyBackMs 恢复（MC_Stop 一类写法，评审 B-S1）；没就绪时来了新指令 → 故障 99
struct Actuator {
    AsmMemoryIo& io;
    int nAxes;
    std::atomic<int> nMoveMs{20};                // 走一笔要多久
    std::atomic<bool> bArrive{true};             // 假 = 永远走不到（超时用例）
    std::atomic<int> nFaultAfterAccept{-1};      // ≥ 0：收下指令后这么多 ms 报故障（故障码 77）
    std::atomic<bool> bDropReadyOnHalt{false};   // 停止位为 1 时掉就绪
    std::atomic<int> nReadyBackMs{30};           // 停止位清 0 之后多久恢复就绪
    std::atomic<int> nAccepted{0};               // 收下了几笔指令
    std::atomic<bool> bHaltSeen{false};          // 走的途中被停止位中止过
    std::atomic<bool> bQuit{false};
    // 20261014 ZJH 下面是执行机构自己的状态（构造时上电写好，之后只有线程碰）
    quint16 nStatus = kReadyInPos;   // 状态字：上电就绪、停在原地
    quint16 nEcho = 0;               // 回显
    quint16 nFault = 0;              // 故障码
    QVector<quint16> vecActual;      // 实际位置（两个字一根）
    std::thread th;

    Actuator(AsmMemoryIo& ioIn, int nAxesIn) : io(ioIn), nAxes(nAxesIn) {
        nEcho = io.peek(kO + cm::kSeq);                   // 20261014 ZJH 上电：回显取当前序号、不执行
        vecActual = io.peek(kI + cm::kActual, 2 * nAxes);  // 20261014 ZJH 实际位置（用例可先放好）
        publish();                                        // 20261014 ZJH 上电的输入块
        th = std::thread([this] { loop(); });
    }
    ~Actuator() {
        bQuit = true;
        th.join();
    }
    void setBit(quint16 nBit, bool bOn) { nStatus = static_cast<quint16>(bOn ? (nStatus | nBit) : (nStatus & ~nBit)); }
    void publish() {   // 20261014 ZJH 整个输入块一笔写出（网关一拍刷新一整块：驱动不会读到半新半旧的块）
        QVector<quint16> v{nStatus, nEcho, nFault};
        v += vecActual;
        io.poke(kI, v);
    }
    void loop() {
        const int nOut = cm::outWords(nAxes);   // 输出块字数
        QVector<quint16> vecTarget;             // 锁存的目标
        bool bMoving = false;                   // 正在走
        bool bReadyPending = false;             // 停止位清了、等着恢复就绪
        QElapsedTimer tMove;                    // 这一笔走了多久
        QElapsedTimer tReady;                   // 停止位清 0 之后多久
        while (!bQuit.load()) {
            const QVector<quint16> o = io.peek(kO, nOut);   // 20261014 ZJH 一次读完输出块
            const bool bHalt = (o.at(cm::kCtrl) & cm::kCtrlHalt) != 0;
            const quint16 nSeq = o.at(cm::kSeq);
            const bool bFaulted = (nStatus & cm::kStFault) != 0;
            if (bHalt) {   // 20261014 ZJH 停止位：中止这一笔、保持停住、不收新指令
                if (bMoving) {
                    bMoving = false;
                    bHaltSeen = true;
                }
                if (bDropReadyOnHalt.load()) setBit(cm::kStReady, false);
                bReadyPending = false;
            } else {
                if (!(nStatus & cm::kStReady) && !bFaulted && bDropReadyOnHalt.load()) {   // 20261014 ZJH 停止位清了：过一会儿恢复就绪
                    if (!bReadyPending) {
                        bReadyPending = true;
                        tReady.start();
                    }
                    if (tReady.elapsed() >= nReadyBackMs.load()) {
                        setBit(cm::kStReady, true);
                        bReadyPending = false;
                    }
                }
                if (nSeq != 0 && nSeq != nEcho && !bFaulted) {   // 20261014 ZJH 新指令（走的途中也收：按新目标走）
                    nEcho = nSeq;
                    if (!(nStatus & cm::kStReady)) {   // 20261014 ZJH 没就绪来了指令：MC_Stop 停的过程中拒运动指令
                        nFault = 99;
                        setBit(cm::kStFault, true);
                        bMoving = false;
                    } else {
                        vecTarget = o.mid(cm::kTarget, 2 * nAxes);   // 20261014 ZJH 锁存目标
                        setBit(cm::kStInPos, false);                  // 20261014 ZJH 与回显同一拍清到位
                        bMoving = true;
                        ++nAccepted;
                        tMove.start();
                    }
                }
            }
            if (bMoving) {
                if (nFaultAfterAccept.load() >= 0 && tMove.elapsed() >= nFaultAfterAccept.load()) {   // 20261014 ZJH 途中出故障
                    nFault = 77;
                    setBit(cm::kStFault, true);
                    bMoving = false;
                } else if (bArrive.load() && tMove.elapsed() >= nMoveMs.load()) {   // 20261014 ZJH 走到：实际位置 = 锁存的目标、置到位
                    vecActual = vecTarget;
                    setBit(cm::kStInPos, true);
                    bMoving = false;
                }
            }
            setBit(cm::kStMoving, bMoving);
            publish();
            QThread::msleep(1);
        }
    }
};

}   // namespace

// ============================================================================
// 编解码
// ============================================================================

TEST_CASE("Q11a-T3 codec: 32-bit float and x1000 integer, low-first and high-first word orders, the exact words") {
    QVector<quint16> v(2, 0);
    REQUIRE(putValue(&v, 0, 1.0, AsmWordFormat::F32, AsmWordOrder::HighFirst));   // 20261014 ZJH 1.0f = 0x3F800000
    CHECK(v[0] == 0x3F80);
    CHECK(v[1] == 0x0000);
    REQUIRE(putValue(&v, 0, 1.0, AsmWordFormat::F32, AsmWordOrder::LowFirst));
    CHECK(v[0] == 0x0000);
    CHECK(v[1] == 0x3F80);
    REQUIRE(putValue(&v, 0, 1.5, AsmWordFormat::I32k, AsmWordOrder::HighFirst));  // 20261014 ZJH 1500 = 0x000005DC
    CHECK(v[0] == 0x0000);
    CHECK(v[1] == 0x05DC);
    REQUIRE(putValue(&v, 0, -1.5, AsmWordFormat::I32k, AsmWordOrder::LowFirst));  // 20261014 ZJH −1500 = 0xFFFFFA24
    CHECK(v[0] == 0xFA24);
    CHECK(v[1] == 0xFFFF);
    for (const AsmWordFormat f : {AsmWordFormat::F32, AsmWordFormat::I32k}) {
        for (const AsmWordOrder o : {AsmWordOrder::LowFirst, AsmWordOrder::HighFirst}) {
            INFO("format ", static_cast<int>(f), " order ", static_cast<int>(o));
            REQUIRE(putValue(&v, 0, -123.25, f, o));
            double d = 0.0;
            REQUIRE(getValue(v, 0, f, o, &d));
            CHECK(d == -123.25);                                           // 20261014 ZJH 两种格式都精确（−123.25 在单精度与 × 1000 里都是精确值）
        }
    }
    CHECK_FALSE(putValue(&v, 0, std::nan(""), AsmWordFormat::F32, AsmWordOrder::LowFirst));
    CHECK_FALSE(putValue(&v, 0, 1.0e39, AsmWordFormat::F32, AsmWordOrder::LowFirst));   // 20261014 ZJH 超单精度
    CHECK_FALSE(putValue(&v, 0, 3.0e6, AsmWordFormat::I32k, AsmWordOrder::LowFirst));   // 20261014 ZJH × 1000 超 int32
    CHECK_FALSE(putValue(&v, 1, 1.0, AsmWordFormat::F32, AsmWordOrder::LowFirst));      // 20261014 ZJH 越界
    QVector<quint16> vNan{0x0000, 0x7FC0};                                 // 20261014 ZJH 低字在前的 NaN
    double d = 0.0;
    CHECK_FALSE(getValue(vNan, 0, AsmWordFormat::F32, AsmWordOrder::LowFirst, &d));
    // 20261014 ZJH 评审 A-M4：非零的非规格化数拒——字序配反的典型结果（12.5 低字在前写成 {0x0000, 0x4148}，按高字在前读 = 0x00004148 ≈ 2.3e-41）
    REQUIRE(putValue(&v, 0, 12.5, AsmWordFormat::F32, AsmWordOrder::LowFirst));
    CHECK_FALSE(getValue(v, 0, AsmWordFormat::F32, AsmWordOrder::HighFirst, &d));
    REQUIRE(getValue(v, 0, AsmWordFormat::F32, AsmWordOrder::LowFirst, &d));
    CHECK(d == 12.5);
    QVector<quint16> vNegZero{0x0000, 0x8000};                             // 20261014 ZJH 低字在前的 −0：零照收（不是非规格化数）
    REQUIRE(getValue(vNegZero, 0, AsmWordFormat::F32, AsmWordOrder::LowFirst, &d));
    CHECK(d == 0.0);
}

TEST_CASE("Q11a-T3 cyclic def: bases must fit below 65536 and the two blocks must not overlap; keys and texts both ways; equality compares every field") {
    AsmCyclicDef d = defOf();
    QString strWhy;
    CHECK(d.validate(3, &strWhy));
    d.nInBase = kO + cm::outWords(3) - 1;                                  // 20261014 ZJH 输入块压住输出块最后一个字
    CHECK_FALSE(d.validate(3, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("重叠")));
    d.nInBase = kO + cm::outWords(3);                                      // 20261014 ZJH 紧挨着：不重叠
    CHECK(d.validate(3, &strWhy));
    CHECK_FALSE(d.validate(4, &strWhy));                                   // 20261014 ZJH 四轴输出块多两个字：又重叠了
    d = defOf();
    d.nOutBase = 65536 - cm::outWords(3);                                  // 20261014 ZJH 最后一个字正好 65535
    d.nInBase = 0;
    CHECK(d.validate(3, &strWhy));
    d.nOutBase += 1;
    CHECK_FALSE(d.validate(3, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("输出块")));
    d = defOf();
    d.nInBase = -1;
    CHECK_FALSE(d.validate(3, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("输入块")));
    // 20261014 ZJH 评审 A-M1：基址接近 INT_MAX——「基址 + 字数」会有符号溢出回绕成负数，比较写法不对时会放行
    d = defOf();
    d.nOutBase = std::numeric_limits<int>::max();
    CHECK_FALSE(d.validate(3, &strWhy));
    d = defOf();
    d.nInBase = std::numeric_limits<int>::max() - 2;
    CHECK_FALSE(d.validate(3, &strWhy));
    AsmWordFormat f = AsmWordFormat::I32k;
    REQUIRE(asmWordFormatOf(asmWordFormatKey(AsmWordFormat::F32), &f));
    CHECK(f == AsmWordFormat::F32);
    CHECK_FALSE(asmWordFormatOf(QStringLiteral("real"), &f));
    AsmWordOrder o = AsmWordOrder::LowFirst;
    REQUIRE(asmWordOrderOf(asmWordOrderKey(AsmWordOrder::HighFirst), &o));
    CHECK(o == AsmWordOrder::HighFirst);
    CHECK_FALSE(asmWordOrderOf(QStringLiteral("big"), &o));
    CHECK_FALSE(asmWordFormatText(AsmWordFormat::F32).isEmpty());
    CHECK(asmWordOrderText(AsmWordOrder::LowFirst) != asmWordOrderText(AsmWordOrder::HighFirst));
    // 20261014 ZJH 相等逐项比（向导「设置变了没」与重装判断靠它）
    const AsmCyclicDef base = defOf();
    AsmCyclicDef x = base;
    CHECK(x == base);
    CHECK_FALSE(x != base);
    x.nOutBase += 1;
    CHECK(x != base);
    x = base;
    x.nInBase += 1;
    CHECK(x != base);
    x = base;
    x.eFormat = AsmWordFormat::I32k;
    CHECK(x != base);
    x = base;
    x.eOrder = AsmWordOrder::HighFirst;
    CHECK(x != base);
}

// ============================================================================
// 驱动
// ============================================================================

TEST_CASE("Q11a-T3 cyclic move: the targets go with the old echo (no new command), then the control word and a new sequence in one write; arrives when the echo matches and in-position is set; reads back the target") {
    for (const AsmWordFormat f : {AsmWordFormat::F32, AsmWordFormat::I32k}) {
        for (const AsmWordOrder o : {AsmWordOrder::LowFirst, AsmWordOrder::HighFirst}) {
            INFO("format ", static_cast<int>(f), " order ", static_cast<int>(o));
            AsmMemoryIo io;
            io.poke(kO + cm::kSeq, {41});                                  // 20261014 ZJH 上一笔的序号（执行机构上电把回显取成它）
            Actuator act(io, 3);
            AsmCyclicMotion motion(&io, defOf(f, o), 3, 1);
            bool bTimeout = true;
            QString strErr;
            REQUIRE_MESSAGE(motion.moveAxes(axes({12.5, -3.25, 0.75}), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
            CHECK_FALSE(bTimeout);
            const auto log = io.writeLog();                                // 20261014 ZJH 写序（执行机构不经写口，日志里只有驱动的写）
            REQUIRE(log.size() == 2);
            CHECK(log[0].first == kO + cm::kSeq);                          // 20261014 ZJH ① 序号与全部目标一笔、控制字不碰
            REQUIRE(log[0].second.size() == 1 + 2 * 3);
            CHECK(log[0].second[0] == 41);                                 // 20261014 ZJH 序号 = 回显（没有新指令）
            QVector<quint16> vecWant(6, 0);                                // 20261014 ZJH 目标应编成的字
            REQUIRE(putValue(&vecWant, 0, 12.5, f, o));
            REQUIRE(putValue(&vecWant, 2, -3.25, f, o));
            REQUIRE(putValue(&vecWant, 4, 0.75, f, o));
            CHECK(log[0].second.mid(1) == vecWant);
            CHECK(log[1].first == kO + cm::kCtrl);                         // 20261014 ZJH ② 控制字 0 与新序号一笔
            CHECK(log[1].second == QVector<quint16>{0, 42});
            CHECK(act.nAccepted.load() == 1);
            qal::AxisVec cur;
            REQUIRE_MESSAGE(motion.readAxes(&cur, &strErr), strErr.toStdString());
            CHECK(cur.nCount == 3);
            CHECK(cur.arrV[0] == 12.5);
            CHECK(cur.arrV[1] == -3.25);
            CHECK(cur.arrV[2] == 0.75);
        }
    }
}

TEST_CASE("Q11a-T3 cyclic move: a stale echo and in-position from before do not count; the move waits for this command") {
    AsmMemoryIo io;
    Actuator act(io, 3);
    act.nMoveMs = 150;                                                     // 20261014 ZJH 慢执行机构
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    bool bTimeout = false;
    QString strErr;
    REQUIRE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 2000, nullptr, &bTimeout, &strErr));   // 20261014 ZJH 先走一笔：回显与到位都是这一笔的
    QElapsedTimer t;
    t.start();
    REQUIRE_MESSAGE(motion.moveAxes(axes({4.0, 5.0, 6.0}), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK(t.elapsed() >= 140);                                             // 20261014 ZJH 等到这一笔真走完（不是上一笔的到位）
    qal::AxisVec cur;
    REQUIRE(motion.readAxes(&cur, &strErr));
    CHECK(cur.arrV[0] == 4.0);                                             // 20261014 ZJH 返回时已在新目标
}

TEST_CASE("Q11a-T3 cyclic move: a fault or not-ready actuator is refused before anything is written, naming the fault code") {
    AsmMemoryIo io;
    io.poke(kI + cm::kStatus, {static_cast<quint16>(cm::kStReady | cm::kStFault)});
    io.poke(kI + cm::kFault, {42});
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("42")));
    CHECK(strErr.contains(QStringLiteral("没下发")));
    CHECK(io.writeLog().isEmpty());
    io.poke(kI + cm::kStatus, {0});                                        // 20261014 ZJH 没就绪（停止位没置着：执行机构自己的事）
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("就绪")));
    CHECK(io.writeLog().isEmpty());
    CHECK_FALSE(bTimeout);
}

// 20261014 ZJH 评审 B-S1：停止位置着（上一笔留下的）且没就绪——不当成「执行机构自己没就绪」拒，而是单独清停止位、等就绪；
// 一直不就绪：超时、新指令没发、停止位重新置上。清停止位那一笔写失败：照说、没发新指令
TEST_CASE("Q11a review B-S1 cyclic: with the halt bit left set and the actuator not ready, the move clears the halt bit alone and waits for ready; never ready times out without a new command and sets the halt bit again") {
    AsmMemoryIo io;
    io.poke(kO, {cm::kCtrlHalt, 5});                                       // 20261014 ZJH 停止位置着、序号 5
    pokeIn(io, 0, 5);                                                      // 20261014 ZJH 没就绪、回显 5
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 120, nullptr, &bTimeout, &strErr));
    CHECK(bTimeout);
    CHECK(strErr.contains(QStringLiteral("就绪超时")));
    CHECK(strErr.contains(QStringLiteral("已置停止位")));
    const auto log = io.writeLog();
    REQUIRE(log.size() == 3);
    CHECK(log[0].first == kO + cm::kSeq);                                  // 20261014 ZJH ① 序号 = 回显、目标
    CHECK(log[0].second.at(0) == 5);
    CHECK(log[1].first == kO + cm::kCtrl);                                 // 20261014 ZJH ①b 单独清停止位（不带新序号）
    CHECK(log[1].second == QVector<quint16>{0});
    CHECK(log[2].first == kO + cm::kCtrl);                                 // 20261014 ZJH 截止：重新置上
    CHECK(log[2].second == QVector<quint16>{cm::kCtrlHalt});
    CHECK(io.peek(kO + cm::kSeq) == 5);                                    // 20261014 ZJH 没发新指令
    // 20261014 ZJH 清停止位那一笔写失败
    FlakyIo fio(io);
    fio.failWrite = [](int nAddr, const QVector<quint16>& v) { return nAddr == kO + cm::kCtrl && v == QVector<quint16>{0}; };
    AsmCyclicMotion motion2(&fio, defOf(), 3, 1);
    io.clearWriteLog();
    CHECK_FALSE(motion2.moveAxes(axes({1.0, 2.0, 3.0}), 120, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("清周期交换的停止位")));
    CHECK(strErr.contains(QStringLiteral("没发新指令")));
    CHECK(io.peek(kO + cm::kCtrl) == cm::kCtrlHalt);
    CHECK(io.peek(kO + cm::kSeq) == 5);
}

TEST_CASE("Q11a-T3 cyclic move: a fault while moving fails with the fault code and sets the halt bit") {
    AsmMemoryIo io;
    Actuator act(io, 3);
    act.nMoveMs = 500;
    act.nFaultAfterAccept = 30;                                            // 20261014 ZJH 收下 30 ms 后出故障
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 2000, nullptr, &bTimeout, &strErr));
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("77")));
    CHECK(strErr.contains(QStringLiteral("已置停止位")));
    CHECK(io.peek(kO + cm::kCtrl) == cm::kCtrlHalt);                       // 20261014 ZJH 置了停止位
}

TEST_CASE("Q11a-T3 cyclic move: stop sets the halt bit and the actuator halts; the next move clears it") {
    AsmMemoryIo io;
    Actuator act(io, 3);
    act.nMoveMs = 2000;                                                    // 20261014 ZJH 走得很慢
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    std::atomic_bool bStop{false};
    std::thread th([&bStop] { QThread::msleep(80); bStop.store(true); });
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 5000, &bStop, &bTimeout, &strErr));
    th.join();
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("停止位")));
    CHECK(io.peek(kO + cm::kCtrl) == cm::kCtrlHalt);
    REQUIRE(waitFor([&] { return act.bHaltSeen.load(); }, 1000));   // 20261014 ZJH 执行机构看到停止位、停了
    CHECK(motion.driveInfo().bStopHalts);
    act.nMoveMs = 10;
    bStop = false;
    REQUIRE_MESSAGE(motion.moveAxes(axes({4.0, 5.0, 6.0}), 2000, &bStop, &bTimeout, &strErr), strErr.toStdString());
    CHECK(io.peek(kO + cm::kCtrl) == 0);                                   // 20261014 ZJH 下一笔清了停止位
    CHECK(act.nAccepted.load() == 2);
}

// 20261014 ZJH 评审 B-S1：MC_Stop 一类写法停止位为 1 时掉就绪——被停之后的下一笔不能当「没就绪」拒（原来会永远拒，只能重启），
// 也不能清停止位的同一拍就发新指令（执行机构还没就绪，拒指令报故障 99）：先清、等就绪、再发
TEST_CASE("Q11a review B-S1 cyclic: an actuator that drops ready while the halt bit is set (MC_Stop style) recovers: the next move clears the halt bit, waits for ready, then sends") {
    AsmMemoryIo io;
    Actuator act(io, 3);
    act.bDropReadyOnHalt = true;
    act.nMoveMs = 2000;
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    std::atomic_bool bStop{false};
    std::thread th([&bStop] { QThread::msleep(60); bStop.store(true); });
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 5000, &bStop, &bTimeout, &strErr));
    th.join();
    REQUIRE(waitFor([&] { return (io.peek(kI + cm::kStatus) & cm::kStReady) == 0; }, 1000));   // 20261014 ZJH 停止位为 1：掉了就绪
    act.nMoveMs = 10;
    bStop = false;
    REQUIRE_MESSAGE(motion.moveAxes(axes({4.0, 5.0, 6.0}), 2000, &bStop, &bTimeout, &strErr), strErr.toStdString());
    CHECK(act.nAccepted.load() == 2);
    CHECK(io.peek(kI + cm::kFault) == 0);                                  // 20261014 ZJH 没在没就绪时收到指令
    qal::AxisVec cur;
    REQUIRE(motion.readAxes(&cur, &strErr));
    CHECK(cur.arrV[0] == 4.0);
}

// 20261014 ZJH 评审 A-I1：停止位底下悬着一个没被收下的序号（按停时 ② 刚写出去、执行机构还没扫到）。下一笔先把序号写回回显（作废它）再清停止位——
// 否则清停止位那一拍执行机构就把悬着的序号当新指令收下（MC_Stop 写法此时还没就绪：故障 99）
TEST_CASE("Q11a review A-I1 cyclic: a sequence left pending under the halt bit is voided before the halt bit is cleared") {
    AsmMemoryIo io;
    io.poke(kO, {cm::kCtrlHalt, 8});                                       // 20261014 ZJH 停止位置着、序号 8（执行机构上电回显 8）
    Actuator act(io, 3);
    act.bDropReadyOnHalt = true;
    act.nMoveMs = 10;
    REQUIRE(waitFor([&] { return (io.peek(kI + cm::kStatus) & cm::kStReady) == 0; }, 1000));   // 20261014 ZJH 停止位为 1：掉了就绪
    io.poke(kO + cm::kSeq, {9});                                           // 20261014 ZJH 悬着的序号 9（停止位置着，执行机构不收）
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    bool bTimeout = false;
    QString strErr;
    REQUIRE_MESSAGE(motion.moveAxes(axes({4.0, 5.0, 6.0}), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK(act.nAccepted.load() == 1);                                      // 20261014 ZJH 只收了这一笔
    CHECK(io.peek(kI + cm::kFault) == 0);
    CHECK(io.peek(kO + cm::kSeq) == 10);                                   // 20261014 ZJH 新序号避开悬着的 9
    qal::AxisVec cur;
    REQUIRE(motion.readAxes(&cur, &strErr));
    CHECK(cur.arrV[1] == 5.0);
}

// 20261014 ZJH 评审 A-I2：输出块里悬着上一笔没被收下的序号 6（回显 5）。执行机构恰在 ⓪ 与 ① 之间收下 6（带着旧目标、立刻到位），
// 之后到 ② 之前不再扫——新序号若是「回显 + 1」= 6，就和执行机构手上那一笔同号，旧目标上的「回显 6 + 到位」会被当成这一笔到位。
// 新序号避开悬着的序号（7），执行机构见新号按新目标走
TEST_CASE("Q11a review A-I2 cyclic: a pending sequence accepted between the first read and the block write is not mistaken for this command") {
    AsmMemoryIo io;
    QVector<quint16> vecOld(6, 0);                                         // 20261014 ZJH 悬着那一笔的目标（1, 1, 1）
    for (int k = 0; k < 3; ++k) REQUIRE(putValue(&vecOld, 2 * k, 1.0, AsmWordFormat::F32, AsmWordOrder::LowFirst));
    QVector<quint16> vecOut{0, 6};                                         // 20261014 ZJH 控制字 0、悬着的序号 6
    vecOut += vecOld;
    io.poke(kO, vecOut);
    pokeIn(io, kReadyInPos, 5);                                            // 20261014 ZJH 就绪到位、回显 5
    io.setHook([vecOld](AsmMemoryIo& m, int nAddr, const QVector<quint16>&) {
        if (nAddr == kO + cm::kSeq) {   // 20261014 ZJH ① 那一笔：扮「⓪ 与 ① 之间收下了 6、带旧目标立刻到位」，到 ② 之前不再扫
            QVector<quint16> v{kReadyInPos, 6, 0};
            v += vecOld;
            m.poke(kI, v);
            return;
        }
        scanInstant(m, 3);              // 20261014 ZJH ② 那一笔：扫一拍
    });
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    bool bTimeout = false;
    QString strErr;
    REQUIRE_MESSAGE(motion.moveAxes(axes({4.0, 5.0, 6.0}), 1000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK(io.peek(kO + cm::kSeq) == 7);                                    // 20261014 ZJH 新序号避开悬着的 6
    qal::AxisVec cur;
    REQUIRE(motion.readAxes(&cur, &strErr));
    CHECK(cur.arrV[0] == 4.0);                                             // 20261014 ZJH 走到的是这一笔的目标（不是悬着那笔的 1.0）
}

TEST_CASE("Q11a-T3 cyclic move: never arriving times out and sets the halt bit") {
    AsmMemoryIo io;
    Actuator act(io, 3);
    act.bArrive = false;
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    bool bTimeout = false;
    QString strErr;
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 120, nullptr, &bTimeout, &strErr));
    CHECK(bTimeout);
    CHECK(t.elapsed() >= 110);
    CHECK(strErr.contains(QStringLiteral("超时")));
    CHECK(io.peek(kO + cm::kCtrl) == cm::kCtrlHalt);
}

TEST_CASE("Q11a-T3 cyclic move: four axes use two more words in each block; a wrong axis count or an unencodable target writes nothing") {
    AsmMemoryIo io;
    Actuator act(io, 4);
    AsmCyclicMotion motion(&io, defOf(AsmWordFormat::I32k), 4, 1);
    CHECK(motion.axisCount() == 4);
    bool bTimeout = false;
    QString strErr;
    REQUIRE_MESSAGE(motion.moveAxes(axes({1.0, 2.0, 3.0, 4.5}), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    double d = 0.0;
    REQUIRE(getValue(io.peek(kO, cm::outWords(4)), cm::kTarget + 6, AsmWordFormat::I32k, AsmWordOrder::LowFirst, &d));   // 20261014 ZJH 第 4 根在 O+8..9
    CHECK(d == 4.5);
    qal::AxisVec cur;
    REQUIRE(motion.readAxes(&cur, &strErr));
    CHECK(cur.nCount == 4);
    CHECK(cur.arrV[3] == 4.5);                                             // 20261014 ZJH I+9..10
    io.clearWriteLog();
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 500, nullptr, &bTimeout, &strErr));   // 20261014 ZJH 三根目标
    CHECK(strErr.contains(QStringLiteral("轴数不对")));
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0e9, 4.0}), 500, nullptr, &bTimeout, &strErr));   // 20261014 ZJH × 1000 超 int32
    CHECK(strErr.contains(QStringLiteral("第 3 根")));
    CHECK(io.writeLog().isEmpty());
}

TEST_CASE("Q11a-T3 cyclic sequence: echo plus one, wrapping past 65535 skips 0; the new sequence differs from both the echo and a pending one") {
    CHECK(AsmCyclicMotion::nextSeq(0) == 1);
    CHECK(AsmCyclicMotion::nextSeq(41) == 42);
    CHECK(AsmCyclicMotion::nextSeq(65534) == 65535);
    CHECK(AsmCyclicMotion::nextSeq(65535) == 1);
    for (int n = 0; n <= 65535; n += 4097) CHECK(AsmCyclicMotion::nextSeq(static_cast<quint16>(n)) != static_cast<quint16>(n));
    // 20261014 ZJH 评审 A-I2：撞上输出块里悬着的序号就再下一个
    CHECK(AsmCyclicMotion::pickSeq(41, 41) == 42);                         // 20261014 ZJH 没悬着（序号 = 回显）
    CHECK(AsmCyclicMotion::pickSeq(41, 0) == 42);                          // 20261014 ZJH 从站映像刚清零
    CHECK(AsmCyclicMotion::pickSeq(41, 42) == 43);                         // 20261014 ZJH 悬着 42：跳过
    CHECK(AsmCyclicMotion::pickSeq(65534, 65535) == 1);                    // 20261014 ZJH 跳过 65535 再回绕、跳过 0
    CHECK(AsmCyclicMotion::pickSeq(65535, 1) == 2);                        // 20261014 ZJH 回绕后撞上 1
    AsmMemoryIo io;
    io.poke(kO + cm::kSeq, {65535});                                       // 20261014 ZJH 执行机构上电回显 65535
    Actuator act(io, 3);
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    bool bTimeout = false;
    QString strErr;
    REQUIRE_MESSAGE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK(io.peek(kO + cm::kSeq) == 1);
}

TEST_CASE("Q11a-T3 cyclic read: one read of the whole input block; an undecodable value, an all-zero status or a link failure is named; a fault does not block reading") {
    AsmMemoryIo io;
    io.poke(kI + cm::kStatus, {static_cast<quint16>(cm::kStReady | cm::kStFault)});   // 20261014 ZJH 有故障也照读位置
    QVector<quint16> vecAct(6, 0);
    REQUIRE(putValue(&vecAct, 0, 7.5, AsmWordFormat::F32, AsmWordOrder::LowFirst));
    REQUIRE(putValue(&vecAct, 2, -1.0, AsmWordFormat::F32, AsmWordOrder::LowFirst));
    REQUIRE(putValue(&vecAct, 4, 0.25, AsmWordFormat::F32, AsmWordOrder::LowFirst));
    io.poke(kI + cm::kActual, vecAct);
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    qal::AxisVec cur;
    QString strErr;
    const int nReads0 = io.reads();
    REQUIRE_MESSAGE(motion.readAxes(&cur, &strErr), strErr.toStdString());
    CHECK(io.reads() - nReads0 == 1);                                      // 20261014 ZJH 一次读完
    CHECK(cur.arrV[0] == 7.5);
    CHECK(cur.arrV[1] == -1.0);
    // 20261014 ZJH 评审 A-M4：字序配反（驱动按高字在前读低字在前写的 7.5）——非规格化数拒，报错点名第几根并提示字序 / 格式
    AsmCyclicMotion swapped(&io, defOf(AsmWordFormat::F32, AsmWordOrder::HighFirst), 3, 1);
    CHECK_FALSE(swapped.readAxes(&cur, &strErr));
    CHECK(strErr.contains(QStringLiteral("第 1 根")));
    CHECK(strErr.contains(QStringLiteral("配反")));
    io.poke(kI + cm::kActual + 2, {0x0000, 0x7FC0});                       // 20261014 ZJH 第 2 根读成 NaN
    CHECK_FALSE(motion.readAxes(&cur, &strErr));
    CHECK(strErr.contains(QStringLiteral("第 2 根")));
    // 20261014 ZJH 评审 A-M5：状态字全 0（网关断总线清零、执行机构没上电）——位置不可信，拒
    pokeIn(io, 0, 0);
    CHECK_FALSE(motion.readAxes(&cur, &strErr));
    CHECK(strErr.contains(QStringLiteral("状态字为 0")));
    io.setFailRead(true);
    CHECK_FALSE(motion.readAxes(&cur, &strErr));
    CHECK(strErr.contains(QStringLiteral("输入块")));
}

// 20261014 ZJH 评审 A-I3 / A-I4：① 写失败——什么都没发；② 写失败——主站应答超时不等于没送到，置停止位并照说；
// 置停止位也失败——如实说「执行机构可能还在走」、驱动自述改报停不住，走到位一笔后恢复
TEST_CASE("Q11a review A-I3 / A-I4 cyclic: a failed block write sends nothing; a failed new-command write may have landed so the halt bit is set; a failed halt write is said and the drive reports it cannot halt until a move arrives") {
    AsmMemoryIo io;
    io.poke(kO + cm::kSeq, {3});
    pokeIn(io, kReadyInPos, 3);
    armInstant(io, 3);
    FlakyIo fio(io);
    AsmCyclicMotion motion(&fio, defOf(), 3, 1);
    bool bTimeout = false;
    QString strErr;
    fio.failWrite = [](int nAddr, const QVector<quint16>&) { return nAddr == kO + cm::kSeq; };   // 20261014 ZJH ① 失败
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("没发新指令")));
    CHECK(io.writeLog().isEmpty());
    fio.failWrite = [](int nAddr, const QVector<quint16>& v) { return nAddr == kO + cm::kCtrl && v.size() == 2; };   // 20261014 ZJH ② 失败、置停止位成
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("可能已送到")));
    CHECK(strErr.contains(QStringLiteral("已置停止位")));
    CHECK(io.peek(kO + cm::kCtrl) == cm::kCtrlHalt);
    CHECK(motion.driveInfo().bStopHalts);
    io.poke(kO + cm::kCtrl, {0});                                          // 20261014 ZJH 停止位先清掉（这一笔不走 ①b）
    fio.failWrite = [](int nAddr, const QVector<quint16>&) { return nAddr == kO + cm::kCtrl; };   // 20261014 ZJH ② 与置停止位都失败
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("置停止位也失败")));
    CHECK(strErr.contains(QStringLiteral("可能还在走")));
    CHECK_FALSE(motion.driveInfo().bStopHalts);                            // 20261014 ZJH 停不住：如实报
    fio.failWrite = nullptr;                                               // 20261014 ZJH 通道好了
    REQUIRE_MESSAGE(motion.moveAxes(axes({4.0, 5.0, 6.0}), 500, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK(motion.driveInfo().bStopHalts);                                  // 20261014 ZJH 走到位一笔：恢复
}

TEST_CASE("Q11a review cyclic: already stopped reads and writes nothing") {
    AsmMemoryIo io;
    pokeIn(io, kReadyInPos, 0);
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    std::atomic_bool bStop{true};
    bool bTimeout = true;
    QString strErr;
    const int nReads0 = io.reads();
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 500, &bStop, &bTimeout, &strErr));
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("中止")));
    CHECK(io.writeLog().isEmpty());
    CHECK(io.reads() == nReads0);
}

// 20261014 ZJH 评审 A-I4：新指令发出去之后输入块读不到了——照样试着置停止位、结果如实说；读输出块头失败——一个字都不写
TEST_CASE("Q11a review A-I4 cyclic: losing the input block while waiting sets the halt bit and says so; failing to read the output head writes nothing") {
    AsmMemoryIo io;
    io.poke(kO + cm::kSeq, {3});
    pokeIn(io, kReadyInPos, 3);
    FlakyIo fio(io);
    bool bFailIn = false;                                                  // 20261014 ZJH 输入块读不到了
    fio.failRead = [&bFailIn](int nAddr, int) { return bFailIn && nAddr == kI; };
    io.setHook([&bFailIn](AsmMemoryIo&, int nAddr, const QVector<quint16>& v) {
        if (nAddr == kO + cm::kCtrl && v.size() == 2) bFailIn = true;     // 20261014 ZJH ② 发出去之后
    });
    AsmCyclicMotion motion(&fio, defOf(), 3, 1);
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 500, nullptr, &bTimeout, &strErr));
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("输入块")));
    CHECK(strErr.contains(QStringLiteral("已置停止位")));
    CHECK(io.peek(kO + cm::kCtrl) == cm::kCtrlHalt);
    io.setHook(nullptr);
    bFailIn = false;
    io.poke(kO + cm::kCtrl, {0});
    io.clearWriteLog();
    fio.failRead = [](int nAddr, int) { return nAddr == kO; };            // 20261014 ZJH 读输出块头失败
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 500, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("输出块头")));
    CHECK(io.writeLog().isEmpty());
}

// 20261014 ZJH 评审 A-M3：轮询周期可配到 1000 ms——等待按片睡，停止旗在一片（≤ 50 ms）之内见效（原来整段睡，停止慢 1 s）
TEST_CASE("Q11a review A-M3 cyclic: with a 1000 ms poll period a stop is seen within a slice") {
    AsmMemoryIo io;
    pokeIn(io, kReadyInPos, 0);                                            // 20261014 ZJH 没有执行机构：永远等不到回显
    AsmCyclicMotion motion(&io, defOf(), 3, 1000);
    std::atomic_bool bStop{false};
    std::thread th([&bStop] { QThread::msleep(100); bStop.store(true); });
    bool bTimeout = false;
    QString strErr;
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 10000, &bStop, &bTimeout, &strErr));
    const qint64 nMs = t.elapsed();
    th.join();
    CHECK(nMs < 600);                                                      // 20261014 ZJH 整段睡要 ≥ 1000 ms
    CHECK_FALSE(bTimeout);
    CHECK(strErr.contains(QStringLiteral("中止")));
}

// 20261014 ZJH 评审 A-S1：装配时预置 {停止位, 序号 0}——执行机构不动；第一笔先清停止位再发；没接通道报原因
TEST_CASE("Q11a review A-S1 cyclic: priming writes the halt bit and sequence 0, the actuator holds, the first move clears it and goes; no channel fails by name") {
    AsmMemoryIo io;
    io.poke(kO + cm::kSeq, {77});                                          // 20261014 ZJH 执行机构上电回显 77
    Actuator act(io, 3);
    AsmCyclicMotion motion(&io, defOf(), 3, 1);
    QString strErr;
    REQUIRE_MESSAGE(motion.primeHalt(&strErr), strErr.toStdString());
    CHECK(io.peek(kO, 2) == QVector<quint16>{cm::kCtrlHalt, 0});
    QThread::msleep(20);
    CHECK(act.nAccepted.load() == 0);                                      // 20261014 ZJH 序号 0 不算指令、停止位置着：不动
    bool bTimeout = false;
    REQUIRE_MESSAGE(motion.moveAxes(axes({1.0, 2.0, 3.0}), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK(act.nAccepted.load() == 1);
    CHECK(io.peek(kO + cm::kCtrl) == 0);
    CHECK(io.peek(kO + cm::kSeq) == 78);
    AsmCyclicMotion bare(nullptr, defOf(), 3, 1);
    CHECK_FALSE(bare.primeHalt(&strErr));
    CHECK(strErr.contains(QStringLiteral("没有接通信通道")));
}
