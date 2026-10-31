#pragma once
// 20260925 ZJH B4（阿丘 qjblgl.png：保存一律主色实心、取消一律灰）：**按钮的语气**集中一处设。
//
// 原先主色蓝同时表示三种意思：生产/调机的选中段、「应用到运行」、单帧/预览。预览会**停检**，
// 却和一个普通的选中段长得一样；各处还各自 setProperty + unpolish/polish 三行抄一遍。
// 三档：
//   Normal  —— 普通按钮
//   Primary —— 这个窗里「要做的那件事」（确定、应用到运行、选中的段）：主色实心白字
//   Warn    —— 异常态，现在不是在正常检测（预览停检）：琥珀实心深字
// 对话框里的缺省按钮（QDialogButtonBox 的「确定」、消息框的缺省键）由样式表 `QDialog QPushButton:default`
// 统一上主色，不用每个对话框单独调；非对话框里的（节点设置窗口底栏的「确定」）才需要调本函数
#include <QAbstractButton>
#include <QStyle>

namespace quartz::ui {

// 20261028 ZJH P3-a（审核 V9 / V7）：再加三档——
//   Danger —— 删除、清空、退出这类不可轻点的：红描边红字，悬停红底白字
//   Go     —— 产线「启动」：OK 绿实心白字
//   Stop   —— 产线「停止」：NG 红实心白字
enum class ButtonTone { Normal, Primary, Warn, Danger, Go, Stop };

// 20261028 ZJH 语气 → 样式表 tone 属性值（Normal / Primary 不占 tone：主色走 primary 属性，老规则不动）。纯函数，测试直接调
inline QString buttonToneName(ButtonTone tone) {
    switch (tone) {   // 20261028 ZJH 按语气分派
    case ButtonTone::Warn:   return QStringLiteral("warn");     // 20261028 ZJH 琥珀：预览停检
    case ButtonTone::Danger: return QStringLiteral("danger");   // 20261028 ZJH 危险：删除 / 清空 / 退出
    case ButtonTone::Go:     return QStringLiteral("go");       // 20261028 ZJH 启动
    case ButtonTone::Stop:   return QStringLiteral("stop");     // 20261028 ZJH 停止
    default:                 return QString();                  // 20261028 ZJH 普通 / 主色：tone 清空
    }
}

// 20261031 ZJH 给按钮套一种语气：写 primary 与 tone 两个动态属性，再让样式表重新匹配
inline void setButtonTone(QAbstractButton* pBtn, ButtonTone tone) {
    if (!pBtn) return;  // 20261031 ZJH 空指针直接不处理
    // 两个属性都显式写：上一次的语气不能残留（Warn → Primary 时 tone 属性要清掉）
    pBtn->setProperty("primary", tone == ButtonTone::Primary);
    pBtn->setProperty("tone", buttonToneName(tone));   // 20261028 ZJH P3-a：名字表收在 buttonToneName
    // 属性选择器只在控件重新走一遍样式匹配时才生效
    pBtn->style()->unpolish(pBtn);
    pBtn->style()->polish(pBtn);                       // 20261031 ZJH 重新套一遍样式，新属性才命中选择器
    pBtn->update();  // 20261031 ZJH 请求重画，立刻显出新配色
}

}
