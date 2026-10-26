#pragma once
// ============================================================================
// 20261026 ZJH P2-t2：模板页图下沿的效果条（D-p「效果画在图上」）。照 TemplateEffect 的数画：
//   第一行：结论（找到绿 / 没找到红 / 比调之前差另标红）＋ 分数条（满格 = 1.0，黄线 = 最低分数）
//   第二行：角度刻度（−半宽..+半宽，蓝带 = 查找范围，针 = 这一件）＋ 信息（版本 / 点数 / 金字塔 / 耗时）
// 不做决策、不读文件：控制器算好 TemplateEffect，页面 setEffect 一下
// ============================================================================
#include "TemplateEffect.h"

#include <QWidget>

namespace quartz::ui {

class TemplateEffectBar : public QWidget {
    Q_OBJECT
public:
    explicit TemplateEffectBar(QWidget* pParent = nullptr);
    void setEffect(const TemplateEffect& e);           // 换内容（同样的不重画）
    const TemplateEffect& effect() const { return m_effect; }
    QString verdictText() const { return m_effect.strVerdict; }   // 用例看结论
    QString infoText() const { return m_effect.strInfo; }         // 用例看信息行
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* pEvent) override;

private:
    TemplateEffect m_effect;   // 20261026 ZJH 此刻画的
};

}   // namespace quartz::ui
