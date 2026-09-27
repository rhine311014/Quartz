#pragma once
#include "CheckItem.h"
#include <QString>
#include <QVector>

namespace quartz::ui {

enum class CheckRowState { Ok, Ng, Missing };

// 20260906 ZJH 检查项表的一行（U1 设计 §5）：五列文本 + 行状态，纯数据，表格控件只负责上色
struct CheckItemRow {
    QString strIndex, strName, strValue, strRange, strVerdict;
    CheckRowState state = CheckRowState::Ok;
    // 20260915 ZJH M8-T2（U-17）：这一行对应 checkItemRows 输入表里的第几项（按过滤前的原始下标）。表格双击某行
    // 要找回那条检查项去改上下限——按行号回查不行，节点过滤会让行号与原始下标错开。失败节点行是 -1：没有检查项可改
    int nItemIndex = -1;
};

// nodeFilter 空 = 全部；序号从 1 起；值 NaN → strValue "—" 且 Missing；±1e9 视为不限：范围显示「≥min」「≤max」「—」
QVector<CheckItemRow> checkItemRows(const QVector<quartz::abi::CheckItem>& vecItems, const QString& strNodeFilter);
QString formatRange(double dMin, double dMax, const QString& strUnit);   // 20260906 ZJH 单独暴露便于测试与复用

// 20260914 ZJH M0-T2（缺口存档 U-07）：一个节点这一轮的失败原因。
// 刻意**不**直接吃 vision::NodeBrief——本文件是纯格式化层，只认 abi 的检查项，
// 把内核的显示包类型拖进来会让它跟着内核头文件一起变动；调用方摘两个字符串出来即可
struct NodeError {
    QString strNode;
    QString strError;
    // 20260927 ZJH ④ J1 / J3：这一行不是「节点跑失败了」，而是「本件没有判」（判定停用、一个判定都没参与）。
    // 判定列写「未判」不写「失败」——判定节点根本没跑，说它失败会让人去查一个没毛病的算子
    bool    bNotJudged = false;
};

// 20260914 ZJH 把失败节点变成接在检查项之后的几行。nFirstIndex 是起始序号（调用方传"检查项行数 + 1"，
// 两段序号连续不重号）；strNodeFilter 空 = 全部；**原因为空的节点不出行**（正常跑完的节点占一行没有信息量）。
//
// 列的分派（这是被表格布局逼出来的，不是随便定的）：「节点名：原因」**合并进第 1 列**，实测与合格范围
// 都给破折号。第 1 列是 CheckItemTable 里唯一 Stretch 的一列，文字放不下会自动省略号收尾；其余四列都是
// ResizeToContents 且表格的横向滚动条是**永久关闭**的，把长度不可控的原因摆进那些列，列宽会被撑到上千像素，
// 把右边的「合格范围」「判定」整个挤出可视区——操作员看到一行红底却看不见判定，比看不到原因更糟。
// 完整原因由调用方挂成该行的 tooltip，省略号截掉的部分鼠标一停就能看全。
//
// 判定列写「失败」而不是「NG」——NG 是"量出来了但超差"，失败是"根本没量出来"，现场处理方式完全不同
QVector<CheckItemRow> nodeErrorRows(const QVector<NodeError>& vecErrors, const QString& strNodeFilter, int nFirstIndex);

}
