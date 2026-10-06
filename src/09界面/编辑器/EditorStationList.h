#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2-5a（P1-收尾 B7）：编辑器顶栏工位下拉的「该列哪些、该选哪个」——纯逻辑，测试进程里直接跑。
//
// B7 的根因：工位下拉只在 FlowEditController 构造时按方案填过一次（EditorToolBar::setStations），之后换型、BV 导入整批换工位，
// 运行画面的左栏与网格都按新方案重铺了（RunWindow::rebuildForNewSolution），编辑器的下拉却还是开机那一份——
// 导入新增的位置工位在下拉里没有，要重启才出现；被删掉的工位还留在下拉里，选它会载一份空流程。
// 修法：方案换过（换型 / 导入 / 重载工位）之后由编辑器按方案现算一遍（本文件），列表变了才重填下拉；
// 当前工位还在就留在它上面（不打扰用户），没了才换到第一个并重载画布。
// ============================================================================
#include <QString>
#include <QStringList>

namespace quartz::vision {
class Solution;   // 20261007 ZJH 只读工位表
}

namespace quartz::ui {

// 20261007 ZJH 编辑器下拉里该列的工位：本机执行的（strExecutor == "local"），按方案里的顺序。从机工位不在本机跑，编辑它的拓扑无从应用与试跑
QStringList editorStationNames(const vision::Solution& solution);

// 20261007 ZJH 下拉该怎么跟上
struct EditorStationSync {
    bool        bChanged = false;   // 20261007 ZJH 列表变了（要重填下拉）
    QStringList lstStations;        // 20261007 ZJH 新的列表
    QString     strSelect;          // 20261007 ZJH 重填后该选中的工位（空 = 没有工位）
    bool        bReload = false;    // 20261007 ZJH 当前工位已不在列表里：要按 strSelect 重载画布
};

// 20261007 ZJH lstShown = 下拉此刻列的；strCurrent = 编辑器此刻载着的工位；lstNow = 按方案现算的
EditorStationSync syncEditorStations(const QStringList& lstShown, const QString& strCurrent, const QStringList& lstNow);

}  // namespace quartz::ui
