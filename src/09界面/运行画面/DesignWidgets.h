#pragma once
// 20261019 ZJH Q14a 操作员界面设计器（设计 R4 / R8）新加的两种样式控件：标签（一段静态文字）、矩形（底框 / 分区）。
// 运行画面与设计页预览用同一个类（设计页里它就是真控件，所见即所得）。属性键与 UiCatalog 里的规格一致：
//   标签 text / fontPt / bold / color / align / background；矩形 fill / border / borderPx / radiusPx。
// 颜色空 = 跟主题（主题切换时重画）。自画不用 QLabel：标签的字要按控件宽省略、背景可透明，矩形要圆角 + 边框，QSS 做不干净。
#include <QString>
#include <QVariantMap>
#include <QWidget>

namespace quartz::ui {

// 20261031 ZJH 标签控件：自画一段文字，可连开放项显示实时值
class LabelWidget : public QWidget {
    Q_OBJECT
public:
    explicit LabelWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建标签（接主题重画）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH 按属性重配并重画
    QString text() const { return m_strText; }   // 20261019 ZJH 此刻的文字（用例核对）
    // 20261019 ZJH Q14c（设计 R6）：连了开放项（空 = 静态文字）。连了时文字由运行画面交（setExposeText）；交之前与设计页预览显示「〈名字〉」
    QString exposeName() const { return m_strExpose; }
    int decimals() const { return m_nDecimals; }   // 20261019 ZJH Q14c：小数位数（0–8）
    void setExposeText(const QString& strText, const QString& strTip);   // 20261019 ZJH Q14c：交此刻的值文字与悬停（没变不重画）

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 20261019 ZJH 背景（有就填）+ 按宽省略的文字

private:
    QString m_strText;              // 20261019 ZJH 显示的文字（用户填的；Q14g：运行画面交进来的已套过译文）
    int     m_nFontPt = 12;         // 20261019 ZJH 字号
    bool    m_bBold = false;        // 20261019 ZJH 加粗
    QString m_strColor;             // 20261019 ZJH 文字色（空 = 主题文字色）
    QString m_strBg;                // 20261019 ZJH 背景色（空 = 透明）
    Qt::Alignment m_align = Qt::AlignLeft | Qt::AlignVCenter;   // 20261019 ZJH 水平对齐（竖直一律居中）
    QString m_strExpose;            // 20261019 ZJH Q14c：连的开放项名（空 = 静态文字）
    int     m_nDecimals = 3;        // 20261019 ZJH Q14c：小数位数
};

// 20261031 ZJH 矩形控件：自画圆角底框，用作分区背景
class RectWidget : public QWidget {
    Q_OBJECT
public:
    explicit RectWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 建矩形（接主题重画）
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH 按属性重配并重画

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 20261019 ZJH 圆角矩形：填充 + 边框

private:
    QString m_strFill;      // 20261019 ZJH 填充色（空 = 主题面板色）
    QString m_strBorder;    // 20261019 ZJH 边框色（空 = 主题边框色）
    int     m_nBorderPx = 1;   // 20261019 ZJH 边框宽（0 = 不画边框）
    int     m_nRadiusPx = 6;   // 20261019 ZJH 圆角
};

}
