#pragma once
// 20260915 ZJH M8-T4（U-08）：关于框。一段可选中的纯文本 + 「复制」+「关闭」。复制是给报障用的：现场把这几行贴进工单，
// 比让他念一遍版本号靠谱
#include "AboutInfo.h"

#include <QDialog>

namespace quartz::ui {

// 20261031 ZJH 关于框：可选中的版本信息正文，加「复制」「关闭」两颗按钮
class AboutDialog : public QDialog {
    Q_OBJECT
public:
    explicit AboutDialog(const AboutInfo& info, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：按传入的版本信息摆好正文与按钮
};

}
