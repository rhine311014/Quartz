#pragma once
// ============================================================================
// 20261111 ZJH S3：模板页右栏的「更多」区部件——存 / 装模板包、标准形状、金字塔层次滑块。
// 只摆与转发（同 CavityPage 的做法）：不认识方案、不弹文件框；按钮的亮灭与悬停说明由页面喂 ExtrasView，点了发信号交页面转给 TemplateExtras。
// 不常用的三样收进一个可开合的区块（缺省收起：右栏别堆太长）；金字塔层次滑块在区块里，没模型 / 只有一层时灰着并说原因（滑块旁边的标签就是原因）。
// ============================================================================
#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;
class QPushButton;
class QSlider;

namespace quartz::ui {

// 20261111 ZJH 页面喂给部件的内容
struct ExtrasView {
    bool    bExportOk = false;        // 存模板包亮不亮
    QString strExportWhy;             // 不亮时的原因（悬停 + 下面的原因行）
    bool    bImportOk = false;        // 装模板包亮不亮
    QString strImportWhy;             // 不亮时的原因
    bool    bShapeOk = false;         // 标准形状亮不亮
    QString strShapeWhy;              // 不亮时的原因
    int     nLevels = 0;              // 线上模型的金字塔层数（不足两层 = 0：滑块灰着）
    QString strLevelWhy;              // nLevels 为 0 时的原因
    QVector<int> vecLevelPts;         // 各层轮廓的点数（下标 0 = 第 1 层；滑块旁边的说明用）
    bool    bBusy = false;            // 训练 / 回测在途：写类的三颗灰着
};

// 20261111 ZJH 「更多」区部件
class TemplateExtrasPanel : public QWidget {
    Q_OBJECT
public:
    explicit TemplateExtrasPanel(QWidget* pParent = nullptr);   // 20261111 ZJH 构造：开关 + 收起的区块（缺省收起）
    void setView(const ExtrasView& view);                       // 20261111 ZJH 喂内容：按钮亮灭 / 悬停、原因行、滑块上限与说明
    int level() const;                                          // 20261111 ZJH 滑块此刻的值（0 = 全部）
    void resetLevel();                                          // 20261111 ZJH 滑块拉回 0（不发信号：调用方自己处理画面）
    bool expanded() const { return m_bOpen; }                   // 20261111 ZJH 区块展开着没有

signals:
    void exportRequested();            // 20261111 ZJH 点了「存模板包…」
    void importRequested();            // 20261111 ZJH 点了「装模板包…」
    void standardShapeRequested();     // 20261111 ZJH 点了「标准形状…」
    void levelChanged(int nLevel);     // 20261111 ZJH 用户拖了金字塔层滑块（0 = 全部，n = 第 n 层）
    void expandedChanged(bool bOpen);  // 20261111 ZJH S3 修（评审 S1 / S3）：点开关展开 / 收起（页面据此懒读层次、收起时退出看层）

private:
    void syncOpen();                   // 20261111 ZJH 区块按展开状态露 / 藏、开关箭头跟着换
    void syncLevelLabel();             // 20261111 ZJH 滑块说明按此刻的层写

    QPushButton* m_pToggle = nullptr;       // 20261111 ZJH 开合开关
    QWidget*     m_pBody = nullptr;         // 20261111 ZJH 区块（展开时露）
    QPushButton* m_pBtnExport = nullptr;    // 20261111 ZJH 存模板包…
    QPushButton* m_pBtnImport = nullptr;    // 20261111 ZJH 装模板包…
    QPushButton* m_pBtnShape = nullptr;     // 20261111 ZJH 标准形状…
    QLabel*      m_pWhy = nullptr;          // 20261111 ZJH 原因行（灰着的按钮为什么灰）
    QLabel*      m_pLevelLabel = nullptr;   // 20261111 ZJH 金字塔层说明
    QSlider*     m_pLevelSlider = nullptr;  // 20261111 ZJH 金字塔层滑块（0 = 全部）
    bool         m_bOpen = false;           // 20261111 ZJH 区块展开着
    ExtrasView   m_view;                    // 20261111 ZJH 最近一次喂的内容（说明按它写）
};

}   // namespace quartz::ui
