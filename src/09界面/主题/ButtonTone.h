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

enum class ButtonTone { Normal, Primary, Warn };

inline void setButtonTone(QAbstractButton* pBtn, ButtonTone tone) {
    if (!pBtn) return;
    // 两个属性都显式写：上一次的语气不能残留（Warn → Primary 时 tone 属性要清掉）
    pBtn->setProperty("primary", tone == ButtonTone::Primary);
    pBtn->setProperty("tone", tone == ButtonTone::Warn ? QStringLiteral("warn") : QString());
    // 属性选择器只在控件重新走一遍样式匹配时才生效
    pBtn->style()->unpolish(pBtn);
    pBtn->style()->polish(pBtn);
    pBtn->update();
}

}
