#pragma once
// 20260913 ZJH H1 P2：图像视图工具条（缺口存档 U-02）。一条窄横栏：适配 / 1:1 / 十字线 / 测距 / 截图，
// 右侧一块只读读数区（坐标 + 原始灰度 + 缩放比 + 测距结果）。
//
// 为什么单独一个部件而不是把按钮塞进 GlImageView：视图要能被放进九宫格里当一格用（P3），
// 那时每格不该各带一条工具条；工具条属于"当前选中的那一个视图"，由容器决定挂在哪。
// 本类**不认识** GlImageView——它只发信号、收文本，接线由容器做（构造时传视图的是 attach 而不是构造参数，
// 见 attach()）。这样单元测试可以不带 GL 上下文就构造它。
//
// 本头文件含 QWidget 但不含任何 GL/HALCON 头：包含它的翻译单元不会被拖进 windows.h 的 far/near 坑。
#include <QString>
#include <QWidget>

class QLabel;
class QToolButton;

namespace quartz::ui {

class GlImageView;

class ViewToolBar : public QWidget {
    Q_OBJECT
public:
    explicit ViewToolBar(QWidget* pParent = nullptr);

    // 20260913 ZJH 把工具条接到一个视图上：按钮 → 视图的动作，视图的读数信号 → 本条右侧的文本。
    // 可以反复调（切换当前工位时换绑），旧连接会先断开。传 nullptr = 解绑并灰化
    void attach(GlImageView* pView);
    GlImageView* view() const { return m_pView; }

signals:
    void screenshotSaved(const QString& strPath);      // 截图成功，带落盘路径（容器可弹个提示）
    void screenshotFailed(const QString& strReason);

private slots:
    void onShoot();                                    // 截图按钮

private:
    void applyTheme();                                 // 主题令牌变化时重新上色
    void updateReadout();                              // 把三段文本拼进右侧标签

    GlImageView* m_pView = nullptr;
    QToolButton* m_pBtnFit = nullptr;
    QToolButton* m_pBtn1to1 = nullptr;
    QToolButton* m_pBtnCross = nullptr;                // 可勾选
    QToolButton* m_pBtnMeasure = nullptr;              // 可勾选
    QToolButton* m_pBtnShoot = nullptr;
    QLabel*      m_pLblReadout = nullptr;

    // 20260913 ZJH 读数分三段各自缓存、拼的时候再合起来：三个信号来的频率不同（坐标每次鼠标移动、
    // 缩放比只在缩放时、测距只在点完时），不分开存的话后来的那条会把另外两条抹掉
    QString m_strPos;                                  // 坐标 + 灰度
    QString m_strZoom;                                 // 缩放比
    QString m_strMeasure;                              // 测距结果
};

}
