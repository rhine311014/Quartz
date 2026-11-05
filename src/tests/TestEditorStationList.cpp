// 20261007 ZJH P1-收尾 B7：编辑器顶栏工位下拉随导入 / 换型 / 增删工位刷新（09界面/编辑器/EditorStationList，纯逻辑）。
// 根因见 EditorStationList.h：下拉只在编辑器构造时填过一次。这里钉住「列哪些、选哪个、要不要重载画布」三件事
#include <doctest/doctest.h>
#include "EditorStationList.h"   // 被测
#include "Solution.h"            // 内存版方案

#include <string>

using namespace quartz::ui;
namespace qv = quartz::vision;

namespace {
// 20261007 ZJH 一个工位
qv::StationDef stationOf(const char* szName, const char* szExecutor = "local") {
    qv::StationDef st;                                   // 20261007 ZJH 工位
    st.strName = QString::fromUtf8(szName);              // 20261007 ZJH 名字
    st.strExecutor = QString::fromUtf8(szExecutor);      // 20261007 ZJH 谁执行
    return st;                                           // 20261007 ZJH 交回
}
std::string s8(const QStringList& lst) { return lst.join(QStringLiteral(",")).toStdString(); }   // 20261007 ZJH 打印用
}  // namespace

TEST_CASE("B7 编辑器下拉该列的工位：只列本机执行的、按方案顺序；从机工位不列") {
    qv::Solution sol;                                    // 20261007 ZJH 方案
    sol.stations = {stationOf("工位1"), stationOf("远端", "slave:B"), stationOf("WS0-位置1"), stationOf("WS0-位置2")};
    const QStringList lst = editorStationNames(sol);     // 20261007 ZJH 被测
    INFO(s8(lst));
    CHECK(lst == QStringList{QStringLiteral("工位1"), QStringLiteral("WS0-位置1"), QStringLiteral("WS0-位置2")});
    CHECK(editorStationNames(qv::Solution()).isEmpty());  // 20261007 ZJH 空方案：空表
}

TEST_CASE("B7 下拉跟上方案：列表没变什么都不做；导入新增工位 → 重填、当前工位还在就留在它上面（不重载画布）；"
          "当前工位被删 → 换到第一个并重载；全删光 → 空表、重载空流程") {
    const QStringList lstOld{QStringLiteral("工位1")};   // 20261007 ZJH 开机时的下拉
    // 20261007 ZJH ① 没变
    EditorStationSync s = syncEditorStations(lstOld, QStringLiteral("工位1"), lstOld);
    CHECK_FALSE(s.bChanged);
    CHECK_FALSE(s.bReload);
    CHECK(s.strSelect == QStringLiteral("工位1"));
    // 20261007 ZJH ② BV 导入新增两个位置工位（原工位还在）
    const QStringList lstImport{QStringLiteral("工位1"), QStringLiteral("WS0-位置1"), QStringLiteral("WS0-位置2")};
    s = syncEditorStations(lstOld, QStringLiteral("工位1"), lstImport);
    CHECK(s.bChanged);
    CHECK(s.lstStations == lstImport);
    CHECK(s.strSelect == QStringLiteral("工位1"));       // 20261007 ZJH 留在原工位
    CHECK_FALSE(s.bReload);                              // 20261007 ZJH 不打扰用户
    // 20261007 ZJH ③ 换型：当前工位没了 → 第一个、重载
    const QStringList lstSwitch{QStringLiteral("A"), QStringLiteral("B")};
    s = syncEditorStations(lstImport, QStringLiteral("WS0-位置2"), lstSwitch);
    CHECK(s.bChanged);
    CHECK(s.strSelect == QStringLiteral("A"));
    CHECK(s.bReload);
    // 20261007 ZJH ④ 列表没变、但编辑器载着的工位不在里面（别处把它删了又加回同名表的边角）：同样换到第一个并重载
    s = syncEditorStations(lstSwitch, QStringLiteral("Z"), lstSwitch);
    CHECK_FALSE(s.bChanged);
    CHECK(s.bReload);
    CHECK(s.strSelect == QStringLiteral("A"));
    // 20261007 ZJH ⑤ 全删光：空表、选空、重载（画布换成空流程，不留旧工位的草稿）
    s = syncEditorStations(lstSwitch, QStringLiteral("A"), QStringList());
    CHECK(s.bChanged);
    CHECK(s.lstStations.isEmpty());
    CHECK(s.strSelect.isEmpty());
    CHECK(s.bReload);
    // 20261007 ZJH ⑥ 编辑器还没载过任何工位（空串）：选第一个、要载
    s = syncEditorStations(QStringList(), QString(), lstSwitch);
    CHECK(s.bChanged);
    CHECK(s.strSelect == QStringLiteral("A"));
    CHECK(s.bReload);
}
