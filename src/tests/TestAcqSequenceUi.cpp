// 20261014 ZJH Q10c-T4 采集序列的界面逻辑（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §6，裁定 Q10c-R7 / R11）：
// 向导的序列目录（基本在前、有问题的灰并说原因、硬触发同步全灰）与阶段（按工段有的列）、向导模型选序列与相机同步互斥；
// 设备窗口「采集序列」页的列表行（通道数、图像名、问题）与导入 .seq（名字取文件名、重名要确认、一模一样不置脏、坏 JSON / 结构读不进点名）
#include <doctest/doctest.h>
#include "AcqSequence.h"            // acqSequenceNames / acqSequenceProblemsIn：导入后核方案
#include "AcqSequenceListModel.h"   // 被测：列表行、导入
#include "AsmCreate.h"              // 被测：目录与阶段
#include "AsmWizardModel.h"         // 被测：向导模型
#include "Solution.h"
#include <QJsonDocument>
#include <QJsonObject>

using namespace quartz::vision;
namespace qa = quartz::assembly;
using quartz::ui::AsmWizardModel;

namespace {

// 20261014 ZJH 目录里某一项（没有返回空指针）
const qa::AsmChoice* choiceOf(const QVector<qa::AsmChoice>& vec, const QString& strId) {
    for (const qa::AsmChoice& c : vec) {
        if (c.strId == strId) return &c;   // 20261014 ZJH 找到
    }
    return nullptr;                        // 20261014 ZJH 没有
}

// 20261014 ZJH 方案：Cam1 / Cam2，一条可用的「双曝光」、一条不可用的「坏」（相机不在方案）、一条读不进的「烂」
Solution uiSolution() {
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(sol.fromJson(QJsonDocument::fromJson(R"({"version": 1, "name": "ui", "stations": [],
        "cameras": {"Cam1": {}, "Cam2": {}},
        "acquisition": {"sequences": {
            "双曝光": {"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [
                {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}, {"Type": "AcquireImage", "Attributes": {"ImageName": "B"}}]},
                                 {"DeviceType": "ImageSource", "DeviceId": "Cam2", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "C"}}]}]},
            "坏": {"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "CamX", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]},
            "烂": {"Lanes": 3}}}})").object(), &strErr), strErr.toStdString());
    return sol;
}

// 20261014 ZJH MERLIC 手册「两个图像源」样例（原样，相机名 TopCamera / SideCamera）
const char* s_pszMerlicTwo = R"({
  "$schema": "http://download.mvtec.com/acquisition-sequence-v2.0.schema.json",
  "Version": "2.0",
  "Lanes": [
    {"DeviceType": "ImageSource", "DeviceId": "TopCamera", "AlternativeParameterSet": null,
     "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "Image1"}}]},
    {"DeviceType": "ImageSource", "DeviceId": "SideCamera", "AlternativeParameterSet": null,
     "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "Image2"}}]}]})";

}   // namespace

TEST_CASE("Q10c-T4 sequence choices: basic first, broken ones greyed with the reason, all greyed under hardware sync; shots follow the sections") {
    QMap<QString, QStringList> map;                                         // 20261014 ZJH 序列 → 问题
    map.insert(QStringLiteral("双曝光"), {});
    map.insert(QStringLiteral("坏"), {QStringLiteral("相机「CamX」不在方案里"), QStringLiteral("第二条")});
    QVector<qa::AsmChoice> vec = qa::asmAcqSequenceChoices(map, false);
    REQUIRE(vec.size() == 3);
    CHECK(vec[0].strId.isEmpty());                                         // 20261014 ZJH 基本在前
    CHECK(vec[0].bAvailable);
    REQUIRE(choiceOf(vec, QStringLiteral("双曝光")) != nullptr);
    CHECK(choiceOf(vec, QStringLiteral("双曝光"))->bAvailable);
    REQUIRE(choiceOf(vec, QStringLiteral("坏")) != nullptr);
    CHECK_FALSE(choiceOf(vec, QStringLiteral("坏"))->bAvailable);
    CHECK(choiceOf(vec, QStringLiteral("坏"))->strWhyNot.contains(QStringLiteral("CamX")));   // 20261014 ZJH 说原因
    CHECK(choiceOf(vec, QStringLiteral("坏"))->strWhyNot.contains(QStringLiteral("第二条")));  // 20261014 ZJH 全部问题
    vec = qa::asmAcqSequenceChoices(map, true);                            // 20261014 ZJH 硬触发同步：除基本全灰
    CHECK(vec[0].bAvailable);
    CHECK_FALSE(choiceOf(vec, QStringLiteral("双曝光"))->bAvailable);
    CHECK(choiceOf(vec, QStringLiteral("双曝光"))->strWhyNot.contains(QStringLiteral("硬触发")));

    qa::AssemblyDef d;                                                     // 20261014 ZJH 缺省：引导对位、复检开、拾取关
    CHECK(qa::asmAcqShots(d) == QVector<qa::AsmShot>{qa::AsmShot::Target, qa::AsmShot::Object, qa::AsmShot::Recheck, qa::AsmShot::Calib});
    d.sections.bRecheck = false;                                           // 20261014 ZJH 关复检、开拾取
    d.sections.bPick = true;
    CHECK(qa::asmAcqShots(d) == QVector<qa::AsmShot>{qa::AsmShot::Target, qa::AsmShot::Object, qa::AsmShot::Pick, qa::AsmShot::Calib});
    d.strTemplate = qa::kAsmTemplatePick;                                  // 20261014 ZJH 只拾取：没有核心段
    CHECK(qa::asmAcqShots(d) == QVector<qa::AsmShot>{qa::AsmShot::Pick, qa::AsmShot::Calib});
}

TEST_CASE("Q10c-T4 wizard model: pick a usable sequence per shot, broken / unknown refused, basic clears; hardware sync and sequences exclude each other") {
    AsmWizardModel m;                                                      // 20261014 ZJH 被测
    m.reset({}, {QStringLiteral("相机1")}, {});
    m.setIoDevices({QStringLiteral("IO1")});
    QMap<QString, QStringList> map;                                         // 20261014 ZJH 方案里的序列
    map.insert(QStringLiteral("双曝光"), {});
    map.insert(QStringLiteral("坏"), {QStringLiteral("相机「CamX」不在方案里")});
    m.setAcqSequences(map);
    QString strWhy;
    CHECK(m.acqSequenceId(qa::AsmShot::Target).isEmpty());                 // 20261014 ZJH 缺省基本
    CHECK_FALSE(m.setAcqSequence(qa::AsmShot::Target, QStringLiteral("坏"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("CamX")));
    CHECK_FALSE(m.setAcqSequence(qa::AsmShot::Target, QStringLiteral("没有"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("没有")));
    REQUIRE_MESSAGE(m.setAcqSequence(qa::AsmShot::Target, QStringLiteral("双曝光"), &strWhy), strWhy.toStdString());
    CHECK(m.acqSequenceId(qa::AsmShot::Target) == QStringLiteral("双曝光"));
    CHECK(m.def().acqSequenceOf(qa::AsmShot::Target) == QStringLiteral("双曝光"));   // 20261014 ZJH 进草稿
    CHECK(m.acqSequenceId(qa::AsmShot::Recheck).isEmpty());                // 20261014 ZJH 别的阶段不受影响
    CHECK_FALSE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), 0, 5, &strWhy));   // 20261014 ZJH 用着序列：不切硬触发同步
    CHECK(strWhy.contains(QStringLiteral("基本")));
    REQUIRE(m.setAcqSequence(qa::AsmShot::Target, QString(), &strWhy));    // 20261014 ZJH 改回基本
    CHECK(m.def().mapAcqSequences.isEmpty());
    REQUIRE_MESSAGE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), 0, 5, &strWhy), strWhy.toStdString());
    CHECK_FALSE(m.setAcqSequence(qa::AsmShot::Target, QStringLiteral("双曝光"), &strWhy));   // 20261014 ZJH 硬触发同步下：序列灰
    CHECK(strWhy.contains(QStringLiteral("硬触发")));
    CHECK(m.setAcqSequence(qa::AsmShot::Target, QString(), &strWhy));      // 20261014 ZJH 基本照样能选
}

TEST_CASE("Q10c-T4 device page rows: lanes, image names and problems; an unreadable sequence counts as one problem") {
    const Solution sol = uiSolution();
    const QVector<quartz::ui::AcqSequenceRow> vec = quartz::ui::acqSequenceRows(sol);
    REQUIRE(vec.size() == 3);                                              // 20261014 ZJH 按名字升序
    CHECK(vec[0].strName == QStringLiteral("双曝光"));
    CHECK(vec[1].strName == QStringLiteral("坏"));
    CHECK(vec[2].strName == QStringLiteral("烂"));
    CHECK(vec[0].nLanes == 2);
    CHECK(vec[0].lstImages == QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")});
    CHECK(vec[0].lstProblems.isEmpty());
    CHECK(vec[1].nLanes == 1);
    CHECK(vec[1].lstProblems.size() == 1);
    CHECK(vec[1].lstProblems[0].contains(QStringLiteral("CamX")));
    CHECK(vec[2].nLanes == 0);                                             // 20261014 ZJH 读不进
    CHECK(vec[2].lstProblems.size() == 1);
    CHECK(vec[2].lstProblems[0].contains(QStringLiteral("Lanes")));
}

TEST_CASE("Q10c-T4 device page import: name from the file, kept as is, same name needs overwrite, identical import stays clean, bad JSON and bad structure named") {
    CHECK(quartz::ui::acqSequenceNameOfFile(QStringLiteral("D:/seq/双相机.SEQ")) == QStringLiteral("双相机"));   // 20261014 ZJH 去扩展名（大小写不论）
    CHECK(quartz::ui::acqSequenceNameOfFile(QStringLiteral("D:/seq/x.json")) == QStringLiteral("x"));   // 20261014 ZJH 评审 B-m7：.json 也去掉
    Solution sol = uiSolution();
    sol.clearDirty();
    QString strErr;
    using quartz::ui::AcqImportResult;
    const QByteArray baTwo(s_pszMerlicTwo);                                // 20261014 ZJH MERLIC 样例原文
    CHECK(quartz::ui::importAcqSequence(&sol, QStringLiteral("两相机"), baTwo, false, &strErr) == AcqImportResult::Ok);
    CHECK(sol.isDirty());                                                  // 20261014 ZJH 置脏，随方案存盘
    const QJsonObject jStored = sol.acquisition.value(QStringLiteral("sequences")).toObject().value(QStringLiteral("两相机")).toObject();
    CHECK(jStored == QJsonDocument::fromJson(baTwo).object());             // 20261014 ZJH 原样存（$schema 也在）
    CHECK(jStored.contains(QStringLiteral("$schema")));
    CHECK(acqSequenceNames(sol).contains(QStringLiteral("两相机")));
    CHECK_FALSE(acqSequenceProblemsIn(sol, QStringLiteral("两相机")).isEmpty());   // 20261014 ZJH 相机不在方案：照样导入，有问题列出来

    sol.clearDirty();                                                      // 20261014 ZJH 重名没让覆盖：不动
    const QByteArray baOther(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "Z"}}]}]})");
    CHECK(quartz::ui::importAcqSequence(&sol, QStringLiteral("两相机"), baOther, false, &strErr) == AcqImportResult::Exists);
    CHECK_FALSE(sol.isDirty());
    CHECK(sol.acquisition.value(QStringLiteral("sequences")).toObject().value(QStringLiteral("两相机")).toObject() == jStored);
    CHECK(quartz::ui::importAcqSequence(&sol, QStringLiteral("两相机"), baTwo, true, &strErr) == AcqImportResult::Unchanged);   // 20261014 ZJH 一模一样：单独报、不置脏（评审 B-I3c）
    CHECK_FALSE(sol.isDirty());
    CHECK(quartz::ui::importAcqSequence(&sol, QStringLiteral("两相机"), baOther, true, &strErr) == AcqImportResult::Ok);   // 20261014 ZJH 让覆盖：换掉
    CHECK(sol.isDirty());
    CHECK(acqSequenceProblemsIn(sol, QStringLiteral("两相机")).isEmpty());  // 20261014 ZJH 新内容可用

    sol.clearDirty();                                                      // 20261014 ZJH 坏 JSON（手册样例三少逗号那种）
    CHECK(quartz::ui::importAcqSequence(&sol, QStringLiteral("坏文件"), QByteArray(R"({"Lanes": [{"ParameterName": "Light" "ParameterValue": "On"}]})"), false, &strErr) == AcqImportResult::Bad);
    CHECK(strErr.contains(QStringLiteral("坏文件")));
    CHECK(strErr.contains(QStringLiteral("JSON")));
    CHECK(quartz::ui::importAcqSequence(&sol, QStringLiteral("坏结构"), QByteArray(R"({"Lanes": 3})"), false, &strErr) == AcqImportResult::Bad);   // 20261014 ZJH 结构读不进
    CHECK(strErr.contains(QStringLiteral("Lanes")));
    CHECK(quartz::ui::importAcqSequence(&sol, QStringLiteral("  "), baTwo, false, &strErr) == AcqImportResult::Bad);   // 20261014 ZJH 名字空
    CHECK_FALSE(sol.isDirty());                                            // 20261014 ZJH 拒的都不动方案
    CHECK_FALSE(acqSequenceNames(sol).contains(QStringLiteral("坏文件")));
}

// 20261014 ZJH Q10c 评审 B-I2 / B-m5：向导第 1 步核现有阶段用的序列（方案里没有 / 有问题都点名，停手生效时装配才不失败）；关掉的工段留下的不挡切硬触发同步；
// 方案里没有的序列在下拉里照实列出（灰、说没有）
TEST_CASE("Q10c review B-I2 / B-m5 wizard step 1 checks the live sequences; a closed section's sequence does not block hardware sync; a missing sequence is listed greyed") {
    AsmWizardModel m;
    m.reset({}, {QStringLiteral("相机1")}, {});
    m.setIoDevices({QStringLiteral("IO1")});
    QMap<QString, QStringList> map;                                         // 20261014 ZJH 方案里的序列
    map.insert(QStringLiteral("双曝光"), {});
    m.setAcqSequences(map);
    QString strWhy;
    m.setName(QStringLiteral("装配9"));                                       // 20261014 ZJH 工位名（第 1 步要有名字）
    REQUIRE_MESSAGE(m.setAcqSequence(qa::AsmShot::Recheck, QStringLiteral("双曝光"), &strWhy), strWhy.toStdString());
    REQUIRE(m.canAdvance(1, &strWhy));                                       // 20261014 ZJH 序列在、没问题
    map.insert(QStringLiteral("双曝光"), {QStringLiteral("相机「CamX」不在方案里")});   // 20261014 ZJH 序列改坏了
    m.setAcqSequences(map);
    CHECK_FALSE(m.canAdvance(1, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("复检")));
    CHECK(strWhy.contains(QStringLiteral("CamX")));
    m.setAcqSequences({});                                                  // 20261014 ZJH 序列被删了：点名不在方案里
    CHECK_FALSE(m.canAdvance(1, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("不在方案里")));
    const QVector<qa::AsmChoice> vecChoices = m.acqSequenceChoices();        // 20261014 ZJH 先存下来：指针不能指进临时容器
    const qa::AsmChoice* pMissing = choiceOf(vecChoices, QStringLiteral("双曝光"));   // 20261014 ZJH B-m5：下拉里照实列出
    REQUIRE(pMissing != nullptr);
    CHECK_FALSE(pMissing->bAvailable);
    CHECK_FALSE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), 0, 5, &strWhy));   // 20261014 ZJH 复检用着：点名复检
    CHECK(strWhy.contains(QStringLiteral("复检")));
    m.setRecheck(false);                                                    // 20261014 ZJH 关掉复检段：那一项不算现有阶段
    CHECK(m.canAdvance(1, &strWhy));
    REQUIRE_MESSAGE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), 0, 5, &strWhy), strWhy.toStdString());   // 20261014 ZJH 不挡
    CHECK(m.def().acqSequenceOf(qa::AsmShot::Recheck) == QStringLiteral("双曝光"));   // 20261014 ZJH 留着（复检段再开时还在）
}

// 20261014 ZJH Q10c 评审 B-I3a（修正轮自查）：导入前核问题的纯函数——读不进点名、读得进交回问题（含光源路数）、不动方案
TEST_CASE("Q10c review B-I3a import problems: unreadable named, problems listed with the light count, solution untouched") {
    Solution sol = uiSolution();
    sol.io = QJsonObject{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("IO1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")}}}}}};   // 20261014 ZJH 加一台 IO 设备
    sol.clearDirty();
    const QJsonObject jBefore = sol.acquisition;                            // 20261014 ZJH 方案采集段（核不动）
    QStringList lst;
    QString strErr;
    CHECK_FALSE(quartz::ui::acqImportProblems(sol, QStringLiteral("新"), QByteArray("{oops"), {}, &lst, &strErr));
    CHECK(strErr.contains(QStringLiteral("JSON")));
    CHECK_FALSE(quartz::ui::acqImportProblems(sol, QStringLiteral("新"), QByteArray(R"({"Lanes": 3})"), {}, &lst, &strErr));
    CHECK(strErr.contains(QStringLiteral("Lanes")));
    CHECK_FALSE(quartz::ui::acqImportProblems(sol, QStringLiteral("  "), QByteArray(R"({"Lanes": []})"), {}, &lst, &strErr));
    const QByteArray baBad = R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "CamX", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]})";
    REQUIRE(quartz::ui::acqImportProblems(sol, QStringLiteral("双曝光"), baBad, {}, &lst, &strErr));
    REQUIRE(lst.size() == 1);
    CHECK(lst.first().contains(QStringLiteral("CamX")));
    const QByteArray baLight = R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [{"Type": "Barrier", "Attributes": {"BarrierName": "亮"}},
        {"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}, {"DeviceType": "Io", "DeviceId": "IO1", "Actions": [
        {"Type": "SetLight", "Attributes": {"Channel": 4, "Level": 100}}, {"Type": "Barrier", "Attributes": {"BarrierName": "亮"}}]}]})";
    REQUIRE(quartz::ui::acqImportProblems(sol, QStringLiteral("灯"), baLight, {}, &lst, &strErr));
    CHECK(lst.isEmpty());                                                   // 20261014 ZJH 不知道路数：不核
    REQUIRE(quartz::ui::acqImportProblems(sol, QStringLiteral("灯"), baLight, {{QStringLiteral("IO1"), 4}}, &lst, &strErr));
    REQUIRE(lst.size() == 1);
    CHECK(lst.first().contains(QStringLiteral("光源路数")));                 // 20261014 ZJH 4 路：通道 4 越界
    CHECK(sol.acquisition == jBefore);                                      // 20261014 ZJH 方案不动
    CHECK_FALSE(sol.isDirty());
}
