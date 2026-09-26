#pragma once
// 20260926 ZJH B7 后半：「写入其它配方」窗——上半勾目标配方（同一流程、非正在跑的那份），下半是预览
// （每份写几项、old → new、钳位说明、跳过的与原因），看清楚了再点「写入」。写盘与审计走 RecipePush::writePush
#include "RecipePush.h"

#include <QDialog>
#include <QString>
#include <QVector>

class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace quartz::ui {

// 20260926 ZJH 一个可写的目标配方
struct PushTarget {
    QString strName;   // 显示名（配方管理里那一行）
    QString strPath;   // 绝对路径（.recipe.json）
};

class RecipePushDialog : public QDialog {
public:
    RecipePushDialog(const QVector<PushItem>& vecItems, const QVector<PushTarget>& vecTargets,
                     const vision::ToolRegistry& registry, QWidget* pParent = nullptr);
    int writtenCount() const { return m_nWritten; }   // 「写入」之后：真写了几份配方

private:
    void refreshPreview();   // 按勾选的目标现读文件、规划、显示
    void onWrite();          // 逐份：重读 → 规划 → 备份 → 存 → 审计；汇总结果

    QVector<PushItem>            m_vecItems;
    QVector<PushTarget>          m_vecTargets;
    const vision::ToolRegistry&  m_registry;
    int                          m_nWritten = 0;
    QListWidget*                 m_pTargets = nullptr;
    QPlainTextEdit*              m_pPreview = nullptr;
    QPushButton*                 m_pBtnWrite = nullptr;
};

}
