#pragma once
// ============================================================================
// 20261111 ZJH S3（节点设置窗口整窗退役，第三段）：模板页补齐——把原来只有「节点设置」窗口里建模页（ModelPage）与模板浏览窗（TemplatePane）才有的
// 几样功能搬进主界面的模板页：
//   · 存 / 装模板包（TemplateBundle）  · 标准形状建模（StandardShape）  · 模型区体检（ModelHealth）
//   · 自动建议模型区（ModelSuggest）    · 金字塔层次（TemplateArtifacts::loadModelContoursByLevel）
// 分层与原窗口一致：判据全在上面这几个纯函数模块（有各自用例）；本类做「判能不能做 + 派工 + 写回」，窗口那头的宿主逻辑（NodeSetupWindow::onExportTemplate /
// onImportTemplate / onStandardShape / onModelSuggest / refreshModelPage 的体检 / refreshTemplatePane 的逐层轮廓）逐项照搬：
//   · 装模板包 = 把包读成内存里的内容（TemplateBundle::readTemplateBundle，不写任何文件）→ 放进这一条的草稿并换图（控制器的 installBundle）→ 走页面自己的训练
//     （候选 → 回测 → 版本；资产按带版本号的新名落盘，不覆盖任何现有文件，撤销回得去）。不再走会原地覆盖资产的 importTemplate（20261111 评审 B1，裁定 1「R1」）；
//   · 标准形状 = 合成图当训练图（控制器的 useGeneratedImage）+ 模型框进草稿 + 走页面自己的训练（候选 → 回测 → 版本 → 一步训练撤销），
//     不为它另开一条建模通路（与窗口「合成图当工作图、剩下走既有训练链」同一个理由）；
//   · 自动建议 = 把建议的框放进草稿（同手拖一个框：已改未训练、可撤销、训练才生效），建议不出来只说原因、不动画面；
//   · 体检、逐层轮廓是只读的：按「眼前这张图 + 模型框」「线上模型文件」现算并按键缓存。
// 持有者是 TemplatePageController（建在它的构造里、随它销毁）；页面读 *Capable 决定按钮亮灭与悬停，点按钮时调对应动作。
// ============================================================================
#include "ModelHealth.h"      // ModelHealth（节点设置/）
#include "Overlay.h"          // abi::OverlayItem（逐层轮廓）
#include "StandardShape.h"    // StandardShapeSpec（节点设置/）

#include <HalconCpp.h>
#include <QObject>
#include <QString>
#include <QVector>

namespace quartz::ui {

class TemplatePageController;
struct TemplateEntry;

// 20261111 ZJH 模板页的「更多」会话：模板包、标准形状、体检、自动建议、金字塔层
class TemplateExtras : public QObject {
    Q_OBJECT
public:
    explicit TemplateExtras(TemplatePageController* pCtl);   // 20261111 ZJH 构造：pCtl 是持有者
    ~TemplateExtras() override;                              // 20261111 ZJH 析构：成员（HALCON 对象、容器）自己收

    // ---- 模板包（存 / 装）----
    bool exportCapable(QString* pWhy) const;   // 20261111 ZJH 选中的这一条能不能存模板包（单份 / 多模板的某一份都能；不能时 *pWhy 说原因，按钮灰着并带这句悬停）
    bool importCapable(QString* pWhy) const;   // 20261111 ZJH 能不能装模板包（模板类、不忙、不是现场改模板；不能时说原因）
    bool exportBundle();                       // 20261111 ZJH 存：问文件框（钩子）选文件夹 → exportTemplate / exportTemplateItem → 提示；不写方案。草稿里有没训练的改动时提示「存的是线上那一份」
    bool importBundle();                       // 20261111 ZJH 装：先过权限与工位闸，停防抖重训，问文件框选文件夹 → 读包 → 草稿 + 换图 → 自动训练；训练被拒 / 回测不过时图与草稿留着、说原因
    // 20261111 ZJH 装包留在右栏的一行警告（包里这个工具不认 / 这一份用不上的参数被跳过了）：直到换条目或下一次装包 / 标准形状；没有交回空
    QString importWarning() const;
    void clearWarning();   // 20261111 ZJH S3c：清掉装包留下的右栏警告（换条目 / 撤销 / 换方案 / 下一次装包 / 标准形状时）

    // ---- 标准形状 ----
    bool shapeCapable(QString* pWhy) const;                    // 20261111 ZJH 能不能做标准形状（模板类、不忙、不是现场改模板；不能时说原因）
    bool applyStandardShape(const StandardShapeSpec& spec);    // 20261111 ZJH 合成标准形状图当训练图、框进草稿、开训练；没开成（没权限 / 工位闸 / 合成失败 / 在忙）交回假并说原因

    // ---- 模型区体检（只读）----
    bool healthShown() const;       // 20261111 ZJH 体检该不该露：模板类、有图、模型框已经框过（没框过时量的是缺省框，判词与用户要框的那一块无关——同窗口）
    ModelHealth health() const;     // 20261111 ZJH 眼前这张图上模型框的体检（按「图换代号 + 条目 + 框」缓存；露不了交回 bValid 假）

    // ---- 自动建议模型区 ----
    bool suggestCapable(QString* pWhy) const;   // 20261111 ZJH 能不能建议（模板类有模型框键、有图、不忙；不能时说原因）
    bool suggestBox();                          // 20261111 ZJH 在眼前这张图上猜一个框放进草稿（一步可撤销）；猜不出只说原因、不动画面

    // ---- 金字塔层次（只读）----
    // 20261111 ZJH 线上模型一共几层（读 <stem>.gshm；没有模型 / 读不出 / 只有一层交回 0 并把原因写进 *pWhy）。按文件戳缓存：不是每拖一格读一次
    int levelCount(QString* pWhy) const;
    QVector<abi::OverlayItem> levelContours(int nLevel) const;   // 20261111 ZJH 第 nLevel 层（1 起）的轮廓折线（节点名已填，预览条按它过滤）；越界给空
    HalconCpp::HImage levelBaseImage() const;                    // 20261111 ZJH 看层次时垫底的图 = 线上模型的参考图（读不出给未初始化的图）
    int levelPointCount(int nLevel) const;                       // 20261111 ZJH 第 nLevel 层轮廓的点数合计（滑块旁边的说明用）
    void releaseLevelBase();                                     // 20261111 S3 修（评审 S3）：离开看层 / 收起「更多」区时放掉垫底的参考图（20 MP 的图不常驻）

private:
    void say(const QString& strText, int nLevel) const;   // 20261111 ZJH 提示一句（控制器的提示行，转给宿主底栏；级别 0 普通 1 成功 2 警告 3 错误）
    void ensureLevels() const;                            // 20261111 ZJH 按线上模型文件戳刷新逐层轮廓缓存
    QString bundleStartDir() const;                       // 20261111 ZJH 文件框起始目录：recipes/templates（存时再接节点名）

    TemplatePageController*              m_pCtl = nullptr;   // 20261111 ZJH 持有者（读方案、条目、钩子、图，写撤销登记）
    QString                              m_strWarn;          // 20261111 S3 修：装包留下的警告（importWarning）
    QString                              m_strWarnKey;       // 20261111 S3 修：那条警告属于哪一条条目
    // ---- 缓存（const 方法里要写，所以 mutable）----
    mutable QString                      m_strHealthKey;     // 20261111 ZJH 体检缓存的键（图换代号 | 条目键 | 框）
    mutable ModelHealth                  m_health;           // 20261111 ZJH 缓存的体检
    mutable bool                         m_bLevelInit = false;   // 20261111 ZJH 逐层轮廓缓存算过一次了（「没有模型」这个结论也要缓存）
    mutable QString                      m_strLevelKey;      // 20261111 ZJH 逐层轮廓缓存的键（主干名 | 模型文件大小 | 修改时刻）
    mutable QString                      m_strLevelWhy;      // 20261111 ZJH 读不出逐层轮廓的原因
    mutable QVector<QVector<abi::OverlayItem>> m_vecLevels;  // 20261111 ZJH 缓存的逐层轮廓（下标 0 = 第 1 层）
    mutable QString                      m_strBasePath;      // 20261111 ZJH 垫底图缓存的路径
    mutable HalconCpp::HImage            m_hoBase;           // 20261111 ZJH 缓存的垫底图
};

}   // namespace quartz::ui
