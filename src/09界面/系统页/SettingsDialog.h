#pragma once
// 20260909 ZJH 系统设置对话框（S3 系统页的第一块落点）：目前只有「启动后自动运行工位」一项。做成对话框而不是顶栏
// 上的勾选按钮，是为了以后设置项增多时有地方放，且不让顶栏再挤一个与"看画面"无关的控件。对话框只读写
// AppSettings，不认识装配器——改动下次启动生效，本次运行不动产线（避免"改个开关产线就停"的意外）
#include <QDialog>
#include <functional>   // 20260915 ZJH M8-T1
class QLabel;
class QPushButton;
class QSpinBox;   // 20260925 ZJH B6
class QCheckBox;
class QComboBox;   // 20260929 ZJH P6a
namespace quartz::ui {
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit SettingsDialog(QWidget* pParent = nullptr);
    // 20260915 ZJH M8-T1：「用户管理…」入口由组合根注入（它认识 UserStore 与文件路径）；没注入就不显示这颗按钮
    void setUserManagerFn(std::function<void()> fn);
    // 20260916 ZJH M8-T5（O-15）：「查看日志…」开日志查看器；「导出诊断包…」由组合根做（它认识日志/崩溃/方案路径），
    // 返回导出的 zip 或目录路径（空串 = 失败，原因在 pErr）。两个都由组合根注入，没注入就不显示
    void setLogViewerFn(std::function<void()> fn);
    void setDiagExportFn(std::function<QString(QString* pErr)> fn);
    // 20260927 ZJH ① 结果落库与按条件存图：「存储与存图…」入口由组合根注入（它认识落盘出口与配置文件）；没注入就不显示
    void setStorageFn(std::function<void()> fn);
protected:
    void accept() override;   // 确定：写 AppSettings 后关闭
private:
    QPushButton*          m_pBtnUsers = nullptr;   // 20260915 ZJH M8-T1
    std::function<void()> m_fnUsers;
    QPushButton*          m_pBtnStorage = nullptr;   // 20260927 ZJH ① 存储与存图
    std::function<void()> m_fnStorage;
    QPushButton*          m_pBtnLogs = nullptr;      // 20260916 ZJH M8-T5
    QPushButton*          m_pBtnDiag = nullptr;
    QPushButton*          m_pBtnOpenDiag = nullptr;  // 导出成功后出现：打开所在文件夹
    QLabel*               m_pDiagResult = nullptr;
    std::function<void()> m_fnLogs;
    std::function<QString(QString*)> m_fnDiag;
    QString               m_strDiagPath;
    QCheckBox* m_pChkAutoStart = nullptr;
    QCheckBox* m_pChkAutoRun   = nullptr;   // 20260914 ZJH M1-T4（D3）：改参后自动运行到此
    QCheckBox* m_pChkIdle      = nullptr;   // 20260925 ZJH B6：闲置自动退回操作员
    QSpinBox*  m_pSpinIdle     = nullptr;   // 20260925 ZJH B6：闲置多少分钟
    QComboBox* m_pComboLang    = nullptr;   // 20260929 ZJH P6a：界面语言（重启生效）
};
}
