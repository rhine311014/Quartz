// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 4 条）：BV 协议语义层 BvLink（内存版字读写，逐帧穷举）。
// 判据是**操作序列**：每一次读写的地址、字数、内容（十六进制，与基恩士 .H 帧里的字一致，便于和 05 章逐字对照）与先后。
// 期望值抄 05 章 §3–§7、§12、§14 与 10 章 S-HSK / S-MV / S-REG；用例名以规格编号开头
#include <doctest/doctest.h>
#include "BvLink.h"
#include "BvMemoryIo.h"
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <set>
#include <string>
#include <vector>

using namespace quartz::align;
using quartz::test::BvMemoryIo;

namespace {

// 20261005 ZJH 字序列 → "1388 0000 EC78 FFFF"（4 位大写十六进制，空格分隔）
std::string hexWords(const QVector<quint16>& vec) {
    std::string s;   // 20261005 ZJH 结果
    for (qsizetype i = 0; i < vec.size(); ++i) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "%04X", static_cast<unsigned>(vec[i]));   // 20261005 ZJH 一个字
        if (i > 0) s += ' ';
        s += buf;
    }
    return s;
}

// 20261005 ZJH 一次操作 → "R100#14"（读 100 起 14 个字）或 "W164:1388 0000 …"（写）
std::string opStr(const BvMemoryIo::Op& op) {
    if (!op.bWrite) return "R" + std::to_string(op.nAddr) + "#" + std::to_string(op.nCount) + (op.bOk ? "" : "!");
    return "W" + std::to_string(op.nAddr) + ":" + hexWords(op.vecWords) + (op.bOk ? "" : "!");
}

// 20261005 ZJH 全部操作 → 字符串数组（失败的操作带 "!"）
std::vector<std::string> opsStr(const BvMemoryIo& io) {
    std::vector<std::string> vec;
    for (const BvMemoryIo::Op& op : io.ops()) vec.push_back(opStr(op));
    return vec;
}

// 20261005 ZJH 双字分体、B=100、指数 3/3/3（现场生效值）的缺省形态
BvLinkOptions dwOpts(bool bCombined = false) {
    BvLinkOptions o;          // 20261005 ZJH 缺省
    o.nBaseAddr = 100;        // 20261005 ZJH WS0
    o.bCombined = bCombined;  // 20261005 ZJH 分体 / 合帧
    o.exp.nX = 3;             // 20261005 ZJH 现场生效 3/3/3（C-11）
    o.exp.nY = 3;
    o.exp.nD = 3;
    return o;
}

// 20261005 ZJH 单字形态
BvLinkOptions swOpts(bool bCombined = false) {
    BvLinkOptions o = dwOpts(bCombined);   // 20261005 ZJH 同上
    o.eMode = BvRegMode::SingleWord;       // 20261005 ZJH 单字
    return o;
}

// 20261005 ZJH 往双字指令块（B 起）放 [触发, 码, P1..P5]
void plcCommandDw(BvMemoryIo& io, int nB, int nTrigger, int nCode, std::vector<std::int32_t> vecP = {}) {
    std::vector<std::int32_t> vec = {nTrigger, nCode};
    for (std::int32_t p : vecP) vec.push_back(p);
    io.pokeDwords(nB, vec);
}

// 20261005 ZJH 脚本 PLC：收到 MMVA 触发后，第 nAfterReads 次读指令块时在自己的块里写 [1, 码, 结果]（码 / 结果可改，造失败）
struct MmvaPlc {
    bool bArmed = false;       // 20261005 ZJH 已收到 MMVA
    int nReads = 0;            // 20261005 ZJH 收到后读了几次
    int nAfterReads = 1;       // 20261005 ZJH 第几次读时到位
    std::int32_t nReplyCode = 3;   // 20261005 ZJH PLC 回的码（3 = MMVA；别的值造「回了别的指令」）
    std::int32_t nResult = 0;      // 20261005 ZJH PLC 回的结果（双字 0 / 单字 1 = 成功）
    int nArmCount = 0;             // 20261005 ZJH 收到了几次 MMVA
};

// 20261005 ZJH 把脚本 PLC 挂到 io 上（B=nB，bDword 选双字 / 单字地址）
void attachMmvaPlc(BvMemoryIo& io, MmvaPlc& plc, int nB, bool bDword) {
    const int nTrig = bDword ? nB + 50 : nB + 20;   // 20261005 ZJH 视觉触发地址
    const int nCmd = bDword ? nB + 52 : nB + 21;    // 20261005 ZJH 视觉回显码地址
    const int nMmva = bDword ? 3 : 10;              // 20261005 ZJH MMVA 码
    io.setWriteHook([&plc, nTrig, nCmd, nMmva, bDword](BvMemoryIo& self, int nAddr, const QVector<quint16>& w) {
        if (nAddr != nTrig || w.isEmpty() || w[0] != 1) return;   // 20261005 ZJH 只看写视觉触发 = 1 的帧
        // 20261005 ZJH 合帧（一帧写满整块）：码就在同一帧里（双字第 3 个字、单字第 2 个字）；分体：码已先写到回显寄存器
        const bool bCombinedFrame = w.size() > (bDword ? 2 : 1);
        const qsizetype nCodeAt = bDword ? 2 : 1;
        const int nCode = bCombinedFrame ? static_cast<int>(static_cast<std::int16_t>(w[nCodeAt]))
                                         : static_cast<int>(static_cast<std::int16_t>(self.peekWords(nCmd, 1)[0]));
        if (nCode == nMmva) {
            plc.bArmed = true;   // 20261005 ZJH 收到 MMVA，开始走位
            plc.nReads = 0;
            ++plc.nArmCount;
        }
    });
    io.setReadHook([&plc, nB, bDword](BvMemoryIo& self, int nAddr, int /*nCount*/) {
        if (!plc.bArmed || nAddr != nB) return;   // 20261005 ZJH 只关心读指令块
        if (++plc.nReads < plc.nAfterReads) return;
        // 20261005 ZJH 到位：在 PLC 自己的块写 [1, 码, 结果]（B+6 留残值 1，同日志 G1 #10）
        if (bDword) {
            self.pokeDwords(nB, {1, plc.nReplyCode, plc.nResult, 1});
        } else {
            self.pokeWords(nB, {1, static_cast<quint16>(plc.nReplyCode), static_cast<quint16>(plc.nResult), 1});
        }
        plc.bArmed = false;
    });
}

// 20261005 ZJH 有没有哪一次写把视觉触发写成了 0（S-HSK-05）：写帧覆盖到 nTrigAddr 时，看该位置的值
bool anyZeroToVisionTrigger(const BvMemoryIo& io, int nTrigAddr, bool bDword) {
    for (const BvMemoryIo::Op& op : io.ops()) {
        if (!op.bWrite) continue;
        const int nOff = nTrigAddr - op.nAddr;   // 20261005 ZJH 触发在本帧里的字偏移
        if (nOff < 0 || nOff >= op.vecWords.size()) continue;
        std::int32_t nValue = static_cast<std::int16_t>(op.vecWords[nOff]);   // 20261005 ZJH 单字
        if (bDword && nOff + 1 < op.vecWords.size()) {
            nValue = bvJoinDWord(static_cast<std::int16_t>(op.vecWords[nOff]), static_cast<std::int16_t>(op.vecWords[nOff + 1]));
        }
        if (nValue == 0) return true;
    }
    return false;
}

}  // namespace

// ============================================================================
// 20261005 ZJH 轮询与清触发
// ============================================================================

TEST_CASE("S-HSK-01 读到触发（包括 14）后下一帧一定是写 B+0=0，05-AC-16") {
    BvMemoryIo io;
    plcCommandDw(io, 100, 14, 10, {1, 1});   // 20261005 ZJH 触发值 14、FCLB、P1=1、P2=1
    BvLink link(&io, dwOpts());
    BvCommand cmd;
    BvIoReport rep;
    CHECK(link.pollCommand(&cmd, &rep) == BvPollStatus::Command);
    CHECK(rep.bOk);
    // 20261005 ZJH 恰好两帧：读 B 起 14 个字 → 写 B+0 = 0（1 个双字）
    CHECK(opsStr(io) == std::vector<std::string>{"R100#14", "W100:0000 0000"});
    CHECK(cmd.eCmd == BvCmd::FCLB);
    CHECK(cmd.eClass == BvCommandClass::Normal);
    CHECK(cmd.nTrigger == 14);
    CHECK(cmd.nCode == 10);
    CHECK(cmd.anP[0] == 1);
    CHECK(cmd.anP[1] == 1);
    CHECK(cmd.nParamCount == 5);
    CHECK_FALSE(cmd.bHasAxis);   // 20261005 ZJH 分体：不带轴
    REQUIRE(cmd.vecBlock.size() == 7);
    CHECK(io.peekDwords(100, 1)[0] == 0);   // 20261005 ZJH PLC 侧触发已清
    // 20261005 ZJH 单字模式：读 6 个字、清 1 个字
    BvMemoryIo io2;
    io2.pokeWords(100, {1, 5, 1, 1, 0, 0});   // 20261005 ZJH 单字 FCLB = 5
    BvLink link2(&io2, swOpts());
    CHECK(link2.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(opsStr(io2) == std::vector<std::string>{"R100#6", "W100:0000"});
    CHECK(cmd.eCmd == BvCmd::FCLB);
    CHECK(cmd.nParamCount == 4);
    CHECK(cmd.anP[4] == 0);   // 20261005 ZJH 单字没有 P5
}

TEST_CASE("S-HSK-01 清零写失败：本轮不执行（不交出指令），下一轮还读到同一触发") {
    BvMemoryIo io;
    plcCommandDw(io, 100, 1, 30, {1});   // 20261005 ZJH FACO
    io.failOp(1, BvIoError::Timeout);    // 20261005 ZJH 第 2 次操作（清零写）超时
    BvLink link(&io, dwOpts());
    BvCommand cmd;
    BvIoReport rep;
    CHECK(link.pollCommand(&cmd, &rep) == BvPollStatus::ClearFailed);
    CHECK_FALSE(rep.bOk);
    CHECK(rep.eError == BvIoError::Timeout);
    CHECK(rep.nFailedFrame == 0);
    CHECK(opsStr(io) == std::vector<std::string>{"R100#14", "W100:0000 0000!"});
    CHECK(cmd.eCmd == BvCmd::Unknown);       // 20261005 ZJH 没交出指令
    CHECK(bvPollDelayMs(BvPollStatus::ClearFailed) == 80);
    // 20261005 ZJH 下一轮：触发还在，照常受理
    CHECK(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eCmd == BvCmd::FACO);
}

TEST_CASE("S-REG-04 未触发 / 读失败 / 字数不符一律按未触发：不写任何帧") {
    BvMemoryIo io;
    io.pokeDwords(100, {0, 10, 1, 1});   // 20261005 ZJH v0 == 0
    BvLink link(&io, dwOpts());
    BvCommand cmd;
    CHECK(link.pollCommand(&cmd) == BvPollStatus::NoTrigger);
    io.pokeDwords(100, {1});
    io.failOp(1, BvIoError::PlcNak);     // 20261005 ZJH 第 2 次读被拒（串口 62 的 E1 那一轮就是这样）
    BvIoReport rep;
    CHECK(link.pollCommand(&cmd, &rep) == BvPollStatus::ReadFailed);
    CHECK(rep.eError == BvIoError::PlcNak);
    io.shortReadAt(2);                   // 20261005 ZJH 第 3 次读少回一个字
    CHECK(link.pollCommand(&cmd) == BvPollStatus::BadReply);
    CHECK(io.writes().empty());          // 20261005 ZJH 三轮都没写
    CHECK(opsStr(io) == std::vector<std::string>{"R100#14", "R100#14!", "R100#14"});
}

TEST_CASE("S-HSK-02 节拍：启动后 2 s 才轮询、无触发 Sleep(80)、每条指令后 Sleep(5)、心跳 1500 ms、MMVA 1 ms / 30 s") {
    CHECK(kBvStartupDelayMs == 2000);
    CHECK(kBvPollIdleMs == 80);
    CHECK(kBvAfterCommandMs == 5);
    CHECK(kBvHeartbeatPeriodMs == 1500);
    CHECK(kBvCommWaitMs == 30000);
    CHECK(kBvMmvaPollMs == 1);
    CHECK(kBvMaxWaitSliceMs <= 50);
    CHECK(bvPollDelayMs(BvPollStatus::NoTrigger) == 80);
    CHECK(bvPollDelayMs(BvPollStatus::ReadFailed) == 80);
    CHECK(bvPollDelayMs(BvPollStatus::BadReply) == 80);
    CHECK(bvPollDelayMs(BvPollStatus::Command) == 5);
    BvLinkOptions o;   // 20261005 ZJH 生产缺省
    CHECK(o.nMmvaTimeoutMs == 30000);
    CHECK(o.nMmvaPollIntervalMs == 1);
    CHECK(o.nHeartbeatPeriodMs == 1500);
    CHECK(o.nRePlcSymbol == 2);
    CHECK(o.nMaxWriteRegAddrNum == 200);
}

TEST_CASE("S-HSK-07 未知码 230 与已注释码（FAHL 34、FOBS 27）：清触发、不回复、报警；2/3/4/66：清触发、不回复、不报警（05-AC-08/09）") {
    struct Case { int nCode; BvCommandClass eClass; bool bAlarm; };
    const std::vector<Case> vecCases = {
        {230, BvCommandClass::Unknown, true},   {34, BvCommandClass::Commented, true},
        {27, BvCommandClass::Commented, true},  {36, BvCommandClass::Commented, true},
        {2, BvCommandClass::VisionSide, false}, {3, BvCommandClass::VisionSide, false},
        {4, BvCommandClass::VisionSide, false}, {66, BvCommandClass::VisionSide, false},
    };
    for (const Case& c : vecCases) {
        INFO(("code " + std::to_string(c.nCode)));
        BvMemoryIo io;
        plcCommandDw(io, 100, 1, c.nCode, {0, 1});
        BvLink link(&io, dwOpts());
        BvCommand cmd;
        CHECK(link.pollCommand(&cmd) == BvPollStatus::Command);
        CHECK(cmd.eClass == c.eClass);
        CHECK(bvCommandClassAlarms(cmd.eClass) == c.bAlarm);
        // 20261005 ZJH 只有读块与清零两帧，B+50 / B+52 没被碰
        CHECK(opsStr(io) == std::vector<std::string>{"R100#14", "W100:0000 0000"});
    }
    CHECK(bvCommandClassAlarms(BvCommandClass::Normal) == false);
    CHECK(bvCommandClassAlarms(BvCommandClass::AxisConvertFailed) == true);
    CHECK(std::string(bvCommandClassName(BvCommandClass::HandshakeRejected)) == "HandshakeRejected");
}

TEST_CASE("S-REG-11 合帧取块尾轴位并置「指令自带轴位」；不带轴的指令不取；非 XYD 平台换算失败按未知（触发仍清）") {
    BvMemoryIo io;
    io.pokeDwords(100, {1, 10, 1, 1, 0, 0, 0, 5000, -5000, 8000});   // 20261005 ZJH G3 #2 形状：FCLB + 块尾轴位
    BvLink link(&io, dwOpts(true));
    BvCommand cmd;
    CHECK(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(opsStr(io) == std::vector<std::string>{"R100#20", "W100:0000 0000"});
    CHECK(cmd.bHasAxis);
    CHECK(cmd.axis.dX == doctest::Approx(5.0));
    CHECK(cmd.axis.dY == doctest::Approx(-5.0));
    CHECK(cmd.axis.dD == doctest::Approx(8.0));
    CHECK(cmd.anAxisRaw[1] == -5000);
    CHECK(cmd.anP[0] == 1);
    // 20261005 ZJH FACO（解析只取 P1..P3）在合帧下也不带轴
    io.pokeDwords(100, {1, 30, 1, 0, 0, 0, 0, 5000, 5000, 5000});
    CHECK(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eCmd == BvCmd::FACO);
    CHECK_FALSE(cmd.bHasAxis);
    // 20261005 ZJH 非 XYD 平台：换算失败 → 按未知（报警），触发照样清了
    BvLinkOptions o = dwOpts(true);
    o.ePlatform = PlatformType::XY1Y2;
    BvMemoryIo io2;
    io2.pokeDwords(100, {1, 20, 1, 0, 0, 0, 0, 1, 2, 3});   // 20261005 ZJH FTGT 带轴
    BvLink link2(&io2, o);
    CHECK(link2.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eClass == BvCommandClass::AxisConvertFailed);
    CHECK(bvCommandClassAlarms(cmd.eClass));
    CHECK(io2.peekDwords(100, 1)[0] == 0);
    // 20261005 ZJH 单字合帧：12 个字，块尾 6 个字两两拼成 32 位（G4 的 PLC 侧）
    BvLinkOptions os = swOpts(true);
    os.exp = BvUnitExp{4, 4, 5, 0};
    BvMemoryIo io3;
    io3.pokeWords(100, {1, 6, 1, 0, 0, 1, 0xE240, 0x0001, 0xC568, 0xFFFF, 0x3039, 0x0000});
    BvLink link3(&io3, os);
    CHECK(link3.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(opsStr(io3) == std::vector<std::string>{"R100#12", "W100:0000"});
    CHECK(cmd.eCmd == BvCmd::FTGT);
    CHECK(cmd.anP[3] == 1);   // 20261005 ZJH P4 = 拍完即对位码
    CHECK(cmd.bHasAxis);
    CHECK(cmd.axis.dX == doctest::Approx(12.3456));
    CHECK(cmd.axis.dY == doctest::Approx(-1.5));
    CHECK(cmd.axis.dD == doctest::Approx(0.12345));
}

TEST_CASE("S-REG-10 YXD：读块尾 [a,b,c] 解为 X=b、Y=a、D=c；写 [Y,X,D]，指数仍跟物理轴；备用轴位与 FGAL 类不交换（05-AC-15、K-19）") {
    BvLinkOptions o = dwOpts(true);
    o.bYxd = true;
    o.exp = BvUnitExp{4, 3, 5, 0};   // 20261005 ZJH 三个指数故意不同，指数跟错轴就会差 10 倍
    BvMemoryIo io;
    io.pokeDwords(100, {1, 10, 1, 1, 0, 0, 0, 2250, 15000, 50000});   // 20261005 ZJH a=2250（Y）、b=15000（X）
    BvLink link(&io, o);
    BvCommand cmd;
    CHECK(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.axis.dX == doctest::Approx(1.5));    // 20261005 ZJH b / 10^4
    CHECK(cmd.axis.dY == doctest::Approx(2.25));   // 20261005 ZJH a / 10^3
    CHECK(cmd.axis.dD == doctest::Approx(0.5));    // 20261005 ZJH c / 10^5
    std::array<std::int32_t, 3> an{};
    REQUIRE(link.packXyd(Axis3{1.5, 2.25, 0.5}, true, &an));
    CHECK(an == std::array<std::int32_t, 3>{2250, 15000, 50000});   // 20261005 ZJH [Y·10^3, X·10^4, D·10^5]
    REQUIRE(link.packXyd(Axis3{1.5, 2.25, 0.5}, false, &an));
    CHECK(an == std::array<std::int32_t, 3>{15000, 2250, 50000});   // 20261005 ZJH 不交换的场景
    BvFrame f;
    REQUIRE(link.frameBackup(Axis3{1.5, 2.25, 0.5}, false, &f));    // 20261005 ZJH FGAL / FGOF / FGPO：不交换
    CHECK(f.nAddr == 172);
    CHECK(hexWords(f.vecWords) == "3A98 0000 08CA 0000 C350 0000");
    // 20261005 ZJH 当前轴位（MNPS）按 YXD 交换；备用轴位（MPSB）不交换
    io.pokeDwords(114, {2250, 15000, 50000});
    io.pokeDwords(122, {15000, 2250, 50000});
    Axis3 a;
    REQUIRE(link.readCurrentAxis(&a));
    CHECK(a.dX == doctest::Approx(1.5));
    CHECK(a.dY == doctest::Approx(2.25));
    REQUIRE(link.readBackupAxis(&a));
    CHECK(a.dX == doctest::Approx(1.5));
    CHECK(a.dY == doctest::Approx(2.25));
    // 20261005 ZJH 不开 YXD 时同样的读块解为 X=a
    BvMemoryIo io2;
    io2.pokeDwords(100, {1, 10, 1, 1, 0, 0, 0, 2250, 15000, 50000});
    BvLinkOptions o2 = o;
    o2.bYxd = false;
    BvLink link2(&io2, o2);
    CHECK(link2.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.axis.dX == doctest::Approx(0.225));
    CHECK(cmd.axis.dY == doctest::Approx(15.0));
}

TEST_CASE("05-AC-27 读当前轴位（寄存器版 MNPS）读 B+14 起 6 个字、不重试；读入 n/10^e 不取整") {
    BvMemoryIo io;
    io.pokeDwords(114, {-5000, 1, 123456});
    BvLink link(&io, dwOpts());
    Axis3 a;
    REQUIRE(link.readCurrentAxis(&a));
    CHECK(opsStr(io) == std::vector<std::string>{"R114#6"});   // 20261005 ZJH G1 #5 `RDS DM00114.H 0006`
    CHECK(a.dX == doctest::Approx(-5.0));
    CHECK(a.dY == doctest::Approx(0.001));
    CHECK(a.dD == doctest::Approx(123.456));
    io.clearOps();
    io.failOp(0, BvIoError::Timeout);
    BvIoReport rep;
    CHECK_FALSE(link.readCurrentAxis(&a, &rep));
    CHECK(rep.eError == BvIoError::Timeout);
    CHECK(io.ops().size() == 1);   // 20261005 ZJH 只读一次，不重试
    // 20261005 ZJH 单字模式：B+6 起 3 个双字
    BvMemoryIo io2;
    io2.pokeDwords(106, {1000, 2000, 3000});
    BvLink link2(&io2, swOpts());
    REQUIRE(link2.readCurrentAxis(&a));
    CHECK(opsStr(io2) == std::vector<std::string>{"R106#6"});
    CHECK(a.dX == doctest::Approx(1.0));
    CHECK(a.dD == doctest::Approx(3.0));
}

// ============================================================================
// 20261005 ZJH 回复写序与结果码
// ============================================================================

TEST_CASE("S-HSK-03 分体写序：Bench → 数据块 → 结果块 [码,R] → B+50=1（05-AC-17、G5 分体）") {
    BvMemoryIo io;
    BvLinkOptions o = dwOpts();
    o.exp = BvUnitExp{4, 4, 5, 0};   // 20261005 ZJH G5 用结构缺省指数
    BvLink link(&io, o);
    BvFrame bench;
    REQUIRE(link.frameBackup(Axis3{0.001, 0.002, 0.0}, true, &bench));   // 20261005 ZJH 居中基准偏移（B+72）
    // 20261005 ZJH FACO：Bench → B+64 偏移 → [30, 0] → 触发
    const BvIoReport rep = link.replyResultWithAxis(BvCmd::FACO, BvResultKind::Ok, Axis3{0.0123, -0.5, 0.01}, {bench});
    CHECK(rep.bOk);
    CHECK(rep.nFramesDone == 4);
    CHECK(opsStr(io) == std::vector<std::string>{
        "W172:000A 0000 0014 0000 0000 0000",              // 20261005 ZJH Bench（0.001·10^4 = 10，0.002 → 20）
        "W164:007B 0000 EC78 FFFF 03E8 0000",              // 20261005 ZJH G5：123、−5000、1000
        "W152:001E 0000 0000 0000",                        // 20261005 ZJH [30, 0]
        "W150:0001 0000",                                  // 20261005 ZJH 视觉触发
    });
    // 20261005 ZJH FAAL：Bench 与「目标补偿绝对位」同写 B+72，后写覆盖先写（X-29 照抄）→ [32, R] → 触发
    io.clearOps();
    BvFrame abs;
    REQUIRE(link.frameBackup(Axis3{1.0, 2.0, 0.0}, true, &abs));
    CHECK(link.replyResult(BvCmd::FAAL, BvResultKind::Ok, {bench, abs}).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{
        "W172:000A 0000 0014 0000 0000 0000", "W172:2710 0000 4E20 0000 0000 0000",
        "W152:0020 0000 0000 0000", "W150:0001 0000"});
}

TEST_CASE("S-HSK-03 任一帧失败：后续一律不发、不重试、不补触发（X-63 照抄）") {
    // 20261005 ZJH 4 帧的回复（Bench、偏移、结果、触发）分别在第 k 帧失败
    for (int k = 0; k < 4; ++k) {
        INFO(("fail at frame " + std::to_string(k)));
        BvMemoryIo io;
        io.failOp(k, BvIoError::PlcNak);
        BvLink link(&io, dwOpts());
        BvFrame bench;
        REQUIRE(link.frameBackup(Axis3{0, 0, 0}, true, &bench));
        const BvIoReport rep = link.replyResultWithAxis(BvCmd::FACO, BvResultKind::Ok, Axis3{1, 2, 3}, {bench});
        CHECK_FALSE(rep.bOk);
        CHECK(rep.nFailedFrame == k);
        CHECK(rep.nFramesDone == k);
        CHECK(rep.eError == BvIoError::PlcNak);
        CHECK(io.ops().size() == static_cast<std::size_t>(k + 1));   // 20261005 ZJH 失败那帧之后什么都没发
        CHECK(io.ops().back().bOk == false);
    }
}

TEST_CASE("S-HSK-04 合帧：有合帧分支的结果包 B+50 一帧 [1,码,R]，不单独写触发；带轴的一次写满 10 个值、P2…P5 写 0（05-AC-18）") {
    BvMemoryIo io;
    BvLinkOptions o = dwOpts(true);
    o.exp = BvUnitExp{4, 4, 5, 0};
    BvLink link(&io, o);
    CHECK(link.replyResult(BvCmd::FCLB, BvResultKind::Ok).bOk);
    CHECK(link.replyResult(BvCmd::FCLB, BvResultKind::Fail).bOk);
    // 20261005 ZJH FACO 带轴合帧（G5 合帧版）：[1, 30, 0, 0, 0, 0, 0, 123, −5000, 1000]
    CHECK(link.replyResultWithAxis(BvCmd::FACO, BvResultKind::Ok, Axis3{0.0123, -0.5, 0.01}).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{
        "W150:0001 0000 000A 0000 0000 0000",              // 20261005 ZJH G3 #7：[1, 10, 0]
        "W150:0001 0000 000A 0000 FFFF FFFF",              // 20261005 ZJH G3 #7′：[1, 10, −1]
        "W150:0001 0000 001E 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 007B 0000 EC78 FFFF 03E8 0000"});
    // 20261005 ZJH 没有合帧分支的（FCNT、FGSP、FGAL…）在合帧下照分体写，再补触发
    io.clearOps();
    CHECK(link.replyResult(BvCmd::FCNT, BvResultKind::Ok).bOk);
    CHECK(link.replyResult(BvCmd::FGSP, BvResultKind::Ok, {}, {3, 1}).bOk);   // 20261005 ZJH 产品号 3、辅助号 1
    CHECK(opsStr(io) == std::vector<std::string>{
        "W152:0033 0000 0000 0000", "W150:0001 0000",
        "W152:0006 0000 0000 0000 0003 0000 0001 0000", "W150:0001 0000"});
    // 20261005 ZJH 单字合帧（G5 单字版）：B+20 起 12 个字 [1, 13, 1, 0, 0, 0, 123, 0, −5000, −1, 1000, 0]
    BvMemoryIo io2;
    BvLinkOptions os = swOpts(true);
    os.exp = BvUnitExp{4, 4, 5, 0};
    BvLink link2(&io2, os);
    CHECK(link2.replyResultWithAxis(BvCmd::FACO, BvResultKind::Ok, Axis3{0.0123, -0.5, 0.01}).bOk);
    CHECK(link2.replyResult(BvCmd::FCLB, BvResultKind::Ok).bOk);
    CHECK(opsStr(io2) == std::vector<std::string>{
        "W120:0001 000D 0001 0000 0000 0000 007B 0000 EC78 FFFF 03E8 0000", "W120:0001 0005 0001"});
}

TEST_CASE("S-HSK-06 结果码：双字 0/−1、单字 1/2；FACO 精度未达 = RePlcSymbol（缺省 2，单字 3）；FTOC；FALP 特例（05-AC-20）") {
    BvMemoryIo io;
    BvLink dw(&io, dwOpts());
    CHECK(dw.resultCode(BvResultKind::Ok) == 0);
    CHECK(dw.resultCode(BvResultKind::Fail) == -1);
    CHECK(dw.resultCode(BvResultKind::PrecisionRetry) == 2);
    CHECK(dw.resultCode(BvResultKind::FtocOk) == 0);
    CHECK(dw.resultCode(BvResultKind::FalpLastOne) == 1);
    CHECK(dw.resultCode(BvResultKind::FalpEmptyTray) == -1);   // 20261005 ZJH 空盘与失败同码（X-30 照抄）
    BvLinkOptions o = dwOpts();
    o.nRePlcSymbol = 7;
    o.nRePlcSymbolFtoc = 5;
    BvLink dw2(&io, o);
    CHECK(dw2.resultCode(BvResultKind::PrecisionRetry) == 7);
    CHECK(dw2.resultCode(BvResultKind::FtocOk) == 5);
    BvLink sw(&io, swOpts());
    CHECK(sw.resultCode(BvResultKind::Ok) == 1);
    CHECK(sw.resultCode(BvResultKind::Fail) == 2);
    CHECK(sw.resultCode(BvResultKind::PrecisionRetry) == 3);
    CHECK(sw.resultCode(BvResultKind::FtocOk) == 1);
    CHECK(sw.resultCode(BvResultKind::FalpLastOne) == 3);
    CHECK(sw.resultCode(BvResultKind::FalpEmptyTray) == 2);
    // 20261005 ZJH 双字分体 FACOOver：[30, 2]（码 3 不产生）
    CHECK(dw.replyResult(BvCmd::FACO, BvResultKind::PrecisionRetry).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{"W152:001E 0000 0002 0000", "W150:0001 0000"});
}

TEST_CASE("S-HSK-06 FRST / FCHK 只写 1 个值 [码]，然后总是写触发（没有 R）") {
    BvMemoryIo io;
    BvLink dw(&io, dwOpts(true));   // 20261005 ZJH 合帧下也一样
    CHECK(dw.replyCodeOnly(BvCmd::FRST).bOk);
    CHECK(dw.replyCodeOnly(BvCmd::FCHK).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{"W152:0001 0000", "W150:0001 0000", "W152:0032 0000", "W150:0001 0000"});
    BvMemoryIo io2;
    BvLink sw(&io2, swOpts());
    CHECK(sw.replyCodeOnly(BvCmd::FCHK).bOk);
    CHECK(opsStr(io2) == std::vector<std::string>{"W121:001F", "W120:0001"});   // 20261005 ZJH 单字 [31]
    CHECK_FALSE(sw.replyCodeOnly(BvCmd::Unknown).bOk);
}

TEST_CASE("S-HSK-11 结果码只来自结果类别：内部错误码（2032、7002…）没有路径写进 R") {
    BvMemoryIo io;
    const std::set<int> setAllowed = {0, -1, 1, 2, 3};   // 20261005 ZJH 缺省 RePlcSymbol = 2、RePlcSymbolFtoc = 0
    for (BvRegMode eMode : {BvRegMode::DoubleWord, BvRegMode::SingleWord}) {
        BvLinkOptions o = dwOpts();
        o.eMode = eMode;
        BvLink link(&io, o);
        for (BvResultKind e : {BvResultKind::Ok, BvResultKind::Fail, BvResultKind::PrecisionRetry, BvResultKind::FtocOk,
                               BvResultKind::FalpLastOne, BvResultKind::FalpEmptyTray}) {
            CHECK(setAllowed.count(link.resultCode(e)) == 1);
        }
    }
}

TEST_CASE("S-HSK-10 失败回复仍带数据：FALG 失败照样写轴位（分体 B+64；合帧在块尾）") {
    BvMemoryIo io;
    BvLink dw(&io, dwOpts());
    CHECK(dw.replyResultWithAxis(BvCmd::FALG, BvResultKind::Fail, Axis3{5, -5, 0}).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{
        "W164:1388 0000 EC78 FFFF 0000 0000", "W152:001F 0000 FFFF FFFF", "W150:0001 0000"});
    BvMemoryIo io2;
    BvLink cb(&io2, dwOpts(true));
    CHECK(cb.replyResultWithAxis(BvCmd::FALG, BvResultKind::Fail, Axis3{5, -5, 0}).bOk);
    CHECK(opsStr(io2) == std::vector<std::string>{
        "W150:0001 0000 001F 0000 FFFF FFFF 0000 0000 0000 0000 0000 0000 0000 0000 1388 0000 EC78 FFFF 0000 0000"});
}

TEST_CASE("S-HSK-05 视觉在任何路径都不向 B+50 写 0（回复、MMVA、状态、轮询全覆盖，05-AC-19）") {
    for (bool bCombined : {false, true}) {
        for (BvRegMode eMode : {BvRegMode::DoubleWord, BvRegMode::SingleWord}) {
            INFO((std::string(bCombined ? "combined " : "split ") + (eMode == BvRegMode::DoubleWord ? "dword" : "word")));
            BvMemoryIo io;
            BvLinkOptions o = dwOpts(bCombined);
            o.eMode = eMode;
            o.bVisionOnlineStatus = true;
            o.nMmvaTimeoutMs = 200;
            const bool bDword = (eMode == BvRegMode::DoubleWord);
            MmvaPlc plc;
            attachMmvaPlc(io, plc, 100, bDword);
            plc.nReplyCode = bDword ? 3 : 10;   // 20261005 ZJH 单字 MMVA 码 10
            plc.nResult = bDword ? 0 : 1;       // 20261005 ZJH 单字成功码 1
            BvLink link(&io, o);
            BvFrame f;
            REQUIRE(link.frameMovePos(Axis3{1, 2, 3}, true, &f));
            CHECK(link.replyResult(BvCmd::FCLB, BvResultKind::Fail).bOk);
            CHECK(link.replyResult(BvCmd::FACO, BvResultKind::PrecisionRetry, {f}).bOk);
            CHECK(link.replyResult(BvCmd::FGAC, BvResultKind::Ok, {}, {0}).bOk);
            CHECK(link.replyResultWithAxis(BvCmd::FTGT, BvResultKind::Ok, Axis3{0, 0, 0}).bOk);
            CHECK(link.replyResultWithAxis(BvCmd::FOBJ, BvResultKind::Fail, Axis3{0, 0, 0}).bOk);
            CHECK(link.replyCodeOnly(BvCmd::FRST).bOk);
            BvMmvaWait w;
            REQUIRE(link.startMmva(Axis3{0, 0, 0}, nullptr, &w));
            std::atomic<bool> bStop{false};
            while (link.waitMmva(&w, &bStop) == BvMmvaState::Waiting) {}
            CHECK(w.eState == BvMmvaState::Arrived);
            link.resetHeartbeatClock(0);
            CHECK(link.heartbeat(5000) == BvStatusWrite::Written);
            CHECK(link.writeSuspended() == BvStatusWrite::Written);
            CHECK(link.writeExit() == BvStatusWrite::Written);
            const int nTrig = bDword ? 150 : 120;
            CHECK_FALSE(anyZeroToVisionTrigger(io, nTrig, bDword));
            CHECK(io.writes().size() > 8);
        }
    }
}

TEST_CASE("S-HSK-06 附加值的回复形状：FGSP [码,R,产品号,辅助号]、FGAC [码,R,次数]、FGAL/FGOF/FGPO BK + [码,R]，都总是补触发") {
    BvMemoryIo io;
    BvLink link(&io, dwOpts(true));
    CHECK(link.replyResult(BvCmd::FGAC, BvResultKind::Ok, {}, {5}).bOk);
    BvFrame bk;
    REQUIRE(link.frameBackup(Axis3{0.003, 0.004, 0.005}, false, &bk));   // 20261005 ZJH 精度 X/Y/D，不排 YXD
    CHECK(link.replyResult(BvCmd::FGAL, BvResultKind::Ok, {bk}).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{
        "W152:0010 0000 0000 0000 0005 0000", "W150:0001 0000",
        "W172:0003 0000 0004 0000 0005 0000", "W152:000E 0000 0000 0000", "W150:0001 0000"});
}

// ============================================================================
// 20261005 ZJH FCHK 特殊握手与视觉状态
// ============================================================================

TEST_CASE("S-HSK-09 特殊握手：握手前只接受 P1=10 的 FCHK，其它丢弃且不回复；回复 B+52=[50] 后写触发（05-AC-30）") {
    BvMemoryIo io;
    BvLinkOptions o = dwOpts();
    o.bUseSpecialComm = true;
    BvLink link(&io, o);
    BvCommand cmd;
    // 20261005 ZJH 握手前的 FCLB：丢弃、报「握手失败」
    plcCommandDw(io, 100, 1, 10, {1, 1});
    CHECK(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eClass == BvCommandClass::HandshakeRejected);
    CHECK(bvCommandClassAlarms(cmd.eClass));
    // 20261005 ZJH 握手前的未知码：同样按握手失败
    plcCommandDw(io, 100, 1, 230);
    CHECK(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eClass == BvCommandClass::HandshakeRejected);
    // 20261005 ZJH P1 ≠ 10 的 FCHK：静默丢弃
    plcCommandDw(io, 100, 1, 50, {5});
    CHECK(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eClass == BvCommandClass::HandshakeIgnored);
    CHECK_FALSE(bvCommandClassAlarms(cmd.eClass));
    bool bReplied = true;
    CHECK(link.handleFchk(cmd, &bReplied).nFramesDone == 0);
    CHECK_FALSE(bReplied);
    CHECK_FALSE(link.specialHandshakeDone());
    // 20261005 ZJH 到此只有读块与清零（3 轮各两帧）
    CHECK(io.writes().size() == 3);
    // 20261005 ZJH FCHK P1=10：握手成功、回复 [50] + 触发
    plcCommandDw(io, 100, 1, 50, {10});
    CHECK(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eClass == BvCommandClass::Normal);
    CHECK(link.specialHandshakeDone());
    io.clearOps();
    CHECK(link.handleFchk(cmd, &bReplied).bOk);
    CHECK(bReplied);
    CHECK(opsStr(io) == std::vector<std::string>{"W152:0032 0000", "W150:0001 0000"});
    // 20261005 ZJH 握手之后：正常受理
    plcCommandDw(io, 100, 1, 10, {1, 1});
    CHECK(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eClass == BvCommandClass::Normal);
    // 20261005 ZJH 不开特殊握手：FCHK P1≠10 什么也不回复
    BvMemoryIo io2;
    BvLink link2(&io2, dwOpts());
    plcCommandDw(io2, 100, 1, 50, {7});
    CHECK(link2.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eClass == BvCommandClass::Normal);
    io2.clearOps();
    link2.handleFchk(cmd, &bReplied);
    CHECK_FALSE(bReplied);
    CHECK(io2.ops().empty());
}

TEST_CASE("S-HSK-08 视觉状态：在线选项开时每 1500 ms（严格大于）写一次 1、不翻转；挂起只写一次 2；退出写 3；从不写 4（05-AC-26）") {
    BvMemoryIo io;
    BvLinkOptions o = dwOpts();
    o.bVisionOnlineStatus = true;
    BvLink link(&io, o);
    link.resetHeartbeatClock(10000);
    CHECK(link.heartbeat(11500) == BvStatusWrite::NotDue);   // 20261005 ZJH 恰好 1500：不到期（严格大于）
    CHECK(link.heartbeat(11501) == BvStatusWrite::Written);
    CHECK(link.heartbeat(12000) == BvStatusWrite::NotDue);
    CHECK(link.heartbeat(13002) == BvStatusWrite::Written);
    CHECK(link.writeSuspended() == BvStatusWrite::Written);
    CHECK(link.writeSuspended() == BvStatusWrite::AlreadyWritten);
    link.markRunning();
    CHECK(link.writeSuspended() == BvStatusWrite::Written);
    CHECK(link.writeExit() == BvStatusWrite::Written);
    CHECK(opsStr(io) == std::vector<std::string>{
        "W148:0001 0000", "W148:0001 0000", "W148:0002 0000", "W148:0002 0000", "W148:0003 0000"});
    // 20261005 ZJH 写失败：挂起旗照样置上（BV 不论成败都置 bWrtWorkStatus）
    io.clearOps();
    link.markRunning();
    io.failOp(0, BvIoError::LinkDown);
    CHECK(link.writeSuspended() == BvStatusWrite::Failed);
    CHECK(link.writeSuspended() == BvStatusWrite::AlreadyWritten);
    // 20261005 ZJH 选项关：什么都不写（心跳计时照样走）
    BvMemoryIo io2;
    BvLink off(&io2, dwOpts());
    off.resetHeartbeatClock(0);
    CHECK(off.heartbeat(2000) == BvStatusWrite::Disabled);
    CHECK(off.heartbeat(2100) == BvStatusWrite::NotDue);   // 20261005 ZJH 到期时已重新计时
    CHECK(off.writeSuspended() == BvStatusWrite::Disabled);
    CHECK(off.writeExit() == BvStatusWrite::Disabled);
    CHECK(io2.ops().empty());
    // 20261005 ZJH 单字：B+48 写 1 个字
    BvMemoryIo io3;
    BvLinkOptions os = swOpts();
    os.bVisionOnlineStatus = true;
    BvLink sw(&io3, os);
    sw.resetHeartbeatClock(0);
    CHECK(sw.heartbeat(1501) == BvStatusWrite::Written);
    CHECK(opsStr(io3) == std::vector<std::string>{"W148:0001"});
}

// ============================================================================
// 20261005 ZJH MMVA：下发与等到位
// ============================================================================

TEST_CASE("S-MV-01 分体 MMVA 三帧：B+64 写 3 个双字 → B+52 写 3 → B+50 写 1（单字 B+26 / B+21=10 / B+20=1），05-AC-21") {
    BvMemoryIo io;
    BvLink link(&io, dwOpts());
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{5, -5, 0}, nullptr, &w));
    CHECK(w.eState == BvMmvaState::Waiting);
    CHECK(opsStr(io) == std::vector<std::string>{
        "W164:1388 0000 EC78 FFFF 0000 0000",   // 20261005 ZJH G1 #12
        "W152:0003 0000",                       // 20261005 ZJH G1 #8
        "W150:0001 0000"});                     // 20261005 ZJH G1 #9
    BvMemoryIo io2;
    BvLink sw(&io2, swOpts());
    REQUIRE(sw.startMmva(Axis3{5, -5, 0}, nullptr, &w));
    CHECK(opsStr(io2) == std::vector<std::string>{
        "W126:1388 0000 EC78 FFFF 0000 0000",   // 20261005 ZJH 单字也按 32 位写（G6 是反例）
        "W121:000A", "W120:0001"});
}

TEST_CASE("S-MV-01 合帧 MMVA 一帧：B+50 起 [1, 3, 0×5, X, Y, D]（单字 B+20 起 12 个字）") {
    BvMemoryIo io;
    BvLink link(&io, dwOpts(true));
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{5, -5, 0}, nullptr, &w));
    CHECK(opsStr(io) == std::vector<std::string>{
        "W150:0001 0000 0003 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 0000 1388 0000 EC78 FFFF 0000 0000"});
    BvMemoryIo io2;
    BvLink sw(&io2, swOpts(true));
    REQUIRE(sw.startMmva(Axis3{5, -5, 0}, nullptr, &w));
    CHECK(opsStr(io2) == std::vector<std::string>{"W120:0001 000A 0000 0000 0000 0000 1388 0000 EC78 FFFF 0000 0000"});
}

TEST_CASE("S-MV-01 下发时任一写失败：返回失败、后续帧不发、不清 PLC 触发") {
    BvMemoryIo io;
    io.failOp(1, BvIoError::Timeout);   // 20261005 ZJH 第二帧（写码）失败
    BvLink link(&io, dwOpts());
    BvMmvaWait w;
    CHECK_FALSE(link.startMmva(Axis3{1, 1, 1}, nullptr, &w));
    CHECK(w.eState == BvMmvaState::SendFailed);
    CHECK(w.report.nFailedFrame == 1);
    CHECK(w.report.eError == BvIoError::Timeout);
    CHECK(io.ops().size() == 2);   // 20261005 ZJH 触发帧没发
    CHECK(link.waitMmva(&w, nullptr) == BvMmvaState::SendFailed);   // 20261005 ZJH 不再读
    CHECK(io.ops().size() == 2);
}

TEST_CASE("S-MV-02 等到位：v0==0 继续；v1≠3 判失败；v2==0 到位；其它 v2 判失败；结束后写 B+0=0（05-AC-22、K-23）") {
    struct Case { std::int32_t nCode; std::int32_t nResult; BvMmvaState eExpect; };
    const std::vector<Case> vecCases = {
        {3, 0, BvMmvaState::Arrived},
        {3, -1, BvMmvaState::Rejected},
        {3, 2, BvMmvaState::Rejected},
        {20, 0, BvMmvaState::Rejected},   // 20261005 ZJH PLC 回了别的指令（FTGT）：判失败，这条新指令丢失（X-61）
    };
    for (const Case& c : vecCases) {
        INFO(("plc reply code " + std::to_string(c.nCode) + " result " + std::to_string(c.nResult)));
        BvMemoryIo io;
        MmvaPlc plc;
        plc.nAfterReads = 3;
        plc.nReplyCode = c.nCode;
        plc.nResult = c.nResult;
        attachMmvaPlc(io, plc, 100, true);
        BvLink link(&io, dwOpts());
        BvMmvaWait w;
        REQUIRE(link.startMmva(Axis3{1, 2, 3}, nullptr, &w));
        std::atomic<bool> bStop{false};
        while (link.waitMmva(&w, &bStop) == BvMmvaState::Waiting) {}
        CHECK(w.eState == c.eExpect);
        CHECK(w.nPolls == 3);   // 20261005 ZJH 前两次 v0==0 继续等，第三次判定
        const std::vector<std::string> vecOps = opsStr(io);
        REQUIRE(vecOps.size() == 7);
        CHECK(vecOps[3] == "R100#14");
        CHECK(vecOps[5] == "R100#14");
        CHECK(vecOps[6] == "W100:0000 0000");   // 20261005 ZJH 判定结束（成败都）清 PLC 触发
        CHECK(io.peekDwords(100, 1)[0] == 0);
    }
    // 20261005 ZJH 单字：成功码是 1；回 0 反而判失败
    for (std::int32_t nResult : {1, 0}) {
        BvMemoryIo io;
        MmvaPlc plc;
        plc.nReplyCode = 10;
        plc.nResult = nResult;
        attachMmvaPlc(io, plc, 100, false);
        BvLink link(&io, swOpts());
        BvMmvaWait w;
        REQUIRE(link.startMmva(Axis3{1, 2, 3}, nullptr, &w));
        while (link.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {}
        CHECK(w.eState == (nResult == 1 ? BvMmvaState::Arrived : BvMmvaState::Rejected));
        CHECK(opsStr(io).back() == "W100:0000");
    }
}

TEST_CASE("S-MV-02 到位轮询每 1 ms 读一次：同一分片里多次读，读与读之间至少隔一个轮询间隔") {
    BvMemoryIo io;
    MmvaPlc plc;
    plc.nAfterReads = 6;
    attachMmvaPlc(io, plc, 100, true);
    BvLink link(&io, dwOpts());
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{0, 0, 0}, nullptr, &w));
    const auto t0 = std::chrono::steady_clock::now();
    while (link.waitMmva(&w, nullptr, 50) == BvMmvaState::Waiting) {}   // 20261005 ZJH 分片可能不止一个（Windows 的 Sleep(1) 粒度可达 15 ms）
    CHECK(w.eState == BvMmvaState::Arrived);
    const auto nMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    CHECK(w.nPolls == 6);
    CHECK(nMs >= 5);   // 20261005 ZJH 5 个间隔 × ≥1 ms
}

TEST_CASE("S-MV-03 超时未到位判失败、不写 B+0=0（X-60 照抄，05-AC-23）") {
    BvMemoryIo io;
    BvLinkOptions o = dwOpts();
    o.nMmvaTimeoutMs = 60;   // 20261005 ZJH 生产 30 s，用例调短
    BvLink link(&io, o);
    io.pokeDwords(100, {0});   // 20261005 ZJH PLC 一直不回
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{1, 1, 1}, nullptr, &w));
    const auto t0 = std::chrono::steady_clock::now();
    int nSlices = 0;   // 20261005 ZJH 调了几次 waitMmva（每次 ≤ 50 ms）
    while (link.waitMmva(&w, nullptr, 20) == BvMmvaState::Waiting && nSlices < 200) ++nSlices;
    const auto nMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    CHECK(w.eState == BvMmvaState::TimedOut);
    CHECK(nMs >= 60);
    CHECK(nSlices >= 2);   // 20261005 ZJH 60 ms 的等待被切成多个 20 ms 的分片
    // 20261005 ZJH 下发三帧之后全是读，没有清零写
    CHECK(io.writes().size() == 3);
    CHECK(link.waitMmva(&w, nullptr) == BvMmvaState::TimedOut);   // 20261005 ZJH 已结束：不再读写
}

TEST_CASE("S-MV-06 急停：停止标志置位即结束等待、判失败、不清 B+0；等待期间置位也一样") {
    BvMemoryIo io;
    BvLink link(&io, dwOpts());
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{1, 1, 1}, nullptr, &w));
    std::atomic<bool> bStop{true};
    CHECK(link.waitMmva(&w, &bStop) == BvMmvaState::Stopped);
    CHECK(io.readCount() == 0);   // 20261005 ZJH 每轮先查停止标志，一次都没读
    // 20261005 ZJH 等了几轮之后被停止
    BvMemoryIo io2;
    std::atomic<bool> bStop2{false};
    int nReads = 0;
    io2.setReadHook([&bStop2, &nReads](BvMemoryIo&, int, int) {
        if (++nReads == 3) bStop2.store(true);   // 20261005 ZJH 第 3 次读时操作员按下停止
    });
    BvLink link2(&io2, dwOpts());
    REQUIRE(link2.startMmva(Axis3{1, 1, 1}, nullptr, &w));
    while (link2.waitMmva(&w, &bStop2) == BvMmvaState::Waiting) {}
    CHECK(w.eState == BvMmvaState::Stopped);
    CHECK(io2.readCount() == 3);
    CHECK(io2.writes().size() == 3);   // 20261005 ZJH 只有下发三帧，没有清零
}

TEST_CASE("S-MV-06 MMVA 等待分片：30 s 的等待不阻塞在一次投递里（每次 ≤ 50 ms 就交还），可被停止") {
    BvMemoryIo io;
    BvLink link(&io, dwOpts());   // 20261005 ZJH 生产超时 30 s
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{1, 1, 1}, nullptr, &w));
    for (int i = 0; i < 3; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        CHECK(link.waitMmva(&w, nullptr, 500) == BvMmvaState::Waiting);   // 20261005 ZJH 要 500 也钳到 50
        const auto nMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
        CHECK(nMs < 400);   // 20261005 ZJH 远小于 WorkerHost::stop 的 3 s（留出调度抖动的余量）
    }
    std::atomic<bool> bStop{true};
    CHECK(link.waitMmva(&w, &bStop) == BvMmvaState::Stopped);
}

TEST_CASE("S-MV-04 载荷口径：没给前一位置发绝对目标；给了发「当前 − 前一」（按物理量相减再整数化，YXD 照排）") {
    const Axis3 abs{5.0, 2.0, 1.0};
    const Axis3 prev{3.0, 2.5, 1.0};
    const Axis3 d0 = BvLink::mmvaPayload(abs, nullptr);
    CHECK(d0.dX == 5.0);
    const Axis3 d1 = BvLink::mmvaPayload(abs, &prev);
    CHECK(d1.dX == doctest::Approx(2.0));
    CHECK(d1.dY == doctest::Approx(-0.5));
    CHECK(d1.dD == doctest::Approx(0.0));
    BvMemoryIo io;
    BvLinkOptions o = dwOpts();
    o.bYxd = true;
    BvLink link(&io, o);
    BvMmvaWait w;
    REQUIRE(link.startMmva(abs, &prev, &w));
    CHECK(opsStr(io)[0] == "W164:FE0C FFFF 07D0 0000 0000 0000");   // 20261005 ZJH [ΔY=−500, ΔX=2000, ΔD=0]
    CHECK(w.anPayload == std::array<std::int32_t, 3>{-500, 2000, 0});
}

TEST_CASE("S-MV-07 MMVA 成功后视觉记录的当前平台位 = 下发的绝对位（发相对量时也是绝对位）") {
    BvMemoryIo io;
    MmvaPlc plc;
    attachMmvaPlc(io, plc, 100, true);
    BvLink link(&io, dwOpts());
    BvMmvaWait w;
    const Axis3 abs{5.0, -5.0, 0.5};
    const Axis3 prev{4.0, -5.0, 0.0};
    REQUIRE(link.startMmva(abs, &prev, &w));
    while (link.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {}
    REQUIRE(w.eState == BvMmvaState::Arrived);
    CHECK(w.axisAbsTarget.dX == 5.0);    // 20261005 ZJH 引擎据此更新 m_CurPlatformAxisPos
    CHECK(w.axisAbsTarget.dD == 0.5);
    CHECK(w.axisPayload.dX == doctest::Approx(1.0));
}

TEST_CASE("S-MV-02 等待中读超时 / 被拒只算这一轮没读到、继续等；读块发不出去（链路不通）立即失败、不清 B+0") {
    BvMemoryIo io;
    MmvaPlc plc;
    plc.nAfterReads = 3;
    attachMmvaPlc(io, plc, 100, true);
    io.failOp(3, BvIoError::Timeout);   // 20261005 ZJH 下发三帧之后的第 1 次读超时
    io.failOp(4, BvIoError::PlcNak);    // 20261005 ZJH 第 2 次读被拒
    BvLink link(&io, dwOpts());
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{1, 1, 1}, nullptr, &w));
    while (link.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {}
    CHECK(w.eState == BvMmvaState::Arrived);   // 20261005 ZJH 第 3 次读到位
    CHECK(w.nPolls == 3);
    // 20261005 ZJH 链路不通：VA.cpp:40085-40091 SendCommInfo 失败即 return FALSE
    BvMemoryIo io2;
    io2.failOp(4, BvIoError::LinkDown);   // 20261005 ZJH 第 2 次读发不出去
    BvLink link2(&io2, dwOpts());
    REQUIRE(link2.startMmva(Axis3{1, 1, 1}, nullptr, &w));
    while (link2.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {}
    CHECK(w.eState == BvMmvaState::LinkDown);
    CHECK(w.report.eError == BvIoError::LinkDown);
    CHECK(io2.writes().size() == 3);   // 20261005 ZJH 没有清零
    CHECK(std::string(bvMmvaStateName(w.eState)) == "LinkDown");
}

TEST_CASE("S-MV-02 清零写失败：MMVA 按失败（ClearFailed）") {
    BvMemoryIo io;
    MmvaPlc plc;
    attachMmvaPlc(io, plc, 100, true);
    io.failOp(4, BvIoError::LinkDown);   // 20261005 ZJH 三帧下发 + 一次读之后的清零写
    BvLink link(&io, dwOpts());
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{1, 1, 1}, nullptr, &w));
    while (link.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {}
    CHECK(w.eState == BvMmvaState::ClearFailed);
    CHECK(w.report.eError == BvIoError::LinkDown);
    CHECK(std::string(bvMmvaStateName(w.eState)) == "ClearFailed");
}

// ============================================================================
// 20261005 ZJH 长块分包、绝对区读写、【修】与【兼】开关
// ============================================================================

TEST_CASE("05 §10.2 长块分包：每包 MaxWriteRegAddrNum/2 个双字，第 i 包地址 = 起址 + 2·max·i") {
    BvMemoryIo io;
    BvLink link(&io, dwOpts());
    std::vector<std::int32_t> vec(250);
    for (int i = 0; i < 250; ++i) vec[static_cast<std::size_t>(i)] = i;
    const std::vector<BvFrame> frames = link.splitAbsoluteDwords(200, vec);
    REQUIRE(frames.size() == 3);
    CHECK(frames[0].nAddr == 200);
    CHECK(frames[0].vecWords.size() == 200);
    CHECK(frames[1].nAddr == 400);
    CHECK(frames[2].nAddr == 600);
    CHECK(frames[2].vecWords.size() == 100);
    CHECK(link.writeFrames(frames).bOk);
    const std::vector<std::int32_t> back = io.peekDwords(200, 250);
    CHECK(back == vec);
    // 20261005 ZJH 读绝对区（不加 B）
    std::vector<std::int32_t> got;
    REQUIRE(link.readAbsoluteDwords(400, 3, &got));
    CHECK(got == std::vector<std::int32_t>{100, 101, 102});
    CHECK(opsStr(io).back() == "R400#6");
    BvLinkOptions o = dwOpts();
    o.nMaxWriteRegAddrNum = 7;   // 20261005 ZJH 7/2 = 3 个双字一包
    BvLink link2(&io, o);
    const std::vector<BvFrame> f2 = link2.splitAbsoluteDwords(1000, {1, 2, 3, 4, 5, 6, 7});
    REQUIRE(f2.size() == 3);
    CHECK(f2[1].nAddr == 1006);
    CHECK(f2[2].nAddr == 1012);
    CHECK(f2[2].vecWords.size() == 2);
}

TEST_CASE("【修】整数化越界 / 非有限、单字 16 位字段越界（QZ-22）：编帧失败、一帧都不写（BV 为未定义行为）") {
    BvMemoryIo io;
    BvLink link(&io, dwOpts());
    BvIoReport rep = link.replyResultWithAxis(BvCmd::FACO, BvResultKind::Ok, Axis3{std::nan(""), 0, 0});
    CHECK_FALSE(rep.bOk);
    CHECK(rep.eError == BvIoError::Encode);
    BvMmvaWait w;
    CHECK_FALSE(link.startMmva(Axis3{3.0e6, 0, 0}, nullptr, &w));   // 20261005 ZJH 3e6 mm × 10^3 超 int32
    CHECK(w.eState == BvMmvaState::SendFailed);
    CHECK(w.report.eError == BvIoError::Encode);
    CHECK(io.ops().empty());
    AlignStatus st = AlignStatus::Ok;
    std::array<std::int32_t, 3> an{};
    CHECK_FALSE(link.packXyd(Axis3{0, std::numeric_limits<double>::infinity(), 0}, true, &an, &st));
    CHECK(st == AlignStatus::NonFinite);
    // 20261005 ZJH 单字：附加值 40000 超出 int16
    BvMemoryIo io2;
    BvLink sw(&io2, swOpts());
    rep = sw.replyResult(BvCmd::FGSP, BvResultKind::Ok, {}, {40000, 1});
    CHECK(rep.eError == BvIoError::Encode);
    CHECK(io2.ops().empty());
    CHECK(sw.replyResult(BvCmd::FGSP, BvResultKind::Ok, {}, {32767, -32768}).bOk);   // 20261005 ZJH 边界内照写
    CHECK(opsStr(io2) == std::vector<std::string>{"W121:0014 0001 7FFF 8000", "W120:0001"});
}

TEST_CASE("X-28【兼】合帧 FOBJ 拍完即对位块长少 1（X 落在 B+62）；修正开关打开写满 10 个；FOBC / FTGT 不受影响") {
    BvMemoryIo io;
    BvLink link(&io, dwOpts(true));
    CHECK(link.replyResultWithAxis(BvCmd::FOBJ, BvResultKind::Ok, Axis3{5.103, 8.747, 4.932}).bOk);
    REQUIRE(io.ops().size() == 1);
    const BvMemoryIo::Op op = io.ops()[0];
    CHECK(op.nAddr == 150);
    CHECK(op.vecWords.size() == 18);   // 20261005 ZJH 9 个双字
    CHECK(io.peekDwords(162, 1)[0] == 5103);   // 20261005 ZJH X 落在 B+62
    CHECK(io.peekDwords(166, 1)[0] == 4932);   // 20261005 ZJH D 在 B+66
    BvMemoryIo io2;
    BvLinkOptions o = dwOpts(true);
    o.bFixFobjAfterSearchBlock = true;
    BvLink fixed(&io2, o);
    CHECK(fixed.replyResultWithAxis(BvCmd::FOBJ, BvResultKind::Ok, Axis3{5.103, 8.747, 4.932}).bOk);
    CHECK(io2.ops()[0].vecWords.size() == 20);
    CHECK(io2.peekDwords(164, 1)[0] == 5103);   // 20261005 ZJH 修正后 X 在 B+64
    BvMemoryIo io3;
    BvLink cb(&io3, dwOpts(true));
    CHECK(cb.replyResultWithAxis(BvCmd::FOBC, BvResultKind::Ok, Axis3{5.103, 8.747, 4.932}).bOk);
    CHECK(io3.ops()[0].vecWords.size() == 20);
    // 20261005 ZJH 单字：11 个字（[1, 7, R, 0, 0, XL, XH, YL, YH, DL, DH]）
    BvMemoryIo io4;
    BvLink sw(&io4, swOpts(true));
    CHECK(sw.replyResultWithAxis(BvCmd::FOBJ, BvResultKind::Ok, Axis3{1, 2, 3}).bOk);
    CHECK(opsStr(io4) == std::vector<std::string>{"W120:0001 0007 0001 0000 0000 03E8 0000 07D0 0000 0BB8 0000"});
}

TEST_CASE("X-27 单字 FACO 精度未达照 BV：B+20 写 [1,13,3]，分体时再补一次触发（共两次）") {
    BvMemoryIo io;
    BvLink sw(&io, swOpts());
    BvFrame mp;
    REQUIRE(sw.frameMovePos(Axis3{1, 2, 3}, true, &mp));
    CHECK(sw.replyResult(BvCmd::FACO, BvResultKind::PrecisionRetry, {mp}).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{
        "W126:03E8 0000 07D0 0000 0BB8 0000", "W120:0001 000D 0003", "W120:0001"});
    BvMemoryIo io2;
    BvLink swc(&io2, swOpts(true));
    REQUIRE(swc.frameMovePos(Axis3{1, 2, 3}, true, &mp));
    CHECK(swc.replyResult(BvCmd::FACO, BvResultKind::PrecisionRetry, {mp}).bOk);
    CHECK(opsStr(io2) == std::vector<std::string>{"W126:03E8 0000 07D0 0000 0BB8 0000", "W120:0001 000D 0003"});
    // 20261005 ZJH 双字合帧的 FACOOver：轴位单独写 B+64，结果块 [1,30,R] 一帧（与 FACO 的整块合帧不同）
    BvMemoryIo io3;
    BvLink dwc(&io3, dwOpts(true));
    REQUIRE(dwc.frameMovePos(Axis3{1, 2, 3}, true, &mp));
    CHECK(dwc.replyResult(BvCmd::FACO, BvResultKind::PrecisionRetry, {mp}).bOk);
    CHECK(opsStr(io3) == std::vector<std::string>{"W164:03E8 0000 07D0 0000 0BB8 0000", "W150:0001 0000 001E 0000 0002 0000"});
}

// ============================================================================
// 20261005 ZJH P1-2 评审修正（R3 / R4 / R5 / R6 / R8）
// ============================================================================

TEST_CASE("S-REG-11 评审 R5：FCBP / FAFO 合帧下不取块尾轴位（两种模式的带轴分支都已注释），其它带轴指令照取") {
    // 20261005 ZJH 双字合帧：块尾放了轴位，FCBP / FAFO 也不能吞
    for (int nCode : {90, 92}) {
        INFO(("dword code " + std::to_string(nCode)));
        BvMemoryIo io;
        io.pokeDwords(100, {1, nCode, 1, 2, 3, 4, 0, 5000, -5000, 8000});
        BvLink link(&io, dwOpts(true));
        BvCommand cmd;
        REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
        CHECK(cmd.eClass == BvCommandClass::Normal);
        CHECK_FALSE(cmd.bHasAxis);   // 20261005 ZJH 引擎据此另读 B+14（BV m_bCmdParamAxisPosEanble 为假）
        CHECK(cmd.anP[0] == 1);
        CHECK(cmd.anP[3] == 4);      // 20261005 ZJH P4 照取（nP4 = v[5]）
    }
    // 20261005 ZJH 单字合帧：同样不取
    for (int nCode : {90, 92}) {
        INFO(("word code " + std::to_string(nCode)));
        BvMemoryIo io;
        io.pokeWords(100, {1, static_cast<quint16>(nCode), 1, 0, 0, 1, 0xE240, 0x0001, 0xC568, 0xFFFF, 0x3039, 0x0000});
        BvLink link(&io, swOpts(true));
        BvCommand cmd;
        REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
        CHECK(cmd.eClass == BvCommandClass::Normal);
        CHECK_FALSE(cmd.bHasAxis);
    }
    // 20261005 ZJH 对照：FTGT（20）合帧照取块尾
    BvMemoryIo io;
    io.pokeDwords(100, {1, 20, 1, 0, 0, 0, 0, 5000, -5000, 8000});
    BvLink link(&io, dwOpts(true));
    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.bHasAxis);
}

TEST_CASE("S-FRM-02 评审 R3：只有轮询读指令块允许 E1 开链路；MMVA 等到位读、读轴位、读绝对区不允许；修正开关打开后都允许") {
    for (bool bAnyRead : {false, true}) {
        INFO((std::string(bAnyRead ? "bOpenLinkOnAnyRead on" : "default (BV)")));
        BvMemoryIo io;
        MmvaPlc plc;
        plc.nAfterReads = 1;
        attachMmvaPlc(io, plc, 100, true);
        BvLinkOptions o = dwOpts();
        o.bOpenLinkOnAnyRead = bAnyRead;
        BvLink link(&io, o);
        BvCommand cmd;
        CHECK(link.pollCommand(&cmd) == BvPollStatus::NoTrigger);   // 20261005 ZJH 第 0 笔：轮询读
        Axis3 a;
        REQUIRE(link.readCurrentAxis(&a));                          // 20261005 ZJH 第 1 笔：读当前轴位
        REQUIRE(link.readBackupAxis(&a));                           // 20261005 ZJH 第 2 笔：读备用轴位
        std::vector<std::int32_t> vec;
        REQUIRE(link.readAbsoluteDwords(400, 2, &vec));             // 20261005 ZJH 第 3 笔：读绝对区
        BvMmvaWait w;
        REQUIRE(link.startMmva(Axis3{1, 1, 1}, nullptr, &w));       // 20261005 ZJH 第 4..6 笔：下发三帧
        while (link.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {}
        REQUIRE(w.eState == BvMmvaState::Arrived);                  // 20261005 ZJH 第 7 笔：等到位读；第 8 笔：清零
        const std::vector<BvMemoryIo::Op>& ops = io.ops();
        REQUIRE(ops.size() == 9);
        CHECK(ops[0].bOpenLink);                                    // 20261005 ZJH 轮询读：总是允许（VA.cpp:6856-6883）
        CHECK(ops[1].bOpenLink == bAnyRead);
        CHECK(ops[2].bOpenLink == bAnyRead);
        CHECK(ops[3].bOpenLink == bAnyRead);
        CHECK_FALSE(ops[7].bWrite);
        CHECK(ops[7].bOpenLink == bAnyRead);                        // 20261005 ZJH MMVA 等到位读：BV 收到 E1 只按没读到继续等
    }
}

TEST_CASE("S-HSK-06 评审 R4：FALP 结果号回复没有合帧分支（合帧下也是 B+52 [码,R] + 触发）；单结果版 bResult=2 分体 2/3、合帧写成功码") {
    // 20261005 ZJH 双字合帧：结果号版
    BvMemoryIo io;
    BvLink cb(&io, dwOpts(true));
    CHECK(cb.replyFalpResultNumber(1).bOk);                                  // 20261005 ZJH 末颗 → R=1
    CHECK(cb.replyFalpResultNumber(2).bOk);                                  // 20261005 ZJH 空盘 → R=−1（X-30）
    CHECK(cb.replyResult(BvCmd::FALP, BvResultKind::FalpLastOne).bOk);       // 20261005 ZJH 经 replyResult 也不走合帧
    CHECK(opsStr(io) == std::vector<std::string>{
        "W152:0026 0000 0001 0000", "W150:0001 0000",
        "W152:0026 0000 FFFF FFFF", "W150:0001 0000",
        "W152:0026 0000 0001 0000", "W150:0001 0000"});
    // 20261005 ZJH 双字合帧：单结果版走合帧分支，bResult=2 只看真假写 0
    io.clearOps();
    CHECK(cb.replyResult(BvCmd::FALP, BvResultKind::Ok).bOk);
    CHECK(cb.replyResult(BvCmd::FALP, BvResultKind::FalpResult2).bOk);
    CHECK(cb.replyResult(BvCmd::FALP, BvResultKind::Fail).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{
        "W150:0001 0000 0026 0000 0000 0000", "W150:0001 0000 0026 0000 0000 0000", "W150:0001 0000 0026 0000 FFFF FFFF"});
    // 20261005 ZJH 双字分体：bResult=2 → R=2
    BvMemoryIo io2;
    BvLink sp(&io2, dwOpts());
    CHECK(sp.resultCode(BvResultKind::FalpResult2) == 2);
    CHECK(sp.replyResult(BvCmd::FALP, BvResultKind::FalpResult2).bOk);
    CHECK(opsStr(io2) == std::vector<std::string>{"W152:0026 0000 0002 0000", "W150:0001 0000"});
    // 20261005 ZJH 单字：分体 bResult=2 → 3；合帧 → 成功码 1；结果号版 1 → 3、其它 → 2，合帧下照样分体写（单字码 29 = 0x1D）
    BvMemoryIo io3;
    BvLink sws(&io3, swOpts());
    CHECK(sws.resultCode(BvResultKind::FalpResult2) == 3);
    CHECK(sws.replyResult(BvCmd::FALP, BvResultKind::FalpResult2).bOk);
    BvMemoryIo io4;
    BvLink swc(&io4, swOpts(true));
    CHECK(swc.replyResult(BvCmd::FALP, BvResultKind::FalpResult2).bOk);
    CHECK(swc.replyFalpResultNumber(1).bOk);
    CHECK(swc.replyFalpResultNumber(0).bOk);
    CHECK(opsStr(io3) == std::vector<std::string>{"W121:001D 0003", "W120:0001"});
    CHECK(opsStr(io4) == std::vector<std::string>{"W120:0001 001D 0001", "W121:001D 0003", "W120:0001", "W121:001D 0002", "W120:0001"});
}

TEST_CASE("X-55 评审 R6：设计内的不回复缺省照 BV 不回；修正开关打开后回 [原码, 失败] + 触发（未知、已注释、换算失败、握手前、FCHK P1≠10）") {
    // 20261005 ZJH 造一条指令（只填处置要看的字段）
    auto makeCmd = [](BvCommandClass eClass, BvCmd eCmd, int nCode, int nP1) {
        BvCommand c;          // 20261005 ZJH 新指令
        c.eClass = eClass;    // 20261005 ZJH 类别
        c.eCmd = eCmd;        // 20261005 ZJH 指令
        c.nCode = nCode;      // 20261005 ZJH 原始码
        c.anP[0] = nP1;       // 20261005 ZJH P1
        return c;
    };
    const BvCommand unknown = makeCmd(BvCommandClass::Unknown, BvCmd::Unknown, 230, 0);
    // 20261005 ZJH 缺省：一帧都不写
    {
        BvMemoryIo io;
        BvLink link(&io, dwOpts());
        bool bReplied = true;
        CHECK(link.replySilentAsFailure(unknown, &bReplied).nFramesDone == 0);
        CHECK_FALSE(bReplied);
        bReplied = true;
        CHECK(link.handleFchk(makeCmd(BvCommandClass::Normal, BvCmd::FCHK, 50, 7), &bReplied).nFramesDone == 0);
        CHECK_FALSE(bReplied);
        CHECK(io.ops().empty());
    }
    // 20261005 ZJH 开关打开：合帧也按无合帧分支写（B+52 [原码, −1] → B+50=1）
    for (bool bCombined : {false, true}) {
        INFO((std::string(bCombined ? "combined" : "split")));
        BvMemoryIo io;
        BvLinkOptions o = dwOpts(bCombined);
        o.bReplyFailInsteadOfSilence = true;
        BvLink link(&io, o);
        struct Case { BvCommand cmd; bool bReply; };
        const std::vector<Case> vecCases = {
            {unknown, true},
            {makeCmd(BvCommandClass::Commented, BvCmd::FAHL, 34, 0), true},
            {makeCmd(BvCommandClass::AxisConvertFailed, BvCmd::FTGT, 20, 0), true},
            {makeCmd(BvCommandClass::HandshakeRejected, BvCmd::FCLB, 10, 1), true},
            {makeCmd(BvCommandClass::HandshakeIgnored, BvCmd::FCHK, 50, 5), true},
            {makeCmd(BvCommandClass::VisionSide, BvCmd::MMVA, 3, 0), false},   // 20261005 ZJH 2/3/4/66 不在 X-55 之列
            {makeCmd(BvCommandClass::Normal, BvCmd::FCLB, 10, 1), false},       // 20261005 ZJH 正常指令由执行体回
        };
        for (const Case& c : vecCases) {
            INFO(("code " + std::to_string(c.cmd.nCode)));
            io.clearOps();
            bool bReplied = !c.bReply;
            CHECK(link.replySilentAsFailure(c.cmd, &bReplied).bOk);
            CHECK(bReplied == c.bReply);
            CHECK(io.ops().size() == (c.bReply ? 2u : 0u));
        }
        io.clearOps();
        CHECK(link.replySilentAsFailure(unknown, nullptr).bOk);
        CHECK(opsStr(io) == std::vector<std::string>{"W152:00E6 0000 FFFF FFFF", "W150:0001 0000"});
        // 20261005 ZJH FCHK P1≠10（握手已过或没开特殊握手时为 Normal 类）：回 [50, −1] + 触发
        io.clearOps();
        bool bReplied = false;
        CHECK(link.handleFchk(makeCmd(BvCommandClass::Normal, BvCmd::FCHK, 50, 7), &bReplied).bOk);
        CHECK(bReplied);
        CHECK(opsStr(io) == std::vector<std::string>{"W152:0032 0000 FFFF FFFF", "W150:0001 0000"});
        // 20261005 ZJH P1==10 不受开关影响：仍只写 [码] + 触发
        io.clearOps();
        CHECK(link.handleFchk(makeCmd(BvCommandClass::Normal, BvCmd::FCHK, 50, 10), &bReplied).bOk);
        CHECK(opsStr(io) == std::vector<std::string>{"W152:0032 0000", "W150:0001 0000"});
    }
    // 20261005 ZJH 单字：[230, 2] + 触发
    BvMemoryIo io;
    BvLinkOptions os = swOpts();
    os.bReplyFailInsteadOfSilence = true;
    BvLink sw(&io, os);
    CHECK(sw.replySilentAsFailure(unknown, nullptr).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{"W121:00E6 0002", "W120:0001"});
    // 20261005 ZJH 原码版回复也能带附加值、按任意原码写（P1-4 的「未实现指令」用）
    io.clearOps();
    CHECK(sw.replyRawResult(17, BvResultKind::Fail, {}, {0}).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{"W121:0011 0002 0000", "W120:0001"});
}

TEST_CASE("S-HSK-08 评审 R8：指令进行中（含 MMVA 等待）心跳与挂起状态都不写、不重新计时；finishCommand 之后到期照写，并先请求重开链路") {
    BvMemoryIo io;
    MmvaPlc plc;
    plc.nAfterReads = 2;
    attachMmvaPlc(io, plc, 100, true);
    BvLinkOptions o = dwOpts();
    o.bVisionOnlineStatus = true;
    BvLink link(&io, o);
    link.resetHeartbeatClock(0);
    plcCommandDw(io, 100, 1, 10, {1, 1});   // 20261005 ZJH FCLB
    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(link.commandActive());
    CHECK(link.heartbeat(5000) == BvStatusWrite::InCommand);    // 20261005 ZJH 已到期，但指令进行中
    BvMmvaWait w;
    REQUIRE(link.startMmva(Axis3{1, 2, 3}, nullptr, &w));
    CHECK(link.heartbeat(6000) == BvStatusWrite::InCommand);    // 20261005 ZJH MMVA 等待中
    while (link.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {
        CHECK(link.heartbeat(7000) == BvStatusWrite::InCommand);
    }
    REQUIRE(w.eState == BvMmvaState::Arrived);
    CHECK(link.writeSuspended() == BvStatusWrite::InCommand);   // 20261005 ZJH 挂起状态同样等指令结束
    CHECK(link.replyResult(BvCmd::FCLB, BvResultKind::Ok).bOk);
    CHECK(link.heartbeat(8000) == BvStatusWrite::InCommand);    // 20261005 ZJH 回复完但还没 finishCommand
    // 20261005 ZJH 整条指令期间一帧 B+48 都没写，也没请求过重开
    for (const BvMemoryIo::Op& op : io.ops()) {
        CHECK(op.nAddr != 148);
    }
    CHECK(io.reopenCalls() == 0);
    link.finishCommand();
    CHECK_FALSE(link.commandActive());
    CHECK(link.heartbeat(8000) == BvStatusWrite::Written);      // 20261005 ZJH 计时没被指令期间重置：一结束就到期
    CHECK(io.reopenCalls() == 1);                               // 20261005 ZJH 到期先请求重开（BV ReOpenComm）
    CHECK(opsStr(io).back() == "W148:0001 0000");
    CHECK(link.writeSuspended() == BvStatusWrite::Written);
    // 20261005 ZJH 引擎忘了 finishCommand：下一次 pollCommand 开头兜底结束上一条指令
    plcCommandDw(io, 100, 1, 1);   // 20261005 ZJH FRST
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(link.heartbeat(20000) == BvStatusWrite::InCommand);
    CHECK(link.pollCommand(&cmd) == BvPollStatus::NoTrigger);   // 20261005 ZJH 触发已清，读到未触发
    CHECK_FALSE(link.commandActive());
    CHECK(link.heartbeat(20000) == BvStatusWrite::Written);
    CHECK(io.reopenCalls() == 2);
    // 20261005 ZJH 在线状态选项关：到期仍请求重开（BV 不论选项都 ReOpenComm），只是不写 B+48
    BvMemoryIo io2;
    BvLink off(&io2, dwOpts());
    off.resetHeartbeatClock(0);
    CHECK(off.heartbeat(1501) == BvStatusWrite::Disabled);
    CHECK(io2.reopenCalls() == 1);
    CHECK(io2.ops().empty());
}

// ============================================================================
// 20261006 ZJH P2-2c 单字模式（RegiterType=0）：读块解析、读轴位、各回复的单字形状、16 位越界拒发、MMVA 单字判定
// ============================================================================

TEST_CASE("P2-2c S-REG-12 05 §5.1 单字分体读块：B+0 起 6 个字 [触发, 码, P1..P4]，每个值按 int16 符号扩展；没有 P5（nParamCount = 4、anP[4] = 0）；清触发写 1 个字") {
    BvMemoryIo io;
    io.pokeWords(100, {14, 6, 1, 0xFFFF, 3, 0x8000});   // 20261006 ZJH 触发 14（≠0 即触发）、FTGT 单字码 6、P1=1、P2=−1、P3=3、P4=−32768
    io.pokeWords(106, {0x1234});                        // 20261006 ZJH 块外的字：分体不读
    BvLink link(&io, swOpts());
    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(opsStr(io) == std::vector<std::string>{"R100#6", "W100:0000"});   // 20261006 ZJH 读 6 个字 → 先清触发（1 个字）
    CHECK(io.ops()[0].bOpenLink);                                           // 20261006 ZJH 轮询读指令块允许 E1 开链路
    CHECK(cmd.eCmd == BvCmd::FTGT);
    CHECK(cmd.eClass == BvCommandClass::Normal);
    CHECK(cmd.nTrigger == 14);
    CHECK(cmd.nCode == 6);
    CHECK(cmd.nParamCount == 4);
    CHECK(cmd.anP == std::array<int, 5>{1, -1, 3, -32768, 0});
    CHECK(cmd.vecBlock.size() == 6);
    CHECK_FALSE(cmd.bHasAxis);                                              // 20261006 ZJH 分体不带轴位
    CHECK(io.peekWords(100, 2) == QVector<quint16>({0, 6}));                // 20261006 ZJH 只清了触发那一个字
}

TEST_CASE("P2-2c S-REG-11 S-REG-12 05 §5.1 单字合帧读块：12 个字，块尾 6 个字两两拼成 32 位（低字在前）当轴位；YXD 交换前两槽；不带轴的指令不取") {
    BvMemoryIo io;
    // 20261006 ZJH G4 的 PLC 块：FTGT、P4 = 1，轴位 12.3456 / −1.5 / 0.12345（指数 4/4/5）= E240 0001 / C568 FFFF / 3039 0000
    io.pokeWords(100, {1, 6, 1, 0, 0, 1, 0xE240, 0x0001, 0xC568, 0xFFFF, 0x3039, 0x0000});
    BvLinkOptions o = swOpts(true);
    o.exp = BvUnitExp{4, 4, 5, 0};
    BvLink link(&io, o);
    BvCommand cmd;
    REQUIRE(link.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(opsStr(io) == std::vector<std::string>{"R100#12", "W100:0000"});
    REQUIRE(cmd.bHasAxis);
    CHECK(cmd.anAxisRaw == std::array<std::int32_t, 3>{123456, -15000, 12345});
    CHECK(cmd.axis.dX == doctest::Approx(12.3456));
    CHECK(cmd.axis.dY == doctest::Approx(-1.5));
    CHECK(cmd.axis.dD == doctest::Approx(0.12345));
    CHECK(cmd.anP[3] == 1);                                                 // 20261006 ZJH P4 = 拍完即对位码
    // 20261006 ZJH YXD：块尾 [a, b, c] 解为 X = b、Y = a
    BvMemoryIo io2;
    io2.pokeWords(100, {1, 6, 1, 0, 0, 0, 0xE240, 0x0001, 0xC568, 0xFFFF, 0x3039, 0x0000});
    o.bYxd = true;
    BvLink yxd(&io2, o);
    REQUIRE(yxd.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.axis.dX == doctest::Approx(-1.5));
    CHECK(cmd.axis.dY == doctest::Approx(12.3456));
    // 20261006 ZJH FGSP（单字 20）不带轴：合帧也不取块尾
    BvMemoryIo io3;
    io3.pokeWords(100, {1, 20, 0, 0, 0, 0, 0xE240, 0x0001, 0, 0, 0, 0});
    BvLink fgsp(&io3, swOpts(true));
    REQUIRE(fgsp.pollCommand(&cmd) == BvPollStatus::Command);
    CHECK(cmd.eCmd == BvCmd::FGSP);
    CHECK_FALSE(cmd.bHasAxis);
}

TEST_CASE("P2-2c 05 §7.5 单字读轴位：当前轴位 B+6、备用轴位 B+14，都是 3 个 32 位（6 个字）；当前轴位按 YXD 定槽、备用不交换（K-19）") {
    BvMemoryIo io;
    io.pokeDwords(106, {1000, -2000, 3000});   // 20261006 ZJH 当前轴位（指数 3）
    io.pokeDwords(114, {4000, 5000, -6000});   // 20261006 ZJH 备用轴位
    BvLinkOptions o = swOpts();
    o.bYxd = true;
    BvLink link(&io, o);
    Axis3 cur;
    Axis3 bak;
    REQUIRE(link.readCurrentAxis(&cur));
    REQUIRE(link.readBackupAxis(&bak));
    CHECK(opsStr(io) == std::vector<std::string>{"R106#6", "R114#6"});
    CHECK(cur.dX == doctest::Approx(-2.0));    // 20261006 ZJH YXD：X 取第 2 个
    CHECK(cur.dY == doctest::Approx(1.0));
    CHECK(cur.dD == doctest::Approx(3.0));
    CHECK(bak.dX == doctest::Approx(4.0));     // 20261006 ZJH 备用不交换
    CHECK(bak.dY == doctest::Approx(5.0));
    CHECK(bak.dD == doctest::Approx(-6.0));
}

TEST_CASE("P2-2c S-HSK-03 S-HSK-04 05 §4.1 单字回复形状：分体 [码,R] 写 B+21 再补 B+20；合帧有合帧分支的 B+20 一帧 [1,码,R]；带轴分体 B+26 → B+21 → B+20；"
          "BK 区 B+34；FCNT 不看合帧；原码回复") {
    BvMemoryIo io;
    BvLink sw(&io, swOpts());
    CHECK(sw.replyResult(BvCmd::FTGT, BvResultKind::Ok).bOk);                              // 20261006 ZJH FTGT 成功
    CHECK(sw.replyResult(BvCmd::FCLB, BvResultKind::Fail).bOk);                            // 20261006 ZJH FCLB 失败
    CHECK(sw.replyResultWithAxis(BvCmd::FALG, BvResultKind::Ok, Axis3{1, -2, 3}).bOk);     // 20261006 ZJH FALG 绝对位
    BvFrame bk;
    REQUIRE(sw.frameBackup(Axis3{0.003, 0.004, 0.005}, false, &bk));
    CHECK(bk.nAddr == 134);
    CHECK(sw.replyResult(BvCmd::FGPO, BvResultKind::Ok, {bk}).bOk);                        // 20261006 ZJH FGPO：BK → [76, 1] → 触发
    CHECK(sw.replyRawResult(230, BvResultKind::Fail).bOk);                                 // 20261006 ZJH X-55 开关用的原码回复
    CHECK(opsStr(io) == std::vector<std::string>{
        "W121:0006 0001", "W120:0001",
        "W121:0005 0002", "W120:0001",
        "W126:03E8 0000 F830 FFFF 0BB8 0000", "W121:000E 0001", "W120:0001",
        "W134:0003 0000 0004 0000 0005 0000", "W121:004C 0001", "W120:0001",
        "W121:00E6 0002", "W120:0001"});
    BvMemoryIo io2;
    BvLink swc(&io2, swOpts(true));
    CHECK(swc.replyResult(BvCmd::FTGT, BvResultKind::Ok).bOk);                             // 20261006 ZJH 合帧：B+20 [1, 6, 1]
    CHECK(swc.replyResult(BvCmd::FCLB, BvResultKind::Fail).bOk);                           // 20261006 ZJH 合帧：B+20 [1, 5, 2]
    CHECK(swc.replyResult(BvCmd::FCNT, BvResultKind::Ok).bOk);                             // 20261006 ZJH FCNT 不看合帧：B+21 [15, 1] → 触发
    CHECK(swc.replyResult(BvCmd::FGAC, BvResultKind::Ok, {}, {5}).bOk);                    // 20261006 ZJH FGAC 没有合帧分支：[41, 1, 5] → 触发
    CHECK(swc.replyResultWithAxis(BvCmd::FALG, BvResultKind::Fail, Axis3{1, -2, 3}).bOk);  // 20261006 ZJH 带轴合帧一帧 12 个字，失败照样带轴
    CHECK(opsStr(io2) == std::vector<std::string>{
        "W120:0001 0006 0001",
        "W120:0001 0005 0002",
        "W121:000F 0001", "W120:0001",
        "W121:0029 0001 0005", "W120:0001",
        "W120:0001 000E 0002 0000 0000 0000 03E8 0000 F830 FFFF 0BB8 0000"});
}

TEST_CASE("P2-2c D-013 单字 16 位字段越界拒发：原码 / 附加值 / 结果块超出 int16 一帧都不写（Encode）；32 位数据区不受限；T 区分包与双字模式相同") {
    BvMemoryIo io;
    BvLink sw(&io, swOpts());
    BvFrame mp;
    REQUIRE(sw.frameMovePos(Axis3{100.0, -100.0, 50.0}, true, &mp));   // 20261006 ZJH 100000 超 int16，但轴位是 32 位：照编
    CHECK(mp.nAddr == 126);
    CHECK(hexWords(mp.vecWords) == "86A0 0001 7960 FFFE C350 0000");
    BvIoReport rep = sw.replyRawResult(40000, BvResultKind::Fail, {mp});   // 20261006 ZJH 原码超 int16
    CHECK_FALSE(rep.bOk);
    CHECK(rep.eError == BvIoError::Encode);
    CHECK(rep.nFailedFrame == -1);                                       // 20261006 ZJH 编帧阶段就失败：数据块也没写
    rep = sw.replyResult(BvCmd::FGAC, BvResultKind::Ok, {mp}, {-40000});  // 20261006 ZJH 附加值超 int16
    CHECK(rep.eError == BvIoError::Encode);
    CHECK(io.ops().empty());
    // 20261006 ZJH T 区（绝对地址、32 位）：分包口径与双字模式一致
    BvLinkOptions o = swOpts();
    o.nMaxWriteRegAddrNum = 6;                                           // 20261006 ZJH 每包 3 个双字
    BvLink small(&io, o);
    BvLinkOptions od = dwOpts();
    od.nMaxWriteRegAddrNum = 6;
    BvLink dsmall(&io, od);
    const std::vector<std::int32_t> vecVals = {7, -1, 100000, 4, 5};
    const std::vector<BvFrame> vecSw = small.splitAbsoluteDwords(200, vecVals);
    const std::vector<BvFrame> vecDw = dsmall.splitAbsoluteDwords(200, vecVals);
    REQUIRE(vecSw.size() == 2);
    REQUIRE(vecDw.size() == 2);
    for (std::size_t i = 0; i < 2; ++i) {
        CHECK(vecSw[i].nAddr == vecDw[i].nAddr);
        CHECK(vecSw[i].vecWords == vecDw[i].vecWords);
    }
    CHECK(vecSw[1].nAddr == 206);
}

TEST_CASE("P2-2c S-HSK-08 S-HSK-12 单字状态与手动选点标志：B+48 / B+23 各写 1 个字（双字 B+48 / B+56 各 2 个字）") {
    BvMemoryIo io;
    BvLinkOptions o = swOpts();
    o.bVisionOnlineStatus = true;
    BvLink sw(&io, o);
    sw.resetHeartbeatClock(0);
    CHECK(sw.heartbeat(1501) == BvStatusWrite::Written);
    CHECK(sw.writeSuspended() == BvStatusWrite::Written);
    CHECK(sw.writeExit() == BvStatusWrite::Written);
    CHECK(sw.writeManualSearchFlag(true).bOk);
    CHECK(sw.writeManualSearchFlag(false).bOk);
    CHECK(opsStr(io) == std::vector<std::string>{"W148:0001", "W148:0002", "W148:0003", "W123:0001", "W123:0000"});
    BvMemoryIo io2;
    BvLink dw(&io2, dwOpts());
    CHECK(dw.writeManualSearchFlag(true).bOk);
    CHECK(opsStr(io2) == std::vector<std::string>{"W156:0001 0000"});
}

TEST_CASE("P2-2c S-MV-02 单字等到位：v1 ≠ 10 判失败（如 PLC 回 FTGT 6）、v2 == 1 到位、v2 为 2 / 0 / −1 都判失败；合帧等到位读 12 个字；结束清 B+0 写 1 个字") {
    struct Case { std::int32_t nCode; std::int32_t nResult; BvMmvaState eExpect; };
    const std::vector<Case> vecCases = {
        {10, 1, BvMmvaState::Arrived},
        {10, 2, BvMmvaState::Rejected},
        {10, -1, BvMmvaState::Rejected},
        {6, 1, BvMmvaState::Rejected},   // 20261006 ZJH PLC 回了别的指令：判失败，这条新指令丢失（X-61）
        {3, 1, BvMmvaState::Rejected},   // 20261006 ZJH 双字的 MMVA 码 3 在单字下不认
    };
    for (bool bCombined : {false, true}) {
        for (const Case& c : vecCases) {
            INFO(std::string(bCombined ? "combined" : "split"), " code ", c.nCode, " result ", c.nResult);
            BvMemoryIo io;
            MmvaPlc plc;
            plc.nAfterReads = 2;
            plc.nReplyCode = c.nCode;
            plc.nResult = c.nResult;
            attachMmvaPlc(io, plc, 100, false);
            BvLink link(&io, swOpts(bCombined));
            BvMmvaWait w;
            REQUIRE(link.startMmva(Axis3{1, 2, 3}, nullptr, &w));
            while (link.waitMmva(&w, nullptr) == BvMmvaState::Waiting) {}
            CHECK(w.eState == c.eExpect);
            CHECK(w.nPolls == 2);
            const std::vector<std::string> vecOps = opsStr(io);
            REQUIRE(vecOps.size() >= 3);
            CHECK(vecOps[vecOps.size() - 2] == (bCombined ? "R100#12" : "R100#6"));
            CHECK(vecOps.back() == "W100:0000");
        }
    }
}
