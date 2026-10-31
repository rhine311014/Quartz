#pragma once
// 20260926 ZJH B7 后半：「写入其它配方」——上半勾目标配方（同一流程、非正在跑的那份），下半是预览
// （每份写几项、old → new、钳位说明、跳过的与原因），看清楚了再点「写入」。写盘与审计走 RecipePush::writePush。
// 20261027 ZJH P2-h1（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：由对话框改成配方管理页右栏里的一块；
// 结果写在块里（原来又弹一个结果框，第 5 级）
#include "RecipePush.h"

#include <QString>
#include <QVector>
#include <QWidget>
#include <functional>

class QLabel;  // 20261031 ZJH 前置声明：表头与结果
class QListWidget;  // 20261031 ZJH 前置声明：目标配方清单
class QPlainTextEdit;  // 20261031 ZJH 前置声明：预览文本
class QPushButton;     // 20261031 ZJH 前置声明：「写入」与「回到对比」按钮

namespace quartz::ui {

// 20260926 ZJH 一个可写的目标配方
struct PushTarget {
    QString strName;   // 显示名（配方管理里那一行）
    QString strPath;   // 绝对路径（.recipe.json）
};

// 20261031 ZJH 配方管理页右栏的「写入其它配方」块：勾目标、看预览、再写
class RecipePushPanel : public QWidget {
    Q_OBJECT
public:
    RecipePushPanel(const vision::ToolRegistry& registry, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：持算子注册表引用，规划时按规格钳位
    // 20261027 ZJH 换一批要推的参数与目标（目标缺省全勾）
    void setPush(const QVector<PushItem>& vecItems, const QVector<PushTarget>& vecTargets);
    // 20261027 ZJH P2-h1 评审 2：此刻正在跑的配方文件（写之前再核：页开着时可能换过型，正在跑的那份写盘会被内存那份存盘盖掉）
    void setRunningPathFn(std::function<QString()> fn) { m_fnRunningPath = std::move(fn); }
    static constexpr int kArmMs = 400;   // 20261027 ZJH P2-h1 评审 1：换进来之后「写入」多久才能点（双击「写入其它配方…」的第二下不落到它上面）
    int writtenCount() const { return m_nWritten; }   // 「写入」之后：真写了几份配方
    // 20260926 ZJH P3 复查 R14：「写入」之后真写了几处参数（各份 vecChanges 之和，= 审计条数）
    int changedCount() const { return m_nChanged; }
    QString resultText() const;                       // 20261027 ZJH 用例口子：结果那一段
    QListWidget* targetList() const { return m_pTargets; }   // 20261027 ZJH 用例口子
    QPushButton* writeButton() const { return m_pBtnWrite; }  // 20261027 ZJH 用例口子
    QPushButton* backButton() const { return m_pBtnBack; }   // 20261027 ZJH 用例口子

signals:
    void written(int nFiles, int nChanges);   // 20261027 ZJH 写完一次（宿主在底栏说一句）
    void backRequested();                     // 20261027 ZJH 点了「‹ 回到对比」

private:
    void refreshPreview();   // 按勾选的目标现读文件、规划、显示
    void onWrite();          // 逐份：重读 → 规划 → 备份 → 存 → 审计；汇总结果写在块里

    QVector<PushItem>            m_vecItems;  // 20261031 ZJH 要推的参数项
    QVector<PushTarget>          m_vecTargets;     // 20261031 ZJH 可写的目标配方
    const vision::ToolRegistry&  m_registry;       // 20261031 ZJH 算子注册表引用：规划时查参数规格
    int                          m_nWritten = 0;   // 20261031 ZJH 「写入」之后真写了几份配方
    int                          m_nChanged = 0;   // 20260926 ZJH R14：写成的各份 vecChanges 之和
    bool                         m_bArmed = true;  // 20261027 ZJH 评审 1：「写入」可以点了（setPush 后 kArmMs 才置真）
    quint64                      m_nArmGen = 0;    // 20261027 ZJH 第几次 setPush（旧的定时器不认）
    std::function<QString()>     m_fnRunningPath;  // 20261027 ZJH 评审 2
    QLabel*                      m_pHead = nullptr;     // 20261031 ZJH 表头：推几项、往哪推
    QListWidget*                 m_pTargets = nullptr;  // 20261031 ZJH 目标配方清单，可勾选
    QPlainTextEdit*              m_pPreview = nullptr;  // 20261031 ZJH 预览：每份写几项、old → new、跳过的与原因
    QLabel*                      m_pResult = nullptr;   // 20261027 ZJH 写完的结果
    QPushButton*                 m_pBtnWrite = nullptr;  // 20261031 ZJH 「写入」按钮
    QPushButton*                 m_pBtnBack = nullptr;   // 20261031 ZJH 「‹ 回到对比」按钮
};

}
