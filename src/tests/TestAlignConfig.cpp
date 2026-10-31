// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：方案 align 段 ↔ AlignConfig 的规格用例。
//
// 压舱的三条：
//   ① 缺键一律取 **BV 结构缺省**（S-CFG-10 / S-CFG-12）——导入 BV 文件时缺的键、手写方案时省的键，都必须得到与 BV 启动路径相同的值；
//   ② 坏配置在装配期**点名**报错（路径带到工位名与键名），且不改输出——照 05主从/LinkConfig 的规矩，不静默回落；
//   ③ 没有 align 段的方案存盘不凭空多出 "align"，有 align 段的原样往返、各层未知键都在（老方案存一次逐字不变）。
// 用例名以规格编号开头；数值取自 07 章正文与 §10 现场样例（三个工位基址 100 / 200 / 300、系统倍率 3 / 3）。
#include <doctest/doctest.h>
#include "AlignConfig.h"   // 被测：AlignConfig、AlignWorkstationConfig
#include "BvNumeric.h"     // bvPackDouble：生效倍率的整数化验证（S-REG-09）
#include "RecipeDoc.h"     // 配方模式：合成与存盘出口（align 段要落进流程文件）
#include "Solution.h"      // 方案顶层段的原样存取
#include <QDir>            // 建流程目录
#include <QFile>           // 读配方文件原文
#include <QJsonArray>      // 构造用例 JSON
#include <QJsonDocument>   // 字面量 JSON 解析、字节级比对
#include <QTemporaryDir>   // 一次性 recipes 目录
#include <string>          // std::string：INFO 里打印 QString（doctest 把 const char* 打成地址）

using namespace quartz::align;

namespace {

// 20261005 ZJH 字面量 JSON → 对象（用例里的 JSON 都是手写的合法 JSON）
QJsonObject obj(const char* szJson) {
    return QJsonDocument::fromJson(QByteArray(szJson)).object();   // 20261005 ZJH 返回解析结果
}

// 20261005 ZJH 对象 → 紧凑字节（字节级恒等比对用：QJsonObject 键有序，同内容同字节）
QByteArray bytesOf(const QJsonObject& o) {
    return QJsonDocument(o).toJson(QJsonDocument::Compact);   // 20261005 ZJH 返回字节
}

// 20261005 ZJH 解析并断言成功（失败时把原因打出来）
AlignConfig parseOk(const QJsonObject& o) {
    AlignConfig cfg;                                 // 20261005 ZJH 结果
    QString strErr;                                  // 20261005 ZJH 原因
    const bool bOk = AlignConfig::fromJson(o, &cfg, &strErr);   // 20261005 ZJH 解析
    INFO("err=", strErr.toStdString());              // 20261005 ZJH 失败时打出原因
    CHECK(bOk);                                      // 20261005 ZJH 必须成功
    return cfg;                                      // 20261005 ZJH 返回
}

// 20261005 ZJH 解析并断言失败，返回报错原文（用例再查它点没点名）
QString parseErr(const QJsonObject& o) {
    AlignConfig cfg;                                 // 20261005 ZJH 输出（失败时不该被改）
    cfg.system.nMaxFaJobNums = 777;                  // 20261005 ZJH 预置一个记号：失败后它必须还在（*pOut 只在成功时改写）
    QString strErr;                                  // 20261005 ZJH 原因
    CHECK_FALSE(AlignConfig::fromJson(o, &cfg, &strErr));   // 20261005 ZJH 必须失败
    CHECK(cfg.system.nMaxFaJobNums == 777);          // 20261005 ZJH 输出没被动过
    CHECK_FALSE(strErr.isEmpty());                   // 20261005 ZJH 必须给原因
    return strErr;                                   // 20261005 ZJH 返回原因
}

// 20261005 ZJH 现场样例拓扑（07 §10.1）：三个工位共用一台 PLC 通道，基址 100 / 200 / 300、临时区 200 / 1000 / 1000，系统倍率 3 / 3
QJsonObject sampleAlign() {
    return obj(R"({
        "version": 1,
        "system": { "commXYUnitExp": 3, "commDUnitExp": 3, "maxFaJobNums": 10, "maxChildJobNums": 1, "checkModeOnly": true },
        "workstations": [
            { "name": "WS0", "bvIndex": 0, "displayName": "预对位",
              "platform": { "type": 0, "dirX": 1, "dirY": -1, "dirD": 1 }, "midPlatform": { "dirD": -1 },
              "posNum": 2, "camNum": 1, "shareCamSystem": true,
              "positions": [ { "index": 0, "station": "WS0-位置1", "target": { "node": "目标" }, "object": { "node": "对象", "candidates": 2 } },
                             { "index": 1, "station": "WS0-位置2", "target": { "node": "目标" }, "object": { "node": "对象" } } ],
              "comm": { "channel": "plc", "protocol": 65, "regAddress": 100, "tempRegAddress": 200, "rwObjEnable": true, "rwObjAddr": 1100,
                        "unitExpX": 4, "unitExpY": 4, "unitExpD": 5 },
              "options": { "axisMoveMaxX": 500, "axisMoveMinX": -500, "alignAfterSearch": true, "autoCopyCalibData": true } },
            { "name": "WS1", "bvIndex": 1, "displayName": "折弯",
              "comm": { "channel": "plc", "protocol": 65, "regAddress": 200, "tempRegAddress": 1000, "rwObjEnable": true, "rwObjMode": 1, "rwObjAddr": 1100 } },
            { "name": "WS2", "bvIndex": 2, "displayName": "检测",
              "comm": { "channel": "plc", "protocol": 65, "regAddress": 300, "tempRegAddress": 1000 } }
        ]
    })");
}

}  // namespace

TEST_CASE("S-CFG-10 07-R-17: 平台本体缺键取 BV 结构缺省（X=+1 Y=-1 D=-1、直驱、固定型、RLength 100、相机固定）") {
    // 20261005 ZJH 只写一个名字的工位：其余全部走缺省（删掉 RLength 导入得 100，就是这里）
    const AlignConfig cfg = parseOk(obj(R"({ "workstations": [ { "name": "WS0" } ] })"));
    REQUIRE(cfg.vecWorkstations.size() == 1);                     // 20261005 ZJH 取下标前先确认长度
    const AlignWorkstationConfig& ws = cfg.vecWorkstations.at(0);  // 20261005 ZJH 唯一的工位
    CHECK(ws.nBvIndex == 0);                                      // 20261005 ZJH bvIndex 缺省取数组下标
    CHECK(ws.platform.eType == PlatformType::XYD);                // 20261005 ZJH 平台类型 XYD
    CHECK(ws.platform.sign.nX == 1);                              // 20261005 ZJH X 同向
    CHECK(ws.platform.sign.nY == -1);                             // 20261005 ZJH Y 反向
    CHECK(ws.platform.sign.nD == -1);                             // 20261005 ZJH D 反向
    CHECK(ws.platform.eDDrive == DDriveType::Direct);             // 20261005 ZJH 直接驱动
    CHECK(ws.platform.eDLine == DDriveLineType::Fixed);           // 20261005 ZJH 固定型
    CHECK(ws.platform.dRotationLength == 100.0);                  // 20261005 ZJH 臂长 100 mm
    CHECK(ws.platform.eCam == CamPlatformType::SepFix);           // 20261005 ZJH 相机固定
    CHECK(ws.midPlatform.sign.nD == -1);                          // 20261005 ZJH 中间平台同样缺省
    CHECK(ws.nPositionNum == 2);                                  // 20261005 ZJH 平台表缺省：2 个位置
    CHECK(ws.nCameraNum == 1);                                    // 20261005 ZJH 1 台相机
    CHECK(ws.eTargetMove == TargetMoveType::NoMove);              // 20261005 ZJH 结构缺省：目标不随平台（不是 M2 定制的随平台，07 §4.5）
    CHECK(cfg.system.unitExp.nXY == 4);                           // 20261005 ZJH 系统倍率结构缺省 4
    CHECK(cfg.system.unitExp.nD == 5);                            // 20261005 ZJH 5
    CHECK(ws.comm.unitExp.nX == 4);                               // 20261005 ZJH 工位倍率缺省 4 / 4 / 5
    CHECK(ws.comm.unitExp.nD == 5);
    CHECK(ws.comm.eRegMode == BvRegMode::DoubleWord);             // 20261005 ZJH RegiterType 缺省 1 双字
    CHECK(ws.comm.areas.nTempAddr == 200);                        // 20261005 ZJH 临时区缺省 200
    CHECK(ws.comm.areas.nOnlineOffsetAddr == 300);                // 20261005 ZJH 在线补偿区缺省 300
    CHECK(ws.comm.nMaxWriteRegs == 200);                          // 20261005 ZJH 单次写上限 200
}

TEST_CASE("S-CFG-12 07-R-20: 补偿上限 Y / D 可为负（BV 界面允许、FOFS 运行时恒失败，照收）、X 为负拒绝；RePick / 标定验证 / 扩展三项往返") {
    // 20261005 ZJH Y / D 负数照收（用 BV 正规界面存得出来，PLC 看到的是 FOFS 恒失败）
    const AlignConfig cfg = parseOk(obj(R"({ "workstations": [ { "name": "WS0", "options": { "offsetMaxY": -1.5, "offsetMaxD": -0.2,
        "rePickOffsetMaxX": 6, "calibCheckRangeD": 0.5, "alignExProduct": false } } ] })"));
    REQUIRE(cfg.vecWorkstations.size() == 1);
    const AlignPlatformOptions& o = cfg.vecWorkstations.at(0).options;
    CHECK(o.offsetMax.dY == -1.5);
    CHECK(o.offsetMax.dD == -0.2);
    CHECK(o.vRePickOffsetMax.dX == 6.0);           // 20261005 ZJH 写了的照用
    CHECK(o.vRePickOffsetMax.dY == 10.0);          // 20261005 ZJH 没写的取结构缺省
    CHECK(o.calibCheckRange.dD == 0.5);
    CHECK(o.calibCheckRange.dX == 2.0);
    CHECK_FALSE(o.bAlignExProduct);
    CHECK(o.bObjectSearchExProduct);
    const QJsonObject j = cfg.toJson();            // 20261005 ZJH 往返字节恒等
    CHECK(bytesOf(parseOk(j).toJson()) == bytesOf(j));
    CHECK_FALSE(o.extra.contains(QStringLiteral("rePickOffsetMaxX")));   // 20261005 ZJH 是有类型字段，不落进 extra
    // 20261005 ZJH X 为负：BV 界面存不出来，拒绝并点名
    const QString strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "options": { "offsetMaxX": -1 } } ] })"));
    CHECK(strErr.contains(QStringLiteral("options.offsetMaxX")));
}

TEST_CASE("P2-2b S-CMD-16 S-HSK-12 QU-10 X-47: 跨 PC 目标、手动选点三项、手动选点上限与角度复核开关——缺省 0 / 关 / 60 s / 关，往返字节恒等；越界点名拒绝") {
    // 20261006 ZJH 缺省（BV 结构缺省都是 0；Quartz 的上限 60 s、角度复核关 = 照 BV 不查）
    const AlignConfig cfg0 = parseOk(obj(R"({ "workstations": [ { "name": "WS0" } ] })"));
    REQUIRE(cfg0.vecWorkstations.size() == 1);
    const AlignPlatformOptions& o0 = cfg0.vecWorkstations.at(0).options;
    CHECK(o0.nTarInfoCommModeInDiffPc == 0);
    CHECK_FALSE(o0.bManualAfTarSearchFail);
    CHECK_FALSE(o0.bManualAfObjSearchFail);
    CHECK_FALSE(o0.bSetVisionManualSearchToPlc);
    CHECK(o0.nManualPickTimeoutMs == 60000);
    CHECK_FALSE(o0.bSizeCheckAngleEnable);
    // 20261006 ZJH 写了的照用、是有类型字段（不落 extra），往返字节恒等
    const AlignConfig cfg = parseOk(obj(R"({ "workstations": [ { "name": "WS0", "options": { "tarInfoCommModeInDiffPc": 2,
        "manualAfTarSearchFail": true, "manualAfObjSearchFail": true, "setVisionManualSearchToPlc": true, "manualPickTimeoutMs": 15000,
        "sizeCheckAngleEnable": true } } ] })"));
    REQUIRE(cfg.vecWorkstations.size() == 1);
    const AlignPlatformOptions& o = cfg.vecWorkstations.at(0).options;
    CHECK(o.nTarInfoCommModeInDiffPc == 2);
    CHECK(o.bManualAfTarSearchFail);
    CHECK(o.bManualAfObjSearchFail);
    CHECK(o.bSetVisionManualSearchToPlc);
    CHECK(o.nManualPickTimeoutMs == 15000);
    CHECK(o.bSizeCheckAngleEnable);
    CHECK(o.extra.isEmpty());
    const QJsonObject j = cfg.toJson();
    CHECK(bytesOf(parseOk(j).toJson()) == bytesOf(j));
    // 20261006 ZJH 越界：跨 PC 只有 0 / 1 / 2；手动选点上限 1 s .. 10 min
    CHECK(parseErr(obj(R"({ "workstations": [ { "name": "WS0", "options": { "tarInfoCommModeInDiffPc": 3 } } ] })"))
              .contains(QStringLiteral("options.tarInfoCommModeInDiffPc")));
    CHECK(parseErr(obj(R"({ "workstations": [ { "name": "WS0", "options": { "manualPickTimeoutMs": 0 } } ] })"))
              .contains(QStringLiteral("options.manualPickTimeoutMs")));
}

TEST_CASE("P2-5b UI-17 D-149: 系统级 change2um（μm 显示）与平台选项 applyVirtualParamsNow（D-149 修正开关）缺省关、是有类型字段（不落 extra），往返字节恒等；类型不对点名") {
    const AlignConfig cfg0 = parseOk(obj(R"({ "workstations": [ { "name": "WS0" } ] })"));
    CHECK_FALSE(cfg0.system.bChange2um);                                       // 20261007 ZJH 缺省 0（BV 结构缺省）
    REQUIRE(cfg0.vecWorkstations.size() == 1);
    CHECK_FALSE(cfg0.vecWorkstations.at(0).options.bApplyVirtualParamsNow);   // 20261007 ZJH 缺省假 = 照 BV
    const AlignConfig cfg = parseOk(obj(R"({ "system": { "change2um": true }, "workstations": [ { "name": "WS0", "options": { "applyVirtualParamsNow": true } } ] })"));
    CHECK(cfg.system.bChange2um);
    CHECK(cfg.system.extra.isEmpty());
    REQUIRE(cfg.vecWorkstations.size() == 1);
    CHECK(cfg.vecWorkstations.at(0).options.bApplyVirtualParamsNow);
    CHECK(cfg.vecWorkstations.at(0).options.extra.isEmpty());
    const QJsonObject j = cfg.toJson();
    CHECK(bytesOf(parseOk(j).toJson()) == bytesOf(j));
    CHECK(parseErr(obj(R"({ "system": { "change2um": 3 }, "workstations": [ { "name": "WS0" } ] })")).contains(QStringLiteral("change2um")));
    CHECK(parseErr(obj(R"({ "workstations": [ { "name": "WS0", "options": { "applyVirtualParamsNow": "yes" } } ] })"))
              .contains(QStringLiteral("options.applyVirtualParamsNow")));
}

TEST_CASE("P2-3 07 §5 S-PIX-09: 位置虚拟总开关 positionVirtualMode（缺省关）与位置的虚拟对象节点 virtualObject 往返字节恒等；没配虚拟对象节点的位置不写这个键；"
          "配了虚拟对象节点却没有工位点名拒绝；引用检查覆盖虚拟对象节点") {
    // 20261006 ZJH 缺省：关、没有虚拟对象节点
    const AlignConfig cfg0 = parseOk(obj(R"({ "workstations": [ { "name": "WS0", "positions": [ { "index": 0, "station": "S0" } ] } ] })"));
    REQUIRE(cfg0.vecWorkstations.size() == 1);
    CHECK_FALSE(cfg0.vecWorkstations.at(0).options.bPositionVirtualMode);
    REQUIRE(cfg0.vecWorkstations.at(0).vecPositions.size() == 1);
    CHECK(cfg0.vecWorkstations.at(0).vecPositions.at(0).virtualObject.strNode.isEmpty());
    const QJsonObject j0 = cfg0.toJson();
    const QJsonObject oPos0 = j0.value(QStringLiteral("workstations")).toArray().at(0).toObject().value(QStringLiteral("positions")).toArray().at(0).toObject();
    CHECK_FALSE(oPos0.contains(QStringLiteral("virtualObject")));   // 20261006 ZJH 没配不写
    // 20261006 ZJH 写了的照用、有类型字段（不落 extra），往返字节恒等
    const AlignConfig cfg = parseOk(obj(R"({ "workstations": [ { "name": "WS0", "options": { "positionVirtualMode": true },
        "positions": [ { "index": 0, "station": "S0", "object": { "node": "对象Mark" }, "virtualObject": { "node": "虚拟对象Mark" } } ] } ] })"));
    REQUIRE(cfg.vecWorkstations.size() == 1);
    CHECK(cfg.vecWorkstations.at(0).options.bPositionVirtualMode);
    CHECK(cfg.vecWorkstations.at(0).options.extra.isEmpty());
    REQUIRE(cfg.vecWorkstations.at(0).vecPositions.size() == 1);
    CHECK(cfg.vecWorkstations.at(0).vecPositions.at(0).virtualObject.strNode == QStringLiteral("虚拟对象Mark"));
    CHECK(cfg.vecWorkstations.at(0).vecPositions.at(0).extra.isEmpty());
    const QJsonObject j = cfg.toJson();
    CHECK(bytesOf(parseOk(j).toJson()) == bytesOf(j));
    // 20261006 ZJH 只配了虚拟对象节点、没有工位：拒绝
    CHECK(parseErr(obj(R"({ "workstations": [ { "name": "WS0", "positions": [ { "index": 0, "virtualObject": { "node": "V" } } ] } ] })"))
              .contains(QStringLiteral("station")));
    // 20261006 ZJH 引用检查：虚拟对象节点不在工位里
    QHash<QString, QSet<QString>> mapNodes;   // 20261006 ZJH 工位 → 节点（缺虚拟对象节点）
    mapNodes.insert(QStringLiteral("S0"), {QStringLiteral("对象Mark")});
    AlignConfig cfgRef = cfg;    // 20261006 ZJH 补上通道
    cfgRef.vecWorkstations[0].comm.strChannel = QStringLiteral("plc");
    QString strErr;   // 20261006 ZJH 原因
    CHECK_FALSE(cfgRef.checkReferences(mapNodes, QSet<QString>{QStringLiteral("plc")}, &strErr));
    CHECK(strErr.contains(QStringLiteral("虚拟对象Mark")));
    mapNodes[QStringLiteral("S0")].insert(QStringLiteral("虚拟对象Mark"));
    CHECK(cfgRef.checkReferences(mapNodes, QSet<QString>{QStringLiteral("plc")}, &strErr));
}

TEST_CASE("S-CFG-12 07-R-20: 平台选项结构缺省（防撞 ±5、补偿上限 1/1/0.5、读轴位、保存对位位置、目标基准、重拍 1 次、RePick 10、标定验证 2.0、扩展三项 1）与 RePlcSymbol 2 / FTOC 0") {
    const AlignConfig cfg = parseOk(obj(R"({ "workstations": [ { "name": "WS0" } ] })"));
    REQUIRE(cfg.vecWorkstations.size() == 1);
    const AlignPlatformOptions& o = cfg.vecWorkstations.at(0).options;   // 20261005 ZJH 平台选项
    CHECK(o.moveLimit.dMaxX == 5.0);            // 20261005 ZJH 防撞上限 +5
    CHECK(o.moveLimit.dMinX == -5.0);           // 20261005 ZJH 防撞下限 −5
    CHECK(o.moveLimit.dMaxD == 5.0);
    CHECK(o.moveLimit.dMinD == -5.0);
    CHECK(o.offsetMax.dX == 1.0);               // 20261005 ZJH 补偿上限 X 1 mm
    CHECK(o.offsetMax.dY == 1.0);               // 20261005 ZJH Y 1 mm
    CHECK(o.offsetMax.dD == 0.5);               // 20261005 ZJH D 0.5°
    CHECK(o.bAskStagePosEachMove);              // 20261005 ZJH AskStagePosEachMove 1
    CHECK(o.bSaveAlignPos);                     // 20261005 ZJH SaveAlignPos 1
    CHECK(o.bBenchTarget);                      // 20261005 ZJH BenchTarget 1（C-05：保留目标拍照结果）
    CHECK_FALSE(o.bBenchObject);                // 20261005 ZJH BenchObject 0
    CHECK(o.nSearchTimes == 1);                 // 20261005 ZJH SearchTimes 1
    CHECK_FALSE(o.bSearchCandidate);            // 20261005 ZJH 候补缺省关
    CHECK(o.vRePickOffsetMax.dX == 10.0);       // 20261005 ZJH RePickOffsetMaxX 10（DEF 结构缺省）
    CHECK(o.vRePickOffsetMax.dY == 10.0);       // 20261005 ZJH RePickOffsetMaxY 10
    CHECK(o.calibCheckRange.dX == 2.0);         // 20261005 ZJH CalibrateCheckAxisMoveRangeX 2.0（界面构造的 0.2 会被装载值覆盖）
    CHECK(o.calibCheckRange.dY == 2.0);
    CHECK(o.calibCheckRange.dD == 2.0);
    CHECK(o.bObjectSearchExProduct);            // 20261005 ZJH 扩展三项 1
    CHECK(o.bTargetSearchExProduct);
    CHECK(o.bAlignExProduct);
    const AlignCommConfig& c = cfg.vecWorkstations.at(0).comm;   // 20261005 ZJH 通信
    CHECK(c.nRePlcSymbol == 2);                 // 20261005 ZJH RePlcSymbol 缺键给 2
    CHECK(c.nRePlcSymbolFtoc == 0);             // 20261005 ZJH RePlcSymbolFTOC 缺键给 0
    // 20261005 ZJH 重拍次数只认 [1,10]（C-07）：11 点名报错
    const QString strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "options": { "searchTimes": 11 } } ] })"));
    CHECK(strErr.contains(QStringLiteral("options.searchTimes")));
}

TEST_CASE("S-CFG-09 07-R-15: 组合约束（位置 ≥ 相机；分离时相机 ≥2 且位置 ∈ {4,6,…,16}；不分离位置 ≤8；扩展 0..3；工位 ≤6）") {
    // 20261005 ZJH 用例原文：不分离、位置 9 → 拒绝（路径带工位名）
    QString strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0" }, { "name": "WS1", "posNum": 9 } ] })"));
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("WS1")));
    CHECK(strErr.contains(QStringLiteral("8")));
    // 20261005 ZJH 位置少于相机
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "posNum": 2, "camNum": 3 } ] })"));
    CHECK(strErr.contains(QStringLiteral("WS0")));
    // 20261005 ZJH 分离只有 1 台相机
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "posNum": 4, "camNum": 1, "targetObjectSeparate": true } ] })"));
    CHECK(strErr.contains(QStringLiteral("WS0")));
    // 20261005 ZJH 分离而位置数为奇数 / 小于 4
    parseErr(obj(R"({ "workstations": [ { "name": "WS0", "posNum": 5, "camNum": 2, "targetObjectSeparate": true } ] })"));
    parseErr(obj(R"({ "workstations": [ { "name": "WS0", "posNum": 2, "camNum": 2, "targetObjectSeparate": true } ] })"));
    // 20261005 ZJH 合法边界：分离 4 位 2 相机、不分离 8 位、分离 16 位
    parseOk(obj(R"({ "workstations": [ { "name": "WS0", "posNum": 4, "camNum": 2, "targetObjectSeparate": true } ] })"));
    parseOk(obj(R"({ "workstations": [ { "name": "WS0", "posNum": 8, "camNum": 1 } ] })"));
    parseOk(obj(R"({ "workstations": [ { "name": "WS0", "posNum": 16, "camNum": 2, "targetObjectSeparate": true } ] })"));
    // 20261005 ZJH 扩展数 4 越界
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "calibExtensionNum": 4 } ] })"));
    CHECK(strErr.contains(QStringLiteral("calibExtensionNum")));
    // 20261005 ZJH 7 个工位越界（每系统 ≤ 6）
    strErr = parseErr(obj(R"({ "workstations": [ {"name":"A"},{"name":"B"},{"name":"C"},{"name":"D"},{"name":"E"},{"name":"F"},{"name":"G"} ] })"));
    CHECK(strErr.contains(QStringLiteral("6")));
}

TEST_CASE("S-CFG-09 10-§1.3: 不支持的功能一律报「不支持」不静默（非 XYD、中间平台非 XYD、相机随轴、位置数没有对应的对位方式、协议号）；P2-2a 起多标定扩展与 3v3–5v5 放行") {
    // 20261005 ZJH 全部支持的缺省工位：没有原因
    const AlignConfig cfgOk = parseOk(obj(R"({ "workstations": [ { "name": "WS0", "comm": { "protocol": 34 } } ] })"));
    REQUIRE(cfgOk.vecWorkstations.size() == 1);
    CHECK(cfgOk.vecWorkstations.at(0).unsupportedReasons().isEmpty());
    // 20261005 ZJH 五项不支持叠在一个工位上：一次说全（不让人改一条再撞下一条）
    // 20261006 ZJH P2-2a：多标定扩展（calibExtensionNum 1）不再算不支持；位置数换成不分离 6 位（没有 6v6，BV 分派 default）
    const AlignConfig cfg = parseOk(obj(R"({ "workstations": [ { "name": "WS0",
        "platform": { "type": 1, "camPlatformType": 2 }, "midPlatform": { "type": 2 },
        "posNum": 6, "camNum": 1, "calibExtensionNum": 1, "comm": { "protocol": 0 } } ] })"));
    REQUIRE(cfg.vecWorkstations.size() == 1);
    const QStringList lst = cfg.vecWorkstations.at(0).unsupportedReasons();   // 20261005 ZJH 原因表
    INFO("reasons=", lst.join(QStringLiteral(" | ")).toStdString());
    CHECK(lst.size() == 5);   // 20261006 ZJH 平台、中间平台、相机安装、位置数、协议号（扩展放行）
    for (const QString& strOne : lst) {
        CHECK(strOne.contains(QStringLiteral("WS0")));   // 20261005 ZJH 每条都点名工位
    }
    // 20261005 ZJH P1 的五个协议号逐个放行（65 / 62 基恩士上位链路，34 / 36 / 64 三菱 MC 3E 二进制）
    for (const int nProto : {65, 62, 34, 36, 64}) {
        AlignWorkstationConfig ws;                // 20261005 ZJH 缺省工位
        ws.strName = QStringLiteral("WS0");
        ws.comm.nProtocol = nProto;               // 20261005 ZJH 换协议号
        INFO("protocol=", nProto);
        CHECK(ws.unsupportedReasons().isEmpty());
    }
    // 20261005 ZJH 分离 4 位（2v2）放行；20261006 ZJH P2-2a：分离 6 / 8 / 10 位（3v3–5v5）也放行，分离奇数位不放行
    AlignWorkstationConfig ws;
    ws.strName = QStringLiteral("WS0");
    ws.bTargetObjectSeparate = true;
    ws.nCameraNum = 2;
    for (const int nPos : {4, 6, 8, 10}) {
        ws.nPositionNum = nPos;   // 20261006 ZJH 2v2…5v5
        INFO("separate posNum=", nPos);
        CHECK(ws.unsupportedReasons().isEmpty());
    }
    ws.nPositionNum = 5;          // 20261006 ZJH 分离奇数：没有对应的对位方式
    CHECK(ws.unsupportedReasons().size() == 1);
    // 20261006 ZJH 不分离 1..5 位（1v1…5v5）放行、6 位不放行
    ws.bTargetObjectSeparate = false;
    for (const int nPos : {1, 2, 3, 4, 5}) {
        ws.nPositionNum = nPos;
        INFO("posNum=", nPos);
        CHECK(ws.unsupportedReasons().isEmpty());
    }
    ws.nPositionNum = 6;
    CHECK(ws.unsupportedReasons().size() == 1);
    // 20261006 ZJH 多标定扩展 1..3 放行（S-PIX-04 扩展部分）
    ws.nPositionNum = 2;
    for (const int nEx : {1, 2, 3}) {
        ws.nCalibExtensionNum = nEx;
        INFO("calibExtensionNum=", nEx);
        CHECK(ws.unsupportedReasons().isEmpty());
    }
}

TEST_CASE("S-CFG-11 07-R-19: 寄存器基址 / 临时区 / RWObj 按工位独立（样例 100 / 200 / 300）；QZ-14 重叠只告警") {
    const AlignConfig cfg = parseOk(sampleAlign());
    REQUIRE(cfg.vecWorkstations.size() == 3);
    CHECK(cfg.vecWorkstations.at(0).comm.nRegAddress == 100);            // 20261005 ZJH WS0 基址
    CHECK(cfg.vecWorkstations.at(1).comm.nRegAddress == 200);            // 20261005 ZJH WS1 基址
    CHECK(cfg.vecWorkstations.at(2).comm.nRegAddress == 300);            // 20261005 ZJH WS2 基址
    CHECK(cfg.vecWorkstations.at(0).comm.areas.nTempAddr == 200);        // 20261005 ZJH WS0 临时区
    CHECK(cfg.vecWorkstations.at(1).comm.areas.nTempAddr == 1000);       // 20261005 ZJH WS1 临时区
    CHECK(cfg.vecWorkstations.at(0).comm.nRwObjMode == 0);               // 20261005 ZJH WS0 写跨工位区
    CHECK(cfg.vecWorkstations.at(1).comm.nRwObjMode == 1);               // 20261005 ZJH WS1 读跨工位区
    CHECK(cfg.vecWorkstations.at(1).comm.areas.nRwObjAddr == 1100);      // 20261005 ZJH 同一地址 DM1100
    // 20261005 ZJH 07-Q-03 的样例情形：WS0 的 T=200 落在 WS1 的基址块里；WS1 / WS2 共用 T=1000。基址块之间不重叠（间隔 100 ≥ 88）
    const QStringList lstWarn = cfg.overlapWarnings();
    INFO("warnings=", lstWarn.join(QStringLiteral(" | ")).toStdString());
    REQUIRE(lstWarn.size() == 2);
    CHECK(lstWarn.at(0).contains(QStringLiteral("WS0")));
    CHECK(lstWarn.at(0).contains(QStringLiteral("WS1")));
    CHECK(lstWarn.at(1).contains(QStringLiteral("1000")));
    // 20261005 ZJH 基址块相交（150 与 100 差 50 < 88）：告警；换成不同通道：不告警（不同 PLC 不会撞）
    AlignConfig cfg2 = cfg;
    cfg2.vecWorkstations[2].comm.nRegAddress = 150;
    cfg2.vecWorkstations[2].comm.areas.nTempAddr = 5000;
    CHECK(cfg2.overlapWarnings().size() == 4);   // 20261005 ZJH 原 2 条 − WS1/WS2 共用 T + WS0/WS2、WS1/WS2 两条块相交 + WS0 T=200 落在 WS2 块 [150,238)
    cfg2.vecWorkstations[2].comm.strChannel = QStringLiteral("plc2");
    CHECK(cfg2.overlapWarnings().size() == 1);   // 20261005 ZJH 只剩 WS0 / WS1 那条
    // 20261005 ZJH 每个工位各开一条通道连同一台 PLC（与 BV 的连接形态一致）：通道名都不同，按物理端点比照样告警
    AlignConfig cfg3 = cfg;
    cfg3.vecWorkstations[0].comm.strChannel = QStringLiteral("bv_plc1");
    cfg3.vecWorkstations[1].comm.strChannel = QStringLiteral("bv_plc2");
    cfg3.vecWorkstations[2].comm.strChannel = QStringLiteral("bv_plc3");
    CHECK(cfg3.overlapWarnings().isEmpty());     // 20261005 ZJH 只看通道名：漏掉
    const QStringList lstSameEndpoint{QStringLiteral("tcp 127.0.0.1:40001"), QStringLiteral("tcp 127.0.0.1:40001"), QStringLiteral("tcp 127.0.0.1:40001")};
    CHECK(cfg3.overlapWarnings(lstSameEndpoint).size() == 2);   // 20261005 ZJH 按端点：与样例同一台 PLC 时一样的两条
    const QStringList lstMixed{QStringLiteral("tcp 127.0.0.1:40001"), QStringLiteral("tcp 127.0.0.1:40002"), QString()};
    CHECK(cfg3.overlapWarnings(lstMixed).isEmpty());   // 20261005 ZJH 端点不同 / 没有 PLC：不比
}

TEST_CASE("S-REG-09 07-R-06 C-11: linkOptions 的生效倍率（UsePlatformComm=0 取系统 3/3，=1 取工位 4/4/5）与协议形态") {
    AlignConfig cfg = parseOk(sampleAlign());
    REQUIRE(cfg.vecWorkstations.size() == 3);
    AlignWorkstationConfig& ws = cfg.vecWorkstations[0];
    ws.comm.bCombined = true;                 // 20261005 ZJH 合帧
    ws.comm.bOrderYxd = true;                 // 20261005 ZJH YXD
    ws.comm.nRePlcSymbol = 3;                 // 20261005 ZJH 回码 3
    ws.comm.bUseSpecialComm = true;           // 20261005 ZJH FCHK 特殊握手
    ws.comm.bVisionOnlineStatus = true;       // 20261005 ZJH 视觉在线状态
    ws.comm.bReplyFailInsteadOfSilence = true;   // 20261005 ZJH X-55 修正开关
    BvLinkOptions o = ws.linkOptions(cfg.system);   // 20261005 ZJH UsePlatformComm=0
    CHECK(o.nBaseAddr == 100);
    CHECK(o.bCombined);
    CHECK(o.bYxd);
    CHECK(o.nRePlcSymbol == 3);
    CHECK(o.bUseSpecialComm);
    CHECK(o.bVisionOnlineStatus);
    CHECK(o.bReplyFailInsteadOfSilence);
    CHECK(o.areas.nTempAddr == 200);
    CHECK(o.exp.nX == 3);                     // 20261005 ZJH X、Y 都取系统 CommXYUnitExp
    CHECK(o.exp.nY == 3);
    CHECK(o.exp.nD == 3);                     // 20261005 ZJH θ 取系统 CommDUnitExp
    std::int32_t n = 0;                       // 20261005 ZJH 整数化结果
    REQUIRE(bvPackDouble(5.9853, o.exp.nX, &n) == AlignStatus::Ok);
    CHECK(n == 5985);                         // 20261005 ZJH 07-R-06 原文：5.9853 mm → 5985
    REQUIRE(bvPackDouble(-10.2359, o.exp.nY, &n) == AlignStatus::Ok);
    CHECK(n == -10236);                       // 20261005 ZJH −10.2359 mm → −10236
    REQUIRE(bvPackDouble(0.5, o.exp.nD, &n) == AlignStatus::Ok);
    CHECK(n == 500);                          // 20261005 ZJH 0.5° → 500
    ws.comm.bUsePlatformComm = true;          // 20261005 ZJH 改用工位倍率 4 / 4 / 5
    o = ws.linkOptions(cfg.system);
    REQUIRE(bvPackDouble(5.0, o.exp.nX, &n) == AlignStatus::Ok);
    CHECK(n == 50000);                        // 20261005 ZJH 5 mm → 50000
    REQUIRE(bvPackDouble(0.5, o.exp.nD, &n) == AlignStatus::Ok);
    CHECK(n == 50000);                        // 20261005 ZJH 0.5° → 50000
}

TEST_CASE("S-CFG-08 07-R-11: 品种数 = nMaxFAJobNums ×（大小品种 ? MaxChildJobNums : 1），两项至少按 1 计") {
    AlignSystemConfig sys;            // 20261005 ZJH 缺省 10 / 5
    AlignWorkstationConfig ws;        // 20261005 ZJH 单层
    CHECK(ws.productCount(sys) == 10);        // 20261005 ZJH 单层：10
    ws.bProductFaChd = true;                  // 20261005 ZJH 大小品种
    CHECK(ws.productCount(sys) == 50);        // 20261005 ZJH 10 × 5
    sys.nMaxChildJobNums = 0;                 // 20261005 ZJH 0 按 1 计
    CHECK(ws.productCount(sys) == 10);
    sys.nMaxFaJobNums = 12;                   // 20261005 ZJH 用例原文：10 改 12
    ws.bProductFaChd = false;
    CHECK(ws.productCount(sys) == 12);
}

TEST_CASE("07-R-04 S-CFG-03: align 段各层未知键原样往返（P2 字段导入后不丢），fromJson(toJson) 字节恒等") {
    QJsonObject o = sampleAlign();                                     // 20261005 ZJH 样例
    o.insert(QStringLiteral("futureTop"), 1);                          // 20261005 ZJH 顶层未知键
    QJsonObject oSys = o.value(QStringLiteral("system")).toObject();   // 20261005 ZJH 系统级
    oSys.insert(QStringLiteral("EnableMulitWS"), true);                // 20261005 ZJH 原拼写的 P2 键原样保留
    o.insert(QStringLiteral("system"), oSys);
    QJsonArray arrWs = o.value(QStringLiteral("workstations")).toArray();   // 20261005 ZJH 工位数组
    QJsonObject oWs = arrWs.at(0).toObject();                          // 20261005 ZJH WS0
    oWs.insert(QStringLiteral("wsFuture"), QStringLiteral("x"));       // 20261005 ZJH 工位未知键
    QJsonObject oPlat = oWs.value(QStringLiteral("platform")).toObject();
    oPlat.insert(QStringLiteral("X1"), QJsonArray{67.5, -57.0});       // 20261005 ZJH UVW 连接点（P6）原样保留
    oWs.insert(QStringLiteral("platform"), oPlat);
    QJsonObject oMid = oWs.value(QStringLiteral("midPlatform")).toObject();
    oMid.insert(QStringLiteral("SliderType"), 1);                      // 20261005 ZJH 中间平台未知键
    oWs.insert(QStringLiteral("midPlatform"), oMid);
    QJsonArray arrPos = oWs.value(QStringLiteral("positions")).toArray();
    QJsonObject oPos = arrPos.at(0).toObject();
    oPos.insert(QStringLiteral("posFuture"), 2);                       // 20261005 ZJH 位置未知键
    QJsonObject oTarget = oPos.value(QStringLiteral("target")).toObject();
    oTarget.insert(QStringLiteral("refFuture"), 3);                    // 20261005 ZJH Mark 引用未知键
    oPos.insert(QStringLiteral("target"), oTarget);
    arrPos[0] = oPos;
    oWs.insert(QStringLiteral("positions"), arrPos);
    QJsonObject oComm = oWs.value(QStringLiteral("comm")).toObject();
    oComm.insert(QStringLiteral("EnableCimDataSend"), false);          // 20261005 ZJH 通信未知键（CIM 使能，P7）
    oWs.insert(QStringLiteral("comm"), oComm);
    QJsonObject oOpt = oWs.value(QStringLiteral("options")).toObject();
    oOpt.insert(QStringLiteral("EnableMutiTarget"), false);            // 20261005 ZJH 平台选项未知键（原拼写）
    oWs.insert(QStringLiteral("options"), oOpt);
    arrWs[0] = oWs;
    o.insert(QStringLiteral("workstations"), arrWs);

    const AlignConfig cfg1 = parseOk(o);          // 20261005 ZJH 第一次读
    const QJsonObject j1 = cfg1.toJson();         // 20261005 ZJH 写出
    const QByteArray ba1 = bytesOf(j1);           // 20261005 ZJH 字节
    INFO("json=", std::string(ba1.constData()));
    // 20261005 ZJH 各层未知键都还在
    CHECK(j1.value(QStringLiteral("futureTop")).toInt() == 1);
    CHECK(j1.value(QStringLiteral("system")).toObject().value(QStringLiteral("EnableMulitWS")).toBool());
    const QJsonObject jWs = j1.value(QStringLiteral("workstations")).toArray().at(0).toObject();
    CHECK(jWs.value(QStringLiteral("wsFuture")).toString() == QStringLiteral("x"));
    CHECK(jWs.value(QStringLiteral("platform")).toObject().contains(QStringLiteral("X1")));
    CHECK(jWs.value(QStringLiteral("midPlatform")).toObject().value(QStringLiteral("SliderType")).toInt() == 1);
    const QJsonObject jPos = jWs.value(QStringLiteral("positions")).toArray().at(0).toObject();
    CHECK(jPos.value(QStringLiteral("posFuture")).toInt() == 2);
    CHECK(jPos.value(QStringLiteral("target")).toObject().value(QStringLiteral("refFuture")).toInt() == 3);
    CHECK(jWs.value(QStringLiteral("comm")).toObject().contains(QStringLiteral("EnableCimDataSend")));
    CHECK(jWs.value(QStringLiteral("options")).toObject().contains(QStringLiteral("EnableMutiTarget")));
    // 20261005 ZJH 再读一遍再写：字节恒等（写出是确定性的，load(save()) 不漂移）
    const AlignConfig cfg2 = parseOk(j1);
    CHECK(bytesOf(cfg2.toJson()) == ba1);
    // 20261005 ZJH 关键值也对：候补数、Mark 节点名、显示名（中文）
    REQUIRE(cfg2.vecWorkstations.size() == 3);
    REQUIRE(cfg2.vecWorkstations.at(0).vecPositions.size() == 2);
    CHECK(cfg2.vecWorkstations.at(0).vecPositions.at(0).object.nCandidateCount == 2);
    CHECK(cfg2.vecWorkstations.at(0).vecPositions.at(1).target.strNode == QStringLiteral("目标"));
    CHECK(cfg2.vecWorkstations.at(0).strDisplayName == QStringLiteral("预对位"));
    CHECK(cfg2.vecWorkstations.at(0).platform.sign.nD == 1);       // 20261005 ZJH PlatInfo.DCType=+1
    CHECK(cfg2.vecWorkstations.at(0).midPlatform.sign.nD == -1);   // 20261005 ZJH PlatXYDInfo.DCType=−1（两者相反，QF-03）
    CHECK(cfg2.system.bCheckModeOnly);
}

TEST_CASE("PLAN-P1-3-1: 没有 align 段的方案存盘不写出 align；有 align 段的原样存取；AlignConfig 空对象往返仍是空对象") {
    using quartz::vision::Solution;
    QString strErr;
    // 20261005 ZJH ① 老方案：不带 align 段，存回去也不能凭空多一个 "align": {}
    Solution solOld;
    REQUIRE(solOld.fromJson(obj(R"({"version":1,"name":"甲","stations":[]})"), &strErr));
    CHECK(solOld.align.isEmpty());
    CHECK_FALSE(solOld.toJson().contains(QStringLiteral("align")));
    CHECK_FALSE(solOld.extra.contains(QStringLiteral("align")));   // 20261005 ZJH 已知键：不进 extra
    // 20261005 ZJH ② 带 align 段：原样存取（内核不解释），toJson 里逐字一样
    QJsonObject oSol = obj(R"({"version":1,"name":"乙","stations":[]})");
    oSol.insert(QStringLiteral("align"), sampleAlign());
    Solution solNew;
    REQUIRE(solNew.fromJson(oSol, &strErr));
    CHECK(solNew.align == sampleAlign());
    CHECK(solNew.toJson().value(QStringLiteral("align")).toObject() == sampleAlign());
    CHECK_FALSE(solNew.extra.contains(QStringLiteral("align")));
    // 20261005 ZJH ③ 解释层：空对象 = 没有对位（合法），写出仍是空对象 → 方案据此不写这个段
    AlignConfig cfgEmpty;
    REQUIRE(AlignConfig::fromJson(QJsonObject(), &cfgEmpty, &strErr));
    CHECK(cfgEmpty.vecWorkstations.isEmpty());
    CHECK(cfgEmpty.toJson().isEmpty());
    // 20261005 ZJH 只改了系统级（没有工位）也要写出，不能把用户的改动当空段丢掉
    cfgEmpty.system.unitExp.nXY = 3;
    CHECK_FALSE(cfgEmpty.toJson().isEmpty());
}

TEST_CASE("PLAN-P1-3-1: 配方模式下 align 段跟流程走——合成后存盘写进 flows/<流程>.flow.json，不进配方文件") {
    using namespace quartz::vision;
    QTemporaryDir dir;                                          // 20261005 ZJH 一次性 recipes 目录
    REQUIRE(dir.isValid());
    const QString strFlowDir = flowDirOf(dir.path());           // 20261005 ZJH <recipes>/flows
    REQUIRE(QDir().mkpath(strFlowDir));
    QString strErr;
    Solution flow;                                              // 20261005 ZJH 流程文档（零工位：本用例只关心顶层段）
    flow.strName = QStringLiteral("对位流程");
    flow.align = sampleAlign();                                 // 20261005 ZJH 流程级的对位结构配置
    const QString strFlowPath = strFlowDir + QStringLiteral("/") + RecipeDoc::flowFileName(flow.strName);   // 20261005 ZJH 流程文件
    REQUIRE(flow.save(strFlowPath, &strErr));
    RecipeDoc recipe;                                           // 20261005 ZJH 引用这条流程的配方
    recipe.strName = QStringLiteral("型号A");
    recipe.strFlow = flow.strName;
    const QString strRecipePath = dir.path() + QStringLiteral("/型号A.recipe.json");
    REQUIRE(recipe.save(strRecipePath, &strErr));
    ToolRegistry registry;                                      // 20261005 ZJH 空注册表：零工位用不到算子规格
    Solution running;                                           // 20261005 ZJH 装载 = 合成
    REQUIRE_MESSAGE(loadSolutionFile(strRecipePath, strFlowDir, registry, &running, &strErr), strErr.toStdString());
    CHECK(running.align == sampleAlign());                      // 20261005 ZJH 合成产物带着流程的 align 段
    QJsonObject oAlign = running.align;                         // 20261005 ZJH 模拟对位窗口改了一个值
    QJsonObject oSys = oAlign.value(QStringLiteral("system")).toObject();
    oSys.insert(QStringLiteral("commDUnitExp"), 4);
    oAlign.insert(QStringLiteral("system"), oSys);
    running.align = oAlign;
    REQUIRE_MESSAGE(saveSolutionFile(running, strRecipePath, strFlowDir, &strErr), strErr.toStdString());
    Solution flowBack;                                          // 20261005 ZJH 流程文件读回
    REQUIRE(flowBack.load(strFlowPath, &strErr));
    CHECK(flowBack.align == oAlign);                            // 20261005 ZJH 改动落进流程文件（同一流程的所有配方共用）
    QFile fRecipe(strRecipePath);                               // 20261005 ZJH 配方文件原文
    REQUIRE(fRecipe.open(QIODevice::ReadOnly));
    const QJsonObject oRecipe = QJsonDocument::fromJson(fRecipe.readAll()).object();
    CHECK_FALSE(oRecipe.contains(QStringLiteral("align")));     // 20261005 ZJH 配方只装参数，不带 align 段
}

TEST_CASE("S-CFG-17 PLAN-P1-3-1: 坏配置装配期点名报错（带工位名与键路径），输出不被改") {
    // 20261005 ZJH 类型不对：基址写成字符串
    QString strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0" }, { "name": "WS1", "comm": { "regAddress": "200" } } ] })"));
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("align.workstations[1](WS1).comm.regAddress")));
    // 20261005 ZJH 平台轴方向 2（不动只用于相机轴）
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "platform": { "dirY": 2 } } ] })"));
    CHECK(strErr.contains(QStringLiteral("platform.dirY")));
    // 20261005 ZJH RePlcSymbol 只认 {2,3}
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "comm": { "rePlcSymbol": 1 } } ] })"));
    CHECK(strErr.contains(QStringLiteral("rePlcSymbol")));
    // 20261005 ZJH 位置号越界（N=2 → 只认 0、1）
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "positions": [ { "index": 2, "station": "S" } ] } ] })"));
    CHECK(strErr.contains(QStringLiteral("positions[0]")));
    // 20261005 ZJH 位置号重复
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "positions": [ { "index": 0 }, { "index": 0 } ] } ] })"));
    CHECK(strErr.contains(QStringLiteral("positions[1]")));
    // 20261005 ZJH 配了节点却没写工位
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "positions": [ { "index": 0, "object": { "node": "对象" } } ] } ] })"));
    CHECK(strErr.contains(QStringLiteral("station")));
    // 20261005 ZJH 候补数越界（M1..M4）
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "positions": [ { "index": 0, "station": "S", "target": { "node": "T", "candidates": 5 } } ] } ] })"));
    CHECK(strErr.contains(QStringLiteral("target.candidates")));
    // 20261005 ZJH 防撞上限不大于下限
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "options": { "axisMoveMaxX": -1, "axisMoveMinX": -1 } } ] })"));
    CHECK(strErr.contains(QStringLiteral("axisMoveMaxX")));
    // 20261005 ZJH 工位名重复（不分大小写：两个工位会写进同一个运行数据目录）
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0" }, { "name": "ws0" } ] })"));
    CHECK(strErr.contains(QStringLiteral("ws0")));
    // 20261005 ZJH bvIndex 重复
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "A", "bvIndex": 1 }, { "name": "B", "bvIndex": 1 } ] })"));
    CHECK(strErr.contains(QStringLiteral("bvIndex")));
    // 20261005 ZJH 工位名不能当目录名
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "a/b" } ] })"));
    CHECK(strErr.contains(QStringLiteral("a/b")));
    parseErr(obj(R"({ "workstations": [ { "name": "" } ] })"));
    parseErr(obj(R"({ "workstations": [ { "name": " WS0" } ] })"));
    // 20261005 ZJH 与整套写的旁路目录撞名（工位「WS0.old」会被工位 WS0 的中断恢复当成自己的旧整套收养）、点开头（留给导入的保留名）、
    // 点结尾（Windows 悄悄去掉）、设备保留名（建不出目录）：一律拒绝
    for (const char* szBad : {"WS0.old", "WS0.STAGING", "WS0.Old", ".hidden", ".", "..", "WS0.", "CON", "nul", "NUL.txt", "com1", "LPT9"}) {
        INFO("name=", std::string(szBad));
        QJsonObject oBad = obj(R"({ "workstations": [ { "name": "x" } ] })");
        QJsonArray arrBad = oBad.value(QStringLiteral("workstations")).toArray();
        QJsonObject oWsBad = arrBad.at(0).toObject();
        oWsBad.insert(QStringLiteral("name"), QString::fromLatin1(szBad));
        arrBad[0] = oWsBad;
        oBad.insert(QStringLiteral("workstations"), arrBad);
        const QString strBadErr = parseErr(oBad);
        CHECK(strBadErr.contains(QStringLiteral(".name")));
    }
    for (const char* szOk : {"WS0", "WS0.cfg", "COM10", "Old", "staging", "预对位"}) {   // 20261005 ZJH 对照：这些合法 // i18n: skip
        INFO("name=", std::string(szOk));
        QJsonObject oOk = obj(R"({ "workstations": [ { "name": "x" } ] })");
        QJsonArray arrOk = oOk.value(QStringLiteral("workstations")).toArray();
        QJsonObject oWsOk = arrOk.at(0).toObject();
        oWsOk.insert(QStringLiteral("name"), QString::fromUtf8(szOk));
        arrOk[0] = oWsOk;
        oOk.insert(QStringLiteral("workstations"), arrOk);
        parseOk(oOk);
    }
    // 20261005 ZJH 布尔写成 0 / 1（手改文件常见）：不悄悄接受
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "targetObjectSeparate": 1 } ] })"));
    CHECK(strErr.contains(QStringLiteral("targetObjectSeparate")));
    // 20261005 ZJH 带小数的整数
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "posNum": 2.5 } ] })"));
    CHECK(strErr.contains(QStringLiteral("posNum")));
    // 20261005 ZJH 段格式版本比本程序新：拒绝（新语义会被静默丢掉照跑）
    strErr = parseErr(obj(R"({ "version": 2, "workstations": [] })"));
    CHECK(strErr.contains(QStringLiteral("2")));
    // 20261005 ZJH 子段类型不对
    strErr = parseErr(obj(R"({ "workstations": [ { "name": "WS0", "comm": [] } ] })"));
    CHECK(strErr.contains(QStringLiteral("comm")));
    strErr = parseErr(obj(R"({ "workstations": {} })"));
    CHECK(strErr.contains(QStringLiteral("workstations")));
}

TEST_CASE("PLAN-P1-3-1: 装配期引用检查——位置引用的 Quartz 工位 / 节点与 PLC 通道对不上要点名") {
    const AlignConfig cfg = parseOk(sampleAlign());
    QHash<QString, QSet<QString>> mapNodes;   // 20261005 ZJH 方案里的 工位 → 节点
    mapNodes.insert(QStringLiteral("WS0-位置1"), {QStringLiteral("目标"), QStringLiteral("对象")});
    mapNodes.insert(QStringLiteral("WS0-位置2"), {QStringLiteral("目标"), QStringLiteral("对象")});
    const QSet<QString> setChannels{QStringLiteral("plc")};   // 20261005 ZJH comm 段的通道
    QString strErr;
    CHECK(cfg.checkReferences(mapNodes, setChannels, &strErr));   // 20261005 ZJH 全对得上
    // 20261005 ZJH 节点被改名
    QHash<QString, QSet<QString>> mapRenamed = mapNodes;
    mapRenamed[QStringLiteral("WS0-位置2")] = {QStringLiteral("目标"), QStringLiteral("对象Mark")};
    CHECK_FALSE(cfg.checkReferences(mapRenamed, setChannels, &strErr));
    INFO("err=", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("WS0")));
    CHECK(strErr.contains(QStringLiteral("对象")));
    CHECK(strErr.contains(QStringLiteral("WS0-位置2")));
    // 20261005 ZJH 工位被删
    QHash<QString, QSet<QString>> mapDeleted = mapNodes;
    mapDeleted.remove(QStringLiteral("WS0-位置1"));
    CHECK_FALSE(cfg.checkReferences(mapDeleted, setChannels, &strErr));
    CHECK(strErr.contains(QStringLiteral("WS0-位置1")));
    // 20261005 ZJH 通道不在 comm 段
    CHECK_FALSE(cfg.checkReferences(mapNodes, QSet<QString>{QStringLiteral("plc9")}, &strErr));
    CHECK(strErr.contains(QStringLiteral("plc")));
}
