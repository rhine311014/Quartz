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

// 20261031 ZJH 模板页图下沿的效果条：只照 TemplateEffect 的数画两行，不做判断
class TemplateEffectBar : public QWidget {
    Q_OBJECT
public:
    explicit TemplateEffectBar(QWidget* pParent = nullptr);       // 20261031 ZJH 构造：缺省隐藏，有东西可说时才露出来
    void setEffect(const TemplateEffect& e);           // 换内容（同样的不重画）
    const TemplateEffect& effect() const { return m_effect; }     // 20261031 ZJH 此刻画的那份效果数据
    QString verdictText() const { return m_effect.strVerdict; }   // 用例看结论
    QString infoText() const { return m_effect.strInfo; }         // 用例看信息行
    QSize sizeHint() const override;  // 20261031 ZJH 建议尺寸：宽 480、高两行字加边距
    QSize minimumSizeHint() const override;                       // 20261031 ZJH 最小尺寸：宽 120，窄了字被截、悬停看全文

protected:
    void paintEvent(QPaintEvent* pEvent) override;                // 20261031 ZJH 画结论、信息、分数条和角度刻度

private:
    TemplateEffect m_effect;   // 20261026 ZJH 此刻画的
};

}   // namespace quartz::ui
