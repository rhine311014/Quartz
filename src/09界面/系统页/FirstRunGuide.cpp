// 20260916 ZJH M8-T5：见 FirstRunGuide.h 头注
#include "FirstRunGuide.h"
#include "AppSettings.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-a / i（审核 V1 V10）：字号角色、刻度令牌

#include <QCheckBox>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

QVector<GuidePage> firstRunPages() {
    return {
        {QCoreApplication::translate("quartz::ui::FirstRunGuide", "① 选图像来源"),
         QCoreApplication::translate("quartz::ui::FirstRunGuide", "顶栏点「调机」，工具流程区的「图像源 · 图集」页告诉你图从哪来：真相机由方案里的相机段决定；没接相机时可以用一个图片文件夹回放。\n"
                        "想批量看一批图：「系统设置」里指定图集目录，调机态的图集面板能逐张翻、整批跑。")},
        {QCoreApplication::translate("quartz::ui::FirstRunGuide", "② 选目的，加工具"),
         // 20260930 ZJH 订正：「编辑流程」按钮 09-22 窗口收敛后已收掉，流程编辑区就常驻在调机态中间下半（09-30 改版）
         QCoreApplication::translate("quartz::ui::FirstRunGuide", "调机态中间下半就是流程画布，编辑区顶栏的「添加工具…」按目的选：有没有 / 在哪里 / 多大 / 有没有缺陷 / 读码 / 读字…\n"
                        "不知道该加什么：在目的那一栏点「按这个目的生成骨架」，一键搭出「图像源 → 位置修正 → … → 判定」这条链，再逐个调参。")},
        {QCoreApplication::translate("quartz::ui::FirstRunGuide", "③ 试跑，看结果"),
         // 20260930 ZJH P2：生产态也能直接开「模板设置」（顶栏按钮，或左栏双击节点）
         QCoreApplication::translate("quartz::ui::FirstRunGuide", "顶栏「启动」让产线跑起来，右栏判定块与检查项表随件刷新；SPC 图看趋势。\n"
                        "调参时开「模板设置」：改一个参数停手半秒就自动「运行到此」，图上立刻看到效果。生产态里工程师还能双击检查项直接改上下限，"
                        "或在左栏双击节点直接改模板（改动当场生效，「取消」退回）。")},
    };
}

FirstRunGuide::FirstRunGuide(QWidget* pParent) : QDialog(pParent), m_vecPages(firstRunPages()) {
    setWindowTitle(tr("欢迎使用 Quartz"));
    setModal(true);
    resize(560, 300);
    auto* pLayout = new QVBoxLayout(this);
    m_pStep = new QLabel(this);
    m_pStep->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pStep);
    m_pTitle = new QLabel(this);
    m_pTitle->setTextFormat(Qt::PlainText);
    // 20261028 ZJH P3-a（审核 V1）：原来 16 pt 粗，改报角色「标题」（令牌 14 pt 粗；字号五档里没有 16）
    applyFontRole(m_pTitle, FontRole::Title);   // 20261028 ZJH 标题档字号
    pLayout->addWidget(m_pTitle);
    m_pBody = new QLabel(this);
    m_pBody->setTextFormat(Qt::PlainText);
    m_pBody->setWordWrap(true);
    pLayout->addWidget(m_pBody, 1);
    m_pDontShow = new QCheckBox(tr("下次启动不再显示"), this);
    m_pDontShow->setChecked(true);
    pLayout->addWidget(m_pDontShow);
    auto* pButtons = new QHBoxLayout;
    m_pPrev = new QPushButton(tr("上一步"), this);
    m_pNext = new QPushButton(tr("下一步"), this);
    auto* pSkip = new QPushButton(tr("跳过"), this);
    pButtons->addWidget(pSkip);
    pButtons->addStretch(1);
    pButtons->addWidget(m_pPrev);
    pButtons->addWidget(m_pNext);
    pLayout->addLayout(pButtons);
    connect(m_pPrev, &QPushButton::clicked, this, [this] { showPage(m_nPage - 1); });
    connect(m_pNext, &QPushButton::clicked, this, [this] {
        if (m_nPage + 1 >= m_vecPages.size()) accept(); else showPage(m_nPage + 1);
    });
    connect(pSkip, &QPushButton::clicked, this, &FirstRunGuide::accept);   // 跳过也算看过：勾着「不再显示」就不再烦人
    showPage(0);
}

void FirstRunGuide::showPage(int nIndex) {
    m_nPage = qBound(0, nIndex, static_cast<int>(m_vecPages.size()) - 1);
    const GuidePage& page = m_vecPages[m_nPage];
    m_pStep->setText(tr("第 %1 / %2 步").arg(m_nPage + 1).arg(m_vecPages.size()));
    m_pTitle->setText(page.strTitle);
    m_pBody->setText(page.strBody);
    m_pPrev->setEnabled(m_nPage > 0);
    m_pNext->setText(m_nPage + 1 >= m_vecPages.size() ? tr("完成") : tr("下一步"));
}

bool FirstRunGuide::shouldShow() {
    return !AppSettings::firstRunDone();
}

void FirstRunGuide::accept() {
    if (m_pDontShow->isChecked()) AppSettings::setFirstRunDone(true);
    QDialog::accept();
}

}
