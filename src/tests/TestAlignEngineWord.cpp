// 20261006 ZJH BetterVision 对位复刻 P2-2c：单字寄存器模式（RegiterType=0）的引擎端到端用例。
// 夹具同 TestAlignEngineP2b：AlignEngineRig（B=100、T=200、指数 3/3/3）+ VirtualXydPlatform（真值标定、不加噪声），台架与脚本 PLC 都按
// ws.comm.eRegMode / sim.bSingleWord 切到单字地址表（05 §3.2）。
// 覆盖：
//   ① 差分：同一组场景（管理族、拍照族、对位族与闭环、拍完即对位、FACO 精度未达、FCLB、P2 回读类、品种管理、分离 4 位的 FGTW / FGTP /
//      跨 PC / FAFO、手动选点通知 PLC）在双字与单字下各跑一遍（分体、合帧两种），把双字跑出的每一笔读写按 05 §3.2 / §4.1 / §7 的规则
//      换算成单字应有的读写，与单字实跑逐笔、逐字比对——P1 / P2 已实现的全部指令都过一遍（20261006 ZJH P2-3 加 FVAS / FVPC）；
//   ② 05 §4.1 单字列的回复形状逐条手写期望（不经换算，直接对规格）：码表、结果码 1 / 2 / 3、16 位结果块、32 位数据区、FRST / FCHK 只写码、
//      合帧 B+20 一帧、FCNT 不看合帧、MMVA 单字版；
//   ③ L3 闭环在单字下跑通：FCLB 标定两个位置 + FAAL 自驱收敛（分体、合帧各一遍）；
//   ④ 单字的特例：X-39 FGTC 收 69（兼容开关收 63）、视觉状态 B+48 写 1 个字、FRST / FCHK 的状态结果码按单字成功码记（D-144）。
// 期望值抄 05 §3.2 / §3.4 / §4.1 / §6.5 / §7.2–§7.8 / §12 G4，10 章 S-REG-12、S-HSK-04 / 06 / 08 / 09 / 12、S-MV-01 / 02，差异登记表 P2-2c 一节。
#include <doctest/doctest.h>
#include "AlignCalib.h"
#include "AlignEngineSimSupport.h"
#include "BvCommandTable.h"
#include <QString>
#include <QVector>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>       // std::snprintf：一个字的十六进制文字
#include <functional>
#include <mutex>
#include <string>
#include <vector>

using namespace quartz::align;
using quartz::test::AlignEngineRig;
using quartz::test::BvMemoryIo;
using quartz::test::PlcReply;
using quartz::test::VirtualXydPlatform;

namespace {

constexpr int kB = AlignEngineRig::kB;   // 20261006 ZJH 基址 100
constexpr int kAnyR = 0x7FFFFFFF;        // 20261006 ZJH 步骤的期望 R：不查
constexpr int kNoReply = 0x7FFFFFFE;     // 20261006 ZJH 步骤的期望 R：设计内不回复（清触发之后一帧不写）

// 20261006 ZJH 物理量 → PLC 整数（指数 3，四舍五入远离零）
std::int32_t ints(double v) {
    return static_cast<std::int32_t>(std::lround(v * 1000.0));   // 20261006 ZJH 与 BvLink 同口径
}

// 20261006 ZJH 双字码 → 单字码（按指令表；表外的码原样，比如未知码 230）
int swCodeOf(int nDwCode) {
    const BvCommandInfo* pInfo = bvFindCommandByCode(nDwCode, BvRegMode::DoubleWord);   // 20261006 ZJH 按双字码查表
    // 20261006 ZJH 表外：原样
    if (pInfo == nullptr) {
        return nDwCode;
    }
    const int nWord = bvEchoCode(pInfo->eCmd, BvRegMode::SingleWord);   // 20261006 ZJH 单字码
    return nWord >= 0 ? nWord : nDwCode;                                // 20261006 ZJH 单字表没有（FOBS）也原样
}

// 20261006 ZJH 双字结果码 → 单字结果码（05 §7.3）：0 → 1、−1 → 2、FACO 的 RePlcSymbol 2 → 3；MMVA 帧的 R 位写 0（不是结果码）
int swResultOf(int nDwCode, int nDwR) {
    // 20261006 ZJH MMVA 下发帧（合帧）里 R 位恒 0
    if (nDwCode == 3) {
        return nDwR;
    }
    if (nDwR == 0) return 1;                     // 20261006 ZJH 成功
    if (nDwR == -1) return 2;                    // 20261006 ZJH 失败
    if (nDwCode == 30 && nDwR == 2) return 3;    // 20261006 ZJH FACOOver（缺省 RePlcSymbol = 2，单字固定 3）
    return 0x7FFF;                               // 20261006 ZJH 本表以外：故意给个对不上的值，让比对报出来
}

// 20261006 ZJH 字序列 → 双字（低字在前）
std::vector<std::int32_t> dwordsOf(const QVector<quint16>& w) {
    std::vector<std::int32_t> vec;   // 20261006 ZJH 结果
    // 20261006 ZJH 两两拼
    for (qsizetype i = 0; i + 1 < w.size(); i += 2) {
        vec.push_back(static_cast<std::int32_t>(static_cast<std::uint32_t>(w[i]) | (static_cast<std::uint32_t>(w[i + 1]) << 16)));
    }
    return vec;   // 20261006 ZJH 返回
}

// 20261006 ZJH 一个整数的低 16 位（线上的一个字）
quint16 w16(int n) {
    return static_cast<quint16>(n & 0xFFFF);
}

// 20261006 ZJH 一个 int32 追加成两个字（低字在前，05 §6.5）
void pushDword(QVector<quint16>* pWords, std::int32_t n) {
    const std::uint32_t u = static_cast<std::uint32_t>(n);   // 20261006 ZJH 位模式
    pWords->push_back(static_cast<quint16>(u & 0xFFFFu));     // 20261006 ZJH 低字
    pWords->push_back(static_cast<quint16>(u >> 16));         // 20261006 ZJH 高字
}

// 20261006 ZJH 一笔读写的文字（"W126:03E8 0000" / "R100#6"）：比对失败时直接看出差在哪
std::string opText(const BvMemoryIo::Op& op) {
    // 20261006 ZJH 读：地址 + 字数
    if (!op.bWrite) {
        return "R" + std::to_string(op.nAddr) + "#" + std::to_string(op.nCount);
    }
    std::string str = "W" + std::to_string(op.nAddr) + ":";   // 20261006 ZJH 写：地址 + 每个字的 4 位大写十六进制
    // 20261006 ZJH 逐字
    for (qsizetype i = 0; i < op.vecWords.size(); ++i) {
        char sz[8] = {};                                                  // 20261006 ZJH 一个字的文字
        std::snprintf(sz, sizeof(sz), "%04X", static_cast<unsigned>(op.vecWords[i]));
        str += (i == 0 ? "" : " ");                                       // 20261006 ZJH 空格分隔
        str += sz;
    }
    return str;   // 20261006 ZJH 返回
}

// 20261006 ZJH 一串读写的文字
std::vector<std::string> opsText(const std::vector<BvMemoryIo::Op>& vec) {
    std::vector<std::string> out;   // 20261006 ZJH 结果
    for (const BvMemoryIo::Op& op : vec) out.push_back(opText(op));   // 20261006 ZJH 逐笔
    return out;
}

// 20261006 ZJH 清触发之后的写（回复相关的那几帧）
std::vector<std::string> writesAfterClear(const PlcReply& r) {
    std::vector<std::string> out;   // 20261006 ZJH 结果
    bool bCleared = false;          // 20261006 ZJH 已越过第一笔写（清 B+0）
    // 20261006 ZJH 逐笔
    for (const BvMemoryIo::Op& op : r.vecOps) {
        if (!op.bWrite) continue;                      // 20261006 ZJH 只看写
        if (!bCleared) { bCleared = true; continue; }  // 20261006 ZJH 第一笔是清触发
        out.push_back(opText(op));                     // 20261006 ZJH 收一帧
    }
    return out;   // 20261006 ZJH 返回
}

// 20261006 ZJH 去掉指令处理完之后的空闲轮询（最后一笔写之后、读 B+0 指令块的那些读：时序决定有几笔，与指令无关）
std::vector<BvMemoryIo::Op> trimIdlePolls(std::vector<BvMemoryIo::Op> vec) {
    // 20261006 ZJH 从尾部往前删
    while (!vec.empty() && !vec.back().bWrite && vec.back().nAddr == kB) {
        vec.pop_back();
    }
    return vec;   // 20261006 ZJH 返回
}

// 20261006 ZJH 把双字模式跑出的一串读写，按单字地址表与码表换算成单字模式应有的读写（05 §3.1 → §3.2、§4.1、§7.2、§7.3、§7.4）：
//   读：指令块 B+0 14 / 20 字 → 6 / 12 字；当前轴位 B+14 → B+6；备用轴位 B+22 → B+14；T 等绝对区不变；
//   写：清触发 [0,0] → [0]；B+48 状态 → 1 个字；B+50 触发 → B+20（[1]、[1,码,R]、带轴合帧 n 个双字 → n+2 个字：[1,码,R,0…,a1L,a1H,a2L,a2H,a3L,a3H]）；
//       B+52 [码,R,附加值…] → B+21 同序 16 位（FACOOver 分体 [30,2] → B+20 [1,13,3]，X-27）；B+56 → B+23；
//       MOVE_POS B+64.. → B+26..、备份区 B+72.. → B+34..（都是 32 位，原样）；T 等绝对区原样
std::vector<BvMemoryIo::Op> expectSingleWord(const std::vector<BvMemoryIo::Op>& vecDw) {
    std::vector<BvMemoryIo::Op> out;   // 20261006 ZJH 结果
    // 20261006 ZJH 逐笔换算
    for (const BvMemoryIo::Op& op : vecDw) {
        const int nRel = op.nAddr - kB;   // 20261006 ZJH 相对基址的偏移
        BvMemoryIo::Op o;                 // 20261006 ZJH 换算结果
        o.bWrite = op.bWrite;             // 20261006 ZJH 读写方向不变
        o.nAddr = op.nAddr;               // 20261006 ZJH 缺省原址
        o.nCount = op.nCount;             // 20261006 ZJH 缺省原字数
        // 20261006 ZJH 读：只换地址与字数（读回的内容随模式不同，不比）
        if (!op.bWrite) {
            if (nRel == 0) {
                o.nCount = (op.nCount == 14) ? 6 : (op.nCount == 20 ? 12 : -1);   // 20261006 ZJH 指令块：分体 7 / 合帧 10 个双字 → 6 / 12 个字
            } else if (nRel == 14 && op.nCount == 6) {
                o.nAddr = kB + 6;                                                 // 20261006 ZJH 当前轴位（寄存器版 MNPS）
            } else if (nRel == 22 && op.nCount == 6) {
                o.nAddr = kB + 14;                                                // 20261006 ZJH 备用轴位（寄存器版 MPSB）
            } else if (nRel == 22 && op.nCount == 12) {
                o.nAddr = kB + 14;                                                // 20261006 ZJH P2-3 两相机轴块（FVPC 读产品尺寸）：双字 6 个 → 单字 B+14 起 4 个双字
                o.nCount = 8;
            }
            out.push_back(o);   // 20261006 ZJH 收
            continue;
        }
        const std::vector<std::int32_t> v = dwordsOf(op.vecWords);   // 20261006 ZJH 双字值
        QVector<quint16> w;                                          // 20261006 ZJH 单字下的字
        if (nRel == 0 && v.size() == 1) {
            w = {w16(v[0])};                                         // 20261006 ZJH 清 PLC 触发：1 个字
        } else if (nRel == 48 && v.size() == 1) {
            w = {w16(v[0])};                                         // 20261006 ZJH 视觉状态：1 个字
        } else if (nRel == 50 && v.size() == 1) {
            o.nAddr = kB + 20;                                       // 20261006 ZJH 视觉触发 B+20
            w = {w16(v[0])};
        } else if (nRel == 50 && v.size() >= 3) {
            o.nAddr = kB + 20;                                       // 20261006 ZJH 合帧结果块 / 带轴合帧 / MMVA 合帧
            w = {w16(v[0]), w16(swCodeOf(v[1])), w16(swResultOf(v[1], v[2]))};
            // 20261006 ZJH 带轴的整块（双字 10 个、FOBJ 照抄少 1 是 9 个）：单字 n+2 个字，P2…P4 写 0，轴位在最后 6 个字
            if (v.size() > 3) {
                const int nZeros = static_cast<int>(v.size()) - 7;   // 20261006 ZJH 中间补 0 的字数（10 → 3、9 → 2）
                for (int k = 0; k < nZeros; ++k) w.push_back(0);     // 20261006 ZJH P2…P4
                for (std::size_t k = v.size() - 3; k < v.size(); ++k) pushDword(&w, v[k]);   // 20261006 ZJH 轴位 32 位低字在前
            }
        } else if (nRel == 52 && v.size() == 2 && v[0] == 30 && v[1] == 2) {
            o.nAddr = kB + 20;                                       // 20261006 ZJH X-27 单字 FACOOver：B+20 [1, 13, 3]
            w = {1, w16(swCodeOf(30)), 3};
        } else if (nRel == 52 && !v.empty()) {
            o.nAddr = kB + 21;                                       // 20261006 ZJH 回显码 B+21
            w = {w16(swCodeOf(v[0]))};
            if (v.size() >= 2) w.push_back(w16(swResultOf(v[0], v[1])));       // 20261006 ZJH 结果码
            for (std::size_t k = 2; k < v.size(); ++k) w.push_back(w16(v[k]));  // 20261006 ZJH 附加值（品种号、次数…）16 位
        } else if (nRel == 56 && v.size() == 1) {
            o.nAddr = kB + 23;                                       // 20261006 ZJH 手动选点标志 B+23
            w = {w16(v[0])};
        } else if (nRel >= 64 && nRel < 72) {
            o.nAddr = kB + 26 + (nRel - 64);                         // 20261006 ZJH MOVE_POS（32 位原样）
            w = op.vecWords;
        } else if (nRel >= 72 && nRel < 80) {
            o.nAddr = kB + 34 + (nRel - 72);                         // 20261006 ZJH 备份区（32 位原样）
            w = op.vecWords;
        } else {
            w = op.vecWords;                                         // 20261006 ZJH 临时区 T 等绝对区：不加 B，原样
        }
        o.vecWords = w;                                              // 20261006 ZJH 字
        o.nCount = static_cast<int>(w.size());                       // 20261006 ZJH 字数
        out.push_back(o);                                            // 20261006 ZJH 收
    }
    return out;   // 20261006 ZJH 返回
}

// 20261006 ZJH 真值标定写进品种 0：全部结果槽按位置 c mod N 的真值（基准轴位 0）
void seedCalibW(AlignEngineRig& rig, VirtualXydPlatform& sim) {
    REQUIRE(rig.prepareStore());
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());   // 20261006 ZJH 缺省标定记录
    const int nN = rig.ws.nPositionNum;                                          // 20261006 ZJH 位置数
    for (int c = 0; c < static_cast<int>(rec.vecSlots.size()); ++c) {
        rec.vecSlots[c].info = sim.trueCalib(c % nN, Axis3());                   // 20261006 ZJH 真值
    }
    QString e;   // 20261006 ZJH 报错
    REQUIRE(rig.store->saveCalib(0, rec, &e));
}

// 20261006 ZJH 品种 0 的标定参数（每个位置同一组）：步长、求精角、求精次数；搜索延时 0
void setCalibParamsW(AlignEngineRig& rig, const Pose& step, double dRefineDeg, int nRefineTimes) {
    REQUIRE(rig.prepareStore());
    REQUIRE(rig.store->calib(0));                          // 20261006 ZJH 防御：空指针先拦
    AlignCalibRecord rec = *rig.store->calib(0);           // 20261006 ZJH 工作副本
    for (AlignCalibPosition& p : rec.vecPositions) {
        p.param.poseStep = step;                           // 20261006 ZJH 走位步长
        p.param.dRefineMoveDeg = dRefineDeg;               // 20261006 ZJH 求精角
        p.param.nRefineTimes = nRefineTimes;               // 20261006 ZJH 求精次数
        p.param.nSearchDelayMs = 0;                        // 20261006 ZJH 用例不等搜索延时
    }
    QString e;   // 20261006 ZJH 报错
    REQUIRE(rig.store->saveCalib(0, rec, &e));
}

// 20261006 ZJH 品种 0 的精度与最多次数
void setPrecisionW(AlignEngineRig& rig, double dEps, int nMaxTimes) {
    REQUIRE(rig.editProduct(0, [&](AlignProduct& p) {
        p.precision.dX = dEps;           // 20261006 ZJH X
        p.precision.dY = dEps;           // 20261006 ZJH Y
        p.precision.dD = dEps;           // 20261006 ZJH D
        p.precision.nMaxTimes = nMaxTimes;   // 20261006 ZJH 最多次数
    }));
}

// 20261006 ZJH 分离 4 位的布景（同 TestAlignEngineP2b）：位置 0/1 是对象相机（y≈0），2/3 是目标相机（y≈300）
void setupSeparateW(VirtualXydPlatform& sim, double dDx, double dDy, double dDeg) {
    sim.vecTarget = {Vec2{0.0, 0.0}, Vec2{0.0, 0.0}, Vec2{-50.0, 300.0}, Vec2{50.0, 300.0}};   // 20261006 ZJH 目标 Mark
    sim.vecObject0 = {VirtualXydPlatform::rotate(Vec2{-50.0, 0.0}, dDeg) + Vec2{dDx, dDy},
                      VirtualXydPlatform::rotate(Vec2{50.0, 0.0}, dDeg) + Vec2{dDx, dDy}, Vec2{-49.6, 300.3}, Vec2{50.4, 299.8}};   // 20261006 ZJH 对象 Mark
    sim.vRotCenter0 = Vec2{3.0, -4.0};                             // 20261006 ZJH 旋转中心
    const double arrCx[4] = {-50.0, 50.0, -50.0, 50.0};            // 20261006 ZJH 相机中心 X
    const double arrCy[4] = {0.0, 0.0, 300.0, 300.0};              // 20261006 ZJH 相机中心 Y
    const double arrRot[4] = {0.5, -0.7, 0.2, -0.3};               // 20261006 ZJH 相机转角
    const double arrScale[4] = {0.01, 0.0105, 0.0098, 0.0102};     // 20261006 ZJH 像素当量
    sim.vecCam.clear();
    for (int k = 0; k < 4; ++k) {
        VirtualXydPlatform::Camera c;   // 20261006 ZJH 一台相机
        c.vCenterWorld = Vec2{arrCx[k], arrCy[k]};
        c.dRotDeg = arrRot[k];
        c.dScale = arrScale[k];
        sim.vecCam.push_back(c);
    }
    sim.dNoisePx = 0.0;   // 20261006 ZJH 无噪声
}

// 20261006 ZJH 手动选点替身：总是点在 (321.5, 654.25)（差分场景用；规格细节见 TestAlignEngineP2b）
class PickAlways final : public IManualPickPort {
public:
    bool beginPick(const ManualPickRequest&, QString*) override { return true; }   // 20261006 ZJH 总能弹出
    ManualPickState pollPick(quint64, ManualPickResult* pOut) override {
        pOut->dX = 321.5;      // 20261006 ZJH 点的 x
        pOut->dY = 654.25;     // 20261006 ZJH 点的 y
        pOut->dAngleDeg = 0.0;  // 20261006 ZJH 角度
        return ManualPickState::Picked;   // 20261006 ZJH 立即点好
    }
    void cancelPick(quint64) override {}   // 20261006 ZJH 不会被撤
};

// 20261006 ZJH 一步：PLC 发一条指令（用双字码写；单字跑时换成单字码）
struct Step {
    std::string strName;                                                    // 20261006 ZJH 步骤名（失败信息用）
    int nDwCode = 0;                                                        // 20261006 ZJH 双字码
    std::array<int, 5> anP{};                                               // 20261006 ZJH P1..P5（P5 必须 0：单字没有 P5）
    int nExpectR = kAnyR;                                                   // 20261006 ZJH 双字跑出来的期望 R（kAnyR 不查；kNoReply 设计内不回）
    std::function<void(AlignEngineRig&, VirtualXydPlatform&)> fnBefore;     // 20261006 ZJH 发指令前的动作（PLC 写轴位 / T 区、改品种…）
};

// 20261006 ZJH 一个场景：布景 + 配置 + 一串步骤
struct Scenario {
    std::string strName;                                                    // 20261006 ZJH 场景名
    int nPositionNum = 2;                                                   // 20261006 ZJH 位置数
    bool bSeparate = false;                                                 // 20261006 ZJH 目标对象分离
    bool bUseSim = true;                                                    // 20261006 ZJH 位置端口交给虚拟平台（否则假端口：全部找到在 (100, 200)）
    bool bManualPick = false;                                               // 20261006 ZJH 接手动选点替身
    std::function<void(VirtualXydPlatform&)> fnWorld;                       // 20261006 ZJH 布景（空 = 缺省布景）
    std::function<void(AlignEngineRig&, VirtualXydPlatform&)> fnSetup;      // 20261006 ZJH 起引擎前的配置（运行数据已建、标定已写）
    std::vector<Step> vecSteps;                                             // 20261006 ZJH 步骤
};

// 20261006 ZJH 一步的实跑结果
struct StepRun {
    PlcReply rep;                         // 20261006 ZJH PLC 看到的回复
    std::vector<BvMemoryIo::Op> vecOps;   // 20261006 ZJH 这条指令的全部读写（去掉尾部空闲轮询）
};

// 20261006 ZJH 按模式跑一个场景：bWord 单字 / 双字，bCombined 合帧 / 分体
std::vector<StepRun> runScenario(const Scenario& sc, bool bWord, bool bCombined) {
    PickAlways pick;                                       // 20261006 ZJH 手动选点替身（先建后毁：引擎先停）
    VirtualXydPlatform sim;                                // 20261006 ZJH 虚拟平台（同上）
    // 20261006 ZJH 布景
    if (sc.fnWorld) {
        sc.fnWorld(sim);
    } else {
        sim.setupDefault(0.8, -0.6, 1.2, 0.0);             // 20261006 ZJH 缺省：两颗对象相对目标错位 (0.8, −0.6) mm / 1.2°
    }
    sim.bSingleWord = bWord;                               // 20261006 ZJH 脚本 PLC 的地址表
    AlignEngineRig rig(sc.nPositionNum, sc.bSeparate);     // 20261006 ZJH 台架
    rig.ws.comm.eRegMode = bWord ? BvRegMode::SingleWord : BvRegMode::DoubleWord;   // 20261006 ZJH RegiterType
    rig.ws.comm.bCombined = bCombined;                     // 20261006 ZJH ReadWriteAxisPosWithCmd
    rig.opts.nCalibMoveSettleMs = 0;                       // 20261006 ZJH 用例不等 Sleep(100)
    rig.opts.nCalibRefineSettleMs = 0;                     // 20261006 ZJH 用例不等 Sleep(500)
    rig.opts.nFcpiSettleMs = 1;                            // 20261006 ZJH FCPI 不等 500 ms
    rig.opts.nMmvaTimeoutMs = 3000;                        // 20261006 ZJH 出错时别卡 30 s
    REQUIRE(rig.prepareStore());                           // 20261006 ZJH 运行数据
    seedCalibW(rig, sim);                                  // 20261006 ZJH 真值标定
    // 20261006 ZJH 场景自己的配置
    if (sc.fnSetup) {
        sc.fnSetup(rig, sim);
    }
    // 20261006 ZJH 挂脚本 PLC；位置端口要不要交给虚拟平台
    if (sc.bUseSim) {
        sim.attach(rig.io, rig.port);
    } else {
        rig.io.with([&sim](BvMemoryIo& m) {
            m.setWriteHook([&sim](BvMemoryIo& mm, int nAddr, const QVector<quint16>& w) { sim.onPlcWrite(mm, nAddr, w); });
            return 0;
        });
    }
    sim.publishAxes(rig.io);                               // 20261006 ZJH 当前轴位（合帧时就是指令块尾）
    rig.engine = std::make_unique<AlignEngine>(rig.ws, rig.sys, &rig.io, &rig.port, rig.store.get(), rig.opts);   // 20261006 ZJH 引擎
    // 20261006 ZJH 手动选点端口只在引擎没运行时设
    if (sc.bManualPick) {
        rig.engine->setManualPickPort(&pick);
    }
    QString strErr;                                        // 20261006 ZJH 起引擎的报错
    const bool bStarted = rig.start(&strErr);
    INFO("start: ", strErr.toStdString());
    REQUIRE(bStarted);
    std::vector<StepRun> vecRuns;                          // 20261006 ZJH 结果
    // 20261006 ZJH 逐步发指令
    for (const Step& st : sc.vecSteps) {
        // 20261006 ZJH 发之前的动作
        if (st.fnBefore) {
            st.fnBefore(rig, sim);
        }
        const int nWire = bWord ? swCodeOf(st.nDwCode) : st.nDwCode;    // 20261006 ZJH 线上码
        StepRun run;                                                     // 20261006 ZJH 这一步
        run.rep = rig.runCommand(nWire, st.anP, {}, 15000);              // 20261006 ZJH 发并等处理完
        INFO(sc.strName, " / ", st.strName, std::string(bWord ? " word" : " dword"), std::string(bCombined ? " combined" : " split"));
        REQUIRE(run.rep.bDone);
        run.vecOps = trimIdlePolls(run.rep.vecOps);                      // 20261006 ZJH 去掉尾部空闲轮询
        vecRuns.push_back(run);                                          // 20261006 ZJH 收
    }
    rig.engine->stop(true);   // 20261006 ZJH 停（退出）
    return vecRuns;           // 20261006 ZJH 返回
}

// 20261006 ZJH 差分核对一个场景：双字跑一遍、单字跑一遍，单字的每一笔读写 = 双字按规则换算的结果；双字的 R 符合步骤期望（证明场景真的走到了要测的分支）
void checkScenario(const Scenario& sc) {
    // 20261006 ZJH 分体、合帧各一遍
    for (bool bCombined : {false, true}) {
        const std::vector<StepRun> vecDw = runScenario(sc, false, bCombined);   // 20261006 ZJH 双字
        const std::vector<StepRun> vecSw = runScenario(sc, true, bCombined);    // 20261006 ZJH 单字
        REQUIRE(vecDw.size() == sc.vecSteps.size());
        REQUIRE(vecSw.size() == sc.vecSteps.size());
        // 20261006 ZJH 逐步比
        for (std::size_t i = 0; i < sc.vecSteps.size(); ++i) {
            const Step& st = sc.vecSteps[i];   // 20261006 ZJH 这一步
            INFO(sc.strName, " / step ", i + 1, " ", st.strName, std::string(bCombined ? " (combined)" : " (split)"));
            // 20261006 ZJH 双字的结果码符合期望
            if (st.nExpectR == kNoReply) {
                CHECK(vecDw[i].rep.writesAfterClear() == 0);
            } else if (st.nExpectR != kAnyR) {
                CHECK(vecDw[i].rep.nR == st.nExpectR);
                CHECK(vecDw[i].rep.bTriggered);
            }
            const std::vector<std::string> vecExpect = opsText(expectSingleWord(vecDw[i].vecOps));   // 20261006 ZJH 单字应有
            const std::vector<std::string> vecActual = opsText(vecSw[i].vecOps);                     // 20261006 ZJH 单字实有
            CHECK(vecActual == vecExpect);
        }
    }
}

// 20261006 ZJH 发指令前 PLC 写备用轴位（FALL / FOFS 读它）
std::function<void(AlignEngineRig&, VirtualXydPlatform&)> backupAxis(double dX, double dY, double dD) {
    return [dX, dY, dD](AlignEngineRig& rig, VirtualXydPlatform&) { rig.plcBackupAxis(dX, dY, dD); };
}

// 20261006 ZJH 单字台架的准备：台架与脚本 PLC 切单字、节拍调短、写真值标定（之后还能改标定参数 / 品种，再 goWordWorld 起引擎）
void prepWordWorld(AlignEngineRig& rig, VirtualXydPlatform& sim, bool bCombined) {
    sim.bSingleWord = true;                                // 20261006 ZJH 脚本 PLC 单字
    rig.ws.comm.eRegMode = BvRegMode::SingleWord;          // 20261006 ZJH 台架单字
    rig.ws.comm.bCombined = bCombined;                     // 20261006 ZJH 分体 / 合帧
    rig.opts.nCalibMoveSettleMs = 0;                       // 20261006 ZJH 不等
    rig.opts.nCalibRefineSettleMs = 0;                     // 20261006 ZJH 不等
    rig.opts.nFcpiSettleMs = 1;                            // 20261006 ZJH 不等
    rig.opts.nMmvaTimeoutMs = 3000;                        // 20261006 ZJH 出错别卡 30 s
    seedCalibW(rig, sim);                                  // 20261006 ZJH 真值标定
}

// 20261006 ZJH 单字台架起跑：挂脚本 PLC 与计算端口、写当前轴位 B+6、起引擎
void goWordWorld(AlignEngineRig& rig, VirtualXydPlatform& sim) {
    sim.attach(rig.io, rig.port);                          // 20261006 ZJH 脚本 PLC + 计算端口
    sim.publishAxes(rig.io);                               // 20261006 ZJH 当前轴位 B+6
    QString strErr;                                        // 20261006 ZJH 报错
    const bool bOk = rig.start(&strErr);
    INFO("start: ", strErr.toStdString());
    REQUIRE(bOk);
}

// 20261006 ZJH 单字台架一步到位：准备 + 起跑（不改标定参数的用例）
void startWordWorld(AlignEngineRig& rig, VirtualXydPlatform& sim, bool bCombined) {
    prepWordWorld(rig, sim, bCombined);   // 20261006 ZJH 准备
    goWordWorld(rig, sim);                // 20261006 ZJH 起跑
}

}  // namespace

// ============================================================================
// 20261006 ZJH ① 差分：双字跑出的读写按规则换算 = 单字实跑的读写（逐笔逐字）
// ============================================================================

TEST_CASE("P2-2c S-REG-12 单字差分·管理族：FRST / FCHK / FSPC / FGSP / FSSV / FGAL / FALL / FGAC / FALC / FGOF / FOFS / FGPO / FCCI 与设计内不回复（未知 230、"
          "已注释 FAHL、PLC 发 MMVA 码）、FCHK 特殊握手，分体 / 合帧下单字的每一帧 = 双字按 05 §3.2 / §4.1 换算") {
    Scenario sc;
    sc.strName = "manage";
    sc.vecSteps = {
        {"FRST", 1, {}, kAnyR, {}},
        {"FCHK P1=10", 50, {10}, kAnyR, {}},
        {"FCHK P1=3 silent", 50, {3}, kNoReply, {}},
        {"FSPC 2", 5, {2}, 0, {}},
        {"FGSP", 6, {}, 0, {}},
        {"FSPC 1", 5, {1}, 0, {}},
        {"FSSV 1", 7, {1}, 0, {}},
        {"FGAL 0", 14, {0}, 0, {}},
        {"FGAL 1", 14, {1}, 0, {}},
        {"FALL", 15, {}, 0, backupAxis(0.003, 0.004, 0.005)},
        {"FGAC", 16, {}, 0, {}},
        {"FALC 3", 17, {3}, 0, {}},
        {"FALC 99 fail", 17, {99}, -1, {}},
        {"FGOF 1", 18, {1}, 0, {}},
        {"FOFS 1", 19, {1}, 0, backupAxis(0.01, -0.02, 0.03)},
        {"FGOF 1 again", 18, {1}, 0, {}},
        {"FGPO", 67, {}, 0, {}},
        {"FSPC 0 fail", 5, {0}, -1, {}},
        {"FCCI 1->2", 200, {1, 2}, 0, {}},
        {"unknown 230", 230, {}, kNoReply, {}},
        {"FAHL commented", 34, {}, kNoReply, {}},
        {"MMVA from PLC", 3, {}, kNoReply, {}},
    };
    checkScenario(sc);
    Scenario sc2;   // 20261006 ZJH FCHK 特殊握手（UseSpecialComm，S-HSK-09）：握手前其它指令丢弃、P1≠10 的 FCHK 不回，P1 = 10 回 [码]（单字 [31]）后放行
    sc2.strName = "special-handshake";
    sc2.fnSetup = [](AlignEngineRig& rig, VirtualXydPlatform&) { rig.ws.comm.bUseSpecialComm = true; };
    sc2.vecSteps = {
        {"FTGT before handshake", 20, {5}, kNoReply, {}},
        {"FCHK P1=3 ignored", 50, {3}, kNoReply, {}},
        {"FCHK P1=10", 50, {10}, kAnyR, {}},
        {"FTGT after handshake", 20, {5}, 0, {}},
    };
    checkScenario(sc2);
}

TEST_CASE("P2-2c S-REG-12 单字差分·拍照族：FTGT / FTGC / FOBJ / FOBC / FCNT / FCNO 成功、对象找不到回失败、非法位置码不回复") {
    Scenario sc;
    sc.strName = "snap";
    sc.vecSteps = {
        {"FTGT 5", 20, {5}, 0, {}},
        {"FTGC 5 1", 21, {5, 1}, 0, {}},
        {"FOBJ 5", 25, {5}, 0, {}},
        {"FOBC 5 1", 26, {5, 1}, 0, {}},
        {"FCNT 5", 51, {5}, 0, {}},
        {"FCNO 5", 83, {5}, 0, {}},
        {"FTGT bad pos", 20, {99}, kNoReply, {}},
        {"FOBJ lost", 25, {5}, -1, [](AlignEngineRig&, VirtualXydPlatform& sim) { sim.setLost(0, true); }},
        {"FOBJ again", 25, {5}, 0, [](AlignEngineRig&, VirtualXydPlatform& sim) { sim.setLost(0, false); }},
    };
    checkScenario(sc);
}

TEST_CASE("P2-2c S-REG-12 S-MV-01 S-MV-02 单字差分·对位族：FACO / FALG / FAAL（MMVA 闭环）/ FAAC / FXYA / FMCO 与失败分支；MMVA 单字版 B+26 / B+21=10 / B+20、到位判 v2==1") {
    Scenario sc;
    sc.strName = "align";
    sc.fnSetup = [](AlignEngineRig& rig, VirtualXydPlatform&) { setPrecisionW(rig, 0.002, 5); };
    sc.vecSteps = {
        {"FTGT 5", 20, {5}, 0, {}},
        {"FOBJ 5", 25, {5}, 0, {}},
        {"FACO 1", 30, {1}, 0, {}},
        {"FACO no object", 30, {1}, -1, {}},
        {"FOBJ 5 b", 25, {5}, 0, {}},
        {"FALG 1", 31, {1}, 0, {}},
        {"FAAL 1", 32, {1}, 0, {}},
        {"FAAC 1 1", 33, {1, 1}, 0, {}},
        {"FXYA 1 1", 37, {1, 1}, 0, {}},
        {"FOBJ 5 c", 25, {5}, 0, {}},
        {"FMCO 2", 94, {2}, 0, {}},
    };
    checkScenario(sc);
}

TEST_CASE("P2-2c X-27 S-CMD-03 单字差分·FACO 一次对位精度未达：单字 B+20 写 [1,13,3]（分体再补一次触发），偏差照写 B+26") {
    Scenario sc;
    sc.strName = "faco-over";
    sc.fnSetup = [](AlignEngineRig& rig, VirtualXydPlatform&) {
        rig.ws.options.bOneAlignPrecision = true;   // 20261006 ZJH 开一次对位精度
        setPrecisionW(rig, 1e-6, 5);                // 20261006 ZJH 精度极严：必然未达
    };
    sc.vecSteps = {
        {"FTGT 5", 20, {5}, 0, {}},
        {"FOBJ 5", 25, {5}, 0, {}},
        {"FACO over", 30, {1}, 2, {}},
    };
    checkScenario(sc);
}

TEST_CASE("P2-2c S-REG-07 S-HSK-10 单字差分·拍完即对位：FTGT / FOBJ 的 P4 = 5 回绝对位、105 回相对偏差（合帧 FOBJ 照抄少 1，X-28）；没拍目标时失败也带轴") {
    Scenario sc;
    sc.strName = "align-after-search";
    sc.fnSetup = [](AlignEngineRig& rig, VirtualXydPlatform&) { rig.ws.options.bAlignAfterSearch = true; };
    sc.vecSteps = {
        {"FOBJ P4=5 no target", 25, {5, 0, 0, 5}, -1, {}},
        {"FTGT 5", 20, {5}, 0, {}},
        {"FOBJ P4=5", 25, {5, 0, 0, 5}, 0, {}},
        {"FOBJ P4=105", 25, {5, 0, 0, 105}, 0, {}},
        {"FTGT P4=5", 20, {5, 0, 0, 5}, 0, {}},
    };
    checkScenario(sc);
}

TEST_CASE("P2-2c S-CAL-02 S-MV-01 单字差分·FCLB：两个位置各 12 次 MMVA（单字分体三帧 / 合帧 12 个字），结果 [5, 1]（合帧 B+20 [1, 5, 1]）") {
    Scenario sc;
    sc.strName = "fclb";
    sc.fnSetup = [](AlignEngineRig& rig, VirtualXydPlatform&) { setCalibParamsW(rig, Pose{2.0, 2.0, 2.0}, 2.0, 0); };
    sc.vecSteps = {
        {"FCLB 1 1", 10, {1, 1}, 0, {}},
        {"FCLB 1 2", 10, {1, 2}, 0, {}},
        {"FCLB bad slot", 10, {1, 9}, -1, {}},
    };
    checkScenario(sc);
}

TEST_CASE("P2-2c S-REG-12 单字差分·P2 回读与工具类：FTGG / FOBG / FWLD / FWDR / FGOW / FGAP / FGTC / FSPE / FCPI（数据区 B+26 仍 32 位）") {
    Scenario sc;
    sc.strName = "p2b-readback";
    sc.vecSteps = {
        {"FTGT 5", 20, {5}, 0, {}},
        {"FOBJ 5", 25, {5}, 0, {}},
        {"FTGG 1", 23, {1}, 0, {}},
        {"FTGG bad pos", 23, {9}, -1, {}},
        {"FOBG 2", 28, {2}, 0, {}},
        {"FWLD target 1", 53, {0, 1}, 0, {}},
        {"FWLD object 2", 53, {1, 2}, 0, {}},
        {"FWDR object 1", 61, {1, 1}, 0, {}},
        {"FWDR bad type", 61, {3, 1}, -1, {}},
        {"FGOW 1", 62, {1, 1}, 0, {}},
        {"FGAP 1", 24, {1, 1}, 0, {}},
        {"FGTC 1", 63, {1, 1}, 0, {}},
        {"FSPE target all", 68, {0, 5, 1}, 0, {}},
        {"FCPI 1", 81, {1}, 0, {}},
    };
    checkScenario(sc);
}

namespace {
// 20261006 ZJH P2-3 PLC 放两组产品尺寸（FVPC 读）：双字 B+22 起 [L1, W1, 不用, L2, W2, 不用]，单字 B+14 起 [L1, W1, L2, W2]（XYD.cpp:20857-20963）
std::function<void(AlignEngineRig&, VirtualXydPlatform&)> productSizes(double dL1, double dW1, double dL2, double dW2) {
    return [=](AlignEngineRig& rig, VirtualXydPlatform&) {
        rig.io.with([&](BvMemoryIo& m) {
            // 20261006 ZJH 按模式放
            if (rig.singleWord()) {
                m.pokeDwords(kB + 14, {ints(dL1), ints(dW1), ints(dL2), ints(dW2)});
            } else {
                m.pokeDwords(kB + 22, {ints(dL1), ints(dW1), 777, ints(dL2), ints(dW2), 888});
            }
            return 0;   // 20261006 ZJH 锁内 lambda 的返回值（无意义）
        });
    };
}
}  // namespace

TEST_CASE("P2-3 S-REG-12 单字差分·FVAS / FVPC：FVAS 开关（B+21 [68, R]）、FVPC 系统关只读尺寸 / 系统开读两组尺寸（双字 B+22 6 个 → 单字 B+14 4 个）/ "
          "两侧都关不读、越出 0..4 归 0") {
    Scenario sc;
    sc.strName = "fvas-fvpc-sysoff";
    sc.vecSteps = {
        {"FVAS on", 58, {1}, 0, {}},
        {"FVAS off", 58, {0}, 0, {}},
        {"FVPC sys off reads size", 95, {2, 3}, 0, productSizes(120.5, 80.25, 121.0, 81.0)},
    };
    checkScenario(sc);
    Scenario sc2;
    sc2.strName = "fvpc-syson";
    sc2.fnSetup = [](AlignEngineRig& rig, VirtualXydPlatform&) { rig.ws.options.bPositionVirtualMode = true; };   // 20261006 ZJH 系统总开关
    sc2.vecSteps = {
        {"FVPC obj 0 tar 2 reads size", 95, {1, 3}, 0, productSizes(100.0, 50.0, 101.0, 51.0)},
        {"FVPC both off no read", 95, {0, 0}, 0, {}},
        {"FVPC out of range -> 0", 95, {9, -3}, 0, {}},
    };
    checkScenario(sc2);
}

TEST_CASE("P2-2c S-REG-12 单字差分·品种管理：FPEP / FPCP / FPRN（名字从 T 按单字读，两种模式都按单字）") {
    Scenario sc;
    sc.strName = "product-ops";
    sc.vecSteps = {
        {"FPEP 3", 87, {3}, 0, {}},
        {"FPCP 1->3", 88, {1, 1, 3, 1}, 0, {}},
        {"FPCP family to single fail", 88, {1, 0, 3, 1}, -1, {}},
        {"FPRN 2 len 5", 89, {2, 0, 5}, 0, [](AlignEngineRig& rig, VirtualXydPlatform&) {
             rig.io.with([](BvMemoryIo& m) {
                 m.pokeWords(200, {0x4142, 0x4344, 0x4500});   // 20261006 ZJH "ABCDE"：每字高字节是前一个字符
                 return 0;
             });
         }},
        {"FPRN bad len", 89, {2, 0, 30}, -1, {}},
    };
    checkScenario(sc);
}

TEST_CASE("P2-2c S-CMD-16 单字差分·分离 4 位：FGTW / FGTP 写临时区（T 区数据 32 位）；跨 PC 模式 2 的 FACO 读 T 41 个双字；FAFO 计算步") {
    Scenario sc;
    sc.strName = "separate";
    sc.nPositionNum = 4;
    sc.bSeparate = true;
    sc.fnWorld = [](VirtualXydPlatform& sim) { setupSeparateW(sim, 1.2, -0.7, 0.8); };
    sc.vecSteps = {
        {"FGTW 12", 91, {12}, 0, {}},
        {"FGTP 12", 93, {12}, 0, {}},
        {"FOBJ 12", 25, {12}, 0, {}},
        {"FAFO not enabled", 92, {2, 0, 3}, -1, {}},
        {"FAFO calc", 92, {2, 0, 3}, 0, [](AlignEngineRig& rig, VirtualXydPlatform&) {
             REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.bTargetFixOffsetEnable = true; }));
         }},
        {"FAFO bad step silent", 92, {3, 0, 1}, kNoReply, {}},
    };
    checkScenario(sc);
    Scenario sc2;   // 20261006 ZJH 跨 PC 模式 2：FGTP 写好 T，FACO 读 T 当目标
    sc2.strName = "cross-pc";
    sc2.nPositionNum = 4;
    sc2.bSeparate = true;
    sc2.fnWorld = [](VirtualXydPlatform& sim) { setupSeparateW(sim, 1.2, -0.7, 0.8); };
    sc2.fnSetup = [](AlignEngineRig& rig, VirtualXydPlatform&) { rig.ws.options.nTarInfoCommModeInDiffPc = 2; };
    sc2.vecSteps = {
        {"FGTP 12", 93, {12}, 0, {}},
        {"FOBJ 12", 25, {12}, 0, {}},
        {"FACO cross-pc", 30, {1}, -1, {}},   // 20261006 ZJH 跨 300 mm 必超限：偏差照写、回失败（同 TestAlignEngineP2b）
    };
    checkScenario(sc2);
}

TEST_CASE("P2-2c S-HSK-12 单字差分·手动选点通知 PLC：FTGT 全部找不到 → 弹框前 B+23 写 1、结束写 0（单字 1 个字），选成回成功") {
    Scenario sc;
    sc.strName = "manual-pick";
    sc.bUseSim = false;
    sc.bManualPick = true;
    sc.fnSetup = [](AlignEngineRig& rig, VirtualXydPlatform&) {
        rig.ws.options.bManualAfTarSearchFail = true;       // 20261006 ZJH 目标失败弹手动选点
        rig.ws.options.bSetVisionManualSearchToPlc = true;  // 20261006 ZJH 通知 PLC
    };
    sc.vecSteps = {
        {"FTGT picked", 20, {5}, 0, [](AlignEngineRig& rig, VirtualXydPlatform&) { rig.port.setFailSearches(10); }},
    };
    checkScenario(sc);
}

// ============================================================================
// 20261006 ZJH ② 05 §4.1 单字列：逐条手写期望（不经换算）
// ============================================================================

TEST_CASE("P2-2c 05 §4.1 单字分体回复形状：16 位 [码, R] 写 B+21、触发 B+20 单独写；FRST [1] / FCHK [31] 没有 R；FGSP / FGAC 附加值 16 位；BK 区 B+34、MOVE_POS B+26 是 32 位") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    AlignEngineRig rig;
    startWordWorld(rig, sim, false);
    PlcReply r = rig.runCommand(1);                          // 20261006 ZJH FRST 单字码 1
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W121:0001", "W120:0001"});
    REQUIRE(r.vecOps.size() >= 2);
    CHECK(opText(r.vecOps[0]) == "R100#6");                  // 20261006 ZJH 分体读块 6 个字（05 §3.4）
    CHECK(opText(r.vecOps[1]) == "W100:0000");               // 20261006 ZJH 先清触发，1 个字
    r = rig.runCommand(31, {10});                            // 20261006 ZJH FCHK 单字码 31、P1 = 10
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W121:001F", "W120:0001"});
    r = rig.runCommand(20);                                  // 20261006 ZJH FGSP 单字码 20：[20, 1, 品种号+1, 辅助号 1]
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W121:0014 0001 0001 0001", "W120:0001"});
    r = rig.runCommand(41);                                  // 20261006 ZJH FGAC 单字码 41：[41, 1, 次数]
    const std::vector<std::string> vecFgac = writesAfterClear(r);
    REQUIRE(vecFgac.size() == 2);
    CHECK(vecFgac[0].rfind("W121:0029 0001 ", 0) == 0);
    CHECK(vecFgac[0].size() == std::string("W121:0029 0001 0001").size());
    CHECK(vecFgac[1] == "W120:0001");
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.precision.dX = 0.003;   // 20261006 ZJH 精度 X（每条指令现取品种快照）
        p.precision.dY = 0.004;   // 20261006 ZJH 精度 Y
        p.precision.dD = 0.005;   // 20261006 ZJH 精度 D
    }));
    r = rig.runCommand(39, {0});                             // 20261006 ZJH FGAL 单字码 39：BK 区 B+34 [3, 4, 5]（32 位）→ [39, 1] → 触发
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W134:0003 0000 0004 0000 0005 0000", "W121:0027 0001", "W120:0001"});
    r = rig.runCommand(6, {5});                              // 20261006 ZJH FTGT 单字码 6
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W121:0006 0001", "W120:0001"});
    CHECK(r.readsAt(kB + 6) == 1);                           // 20261006 ZJH 寄存器版 MNPS 读 B+6（05 §7.5）
    r = rig.runCommand(7, {5});                              // 20261006 ZJH FOBJ 单字码 7
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W121:0007 0001", "W120:0001"});
    r = rig.runCommand(13, {1});                             // 20261006 ZJH FACO 单字码 13：MOVE_POS B+26 三个 32 位 → [13, 1] → 触发
    const std::vector<std::string> vecFaco = writesAfterClear(r);
    REQUIRE(vecFaco.size() == 3);
    CHECK(vecFaco[0].rfind("W126:", 0) == 0);
    CHECK(vecFaco[0].size() == std::string("W126:0000 0000 0000 0000 0000 0000").size());   // 20261006 ZJH 6 个字
    CHECK(vecFaco[1] == "W121:000D 0001");
    CHECK(vecFaco[2] == "W120:0001");
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.bHasOutputs);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(s.lastOutputs.posePlatformMotion.dX), ints(s.lastOutputs.posePlatformMotion.dY),
                                                    ints(s.lastOutputs.posePlatformMotion.dDeg)});
    r = rig.runCommand(13, {1});                             // 20261006 ZJH 对象已用掉：失败 R = 2，偏差写 0
    CHECK(r.nR == 2);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{0, 0, 0});
    r = rig.runCommand(33, {1});                             // 20261006 ZJH FTGG 单字码 33：B+26 [x, y]（2 个 32 位）→ [33, 1]
    const std::vector<std::string> vecFtgg = writesAfterClear(r);
    REQUIRE(vecFtgg.size() == 3);
    CHECK(vecFtgg[0].size() == std::string("W126:0000 0000 0000 0000").size());
    CHECK(vecFtgg[1] == "W121:0021 0001");
    r = rig.runCommand(71, {0, 1});                          // 20261006 ZJH FWDR 单字码 71：B+26 [r]（1 个 32 位）→ [71, 1]
    const std::vector<std::string> vecFwdr = writesAfterClear(r);
    REQUIRE(vecFwdr.size() == 3);
    CHECK(vecFwdr[0].size() == std::string("W126:0000 0000").size());
    CHECK(vecFwdr[1] == "W121:0047 0001");
    r = rig.runCommand(15, {5});                             // 20261006 ZJH FCNT 单字码 15
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W121:000F 0001", "W120:0001"});
}

TEST_CASE("P2-2c S-HSK-04 05 §7.2 单字合帧：读块 12 个字；有合帧分支的结果 B+20 一帧 [1, 码, R]；带轴的一帧 12 个字 [1,码,R,0,0,0,XL,XH,YL,YH,DL,DH]；"
          "FCNT / FGSP 等没有合帧分支的照分体写再补触发") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.8, -0.6, 1.2, 0.0);
    sim.setAxes(Axis3{1.234, -0.5, 0.01});                   // 20261006 ZJH 块尾轴位
    AlignEngineRig rig;
    startWordWorld(rig, sim, true);
    PlcReply r = rig.runCommand(6, {5});                     // 20261006 ZJH FTGT
    REQUIRE(r.vecOps.size() >= 2);
    CHECK(opText(r.vecOps[0]) == "R100#12");                 // 20261006 ZJH 合帧读块 12 个字
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W120:0001 0006 0001"});
    CHECK(r.readsAt(kB + 6) == 0);                           // 20261006 ZJH 合帧用块尾轴位，不再读 B+6
    const AlignEngineStatus st = rig.status();
    REQUIRE(st.vecTarget.size() == 2);
    CHECK(st.vecTarget[0].axis.dX == doctest::Approx(1.234));   // 20261006 ZJH 块尾 6 个字两两拼成 32 位再换算
    CHECK(st.vecTarget[0].axis.dY == doctest::Approx(-0.5));
    CHECK(st.vecTarget[0].axis.dD == doctest::Approx(0.01));
    r = rig.runCommand(7, {5});                              // 20261006 ZJH FOBJ
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W120:0001 0007 0001"});
    r = rig.runCommand(13, {1});                             // 20261006 ZJH FACO 合帧：一帧 12 个字
    const std::vector<std::string> vecFaco = writesAfterClear(r);
    REQUIRE(vecFaco.size() == 1);
    CHECK(vecFaco[0].rfind("W120:0001 000D 0001 0000 0000 0000 ", 0) == 0);
    CHECK(vecFaco[0].size() == std::string("W120:0001 000D 0001 0000 0000 0000 0000 0000 0000 0000 0000 0000").size());
    CHECK(r.bTriggered);
    CHECK(r.nCode == 13);
    CHECK(r.nR == 1);
    r = rig.runCommand(15, {5});                             // 20261006 ZJH FCNT：结果块不看合帧开关（05 §4.1、03 §1.2.4）
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W121:000F 0001", "W120:0001"});
    r = rig.runCommand(20);                                  // 20261006 ZJH FGSP：没有合帧分支
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W121:0014 0001 0001 0001", "W120:0001"});
    r = rig.runCommand(1);                                   // 20261006 ZJH FRST：只写码、总是补触发
    CHECK(writesAfterClear(r) == std::vector<std::string>{"W121:0001", "W120:0001"});
}

TEST_CASE("P2-2c S-MV-01 S-MV-02 05 §7.4 单字 MMVA：FAAL 走位时分体三帧 B+26（6 个字，32 位，绝不是 G6 的 3 个 16 位）→ B+21 [10] → B+20 [1]，"
          "等到位读 6 个字、v1 = 10 且 v2 = 1 到位、清 B+0 写 1 个字；PLC 回 [1, 10, 2] 判失败、回 [8, 2]") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.3, -0.2, 0.4, 0.0);
    AlignEngineRig rig;
    startWordWorld(rig, sim, false);
    setPrecisionW(rig, 0.002, 5);                            // 20261006 ZJH 精度 0.002、最多 5 次（每条指令现取品种快照）
    REQUIRE(rig.runCommand(6, {5}).nR == 1);                 // 20261006 ZJH FTGT
    PlcReply r = rig.runCommand(8, {1});                     // 20261006 ZJH FAAL 单字码 8
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 8);
    CHECK(r.nR == 1);
    CHECK(r.bTriggered);
    // 20261006 ZJH 找第一次 MMVA：B+26 写 6 个字，紧跟 B+21 [10]、B+20 [1]
    const std::vector<std::string> vecTxt = opsText(r.vecOps);
    std::size_t nMv = vecTxt.size();   // 20261006 ZJH MMVA 轴位帧的下标
    for (std::size_t i = 0; i < vecTxt.size(); ++i) {
        if (vecTxt[i].rfind("W126:", 0) == 0) {
            nMv = i;
            break;
        }
    }
    REQUIRE(nMv + 4 < vecTxt.size());
    CHECK(vecTxt[nMv].size() == std::string("W126:0000 0000 0000 0000 0000 0000").size());   // 20261006 ZJH 3 个 32 位
    CHECK(vecTxt[nMv + 1] == "W121:000A");                   // 20261006 ZJH MMVA 单字码 10
    CHECK(vecTxt[nMv + 2] == "W120:0001");                   // 20261006 ZJH 视觉触发
    CHECK(vecTxt[nMv + 3] == "R100#6");                      // 20261006 ZJH 等到位读块 6 个字
    CHECK(vecTxt[nMv + 4] == "W100:0000");                   // 20261006 ZJH 到位后清 B+0（1 个字）
    for (const std::string& s : vecTxt) {
        const bool bMovePosOk = s.rfind("W126:", 0) != 0 || s.size() == std::string("W126:0000 0000 0000 0000 0000 0000").size();   // 20261006 ZJH 每次 MMVA 都是 6 个字
        CHECK(bMovePosOk);
    }
    // 20261006 ZJH PLC 回走位失败码 2（单字的失败码；0 在单字下也算失败）：MMVA 判失败、FAAL 回 [8, 2]
    REQUIRE(rig.runCommand(6, {5}).nR == 1);
    sim.setupDefault(0.3, -0.2, 0.4, 0.0);                   // 20261006 ZJH 重新错位（布景只改对象初值，平台轴位不变）
    sim.setReplyCode(0);                                     // 20261006 ZJH 双字的成功码在单字下是失败
    r = rig.runCommand(8, {1});
    CHECK(r.nCode == 8);
    CHECK(r.nR == 2);
}

// ============================================================================
// 20261006 ZJH ③ L3 闭环：单字下 FCLB 标定 + FAAL 收敛
// ============================================================================

TEST_CASE("P2-2c L3 单字闭环：σ=0.05 px 的世界里 FCLB 标定两个位置（单字 MMVA 各 12+9 次）→ FTGT → FAAL 自驱收敛，真值残差 <0.002 mm / 0.002°（分体、合帧各一遍）") {
    for (bool bCombined : {false, true}) {
        INFO(std::string(bCombined ? "combined" : "split"));
        VirtualXydPlatform sim;
        sim.setupDefault(-1.5, 2.0, -3.0, 0.05);
        AlignEngineRig rig;
        prepWordWorld(rig, sim, bCombined);                  // 20261006 ZJH 单字台架、真值标定
        setCalibParamsW(rig, Pose{2.0, 2.0, 2.0}, 2.0, 3);   // 20261006 ZJH 求精 3 次（在真值标定之后改参数，槽里的标定保留）
        setPrecisionW(rig, 0.002, 5);
        goWordWorld(rig, sim);
        // 20261006 ZJH 标定：先写的真值标定被 FCLB 用自己的走位与拍照覆盖掉（带噪声）
        PlcReply r = rig.runCommand(5, {1, 1});              // 20261006 ZJH FCLB 单字码 5、对象、标定号 1
        INFO(rig.status().strLastError.toStdString());
        REQUIRE(r.nCode == 5);
        REQUIRE(r.nR == 1);
        r = rig.runCommand(5, {1, 2});                       // 20261006 ZJH 标定号 2
        REQUIRE(r.nR == 1);
        CHECK(sim.mmvaCount() == 2 * (12 + 9));              // 20261006 ZJH 每个位置九宫格 + ±θ + 回零 12 次，求精 3 × 3 次
        const std::shared_ptr<const AlignCalibRecord> pRec = rig.store->calib(0);
        REQUIRE(pRec);
        REQUIRE(pRec->vecSlots.size() >= 2);
        for (int k = 0; k < 2; ++k) {
            const Homography h = sim.trueH(k);               // 20261006 ZJH 真值 H
            INFO("k=", k);
            // 20261006 ZJH 线性部分 h0 h1 h3 h4 与真值逐元素吻合（同双字 FCLB 回归的口径：σ=0.05 px 下 ≤5e-5）；平移项吸收噪声 ≤2e-3
            for (int e : {0, 1, 3, 4}) {
                CHECK(std::fabs(pRec->vecSlots[k].info.h.arrH[static_cast<std::size_t>(e)] - h.arrH[static_cast<std::size_t>(e)]) <= 5e-5);
            }
            CHECK(std::fabs(pRec->vecSlots[k].info.h.arrH[2]) <= 2e-3);
            CHECK(std::fabs(pRec->vecSlots[k].info.h.arrH[5]) <= 2e-3);
        }
        REQUIRE(rig.runCommand(6, {5}).nR == 1);             // 20261006 ZJH FTGT
        sim.clearCounters();
        r = rig.runCommand(8, {1}, {}, 15000);               // 20261006 ZJH FAAL 单字码 8
        CHECK(r.nCode == 8);
        CHECK(r.nR == 1);
        CHECK(r.bTriggered);
        const Pose res = sim.trueResidual();                 // 20261006 ZJH 真值残差
        MESSAGE("word ", std::string(bCombined ? "combined" : "split"), " FAAL residual ", res.dX, " ", res.dY, " ", res.dDeg, " moves ", sim.mmvaCount());
        CHECK(std::fabs(res.dX) < 0.002);
        CHECK(std::fabs(res.dY) < 0.002);
        CHECK(std::fabs(res.dDeg) < 0.002);
        CHECK(sim.mmvaCount() >= 1);                         // 20261006 ZJH 首轮必动
    }
}

// ============================================================================
// 20261006 ZJH ④ 单字特例
// ============================================================================

TEST_CASE("P2-2c D-144 FRST / FCHK 没有 R：状态里的结果码按本模式的成功码记（单字 1、双字 0），界面「最近结果」不再在单字下误报失败") {
    for (bool bWord : {false, true}) {
        INFO(std::string(bWord ? "word" : "dword"));
        AlignEngineRig rig;
        rig.ws.comm.eRegMode = bWord ? BvRegMode::SingleWord : BvRegMode::DoubleWord;
        REQUIRE(rig.prepareStore());
        QString strErr;
        REQUIRE(rig.start(&strErr));
        const int nOk = bWord ? 1 : 0;                       // 20261006 ZJH 本模式成功码
        PlcReply r = rig.runCommand(1);                      // 20261006 ZJH FRST（两种模式都是 1）
        REQUIRE(r.bDone);
        AlignEngineStatus s = rig.status();
        CHECK(s.bLastReplied);
        CHECK(s.bLastReplyOk);
        CHECK(s.nLastResultCode == nOk);
        r = rig.runCommand(bWord ? 31 : 50, {10});           // 20261006 ZJH FCHK P1 = 10
        REQUIRE(r.bDone);
        s = rig.status();
        CHECK(s.bLastReplied);
        CHECK(s.nLastResultCode == nOk);
    }
}

TEST_CASE("P2-2c X-39 D-014 单字 FGTC：缺省收单字码 69、回 [69, R]；PLC 发 63 按未知不回复；兼容开关打开后照 BV 收 63、回显仍是单字码 69") {
    for (bool bCompat : {false, true}) {
        INFO(std::string(bCompat ? "compat" : "default"));
        VirtualXydPlatform sim;
        sim.setupDefault(0.8, -0.6, 1.2, 0.0);
        AlignEngineRig rig;
        rig.ws.comm.bCompatSingleFgtcDwordCode = bCompat;
        startWordWorld(rig, sim, false);
        PlcReply r = rig.runCommand(bCompat ? 63 : 69, {1, 1});   // 20261006 ZJH 被受理的码
        INFO(rig.status().strLastError.toStdString());
        CHECK(r.nCode == 69);                                // 20261006 ZJH 回显单字码（m_nVCmdValue）
        CHECK(r.nR == 1);
        r = rig.runCommand(bCompat ? 69 : 63, {1, 1});       // 20261006 ZJH 另一个码：未知
        CHECK(r.writesAfterClear() == 0);
        CHECK(rig.status().eLastError == AlignErrCode::CmdCommCommandUnknow);
    }
}

TEST_CASE("P2-2c S-HSK-08 单字视觉状态：心跳写 B+48 一个字 1、停止写一次 2、退出写 3（每次都只 1 个字，不碰 B+49）") {
    AlignEngineRig rig;
    rig.ws.comm.eRegMode = BvRegMode::SingleWord;
    rig.ws.comm.bVisionOnlineStatus = true;
    rig.io.with([](BvMemoryIo& m) {
        m.pokeWords(kB + 49, {0xABCD});                      // 20261006 ZJH 哨兵：B+49 不该被写
        return 0;
    });
    REQUIRE(rig.prepareStore());
    QString strErr;
    REQUIRE(rig.start(&strErr));
    auto statusWord = [&] { return rig.io.with([](BvMemoryIo& m) { return m.peekWords(kB + 48, 2); }); };
    CHECK(AlignEngineRig::waitUntil([&] { return statusWord()[0] == 1; }, 4000));   // 20261006 ZJH 1500 ms 心跳
    rig.engine->stop();
    CHECK(statusWord() == QVector<quint16>({2, 0xABCD}));   // 20261006 ZJH 挂起 2，B+49 不动
    REQUIRE(rig.start(&strErr));
    rig.engine->stop(true);
    CHECK(statusWord() == QVector<quint16>({3, 0xABCD}));   // 20261006 ZJH 软件退出 3
    // 20261006 ZJH 每一笔状态写都只有 1 个字
    const std::vector<BvMemoryIo::Op> vecOps = rig.io.with([](BvMemoryIo& m) { return m.ops(); });
    for (const BvMemoryIo::Op& op : vecOps) {
        if (op.bWrite && op.nAddr == kB + 48) CHECK(op.vecWords.size() == 1);
    }
}
