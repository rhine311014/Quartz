#pragma once
// 20260907 ZJH U1-b Task 4（简报 §Step 2）：图标圆点，从 RailBar.cpp 里的文件内 static dotIcon() 抽成头文件，
// 供 RailBar（工位/节点状态点）与 ToolBox（工具箱二级项的类别色点）共用——两处画的是同一种「12×12 逻辑像素
// 实心圆」图标，只是颜色语义不同（运行状态色 vs 工具类别色），不该各自维护一份画法。函数体与既有理由原样
// 保留，只把「.cpp 里的 static 自由函数」改成「头文件 inline 函数」：inline 函数在多个 .cpp 里被 ODR 合并成
// 同一份定义，函数内 static QHash 缓存因此是全程序唯一一份——RailBar 与 ToolBox 两处即使颜色取值表完全不
// 重叠，缓存依旧各自生效（只是多存几条，互不影响），不会因为搬进头文件而失效或变成各 TU 一份互不可见
// 20261028 ZJH P3-z 订正：ToolBox 的类别色点已换成类别行的彩底方块图标（Icons.h 的 themedTileIcon），不再用这里；
// 流程清单（FlowListView）的类别色点改用这里（原来自己画 1× 位图，高分屏发糊，审核 V15）
// 20261104 ZJH S2：流程清单的行改由代理画成小卡片（状态点自己画），已不用这里
#include <QColor>
#include <QHash>
#include <QIcon>
#include <QPainter>
#include <QPair>
#include <QPixmap>

namespace quartz::ui {

// 20260907 ZJH T5 终审 Ruling 9（A）：圆点从「●」文字前缀改画 Qt::DecorationRole 图标——QStyledItemDelegate
// 画选中行时只把 Qt::ForegroundRole 换成 HighlightedText，图标（DecorationRole）走自己的取色路径，不再被
// 整体替换成文字色。
// 20260907 ZJH 终审修复波轮 2：措辞订正——选中行图标并非字面意义上的「不受选中态改色影响」。Qt 默认风格
// （含 Windows）画选中行图标时会用 QIcon::Selected 模式取 pixmap；本函数没有为 dotIcon() 单独提供 Selected
// 模式的专属图，QIcon 在缺失该模式时会退化用当前调色板的 Highlight 色对 Normal 模式的图做一次约 30% 强度的
// 淡化混合，生成一版近似「选中态」的图。效果是圆点在选中行会带一点点主色调子，但底色主体仍是圆点本来的
// 状态色，不会被整个替换成单一文字色。
// 12×12 逻辑像素透明底 + 抗锯齿实心圆，按颜色 + DPI 缓存到 QHash：工位/节点列表刷新频率不低（每条 onFlushed
// 最多 10 次/秒），状态色种类却有限（灰/绿/红/琥珀），现画一份 QPixmap 只在第一次遇到某个「颜色+DPI」组合时发生。
// 20260907 ZJH 终审修复波轮 2：补 DPI 感知——原先固定画 12×12 物理像素的 QPixmap，在系统缩放（本机常见 150%）
// 下被当成 12 个物理像素高的图标去逼近显示到实际更大的图标槽位，画面糊/发虚，与判定块/HalconView 等其余自绘
// 控件早就做的 DPI 处理不一致。改成接收调用方传入的 dpr（各调用方用自己控件的 devicePixelRatioF()，跟随
// 控件实际所在屏幕的缩放，比全局 qApp->devicePixelRatio() 更准，多屏不同缩放时不会用错）：QPixmap 的物理像素
// 尺寸按 dpr 放大，setDevicePixelRatio(dpr) 之后 QPainter 仍用未缩放的逻辑坐标（1,1,10,10）作画，Qt 自动按
// dpr 把画出来的内容映射到放大后的物理像素缓冲——这是 Qt 官方生成高 DPI QPixmap/QIcon 的标准写法，不需要
// 手动 painter.scale()。缓存键从单一 QRgb 扩成 QPair<QRgb,int>，dpr 量化到百分位取整再做键（127% 与 128%
// 这类几乎不可分辨的差异合并成同一份缓存，不为浮点精度差异无限生成新图标）
inline QIcon dotIcon(const QColor& color, qreal dpr) {
    static QHash<QPair<QRgb, int>, QIcon> s_mapCache;              // 20261031 ZJH 全程序唯一一份缓存，键是颜色加 dpr 百分位
    const QPair<QRgb, int> key(color.rgba(), qRound(dpr * 100));   // 颜色（含 alpha）+ dpr 百分位一起做键
    const auto it = s_mapCache.constFind(key);                     // 20261031 ZJH 先查缓存里有没有同色同 dpr 的那一枚
    if (it != s_mapCache.constEnd()) return it.value();            // 20261031 ZJH 命中就直接交回，不再重画
    QPixmap pix(qRound(12 * dpr), qRound(12 * dpr));   // 物理像素按 dpr 放大，逻辑尺寸仍是 12×12
    pix.setDevicePixelRatio(dpr);                       // 之后 QPainter 用逻辑坐标作画，Qt 自动按 dpr 缩放到物理像素
    pix.fill(Qt::transparent);                       // 20261031 ZJH 先铺成全透明底
    QPainter painter(&pix);  // 20261031 ZJH 在这张图上作画
    painter.setRenderHint(QPainter::Antialiasing);   // 12px 的圆没有抗锯齿会很粗糙，同判定块/RailBar 其余自绘一致
    painter.setPen(Qt::NoPen);                       // 20261031 ZJH 实心圆不描边
    painter.setBrush(color);                 // 20261031 ZJH 填充色就是传入的状态色
    painter.drawEllipse(1, 1, 10, 10);       // 留 1px 边距：抗锯齿的边缘像素需要一点余量，贴满 12×12 会被裁切
    painter.end();  // 20261031 ZJH 画完结束绘制，图才能拿去建图标
    const QIcon icon(pix);                   // 20261031 ZJH 用画好的图建图标
    s_mapCache.insert(key, icon);            // 20261031 ZJH 存进缓存，下次同色同 dpr 直接复用
    return icon;    // 20261031 ZJH 交回这枚圆点图标
}

}
