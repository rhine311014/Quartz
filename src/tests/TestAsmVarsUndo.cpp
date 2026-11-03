// 20261025 ZJH P2-b5c 引擎变量与装配标定的撤销步（AsmVarsUndo）：真运行时 + 临时目录 + 真撤销会话
#include <doctest/doctest.h>

#include "AsmCalibStore.h"
#include "AsmRuntime.h"
#include "AsmVarsUndo.h"
#include "AssemblyDef.h"
#include "Solution.h"
#include "UndoSession.h"

#include <QFile>
#include <QJsonDocument>   // 20261026 ZJH 评审 4：读盘上的引擎变量核
#include <QJsonObject>
#include <QTemporaryDir>
#ifdef Q_OS_WIN
#include <windows.h>   // 20261026 ZJH 评审 2：独占打开标定文件，造「在、却读不开」
#endif

using namespace quartz::ui;
namespace qa = quartz::assembly;
namespace qv = quartz::vision;

namespace {

// 20261025 ZJH 一个装配工位的运行时（两个品种、一个目标位置一个对象位置），引擎变量与标定落在临时目录
struct VarsRig {
    QTemporaryDir tmp;                              // 20261025 ZJH 数据目录的根
    qv::Solution sol = qv::Solution::makeEmpty(QStringLiteral("装配"));   // 20261025 ZJH 会话要一份方案（引擎变量不在里头）
    std::shared_ptr<qa::AsmRuntime> pRt;            // 20261025 ZJH 运行时
    AsmRuntimeFn fnRuntime;                         // 20261025 ZJH 按工位取运行时
    VarsRig() {
        REQUIRE(tmp.isValid());
        qa::AssemblyDef def;                        // 20261025 ZJH 定义
        def.lstProducts = {QStringLiteral("P1"), QStringLiteral("P2")};
        def.nProduct = 0;
        qa::AsmPosition t;                          // 20261025 ZJH 目标位置
        t.strName = QStringLiteral("目标1");
        t.strCamera = QStringLiteral("C1");
        t.eRole = qa::AsmRole::Target;
        t.nPoint = 1;
        t.strStation = QStringLiteral("装配1·目标1");
        qa::AsmPosition o = t;                      // 20261025 ZJH 对象位置
        o.strName = QStringLiteral("对象1");
        o.eRole = qa::AsmRole::Object;
        o.strStation = QStringLiteral("装配1·对象1");
        def.vecPositions = {t, o};
        pRt = std::make_shared<qa::AsmRuntime>(QStringLiteral("装配1"), def, tmp.path() + QStringLiteral("/装配1"));
        QStringList lstWarn;
        REQUIRE(pRt->open(&lstWarn));
        fnRuntime = [this](const QString& strSt) { return strSt == QStringLiteral("装配1") ? pRt : nullptr; };
    }
    // 20261025 ZJH 当前品种引擎变量文件的字节
    QByteArray varsBytes() const {
        QFile f(pRt->vars().filePath());
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }
    // 20261026 ZJH 评审 4：盘上那份解析回来（核落盘的是换回之后的值，不是只看有没有某个键）
    qa::AsmVarsData varsOnDisk() const {
        qa::AsmVarsData d;   // 20261026 ZJH 解析结果
        QString strErr;
        qa::AsmVarsData::fromJson(QJsonDocument::fromJson(varsBytes()).object(), &d, &strErr);
        return d;
    }
};

}   // namespace

TEST_CASE("P2-b5c engine vars undo: an offset edit is one step that puts only the offsets back (what the trial runs learned meanwhile stays), redo brings it again; nothing changed is not pushed; a recipe switch in between refuses the undo; no session just runs the action") {
    VarsRig rig;
    UndoSession session(rig.sol);
    QString strWhy;
    // 20261025 ZJH 改第 0 组 X 补偿：一步
    REQUIRE(runAsmVarsStep(&session, QStringLiteral("改补偿"), QStringLiteral("装配1"), rig.fnRuntime, AsmVarsPart::Offsets,
                           [&] { return rig.pRt->setOffset(rig.pRt->vars().owner(), 0, 0, 0.125, &strWhy); }));
    CHECK(session.stack()->count() == 1);
    CHECK(rig.pRt->vars().snapshot().vecOffsetGroups.at(0).dX == doctest::Approx(0.125).epsilon(1e-12));
    // 20261025 ZJH 试跑学到了东西（目标 Mark 拍过）：撤销补偿时它留着
    rig.pRt->vars().update([](qa::AsmVarsData& d) {
        qa::AsmMark m;
        m.bValid = true;
        d.mapTargets.insert(1, m);
    });
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.pRt->vars().snapshot().vecOffsetGroups.at(0).dX == 0.0);
    CHECK(rig.pRt->vars().snapshot().mapTargets.value(1).bValid);   // 20261025 ZJH 别的段照此刻的留着
    const qa::AsmVarsData disk = rig.varsOnDisk();                    // 20261026 ZJH 评审 4：落了盘——解析回来核
    CHECK(disk.vecOffsetGroups.at(0).dX == 0.0);                     // 20261026 ZJH 补偿回到零
    CHECK(disk.mapTargets.value(1).bValid);                          // 20261026 ZJH 目标 Mark 在
    REQUIRE(session.redo(&strWhy));
    CHECK(rig.pRt->vars().snapshot().vecOffsetGroups.at(0).dX == doctest::Approx(0.125).epsilon(1e-12));
    // 20261025 ZJH 改成一样的值：这一段没变，不压
    const int nCount = session.stack()->count();
    REQUIRE(runAsmVarsStep(&session, QStringLiteral("改补偿"), QStringLiteral("装配1"), rig.fnRuntime, AsmVarsPart::Offsets,
                           [&] { return rig.pRt->setOffset(rig.pRt->vars().owner(), 0, 0, 0.125, &strWhy); }));
    CHECK(session.stack()->count() == nCount);
    // 20261025 ZJH 撤之前换了品种：拒、说原因（不往别的品种里写）
    // 20261102 ZJH 第 2 刀 P2（U1）：换配方 = 整份重装、运行时换新的一个（另一份配方的文件、owner 不同）——拒、说原因
    const qa::AssemblyDef defNow = rig.pRt->def();
    rig.pRt = std::make_shared<qa::AsmRuntime>(QStringLiteral("装配1"), defNow, rig.tmp.path() + QStringLiteral("/装配1"),
                                               qa::asmRecipeVarsFile(rig.tmp.path(), QStringLiteral("assets/P2"), QStringLiteral("装配1")), QStringLiteral("assets/P2"));
    {
        QStringList lstWarn;
        REQUIRE(rig.pRt->open(&lstWarn));
    }
    CHECK_FALSE(session.undo(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("换过配方")));
    // 20261025 ZJH 没有会话：只做动作
    REQUIRE(runAsmVarsStep(nullptr, QStringLiteral("改补偿"), QStringLiteral("装配1"), rig.fnRuntime, AsmVarsPart::Offsets,
                           [&] { return rig.pRt->setOffset(rig.pRt->vars().owner(), 0, 1, 0.5, &strWhy); }));
    CHECK(rig.pRt->vars().snapshot().vecOffsetGroups.at(0).dY == doctest::Approx(0.5).epsilon(1e-12));
}

TEST_CASE("P2-b5c assembly calibration undo: when the calibration file changed it is one step — undo writes the old calib.json back, reloads it and gives the invalidated target Marks back; redo the other way; an unchanged file is not pushed") {
    VarsRig rig;
    UndoSession session(rig.sol);
    QString strWhy;
    // 20261025 ZJH 拍过一个目标 Mark（标定换了会被作废）
    rig.pRt->vars().update([](qa::AsmVarsData& d) {
        qa::AsmMark m;
        m.bValid = true;
        d.mapTargets.insert(1, m);
    });
    REQUIRE(rig.pRt->vars().save(&strWhy));
    // 20261026 ZJH 评审 4：先有一份旧标定（撤销走「写回旧字节」那一支，不是删文件）
    quartz::align::CalibInfo infoOld;   // 20261026 ZJH 旧标定
    infoOld.bValid = true;
    infoOld.vBenchPlatform = quartz::align::Vec2{0.5, 0.25};
    rig.pRt->calib().setCalibFor(QStringLiteral("C1"), qa::AsmRole::Target, infoOld);
    REQUIRE(rig.pRt->calib().save(&strWhy));
    // 20261025 ZJH 标定文件没变：不压
    {
        const AsmCalibUndoToken tok0 = beginAsmCalibUndo(QStringLiteral("装配1"), rig.fnRuntime);
        REQUIRE(tok0.bValid);
        CHECK_FALSE(endAsmCalibUndo(&session, tok0, rig.fnRuntime, QStringLiteral("标定")));
        CHECK(session.stack()->count() == 0);
    }
    const AsmCalibUndoToken tok = beginAsmCalibUndo(QStringLiteral("装配1"), rig.fnRuntime);
    REQUIRE(tok.bValid);
    // 20261025 ZJH 「标定」：换上一份有效的标定、落盘，目标 Mark 作废（同标定工具）
    quartz::align::CalibInfo info;
    info.bValid = true;
    info.vBenchPlatform = quartz::align::Vec2{1.5, -2.0};
    rig.pRt->calib().setCalibFor(QStringLiteral("C1"), qa::AsmRole::Target, info);
    REQUIRE(rig.pRt->calib().save(&strWhy));
    rig.pRt->vars().update([](qa::AsmVarsData& d) { d.mapTargets[1].bValid = false; });
    QFile fCalib(rig.pRt->calib().filePath());
    REQUIRE(fCalib.open(QIODevice::ReadOnly));
    const QByteArray baNew = fCalib.readAll();
    fCalib.close();
    REQUIRE(endAsmCalibUndo(&session, tok, rig.fnRuntime, QStringLiteral("标定")));
    CHECK(session.stack()->count() == 1);
    REQUIRE(session.undo(&strWhy));
    REQUIRE(tok.bHadFile);   // 20261026 ZJH 评审 4：走的是写回旧字节
    QFile fAfterUndo(rig.pRt->calib().filePath());
    REQUIRE(fAfterUndo.open(QIODevice::ReadOnly));
    CHECK(fAfterUndo.readAll() == tok.baFile);   // 20261025 ZJH 标定文件回到标定之前
    fAfterUndo.close();
    CHECK(rig.pRt->vars().snapshot().mapTargets.value(1).bValid);   // 20261025 ZJH 目标 Mark 又有效了（那是旧标定下拍的）
    quartz::align::CalibInfo infoNow;   // 20261025 ZJH 运行时手里的标定
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("C1"), qa::AsmRole::Target, &infoNow));   // 20261025 ZJH 重读过
    CHECK(infoNow.vBenchPlatform.dX == 0.5);   // 20261026 ZJH 是旧标定
    REQUIRE(session.redo(&strWhy));
    QFile fAfterRedo(rig.pRt->calib().filePath());
    REQUIRE(fAfterRedo.open(QIODevice::ReadOnly));
    CHECK(fAfterRedo.readAll() == baNew);
    fAfterRedo.close();   // 20261026 ZJH 开着的读句柄会挡住下面那次原子替换（Windows 不让改名覆盖打开着的文件）
    CHECK_FALSE(rig.pRt->vars().snapshot().mapTargets.value(1).bValid);
    REQUIRE(rig.pRt->calib().calibFor(QStringLiteral("C1"), qa::AsmRole::Target, &infoNow));   // 20261025 ZJH 重做：运行时手里又是新标定
    CHECK(infoNow.vBenchPlatform.dX == 1.5);
    // 20261026 ZJH 评审 1：重做之后又标了一次（PLC / 别处）——撤销拒、标定文件不动
    quartz::align::CalibInfo infoPlc;   // 20261026 ZJH 后来的标定
    infoPlc.bValid = true;
    infoPlc.vBenchPlatform = quartz::align::Vec2{9.0, 9.0};
    rig.pRt->calib().setCalibFor(QStringLiteral("C1"), qa::AsmRole::Target, infoPlc);
    REQUIRE(rig.pRt->calib().save(&strWhy));
    QFile fPlc(rig.pRt->calib().filePath());
    REQUIRE(fPlc.open(QIODevice::ReadOnly));
    const QByteArray baPlc = fPlc.readAll();
    fPlc.close();
    CHECK_FALSE(session.undo(&strWhy));
    QFile fAfterRefuse(rig.pRt->calib().filePath());
    REQUIRE(fAfterRefuse.open(QIODevice::ReadOnly));
    CHECK(fAfterRefuse.readAll() == baPlc);   // 20261026 ZJH 后来的标定留着
}

TEST_CASE("P2-b5c review: undo / redo refuse when the part was changed after the step (trial runs / production / PLC) and leave the later value; a calibration file that exists but cannot be read is not taken as the before-state") {
    VarsRig rig;
    QString strWhy;
    {
        UndoSession session(rig.sol);   // 20261026 ZJH 这一段的会话
        // 20261026 ZJH 补偿一步；之后别处（生产态 / PLC）又改了补偿——撤销拒、后来的值留着
        REQUIRE(runAsmVarsStep(&session, QStringLiteral("改补偿"), QStringLiteral("装配1"), rig.fnRuntime, AsmVarsPart::Offsets,
                               [&] { return rig.pRt->setOffset(rig.pRt->vars().owner(), 0, 0, 0.125, &strWhy); }));
        REQUIRE(rig.pRt->setOffset(rig.pRt->vars().owner(), 0, 0, 0.75, &strWhy));   // 20261026 ZJH 栈外改
        CHECK_FALSE(session.undo(&strWhy));
        CHECK(strWhy.contains(QStringLiteral("又被改过")));
        CHECK(rig.pRt->vars().snapshot().vecOffsetGroups.at(0).dX == doctest::Approx(0.75).epsilon(1e-12));
    }
    {
        UndoSession session(rig.sol);   // 20261026 ZJH 新会话（上一段的栈不掺进来）
        // 20261026 ZJH 拾取段一步、撤掉；之后又示教了——重做拒
        REQUIRE(runAsmVarsStep(&session, QStringLiteral("示教"), QStringLiteral("装配1"), rig.fnRuntime, AsmVarsPart::Pick, [&] {
            rig.pRt->vars().update([](qa::AsmVarsData& d) { d.pick.vecSlots[0].bValid = true; });
            return rig.pRt->vars().save(&strWhy);
        }));
        REQUIRE(session.undo(&strWhy));
        rig.pRt->vars().update([](qa::AsmVarsData& d) { d.pick.vecSlots[1].bValid = true; });   // 20261026 ZJH 栈外又示教了槽 1
        CHECK_FALSE(session.redo(&strWhy));
        CHECK(rig.pRt->vars().snapshot().pick.vecSlots.at(1).bValid);         // 20261026 ZJH 后来的留着
        CHECK_FALSE(rig.pRt->vars().snapshot().pick.vecSlots.at(0).bValid);   // 20261026 ZJH 没被重做盖上
    }
#ifdef Q_OS_WIN
    // 20261026 ZJH 评审 2：标定文件在、却被独占（杀毒 / 备份）——取不到，不当成「原来是空的」
    quartz::align::CalibInfo info;
    info.bValid = true;
    rig.pRt->calib().setCalibFor(QStringLiteral("C1"), qa::AsmRole::Target, info);
    REQUIRE(rig.pRt->calib().save(&strWhy));
    const std::wstring wPath = rig.pRt->calib().filePath().toStdWString();
    HANDLE hLock = CreateFileW(wPath.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);   // 20261026 ZJH 不共享
    REQUIRE(hLock != INVALID_HANDLE_VALUE);
    const AsmCalibUndoToken tokLocked = beginAsmCalibUndo(QStringLiteral("装配1"), rig.fnRuntime);
    CloseHandle(hLock);
    CHECK_FALSE(tokLocked.bValid);
#endif
}

TEST_CASE("P2-b5c engine vars undo: the pick part and the EWMA part each put only themselves back") {
    VarsRig rig;
    UndoSession session(rig.sol);
    QString strWhy;
    // 20261025 ZJH 拾取段：示教槽 0 有了；撤销只换回拾取段（同时改的补偿留着）
    REQUIRE(runAsmVarsStep(&session, QStringLiteral("示教"), QStringLiteral("装配1"), rig.fnRuntime, AsmVarsPart::Pick, [&] {
        rig.pRt->vars().update([](qa::AsmVarsData& d) {
            d.pick.vecSlots[0].bValid = true;
            d.vecOffsetGroups[0].dX = 0.5;   // 20261025 ZJH 同一下顺带改了补偿（不属于拾取段）
        });
        return rig.pRt->vars().save(&strWhy);
    }));
    REQUIRE(session.stack()->count() == 1);
    REQUIRE(session.undo(&strWhy));
    CHECK_FALSE(rig.pRt->vars().snapshot().pick.vecSlots.at(0).bValid);
    CHECK(rig.pRt->vars().snapshot().vecOffsetGroups.at(0).dX == 0.5);   // 20261025 ZJH 别的段不动
    // 20261025 ZJH EWMA 段：件数 5；撤销回到 0
    REQUIRE(runAsmVarsStep(&session, QStringLiteral("学"), QStringLiteral("装配1"), rig.fnRuntime, AsmVarsPart::Ewma, [&] {
        rig.pRt->vars().update([](qa::AsmVarsData& d) { d.ewma.nUpdates = 5; });
        return rig.pRt->vars().save(&strWhy);
    }));
    REQUIRE(session.undo(&strWhy));
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 0);
    REQUIRE(session.redo(&strWhy));
    CHECK(rig.pRt->vars().snapshot().ewma.nUpdates == 5);
}

// 20261026 ZJH P2-g3：引擎变量撤销的「基准」段只换基准（补偿表、目标 Mark 不动），按写盘口径比
TEST_CASE("P2-g3 engine vars undo: the refs part copies and compares only the references") {
    quartz::assembly::AsmVarsData a;
    quartz::assembly::AsmVarsData b;
    a.mapRefs.insert(QStringLiteral("装配1·上料1"), quartz::assembly::AsmRefPose{1.0, 2.0, 3.0, QStringLiteral("相机1")});
    a.vecOffsetGroups[0].dX = 0.5;
    CHECK_FALSE(sameAsmVarsPart(AsmVarsPart::Refs, a, b));
    copyAsmVarsPart(AsmVarsPart::Refs, a, &b);
    CHECK(sameAsmVarsPart(AsmVarsPart::Refs, a, b));
    CHECK(b.mapRefs.value(QStringLiteral("装配1·上料1")).dY == 2.0);
    CHECK(b.vecOffsetGroups[0].dX == 0.0);   // 20261026 ZJH 别的段不动
    CHECK_FALSE(sameAsmVarsPart(AsmVarsPart::Offsets, a, b));
}
