// 20261007 ZJH P1-收尾 B7：编辑器工位下拉的纯逻辑（说明见 EditorStationList.h）
#include "EditorStationList.h"

#include "Solution.h"   // 20261007 ZJH 工位表

namespace quartz::ui {

// 20261031 ZJH 列出编辑器工位下拉要显示的工位名：只收本机执行的工位
QStringList editorStationNames(const vision::Solution& solution) {
    QStringList lst;   // 20261007 ZJH 输出
    // 20261007 ZJH 按方案顺序逐个工位：只收本机执行的（与编辑器构造时、运行画面左栏同一个判据）
    for (const vision::StationDef& station : solution.stations) {                                   // 20261007 ZJH 逐个工位
        if (station.strExecutor == QStringLiteral("local")) lst << station.strName;   // 20261007 ZJH 本机工位
    }
    return lst;        // 20261007 ZJH 交回
}

// 20261031 ZJH 方案变化后对照当前下拉算出要选哪个工位、要不要重填下拉、要不要重载画布
EditorStationSync syncEditorStations(const QStringList& lstShown, const QString& strCurrent, const QStringList& lstNow) {
    EditorStationSync s;                         // 20261007 ZJH 结论
    s.bChanged = (lstShown != lstNow);           // 20261007 ZJH 列表变了才重填下拉（没变不动它：不打扰正在看的人）
    s.lstStations = lstNow;                      // 20261007 ZJH 新列表
    // 20261007 ZJH 当前工位还在：留在它上面，画布不重载（导入新增工位、换型保留同名工位都走这里）
    if (!strCurrent.isEmpty() && lstNow.contains(strCurrent)) {                                     // 20261007 ZJH 当前工位还在
        s.strSelect = strCurrent;                // 20261007 ZJH 选原工位
        return s;                                // 20261007 ZJH 不重载
    }
    // 20261007 ZJH 当前工位没了（被删 / 换型换掉）或还没载过：换到第一个（没有工位就空），画布要按它重载——
    // 不重载就是「下拉说工位 A、画布画的是已经不存在的工位 B」
    s.strSelect = lstNow.isEmpty() ? QString() : lstNow.first();                                    // 20261007 ZJH 第一个（没有就空）
    s.bReload = !(strCurrent.isEmpty() && lstNow.isEmpty());   // 20261007 ZJH 从空到空：什么都不用做
    return s;                                    // 20261007 ZJH 交回
}

}  // namespace quartz::ui
