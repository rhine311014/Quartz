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

// 20261031 ZJH 三页引导的纯数据：每页标题与正文，文字走翻译
QVector<GuidePage> firstRunPages() {
    return {  // 20261031 ZJH 按顺序返回三页
        {QCoreApplication::translate("quartz::ui::FirstRunGuide", "① 选图像来源"),  // 20261031 ZJH 第一页：图从哪来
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

// 20261031 ZJH 构造：竖排摆步数、标题、正文、勾选框和按钮行，先显示第一页
FirstRunGuide::FirstRunGuide(QWidget* pParent) : QDialog(pParent), m_vecPages(firstRunPages()) {
    setWindowTitle(tr("欢迎使用 Quartz"));  // 20261031 ZJH 标题栏文字
    setModal(true);                     // 20261031 ZJH 模态：看完或跳过才回主界面
    resize(560, 300);                   // 20261031 ZJH 初始大小，够放下一页正文
    auto* pLayout = new QVBoxLayout(this);  // 20261031 ZJH 自上而下的竖排
    m_pStep = new QLabel(this);             // 20261031 ZJH 步数行
    m_pStep->setTextFormat(Qt::PlainText);  // 20261031 ZJH 纯文本显示
    pLayout->addWidget(m_pStep);            // 20261031 ZJH 步数放在最上面
    m_pTitle = new QLabel(this);            // 20261031 ZJH 标题行
    m_pTitle->setTextFormat(Qt::PlainText);     // 20261031 ZJH 纯文本显示
    // 20261028 ZJH P3-a（审核 V1）：原来 16 pt 粗，改报角色「标题」（令牌 14 pt 粗；字号五档里没有 16）
    applyFontRole(m_pTitle, FontRole::Title);   // 20261028 ZJH 标题档字号
    pLayout->addWidget(m_pTitle);               // 20261031 ZJH 标题放在步数下面
    m_pBody = new QLabel(this);                 // 20261031 ZJH 正文
    m_pBody->setTextFormat(Qt::PlainText);      // 20261031 ZJH 纯文本显示
    m_pBody->setWordWrap(true);                 // 20261031 ZJH 正文长，折行显示
    pLayout->addWidget(m_pBody, 1);             // 20261031 ZJH 正文占掉竖向的剩余空间
    m_pDontShow = new QCheckBox(tr("下次启动不再显示"), this);  // 20261031 ZJH 关框时勾着就记下首次运行已完成
    m_pDontShow->setChecked(true);                      // 20261031 ZJH 缺省勾着：大多数人看一次就够
    pLayout->addWidget(m_pDontShow);                    // 20261031 ZJH 勾选框放在正文下面
    auto* pButtons = new QHBoxLayout;                   // 20261031 ZJH 底部按钮行
    m_pPrev = new QPushButton(tr("上一步"), this);         // 20261031 ZJH 「上一步」
    m_pNext = new QPushButton(tr("下一步"), this);         // 20261031 ZJH 「下一步」，末页改成「完成」
    auto* pSkip = new QPushButton(tr("跳过"), this);      // 20261031 ZJH 「跳过」：直接收尾
    pButtons->addWidget(pSkip);  // 20261031 ZJH 「跳过」靠左
    pButtons->addStretch(1);     // 20261031 ZJH 弹簧把翻页按钮顶到右边
    pButtons->addWidget(m_pPrev);                       // 20261031 ZJH 「上一步」靠右
    pButtons->addWidget(m_pNext);                       // 20261031 ZJH 「下一步」在最右
    pLayout->addLayout(pButtons);                       // 20261031 ZJH 按钮行放到最下面
    connect(m_pPrev, &QPushButton::clicked, this, [this] { showPage(m_nPage - 1); });  // 20261031 ZJH 往前翻一页
    // 20261031 ZJH 「下一步」：末页时收尾，否则往后翻一页
    connect(m_pNext, &QPushButton::clicked, this, [this] {
        if (m_nPage + 1 >= m_vecPages.size()) accept(); else showPage(m_nPage + 1);    // 20261031 ZJH 已到末页就走收尾，否则翻下一页
    });
    connect(pSkip, &QPushButton::clicked, this, &FirstRunGuide::accept);   // 跳过也算看过：勾着「不再显示」就不再烦人
    showPage(0);  // 20261031 ZJH 起始显示第一页
}

// 20261031 ZJH 切页：把页号夹在有效范围内，刷新步数、标题、正文与按钮
void FirstRunGuide::showPage(int nIndex) {
    m_nPage = qBound(0, nIndex, static_cast<int>(m_vecPages.size()) - 1);  // 20261031 ZJH 夹到 0 与末页之间，防止越界
    const GuidePage& page = m_vecPages[m_nPage];  // 20261031 ZJH 取出这一页的内容
    m_pStep->setText(tr("第 %1 / %2 步").arg(m_nPage + 1).arg(m_vecPages.size()));  // 20261031 ZJH 「第 N / M 步」，页号从 1 起显示
    m_pTitle->setText(page.strTitle);             // 20261031 ZJH 本页标题
    m_pBody->setText(page.strBody);               // 20261031 ZJH 本页正文
    m_pPrev->setEnabled(m_nPage > 0);             // 20261031 ZJH 第一页没有上一步
    m_pNext->setText(m_nPage + 1 >= m_vecPages.size() ? tr("完成") : tr("下一步"));  // 20261031 ZJH 末页时「下一步」改叫「完成」
}

// 20261031 ZJH 启动时问要不要弹引导：设置里还没记过「首次运行已完成」才弹
bool FirstRunGuide::shouldShow() {
    return !AppSettings::firstRunDone();  // 20261031 ZJH 记过就不再弹
}

// 20261031 ZJH 收尾：勾着「不再显示」就记进设置，再按接受关框
void FirstRunGuide::accept() {
    if (m_pDontShow->isChecked()) AppSettings::setFirstRunDone(true);  // 20261031 ZJH 勾着才记，没勾下次启动还会弹
    QDialog::accept();  // 20261031 ZJH 交给基类按接受关框
}

}
