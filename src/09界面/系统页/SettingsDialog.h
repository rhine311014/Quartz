#pragma once
// 20260909 ZJH 系统设置对话框（S3 系统页的第一块落点）：目前只有「启动后自动运行工位」一项。做成对话框而不是顶栏
// 上的勾选按钮，是为了以后设置项增多时有地方放，且不让顶栏再挤一个与"看画面"无关的控件。对话框只读写
// AppSettings，不认识装配器——改动下次启动生效，本次运行不动产线（避免"改个开关产线就停"的意外）
#include <QDialog>
#include <functional>   // 20260915 ZJH M8-T1
class QPushButton;
class QCheckBox;
namespace quartz::ui {
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* pParent = nullptr);
    // 20260915 ZJH M8-T1：「用户管理…」入口由组合根注入（它认识 UserStore 与文件路径）；没注入就不显示这颗按钮
    void setUserManagerFn(std::function<void()> fn);
protected:
    void accept() override;   // 确定：写 AppSettings 后关闭
private:
    QPushButton*          m_pBtnUsers = nullptr;   // 20260915 ZJH M8-T1
    std::function<void()> m_fnUsers;
    QCheckBox* m_pChkAutoStart = nullptr;
    QCheckBox* m_pChkAutoRun   = nullptr;   // 20260914 ZJH M1-T4（D3）：改参后自动运行到此
};
}
