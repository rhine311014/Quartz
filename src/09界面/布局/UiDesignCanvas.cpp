// 20261019 ZJH Q14a：见 UiDesignCanvas.h 头注
#include "UiDesignCanvas.h"
#include "UiCatalog.h"       // 20261019 ZJH 种类规格（最小尺寸、单例、图像类、显示名）
#include "UiEditSession.h"   // 20261019 ZJH 编辑会话（全部判据）
#include "BoundWidgets.h"    // 20261019 ZJH 预览用的真控件：数值 / 正常异常 / 按钮
#include "DesignWidgets.h"   // 20261019 ZJH 预览用的真控件：标签 / 矩形
#include "SystemWidgets.h"   // 20261019 ZJH Q14b：预览用的真控件：执行控制 / 执行状态 / 接管开关
#include "ExposeWidgets.h"   // 20261019 ZJH Q14c：预览用的真控件：数字调整框 / 复选框 / 组合框
#include "ViewWidgets.h"     // 20261019 ZJH Q14d：预览用的真控件：对话框按钮 / 选项卡视图
#include "I18n.h"            // 20261019 ZJH Q14g：语言选择预览的当前项
#include "DataVizWidgets.h"  // 20261019 ZJH Q14e：预览用的真控件：表格 / 函数图 / 图片框
#include "InteractWidgets.h"  // 20261019 ZJH Q14f：预览用的真控件：滑动条 / 单选按钮组 / 文本框
#include "Paths.h"           // 20261019 ZJH Q14e：recipes 根（图片相对它）
#include "Theme.h"

#include <QApplication>      // 20261019 ZJH startDragDistance（点一下不算拖）
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPair>
#include <QSet>

#include <algorithm>   // 20261019 ZJH std::max / std::min
#include <functional>  // 20261019 ZJH 右键菜单动作（std::function）
#include <cmath>       // 20261019 ZJH std::sin（函数图示意曲线；20261109 ZJH G1：骨架分格挪进 uiStationGridCells，不再开方）

namespace quartz::ui {

namespace {

constexpr int kHandlePx = 8;    // 20261019 ZJH 手柄方块边长（屏幕像素）
constexpr int kMarginPx = 8;    // 20261019 ZJH 工作区四周留白（屏幕像素）

// 20261019 ZJH 内建面板与图像显示的骨架（R8：不建第二个实例、不开 HALCON 窗口）——标题 + 示意内容，认得出是哪块、占多大
class UiSkeletonPreview : public QWidget {
public:
    UiSkeletonPreview(const QString& strKind, QWidget* pParent) : QWidget(pParent), m_strKind(strKind) {}   // 20261019 ZJH 记下种类
    void setInfo(const QVariantMap& mapProps, const QStringList& lstTitles) {   // 20261019 ZJH 属性与工位表变了：重画（20261109 ZJH G1：工位表换成每一格的标题表）
        m_mapProps = mapProps;          // 20261019 ZJH 图像显示画它绑的工位名
        m_lstTitles = lstTitles;        // 20261109 ZJH G1：工位画面每一格的标题（生产网格的标题；画布没拿到时是本机工位名）
        update();   // 20261019 ZJH 重画
    }
    // 20261109 ZJH G1：图像类此刻画的格子（paintEvent 与画布的 skeletonCells 用同一份）；不是图像类 = 空
    QVector<UiGridCell> imageCells() const {
        const UiKindSpec* pSpec = uiKindSpec(m_strKind);   // 20261109 ZJH 种类规格
        if (!pSpec || !pSpec->bImage) return {};   // 20261109 ZJH 认不出的 / 普通面板：没有格子
        // 20261109 ZJH 工位画面（内建网格）：照标题表分格，格数、行列同生产；图像显示（绑一个工位）：一格写它绑的那个工位（行为不变）
        const QStringList lst = m_strKind == QLatin1String(PanelId::kImage) ? m_lstTitles
                                                                            : QStringList{m_mapProps.value(QStringLiteral("station")).toString()};
        return uiStationGridCells(lst, QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));   // 20261109 ZJH 线画在像素中心（同 paintEvent 的 rc）
    }

protected:
    void paintEvent(QPaintEvent*) override {   // 20261019 ZJH 画骨架
        QPainter p(this);   // 20261019 ZJH 在本部件上画
        p.setRenderHint(QPainter::Antialiasing, true);   // 20261019 ZJH 抗锯齿
        const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
        const QRectF rc = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);   // 20261019 ZJH 线画在像素中心
        const UiKindSpec* pSpec = uiKindSpec(m_strKind);   // 20261019 ZJH 种类规格
        QFont font(t.strFontFamily, t.nFontPt);   // 20261019 ZJH 主题字体与字号
        p.setFont(font);   // 20261019 ZJH 先用常规字
        if (!pSpec) {   // 20261019 ZJH 认不出的种类（比本版新的文件）：斜纹框 + 说明，运行时跳过
            p.fillRect(rc, QBrush(t.colorTextDim, Qt::BDiagPattern));   // 20261019 ZJH 斜纹底
            p.setPen(QPen(t.colorBorder, 1.0, Qt::DashLine));   // 20261019 ZJH 虚线边
            p.drawRect(rc);   // 20261019 ZJH 描边
            p.setPen(t.colorText);   // 20261019 ZJH 字色
            p.drawText(rc, Qt::AlignCenter | Qt::TextWordWrap,   // 20261019 ZJH 居中、可折行
                       QCoreApplication::translate("quartz::ui::UiDesignCanvas", "本版不认识的控件「%1」（运行时不显示）").arg(m_strKind));   // 20261019 ZJH 说明这一块运行时不显示
            return;   // 20261019 ZJH 画完
        }
        if (pSpec->bImage) {   // 20261019 ZJH 图像类：深色图像区 + 每一格一条抬头
            p.fillRect(rc, t.colorImageBg);   // 20261019 ZJH 图像底色
            // 20261109 ZJH G1（用户 11-09「界面这个和生产主界面显示不一致」）：分格交给 uiStationGridCells——格数、行列同生产网格（gridShape、一页 9 格），
            // 原来这里按本机工位一个一格（装配方案多画出装配工位与位置工位），列数自己按开方算（1–9 格时恰与 gridShape 同，现在不再另算一套）
            for (const UiGridCell& cell : imageCells()) {   // 20261019 ZJH 每一格
                const QRectF& rcTile = cell.rc;   // 20261019 ZJH 这一格的矩形
                const QRectF rcHead(rcTile.x() + 2, rcTile.y() + 2, rcTile.width() - 4, std::min(22.0, rcTile.height() / 4));   // 20261019 ZJH 抬头条（最高 22 px）
                p.fillRect(rcHead, t.colorPanel);   // 20261019 ZJH 抬头条
                p.setPen(t.colorText);   // 20261019 ZJH 字色
                const QString strName = cell.strTitle.isEmpty() ? uiKindTitle(m_strKind) : cell.strTitle;   // 20261019 ZJH 抬头写这一格的标题（没有就写种类名）
                p.drawText(rcHead.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,   // 20261019 ZJH 抬头里靠左写
                           p.fontMetrics().elidedText(strName, Qt::ElideRight, static_cast<int>(rcHead.width()) - 12));   // 20261019 ZJH 太长省略
                p.setPen(QPen(t.colorImageEdge, 1.0));   // 20261019 ZJH 格边颜色
                p.drawRect(rcTile.adjusted(1, 1, -1, -1));   // 20261019 ZJH 格边
            }
            return;   // 20261019 ZJH 画完
        }
        // 20261019 ZJH 普通面板：面板底 + 圆角边 + 标题 + 示意内容
        QPainterPath path;
        path.addRoundedRect(rc, t.nRadiusPx, t.nRadiusPx);   // 20261019 ZJH 圆角矩形
        p.fillPath(path, t.colorPanel);   // 20261019 ZJH 面板底色
        p.setPen(QPen(t.colorBorder, 1.0));   // 20261019 ZJH 边框色
        p.drawPath(path);   // 20261019 ZJH 描边
        QFont fontTitle = font;   // 20261019 ZJH 标题用粗体
        fontTitle.setBold(true);   // 20261019 ZJH 加粗
        p.setFont(fontTitle);   // 20261019 ZJH 用粗体写标题
        p.setPen(t.colorText);   // 20261019 ZJH 字色
        const QRectF rcTitle(rc.x() + 8, rc.y() + 4, rc.width() - 16, 22);   // 20261019 ZJH 标题条
        p.drawText(rcTitle, Qt::AlignVCenter | Qt::AlignLeft,   // 20261019 ZJH 标题靠左
                   p.fontMetrics().elidedText(uiKindTitle(m_strKind), Qt::ElideRight, static_cast<int>(rcTitle.width())));   // 20261019 ZJH 种类名（太长省略）
        const QRectF rcBody(rc.x() + 8, rc.y() + 30, rc.width() - 16, rc.height() - 38);   // 20261019 ZJH 标题下面的内容区
        if (rcBody.height() < 8 || rcBody.width() < 8) return;   // 20261019 ZJH 太小：只画标题
        if (m_strKind == QLatin1String(PanelId::kVerdict)) {   // 20261019 ZJH 判定块：绿底大字 OK
            QPainterPath ok;   // 20261019 ZJH 判定底
            ok.addRoundedRect(rcBody, t.nRadiusPx, t.nRadiusPx);   // 20261019 ZJH 圆角
            p.fillPath(ok, t.colorOk);   // 20261019 ZJH OK 色填充
            QFont fontBig = font;   // 20261019 ZJH 大字
            fontBig.setBold(true);   // 20261019 ZJH 加粗
            fontBig.setPointSizeF(std::max(10.0, std::min(t.nVerdictFontPt * 1.0, rcBody.height() * 0.45)));   // 20261019 ZJH 字号：不超过判定块字号、也不超过内容区高的 45%
            p.setFont(fontBig);   // 20261019 ZJH 用大字
            p.setPen(t.colorOnAccent);   // 20261019 ZJH 主色上的字色
            p.drawText(rcBody, Qt::AlignCenter, QStringLiteral("OK"));   // 20261019 ZJH 居中写 OK
            return;   // 20261019 ZJH 画完
        }
        QColor colLine = t.colorTextDim;   // 20261019 ZJH 示意行的颜色（淡）
        colLine.setAlpha(70);   // 20261019 ZJH 淡一点
        if (m_strKind == QLatin1String(PanelId::kSpc)) {   // 20261019 ZJH SPC 图：中心线 + 折线
            p.setPen(QPen(colLine, 1.0, Qt::DashLine));   // 20261019 ZJH 中心线（虚线）
            p.drawLine(QPointF(rcBody.left(), rcBody.center().y()), QPointF(rcBody.right(), rcBody.center().y()));   // 20261019 ZJH 横贯内容区
            QPainterPath line;   // 20261019 ZJH 折线
            for (int i = 0; i <= 12; ++i) {   // 20261019 ZJH 13 个点
                const double dX = rcBody.left() + rcBody.width() * i / 12.0;   // 20261019 ZJH 横坐标均分
                const double dY = rcBody.center().y() + ((i % 3) - 1) * rcBody.height() * 0.22;   // 20261019 ZJH 纵坐标三档起伏
                if (i == 0) line.moveTo(dX, dY); else line.lineTo(dX, dY);   // 20261019 ZJH 第一个点起笔，其余连线
            }
            p.setPen(QPen(t.colorAccent, 1.5));   // 20261019 ZJH 强调色
            p.drawPath(line);   // 20261019 ZJH 画折线
            return;   // 20261019 ZJH 画完
        }
        // 20261019 ZJH 其余（检查项 / 统计 / 参数 / 工位栏 / 报警 / 日志 / 历史 / 对位 / 看板 / 模板状态）：几行示意条
        const double dRowH = 18.0;
        for (double dY = rcBody.top(); dY + dRowH <= rcBody.bottom(); dY += dRowH + 6) {   // 20261019 ZJH 一行行往下排，排满为止
            QPainterPath row;   // 20261019 ZJH 一行示意条
            row.addRoundedRect(QRectF(rcBody.left(), dY, rcBody.width(), dRowH), t.nRadiusSm, t.nRadiusSm);   // 20261019 ZJH 圆角条（20261028 ZJH P3-i：圆角取令牌「小」档，原 3）
            p.fillPath(row, colLine);   // 20261019 ZJH 填淡色
        }
    }

private:
    QString     m_strKind;       // 20261019 ZJH 种类
    QVariantMap m_mapProps;      // 20261019 ZJH 属性（图像显示的工位）
    QStringList m_lstTitles;     // 20261109 ZJH G1：工位画面每一格的标题（原来是本机工位名）
};

// 20261019 ZJH 按种类建预览部件：可多实例的用运行时同一个类，其余画骨架
QWidget* makePreview(const QString& strKind, QWidget* pParent) {
    if (strKind == QLatin1String(PanelId::kNumeric)) return new NumericPanel(pParent);   // 20261019 ZJH 数值
    if (strKind == QLatin1String(PanelId::kIndicator)) return new IndicatorPanel(pParent);   // 20261019 ZJH 正常 / 异常
    if (strKind == QLatin1String(PanelId::kButton)) return new ButtonPanel(pParent);   // 20261019 ZJH 按钮
    if (strKind == QLatin1String("label")) return new LabelWidget(pParent);   // 20261019 ZJH 标签
    if (strKind == QLatin1String("rect")) return new RectWidget(pParent);   // 20261019 ZJH 矩形
    // 20261019 ZJH Q14b（设计 R9）：三种系统控件也用运行时同一个类，不接产线、画一份示意状态（就绪、能启动、能单次、没接管）
    if (strKind == QLatin1String("runControl")) {   // 20261019 ZJH 执行控制
        auto* pRun = new RunControlWidget(pParent);   // 20261019 ZJH 真控件
        pRun->setLineState(lineWidgetStatePreview());   // 20261019 ZJH 示意状态
        return pRun;   // 20261019 ZJH 交出去
    }
    if (strKind == QLatin1String("lineState")) {   // 20261019 ZJH 执行状态
        auto* pState = new LineStateWidget(pParent);   // 20261019 ZJH 真控件
        pState->setLineState(lineWidgetStatePreview());   // 20261019 ZJH 示意状态（停止那套）
        return pState;   // 20261019 ZJH 交出去
    }
    if (strKind == QLatin1String("takeOver")) {   // 20261019 ZJH 接管开关
        auto* pTake = new TakeOverWidget(pParent);   // 20261019 ZJH 真控件
        pTake->setLineState(lineWidgetStatePreview());   // 20261019 ZJH 示意状态（可拨的关）
        return pTake;   // 20261019 ZJH 交出去
    }
    // 20261019 ZJH Q14c（设计 R9）：三种参数控件也用运行时同一个类，画示意状态（configurePreview 按属性交）
    if (strKind == QLatin1String("paramSpin")) return new ParamSpinWidget(pParent);     // 20261019 ZJH 数字调整框
    if (strKind == QLatin1String("paramCheck")) return new ParamCheckWidget(pParent);   // 20261019 ZJH 复选框
    if (strKind == QLatin1String("paramCombo")) return new ParamComboWidget(pParent);   // 20261019 ZJH 组合框
    if (strKind == QLatin1String("paramSlider")) return new ParamSliderWidget(pParent);   // 20261019 ZJH Q14f 滑动条
    if (strKind == QLatin1String("paramRadio")) return new ParamRadioWidget(pParent);   // 20261019 ZJH Q14f 单选按钮组
    if (strKind == QLatin1String("paramText")) return new ParamTextWidget(pParent);   // 20261019 ZJH Q14f 文本框
    // 20261019 ZJH Q14d（设计 R10）：视图选择两种也用运行时同一个类（按钮画成可点；选项卡画页签名 + 空白页）
    if (strKind == QLatin1String("dialogButton")) return new DialogButtonWidget(pParent);   // 20261019 ZJH 对话框按钮
    if (strKind == QLatin1String("tabView")) return new TabViewWidget(pParent);   // 20261019 ZJH 选项卡视图
    if (strKind == QLatin1String("languageSelect")) return new LanguageSelectWidget(pParent);   // 20261019 ZJH Q14g 语言选择
    // 20261019 ZJH Q14e（设计 R9）：表格 / 函数图 / 图片框也用运行时同一个类（表格显示文字与〈开放项〉、函数图画示意曲线、图片框画图）
    if (strKind == QLatin1String("table")) return new TableWidget(pParent);   // 20261019 ZJH 表格
    if (strKind == QLatin1String("functionPlot")) return new FunctionPlotWidget(pParent);   // 20261019 ZJH 函数图
    if (strKind == QLatin1String("pictureBox")) return new PictureBoxWidget(pParent);   // 20261019 ZJH 图片框
    return new UiSkeletonPreview(strKind, pParent);   // 20261019 ZJH 内建面板 / 图像显示 / 认不出的
}

// 20261019 ZJH 按属性重配预览（每次会话变了都配一遍：便宜，且不必判哪个属性变了）
// 20261109 ZJH G1：lstGridTitles = 工位画面骨架每一格的标题（画布的 stationGridTitles：生产网格的格子标题，没给时是本机工位名）
void configurePreview(QWidget* p, const UiWidget& w, const QStringList& lstGridTitles, const UiDoc& doc, const QString& strViewId) {   // 20261019 ZJH Q14d：再给文档与所在视图（选项卡的页签名）
    if (auto* pDlg = dynamic_cast<DialogButtonWidget*>(p)) {   // 20261019 ZJH Q14d：对话框按钮——画成可点
        pDlg->configure(w.mapProps);   // 20261019 ZJH 文字、颜色
        UiDialogTarget t;   // 20261019 ZJH 示意状态
        t.bEnabled = true;   // 20261019 ZJH 可点的样子
        pDlg->setTargetState(t);   // 20261019 ZJH 交
        return;   // 20261019 ZJH 完
    }
    if (auto* pLang = dynamic_cast<LanguageSelectWidget*>(p)) {   // 20261019 ZJH Q14g：语言选择——当前项是程序此刻的语言
        pLang->configure(w.mapProps);   // 20261019 ZJH 字号、颜色
        pLang->setCurrentLanguage(i18n::current());   // 20261019 ZJH 示意
        return;   // 20261019 ZJH 完
    }
    if (auto* pTab = dynamic_cast<TabViewWidget*>(p)) {   // 20261019 ZJH Q14d：选项卡视图——页签名 + 空白页
        pTab->configure(w.mapProps);   // 20261019 ZJH 选定的视图、字号、活动色
        QVector<QPair<QString, QString>> vecPages;   // 20261019 ZJH 页（按管理员过滤：设计时看管理员看得到的，T2-d）
        for (const QString& strId : uiTabViews(doc, pTab->selectedViews(), Role::Admin, strViewId)) vecPages << qMakePair(strId, doc.view(strId)->strName);   // 20261019 ZJH 去掉不存在 / 自己 / 重复
        pTab->setPages(vecPages);   // 20261019 ZJH 交
        return;   // 20261019 ZJH 完
    }
    if (auto* pTable = dynamic_cast<TableWidget*>(p)) { pTable->configure(w.mapProps); return; }   // 20261019 ZJH Q14e 表格：文字与〈开放项〉
    if (auto* pPlot = dynamic_cast<FunctionPlotWidget*>(p)) {   // 20261019 ZJH Q14e 函数图：示意曲线（连了几条画几条，一条都没连画一条）
        pPlot->configure(w.mapProps);   // 20261019 ZJH 按属性配
        QVector<QVector<double>> vecCurves(FunctionPlotWidget::kMaxCurves);   // 20261019 ZJH 示意数据
        for (int i = 0; i < FunctionPlotWidget::kMaxCurves; ++i) {   // 20261019 ZJH 每条
            if (pPlot->curveExposes().at(i).isEmpty() && !(i == 0 && pPlot->curveExposes().join(QString()).isEmpty())) continue;   // 20261019 ZJH 没连的不画（全没连时画第一条）
            for (int k = 0; k < 30; ++k) vecCurves[i] << 50.0 + 30.0 * std::sin(k / 5.0 + i);   // 20261019 ZJH 正弦示意
        }
        pPlot->setSeries(vecCurves);   // 20261019 ZJH 交
        return;   // 20261019 ZJH 完
    }
    if (auto* pPic = dynamic_cast<PictureBoxWidget*>(p)) { pPic->configure(w.mapProps, foundation::Paths::recipes()); return; }   // 20261019 ZJH Q14e 图片框：画图
    if (auto* pNum = dynamic_cast<NumericPanel*>(p)) { pNum->configure(w.mapProps); return; }   // 20261019 ZJH 数值：按属性配
    if (auto* pInd = dynamic_cast<IndicatorPanel*>(p)) { pInd->configure(w.mapProps); return; }   // 20261019 ZJH 灯：按属性配
    if (auto* pBtn = dynamic_cast<ButtonPanel*>(p)) { pBtn->configure(w.mapProps); return; }   // 20261019 ZJH 按钮：按属性配
    if (auto* pLabel = dynamic_cast<LabelWidget*>(p)) { pLabel->configure(w.mapProps); return; }   // 20261019 ZJH 标签：按属性配
    if (auto* pRect = dynamic_cast<RectWidget*>(p)) { pRect->configure(w.mapProps); return; }   // 20261019 ZJH 矩形：按属性配
    if (auto* pRun = dynamic_cast<RunControlWidget*>(p)) { pRun->configure(w.mapProps); return; }   // 20261019 ZJH Q14b 执行控制：按属性配
    if (auto* pState = dynamic_cast<LineStateWidget*>(p)) { pState->configure(w.mapProps); return; }   // 20261019 ZJH Q14b 执行状态：按属性配
    if (auto* pTake = dynamic_cast<TakeOverWidget*>(p)) { pTake->configure(w.mapProps); return; }   // 20261019 ZJH Q14b 接管开关：按属性配
    // 20261019 ZJH Q14c：参数控件按属性配、交示意状态（小数位、文字、连的名字改了预览跟着变）
    if (auto* pSpin = dynamic_cast<ParamSpinWidget*>(p)) { pSpin->configure(w.mapProps); pSpin->setExposeState(exposePreviewState(w.strKind, w.mapProps)); return; }   // 20261019 ZJH 数字调整框
    if (auto* pCheck = dynamic_cast<ParamCheckWidget*>(p)) { pCheck->configure(w.mapProps); pCheck->setExposeState(exposePreviewState(w.strKind, w.mapProps)); return; }   // 20261019 ZJH 复选框
    if (auto* pCombo = dynamic_cast<ParamComboWidget*>(p)) { pCombo->configure(w.mapProps); pCombo->setExposeState(exposePreviewState(w.strKind, w.mapProps)); return; }   // 20261019 ZJH 组合框
    if (auto* pSlider = dynamic_cast<ParamSliderWidget*>(p)) { pSlider->configure(w.mapProps); pSlider->setExposeState(exposePreviewState(w.strKind, w.mapProps)); return; }   // 20261019 ZJH Q14f 滑动条
    if (auto* pRadio = dynamic_cast<ParamRadioWidget*>(p)) { pRadio->configure(w.mapProps); pRadio->setExposeState(exposePreviewState(w.strKind, w.mapProps)); return; }   // 20261019 ZJH Q14f 单选按钮组
    if (auto* pText = dynamic_cast<ParamTextWidget*>(p)) { pText->configure(w.mapProps); pText->setExposeState(exposePreviewState(w.strKind, w.mapProps)); return; }   // 20261019 ZJH Q14f 文本框
    if (auto* pSk = dynamic_cast<UiSkeletonPreview*>(p)) pSk->setInfo(w.mapProps, lstGridTitles);   // 20261019 ZJH 骨架：属性与每一格的标题（20261109 ZJH G1）
}

}   // namespace

// 20261019 ZJH 选择层：盖在全部预览之上，只画（选择框、手柄、拉框、拖放落点），不收鼠标
class UiSelectionLayer : public QWidget {
public:
    explicit UiSelectionLayer(UiDesignCanvas* pCanvas) : QWidget(pCanvas), m_pCanvas(pCanvas) {   // 20261019 ZJH 画布作父、记下画布
        setAttribute(Qt::WA_TransparentForMouseEvents);   // 20261019 ZJH 鼠标穿过去给画布
        setAttribute(Qt::WA_NoSystemBackground);           // 20261019 ZJH 透明（只画框）
    }

protected:
    void paintEvent(QPaintEvent*) override {   // 20261019 ZJH 画选择框、手柄、拉框、落点
        if (!m_pCanvas->m_pSession) return;   // 20261019 ZJH 没会话：不画
        QPainter p(this);   // 20261019 ZJH 在选择层上画
        const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
        const UiEditSession& s = *m_pCanvas->m_pSession;   // 20261019 ZJH 会话
        const UiView& v = s.currentView();   // 20261019 ZJH 当前视图
        const QStringList& lstSel = s.selection();   // 20261019 ZJH 选中
        for (const QString& strId : lstSel) {   // 20261019 ZJH 每个选中的：框（主控件实线、其余虚线）
            const UiWidget* w = v.find(strId);   // 20261019 ZJH 选中的控件
            if (!w) continue;   // 20261019 ZJH 已不在：跳过
            const QRect rcScr = m_pCanvas->toScreen(m_pCanvas->m_mapLive.value(strId, w->rc));   // 20261019 ZJH 拖动中按实时位置
            const bool bPrimary = (strId == s.primary());   // 20261019 ZJH 是不是主控件
            p.setPen(QPen(t.colorAccent, bPrimary ? 2.0 : 1.0, bPrimary ? Qt::SolidLine : Qt::DashLine));   // 20261019 ZJH 主控件实线粗、其余虚线细
            p.setBrush(Qt::NoBrush);   // 20261019 ZJH 不填
            p.drawRect(rcScr.adjusted(0, 0, -1, -1));   // 20261019 ZJH 框
            if (bPrimary && lstSel.size() == 1) {   // 20261019 ZJH 只有一个选中时画 8 个手柄（多选不支持一起改大小）
                for (UiHandle h : {UiHandle::TopLeft, UiHandle::Top, UiHandle::TopRight, UiHandle::Right,   // 20261019 ZJH 8 个手柄
                                   UiHandle::BottomRight, UiHandle::Bottom, UiHandle::BottomLeft, UiHandle::Left}) {   // 20261019 ZJH （续）
                    const QRect rcH = uiHandleRect(rcScr, h, kHandlePx);   // 20261019 ZJH 这个手柄的小方块
                    p.fillRect(rcH, t.colorAccent);   // 20261019 ZJH 强调色填充
                    p.setPen(QPen(t.colorOnAccent, 1.0));   // 20261019 ZJH 主色上的字色描边
                    p.drawRect(rcH.adjusted(0, 0, -1, -1));   // 20261019 ZJH 描边
                }
            }
        }
        if (!m_pCanvas->m_rcBand.isNull()) {   // 20261019 ZJH 拉框
            QColor fill = t.colorSelected;   // 20261019 ZJH 选中色
            fill.setAlpha(60);   // 20261019 ZJH 半透明
            p.fillRect(m_pCanvas->m_rcBand, fill);   // 20261019 ZJH 填拉框
            p.setPen(QPen(t.colorAccent, 1.0, Qt::DashLine));   // 20261019 ZJH 虚线描边
            p.drawRect(m_pCanvas->m_rcBand.adjusted(0, 0, -1, -1));   // 20261019 ZJH 描边
        }
        if (!m_pCanvas->m_rcDrop.isNull()) {   // 20261019 ZJH 拖放落点
            p.setPen(QPen(t.colorAccent, 2.0, Qt::DashLine));   // 20261019 ZJH 粗虚线
            p.drawRect(m_pCanvas->m_rcDrop.adjusted(0, 0, -1, -1));   // 20261019 ZJH 描落点
        }
        if (!m_pCanvas->m_vecGuides.isEmpty()) {   // 20261110 ZJH S1：贴边参考线（贴到哪条线就画哪条，贯穿被挪的那块与被参照的那块）
            p.setPen(QPen(t.colorAccent, 1.0, Qt::SolidLine));   // 20261110 ZJH 细实线、强调色
            for (const UiSnapGuide& g : m_pCanvas->m_vecGuides) {   // 20261110 ZJH 每条线
                // 20261110 ZJH 两个端点（设计坐标）：竖线 x 不变、y 从 nFrom 到 nTo；横线反过来
                const QPoint ptA = g.bVertical ? QPoint(g.nPos, g.nFrom) : QPoint(g.nFrom, g.nPos);   // 20261110 ZJH 起点
                const QPoint ptB = g.bVertical ? QPoint(g.nPos, g.nTo) : QPoint(g.nTo, g.nPos);       // 20261110 ZJH 终点
                // 20261110 ZJH 换成本部件像素（借 toScreen 按边映射：与预览的边落在同一个像素上）
                p.drawLine(m_pCanvas->toScreen(QRect(ptA, QSize(1, 1))).topLeft(), m_pCanvas->toScreen(QRect(ptB, QSize(1, 1))).topLeft());
            }
        }
    }

private:
    UiDesignCanvas* m_pCanvas;   // 20261019 ZJH 读画布的状态（friend）
};

// ============================================================================ UiDesignCanvas

// 20261019 ZJH 建工作区（见头文件）
UiDesignCanvas::UiDesignCanvas(QWidget* pParent) : QWidget(pParent) {
    setFocusPolicy(Qt::StrongFocus);   // 20261019 ZJH 方向键 / Del / 快捷键要焦点
    setMouseTracking(true);            // 20261019 ZJH 没按下也收移动：悬停换光标（手柄 / 可拖）
    setAcceptDrops(true);              // 20261019 ZJH 从控件库拖进来
    setMinimumSize(160, 120);          // 20261019 ZJH 很小的下限：不往上顶窗口
    m_pLayer = new UiSelectionLayer(this);   // 20261019 ZJH 选择层（最上面）
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261019 ZJH 换主题重画底色与网格
}

// 20261019 ZJH 接上 / 放手编辑会话（见头文件）
void UiDesignCanvas::setSession(UiEditSession* pSession) {
    if (m_pMenu) m_pMenu->close();   // 20261019 ZJH 开着的右键菜单属于旧会话：关掉（菜单 exec 期间闲置降权 / 换型会走到这里，评审 A-I1）
    m_pSession = pSession;   // 20261019 ZJH 换会话：预览全部按新会话对齐
    if (!m_pSession) {       // 20261019 ZJH 放手（设计页关了）：预览全拆、拖动状态清掉（会话马上要被删，不能再读它）
        for (QWidget* p : m_mapPreviews) {   // 20261019 ZJH 每个预览
            p->hide();   // 20261019 ZJH 藏起
            p->deleteLater();   // 20261019 ZJH 排到下一轮再删
        }
        m_mapPreviews.clear();   // 20261019 ZJH 清表
        m_mapPreviewKey.clear();   // 20261019 ZJH 清种类表
        m_mapLive.clear();   // 20261019 ZJH 拖动中的位置作废
        m_mapStart.clear();   // 20261019 ZJH 拖动起点作废
        m_eDrag = Drag::None;   // 20261019 ZJH 不在拖
        m_rcBand = QRect();   // 20261019 ZJH 没有拉框
        m_rcDrop = QRect();   // 20261019 ZJH 没有落点预示
        m_vecGuides.clear();   // 20261110 ZJH S1：参考线作废
        update();   // 20261019 ZJH 重画（只剩底色）
        return;   // 20261019 ZJH 放手完了
    }
    syncFromSession();   // 20261019 ZJH 按新会话对齐预览
}

// 20261019 ZJH 重算缩放与原点（见头文件）
void UiDesignCanvas::recomputeScale() {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不算
    const QSize szView = m_pSession->currentView().sz;   // 20261019 ZJH 工作区尺寸（设计像素）
    const QSize szArea(std::max(1, width() - 2 * kMarginPx), std::max(1, height() - 2 * kMarginPx));   // 20261019 ZJH 四周留白后的可用区
    // 20261019 ZJH 等比、不放大。Q14g：100% 档位不在这里写死 1——下限已把本部件撑到视图 + 四周留白，算出来恰好是 1、原点恰好在留白处（Q14g 变异 C03 / C04 两处等价删掉）
    m_dScale = uiFitScale(szView, szArea);
    const int nW = qRound(szView.width() * m_dScale);   // 20261019 ZJH 缩放后的工作区宽
    const int nH = qRound(szView.height() * m_dScale);   // 20261019 ZJH 缩放后的工作区高
    m_ptOrigin = QPoint((width() - nW) / 2, (height() - nH) / 2);   // 20261019 ZJH 居中
}

// 20261019 ZJH Q14g：缩放档位（见头文件）
void UiDesignCanvas::setActualSize(bool bActual) {
    if (bActual == m_bActualSize) return;   // 20261019 ZJH 没变
    m_bActualSize = bActual;   // 20261019 ZJH 记下
    syncMinimumForZoom();   // 20261019 ZJH 撑大 / 收回下限（外面的滚动区跟着出 / 收滚动条）
    recomputeScale();   // 20261019 ZJH 重算缩放与原点
    placePreviews();   // 20261019 ZJH 重摆预览与选择层
    update();   // 20261019 ZJH 重画
    emit zoomChanged(m_bActualSize);   // 20261019 ZJH 设计页让按钮跟上
}

// 20261019 ZJH Q14g：按档位设下限（见头文件）
void UiDesignCanvas::syncMinimumForZoom() {
    if (m_bActualSize && m_pSession) {   // 20261019 ZJH 100%：工作区 + 四周留白
        const QSize szView = m_pSession->currentView().sz;   // 20261019 ZJH 工作区尺寸
        setMinimumSize(szView.width() + 2 * kMarginPx, szView.height() + 2 * kMarginPx);   // 20261019 ZJH 撑大
    } else {
        setMinimumSize(160, 120);   // 20261019 ZJH 同构造：很小的下限，不往上顶窗口
    }
}

// 20261019 ZJH 设计矩形 → 本部件像素（见头文件）
QRect UiDesignCanvas::toScreen(const QRect& rcDesign) const {
    // 20261019 ZJH 按边映射（同 uiMapRect）：相邻的两块在预览里也严丝合缝
    const int nX0 = m_ptOrigin.x() + qRound(rcDesign.x() * m_dScale);
    const int nX1 = m_ptOrigin.x() + qRound((rcDesign.x() + rcDesign.width()) * m_dScale);   // 20261019 ZJH 右边
    const int nY0 = m_ptOrigin.y() + qRound(rcDesign.y() * m_dScale);   // 20261019 ZJH 上边
    const int nY1 = m_ptOrigin.y() + qRound((rcDesign.y() + rcDesign.height()) * m_dScale);   // 20261019 ZJH 下边
    return QRect(nX0, nY0, std::max(1, nX1 - nX0), std::max(1, nY1 - nY0));   // 20261019 ZJH 不到 1 像素取 1
}

// 20261019 ZJH 本部件像素 → 设计坐标（见头文件）
QPoint UiDesignCanvas::toDesign(const QPoint& ptScreen) const {
    const double dS = m_dScale > 0 ? m_dScale : 1.0;   // 20261019 ZJH 不除零
    return QPoint(qRound((ptScreen.x() - m_ptOrigin.x()) / dS), qRound((ptScreen.y() - m_ptOrigin.y()) / dS));   // 20261019 ZJH 减原点、除缩放、四舍五入
}

// 20261019 ZJH 背景图此刻画在哪（见头文件）
QRectF UiDesignCanvas::backgroundImageRect() const {
    if (!m_pSession || m_pixBg.isNull()) return QRectF();   // 20261019 ZJH 没会话 / 没图：空
    const UiView& v = m_pSession->currentView();   // 20261019 ZJH 当前视图
    const QSizeF szPix = m_pixBg.deviceIndependentSize();   // 20261019 ZJH 图的设计像素尺寸
    return QRectF(m_ptOrigin.x() + v.ptBgOffset.x() * m_dScale, m_ptOrigin.y() + v.ptBgOffset.y() * m_dScale, szPix.width() * m_dScale, szPix.height() * m_dScale);   // 20261019 ZJH 偏移 × 缩放
}

// 20261019 ZJH 工作区在本部件里的矩形（见头文件）
QRect UiDesignCanvas::workspaceRect() const {
    if (!m_pSession) return QRect();   // 20261019 ZJH 没会话：空
    const QSize szView = m_pSession->currentView().sz;   // 20261019 ZJH 工作区尺寸
    return QRect(m_ptOrigin, QSize(qRound(szView.width() * m_dScale), qRound(szView.height() * m_dScale)));   // 20261019 ZJH 原点 + 缩放后的尺寸
}

// 20261109 ZJH G1：工位画面骨架此刻按哪张标题表分格（见头文件）
QStringList UiDesignCanvas::stationGridTitles() const {
    // 20261109 ZJH 有生产网格的标题就照它（装配工位不占格、同一台相机的位置工位一格）；没给（老调用方）退回本机工位名一个一格
    return m_lstGridTitles.isEmpty() ? m_lstStations : m_lstGridTitles;
}

// 20261109 ZJH G1：某个控件的骨架预览此刻画的格子（见头文件）
QVector<UiGridCell> UiDesignCanvas::skeletonCells(const QString& strWidgetId) const {
    const auto* pSk = dynamic_cast<const UiSkeletonPreview*>(m_mapPreviews.value(strWidgetId, nullptr));   // 20261109 ZJH 这个编号的预览是不是骨架
    return pSk ? pSk->imageCells() : QVector<UiGridCell>();   // 20261109 ZJH 是：交它画的格子；不是 / 没有：空
}

// 20261019 ZJH 会话变了：对齐预览（见头文件）
void UiDesignCanvas::syncFromSession() {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    syncMinimumForZoom();   // 20261019 ZJH Q14g：100% 时工作区尺寸 / 视图换了，下限跟着换
    recomputeScale();   // 20261019 ZJH 先重算缩放（工作区尺寸可能改了）
    const UiView& v = m_pSession->currentView();   // 20261019 ZJH 当前视图
    QSet<QString> setIds;   // 20261019 ZJH 当前视图里的编号
    for (const UiWidget& w : v.vecWidgets) {   // 20261019 ZJH 当前视图的每个控件
        setIds.insert(w.strId);   // 20261019 ZJH 记下编号
        QWidget* p = m_mapPreviews.value(w.strId, nullptr);   // 20261019 ZJH 已有的预览
        if (p && m_mapPreviewKey.value(w.strId) != w.strKind) {   // 20261019 ZJH 同号不同种（手改的文件里才会有）：重建
            p->hide();   // 20261019 ZJH 藏起
            p->deleteLater();   // 20261019 ZJH 排到下一轮再删
            p = nullptr;   // 20261019 ZJH 下面重建
        }
        if (!p) {   // 20261019 ZJH 新出现的：建预览
            p = makePreview(w.strKind, this);   // 20261019 ZJH 按种类建预览
            p->setAttribute(Qt::WA_TransparentForMouseEvents);   // 20261019 ZJH 预览不收鼠标（连同它的孩子：按钮按不下去）
            p->setFocusPolicy(Qt::NoFocus);   // 20261019 ZJH 不接焦点
            for (QWidget* pChild : p->findChildren<QWidget*>()) pChild->setFocusPolicy(Qt::NoFocus);   // 20261019 ZJH Tab 不跳进预览里
            m_mapPreviews.insert(w.strId, p);   // 20261019 ZJH 记下预览
            m_mapPreviewKey.insert(w.strId, w.strKind);   // 20261019 ZJH 记下建它时的种类
            p->show();   // 20261019 ZJH 显示
        }
        // 20261019 ZJH 属性可能改过：重配（Q14d：带文档与所在视图）；20261109 ZJH G1：工位画面骨架拿生产网格的格子标题（没给才是工位名）
        configurePreview(p, w, stationGridTitles(), m_pSession->doc(), m_pSession->currentView().strId);
    }
    for (auto it = m_mapPreviews.begin(); it != m_mapPreviews.end();) {   // 20261019 ZJH 不在当前视图里的（删掉的 / 换了视图）：拆掉
        if (setIds.contains(it.key())) { ++it; continue; }   // 20261019 ZJH 还在：留着
        it.value()->hide();   // 20261019 ZJH 藏起
        it.value()->deleteLater();   // 20261019 ZJH 排到下一轮再删（不在别人的回调里当场拆）
        m_mapPreviewKey.remove(it.key());   // 20261019 ZJH 清种类表
        it = m_mapPreviews.erase(it);   // 20261019 ZJH 摘掉
    }
    placePreviews();   // 20261019 ZJH 摆预览、按先后叠放
    update();   // 20261019 ZJH 重画底色与网格
}

// 20261019 ZJH 按会话里的设计矩形摆预览（见头文件）
void UiDesignCanvas::placePreviews() {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不摆
    for (const UiWidget& w : m_pSession->currentView().vecWidgets) {   // 20261019 ZJH 按先后：后面的 raise 在上（与运行时同一个 Z 顺序）
        QWidget* p = m_mapPreviews.value(w.strId, nullptr);   // 20261019 ZJH 它的预览
        if (!p) continue;   // 20261019 ZJH 没有：跳过
        p->setGeometry(toScreen(m_mapLive.value(w.strId, w.rc)));   // 20261019 ZJH 拖动中按实时位置
        p->raise();   // 20261019 ZJH 按先后提到上面
    }
    m_pLayer->setGeometry(rect());   // 20261019 ZJH 选择层盖满、在最上面
    m_pLayer->raise();   // 20261019 ZJH 选择层在最上
    m_pLayer->update();   // 20261019 ZJH 重画选择层
}

// 20261019 ZJH 拖动中：只动预览（见头文件）
void UiDesignCanvas::applyLiveRects(const QHash<QString, QRect>& mapRects) {
    m_mapLive = mapRects;   // 20261019 ZJH 记下拖动中的位置（松手时交会话）
    for (auto it = mapRects.constBegin(); it != mapRects.constEnd(); ++it) {   // 20261019 ZJH 每个在拖的
        if (QWidget* p = m_mapPreviews.value(it.key(), nullptr)) p->setGeometry(toScreen(it.value()));   // 20261019 ZJH 预览挪过去
    }
    m_pLayer->update();   // 20261019 ZJH 重画选择层（框跟着走）
}

// 20261019 ZJH 拖动时吸的网格（见头文件）
int UiDesignCanvas::gridForDrag() const {
    if (!m_pSession) return 0;   // 20261019 ZJH 没会话：不吸
    const UiGrid& g = m_pSession->doc().grid;   // 20261019 ZJH 网格设置
    return g.bSnap ? g.nSize : 0;   // 20261019 ZJH 吸附关着：按像素
}

// 20261110 ZJH S1：这一下拖动的贴边阈值（见头文件）
int UiDesignCanvas::snapThresholdFor(Qt::KeyboardModifiers eMods) const {
    // 20261110 ZJH 按住 Alt：临时不贴边（Alt 在工作区里没有别的用处——Ctrl 是加减选、Shift 是方向键挪一格）
    if (eMods & Qt::AltModifier) return 0;
    return uiSnapThreshold(m_dScale);   // 20261110 ZJH 8 设计像素，缩小显示时不少于 6 屏幕像素
}

// 20261110 ZJH S1：贴边的参照物（见头文件）
QVector<QRect> UiDesignCanvas::otherRects(const QStringList& lstMoving) const {
    QVector<QRect> vecOthers;   // 20261110 ZJH 没在挪的控件的矩形
    if (!m_pSession) return vecOthers;   // 20261110 ZJH 没会话：空
    for (const UiWidget& w : m_pSession->currentView().vecWidgets) {   // 20261110 ZJH 当前视图的每个控件
        if (!lstMoving.contains(w.strId)) vecOthers << w.rc;   // 20261110 ZJH 正在挪的那一群自己不当参照物
    }
    return vecOthers;   // 20261110 ZJH 交回
}

// 20261110 ZJH S1：从控件库拖进来落下后的设计矩形（见头文件）
QRect UiDesignCanvas::dropRectFor(const QString& strKind, const QPoint& ptScreen, Qt::KeyboardModifiers eMods) {
    m_vecGuides.clear();   // 20261110 ZJH 先清：没贴上就没有线
    if (!m_pSession) return QRect();   // 20261110 ZJH 没会话：空
    const UiKindSpec* pSpec = uiKindSpec(strKind);   // 20261110 ZJH 种类规格
    const UiView& v = m_pSession->currentView();   // 20261110 ZJH 当前视图
    // 20261110 ZJH 左上角落在鼠标处、缺省尺寸；先夹成不比工作区大（uiMoveGroup 只挪不缩）
    const QRect rcRaw = uiClampInto(QRect(toDesign(ptScreen), pSpec ? pSpec->szDefault : QSize(100, 100)), v.sz);
    // 20261110 ZJH 当成「一块控件原地挪 0」：贴边优先，没贴上的方向照吸网格（与拖体移动同一个函数、同一套先后）
    const QVector<QRect> vecOut = uiMoveGroupSnapped({rcRaw}, 0, QPoint(0, 0), v.sz, gridForDrag(), otherRects({}), snapThresholdFor(eMods), kUiPanelGap, &m_vecGuides);
    return uiClampInto(vecOut.value(0, rcRaw), v.sz);   // 20261110 ZJH 再夹一次（吸网格可能把边推出去；取不到时退回没吸的）
}

// 20261019 ZJH 改成了发 changed、没改成说原因（见头文件）
void UiDesignCanvas::emitEdited(bool bChanged, const QString& strWhyNot) {
    if (bChanged) emit changed();                                   // 20261019 ZJH 改成了：设计页刷属性、排存盘、对齐预览
    else if (!strWhyNot.isEmpty()) emit statusMessage(strWhyNot);   // 20261019 ZJH 没改成且有原因：说出来
}

// 20261019 ZJH 画底色、工作区、网格、工作区边框
void UiDesignCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);   // 20261019 ZJH 在本部件上画
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    p.fillRect(rect(), t.colorCanvasBg);   // 20261019 ZJH 工作区之外的底色
    if (!m_pSession) return;   // 20261019 ZJH 没会话：只有底色
    const UiView& v = m_pSession->currentView();   // 20261019 ZJH 当前视图
    const QRect rcWs = workspaceRect();   // 20261019 ZJH 工作区矩形
    const QColor colBg(v.strBg);   // 20261019 ZJH 视图背景色（空 = 主题底色）
    p.fillRect(rcWs, (!v.strBg.isEmpty() && colBg.isValid()) ? colBg : t.colorBg);   // 20261019 ZJH 工作区底色
    const QString strBgPath = uiImagePath(v.strBgImage, foundation::Paths::recipes());   // 20261019 ZJH Q14e（R7）：背景图
    if (strBgPath != m_strBgPath || (m_pixBg.isNull() && !strBgPath.isEmpty())) {   // 20261019 ZJH 换了图才重读；评审 A：上次读不出的再试
        m_strBgPath = strBgPath;   // 20261019 ZJH 记下
        m_pixBg = strBgPath.isEmpty() ? QPixmap() : QPixmap(strBgPath);   // 20261019 ZJH 读（读不出是空）
    }
    if (!m_pixBg.isNull()) {   // 20261019 ZJH 按原尺寸贴在偏移处（设计像素 × 缩放）、裁在工作区里
        p.save();   // 20261019 ZJH 存状态
        p.setClipRect(rcWs);   // 20261019 ZJH 只画在工作区里
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);   // 20261019 ZJH 缩放平滑
        p.drawPixmap(backgroundImageRect(), m_pixBg, QRectF(QPointF(0, 0), m_pixBg.size()));   // 20261019 ZJH 画（位置同用例核的那个）
        p.restore();   // 20261019 ZJH 还原
    }
    const UiGrid& g = m_pSession->doc().grid;   // 20261019 ZJH 网格设置
    if (g.bShow && g.nSize > 0) {   // 20261019 ZJH 点阵网格
        int nStep = g.nSize;        // 20261019 ZJH 设计像素的步长；缩得太密时隔几格画一个点
        while (nStep * m_dScale < 6.0) nStep += g.nSize;   // 20261019 ZJH 点间距不到 6 px 就隔几格画一个
        QColor colDot = t.colorTextDim;   // 20261019 ZJH 点的颜色
        colDot.setAlpha(110);   // 20261019 ZJH 半透明
        p.setPen(QPen(colDot, 1.0));   // 20261019 ZJH 用这个颜色画点
        QVector<QPoint> vecDots;   // 20261019 ZJH 全部点（一次画完）
        for (int y = nStep; y < v.sz.height(); y += nStep) {   // 20261019 ZJH 每一行线
            for (int x = nStep; x < v.sz.width(); x += nStep) {   // 20261019 ZJH 每一列线
                vecDots << QPoint(m_ptOrigin.x() + qRound(x * m_dScale), m_ptOrigin.y() + qRound(y * m_dScale));   // 20261019 ZJH 交点映射到本部件
            }
        }
        p.drawPoints(vecDots.constData(), static_cast<int>(vecDots.size()));   // 20261019 ZJH 一次画完
    }
    p.setPen(QPen(t.colorBorder, 1.0));   // 20261019 ZJH 工作区边框
    p.drawRect(rcWs.adjusted(0, 0, -1, -1));   // 20261019 ZJH 工作区边框
}

// 20261019 ZJH 尺寸变了（见头文件）
void UiDesignCanvas::resizeEvent(QResizeEvent* pEvent) {
    QWidget::resizeEvent(pEvent);   // 20261019 ZJH 基类先处理
    recomputeScale();    // 20261019 ZJH 尺寸变了：重算缩放
    placePreviews();     // 20261019 ZJH 重摆预览与选择层
}

// 20261019 ZJH 快捷键覆盖（见头文件，取舍 T4-e）
bool UiDesignCanvas::event(QEvent* pEvent) {
    if (pEvent->type() == QEvent::ShortcutOverride) {   // 20261019 ZJH 快捷键覆盖事件
        // 20261019 ZJH 窗口上有「→ 下一帧」等快捷键：本部件有焦点时，方向键 / Del / 编辑快捷键先给本部件（接住覆盖 = 当普通按键送来）
        auto* pKey = static_cast<QKeyEvent*>(pEvent);
        const int nKey = pKey->key();   // 20261019 ZJH 键
        const bool bCtrl = pKey->modifiers() & Qt::ControlModifier;   // 20261019 ZJH 按着 Ctrl 没有
        const bool bMine = nKey == Qt::Key_Left || nKey == Qt::Key_Right || nKey == Qt::Key_Up || nKey == Qt::Key_Down   // 20261019 ZJH 方向键
                        || nKey == Qt::Key_Delete || nKey == Qt::Key_Backspace || nKey == Qt::Key_Escape   // 20261019 ZJH Del / 退格 / Esc
                        || (bCtrl && (nKey == Qt::Key_Z || nKey == Qt::Key_Y || nKey == Qt::Key_X || nKey == Qt::Key_C   // 20261019 ZJH Ctrl + Z / Y / X / C
                                      || nKey == Qt::Key_V || nKey == Qt::Key_A || nKey == Qt::Key_0));   // 20261019 ZJH Ctrl + V / A；Q14g：Ctrl+0 切缩放档位
        if (bMine) {   // 20261019 ZJH 是本部件要处理的键
            pEvent->accept();   // 20261019 ZJH 接住：当普通按键送来（不触发窗口快捷键）
            return true;   // 20261019 ZJH 处理了
        }
    }
    return QWidget::event(pEvent);   // 20261019 ZJH 别的事件照常
}

// 20261019 ZJH 快捷键与方向键（见头文件）
bool UiDesignCanvas::handleKey(QKeyEvent* pEvent) {
    if (!m_pSession) return false;   // 20261019 ZJH 没会话：不处理
    const int nKey = pEvent->key();   // 20261019 ZJH 键
    const bool bCtrl = pEvent->modifiers() & Qt::ControlModifier;   // 20261019 ZJH Ctrl
    const bool bShift = pEvent->modifiers() & Qt::ShiftModifier;   // 20261019 ZJH Shift
    QString strWhy;   // 20261019 ZJH 被拒原因
    if (nKey == Qt::Key_Delete || nKey == Qt::Key_Backspace) { emitEdited(m_pSession->removeSelected(&strWhy), strWhy); return true; }   // 20261019 ZJH 删
    if (nKey == Qt::Key_Left || nKey == Qt::Key_Right || nKey == Qt::Key_Up || nKey == Qt::Key_Down) {   // 20261019 ZJH 方向键
        const int nStep = bShift ? m_pSession->doc().grid.nSize : 1;   // 20261019 ZJH Shift：一格；否则 1 px（吸附开着也按像素，MERLIC 同）
        QPoint ptD;   // 20261019 ZJH 这一下挪多少
        if (nKey == Qt::Key_Left) ptD = QPoint(-nStep, 0);   // 20261019 ZJH 左
        else if (nKey == Qt::Key_Right) ptD = QPoint(nStep, 0);   // 20261019 ZJH 右
        else if (nKey == Qt::Key_Up) ptD = QPoint(0, -nStep);   // 20261019 ZJH 上
        else ptD = QPoint(0, nStep);   // 20261019 ZJH 下
        emitEdited(m_pSession->nudgeSelected(ptD));   // 20261019 ZJH 整群挪（不吸网格）
        return true;   // 20261019 ZJH 处理了
    }
    if (nKey == Qt::Key_Escape) {   // 20261019 ZJH 清选中
        m_pSession->clearSelection();   // 20261019 ZJH 清选中
        emit selectionChanged();   // 20261019 ZJH 通知设计页
        m_pLayer->update();   // 20261019 ZJH 重画选择层
        return true;   // 20261019 ZJH 处理了
    }
    if (!bCtrl) return false;   // 20261019 ZJH 下面全是 Ctrl 组合
    if (nKey == Qt::Key_0) { setActualSize(!m_bActualSize); return true; }   // 20261019 ZJH Q14g（R8）：适应窗口 ⇄ 100%
    if (nKey == Qt::Key_Z && !bShift) { emitEdited(m_pSession->undo()); return true; }                          // 20261019 ZJH 撤销
    if (nKey == Qt::Key_Y || (nKey == Qt::Key_Z && bShift)) { emitEdited(m_pSession->redo()); return true; }    // 20261019 ZJH 重做
    if (nKey == Qt::Key_X) { emitEdited(m_pSession->cutSelected(&strWhy), strWhy); return true; }               // 20261019 ZJH 剪切
    if (nKey == Qt::Key_C) {                                                                                     // 20261019 ZJH 复制（文档不变，状态行说一句）
        if (m_pSession->copySelected()) {   // 20261019 ZJH 拷了：说拷了几个，「粘贴」可点
            emit statusMessage(QCoreApplication::translate("quartz::ui::UiDesignCanvas", "已复制 %1 个控件").arg(m_pSession->selection().size()));   // 20261019 ZJH 说拷了几个
            emit copied();   // 20261019 ZJH 评审 A-3：设计页刷工具条
        }
        return true;   // 20261019 ZJH 处理了
    }
    if (nKey == Qt::Key_V) {   // 20261019 ZJH 粘贴（部分跳过时也说原因）
        const bool bOk = m_pSession->paste(&strWhy);   // 20261019 ZJH 粘贴
        emitEdited(bOk, strWhy);   // 20261019 ZJH 改成了 / 被拒
        if (bOk && !strWhy.isEmpty()) emit statusMessage(strWhy);   // 20261019 ZJH 部分跳过：说哪些
        return true;   // 20261019 ZJH 处理了
    }
    if (nKey == Qt::Key_A) {   // 20261019 ZJH 全选
        m_pSession->selectAll();   // 20261019 ZJH 全选
        emit selectionChanged();   // 20261019 ZJH 通知设计页
        m_pLayer->update();   // 20261019 ZJH 重画选择层
        return true;   // 20261019 ZJH 处理了
    }
    return false;   // 20261019 ZJH 别的 Ctrl 组合：不处理
}

// 20261019 ZJH 按键：处理了就不再往上传
void UiDesignCanvas::keyPressEvent(QKeyEvent* pEvent) {
    if (handleKey(pEvent)) { pEvent->accept(); return; }   // 20261019 ZJH 处理了：不再往上传
    QWidget::keyPressEvent(pEvent);   // 20261019 ZJH 没处理：交基类
}

// 20261019 ZJH 按下：抓手柄 / 点选 / 开始拉框（见头文件）
void UiDesignCanvas::mousePressEvent(QMouseEvent* pEvent) {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不处理
    setFocus(Qt::MouseFocusReason);   // 20261019 ZJH 点进工作区就接键盘
    const QPoint pt = pEvent->position().toPoint();   // 20261019 ZJH 按下点
    const QString strHit = m_pSession->widgetAt(toDesign(pt));   // 20261019 ZJH 点中的最上面那个
    if (pEvent->button() == Qt::RightButton) {   // 20261019 ZJH 右键：点在没选中的控件上先选它（菜单在 contextMenuEvent 里弹）
        if (!strHit.isEmpty() && !m_pSession->isSelected(strHit)) {   // 20261019 ZJH 没选中的才改选中
            m_pSession->select(strHit);   // 20261019 ZJH 选它
            emit selectionChanged();   // 20261019 ZJH 通知设计页
            m_pLayer->update();   // 20261019 ZJH 重画选择层
        }
        return;   // 20261019 ZJH 菜单等 contextMenuEvent
    }
    if (pEvent->button() != Qt::LeftButton) return;   // 20261019 ZJH 只认左键
    m_ptPress = pt;   // 20261019 ZJH 记下按下点
    m_bDragStarted = false;   // 20261019 ZJH 还没拖
    m_mapLive.clear();   // 20261019 ZJH 拖动中的位置清掉
    m_mapStart.clear();   // 20261019 ZJH 起点清掉
    m_strPressHit.clear();   // 20261019 ZJH 按下命中的清掉
    m_vecGuides.clear();   // 20261110 ZJH S1：上一次的参考线（不该还有）清掉
    const bool bCtrl = pEvent->modifiers() & Qt::ControlModifier;   // 20261019 ZJH 按着 Ctrl 没有
    const UiView& v = m_pSession->currentView();   // 20261019 ZJH 当前视图
    if (!bCtrl && m_pSession->selection().size() == 1) {   // 20261019 ZJH 单选时先看是不是抓在手柄上（改大小）
        if (const UiWidget* w = v.find(m_pSession->primary())) {   // 20261019 ZJH 主控件
            const UiHandle h = uiHandleAt(toScreen(w->rc), pt, kHandlePx);   // 20261019 ZJH 按下点在不在它的手柄上
            if (h != UiHandle::None) {   // 20261019 ZJH 在手柄上
                m_eDrag = Drag::Resize;   // 20261019 ZJH 开始改大小
                m_eHandle = h;   // 20261019 ZJH 记下手柄
                m_mapStart.insert(w->strId, w->rc);   // 20261019 ZJH 记下起点
                return;   // 20261019 ZJH 等移动
            }
        }
    }
    if (!strHit.isEmpty()) {   // 20261019 ZJH 点中了控件
        if (bCtrl) {   // 20261019 ZJH Ctrl 点：加减选（不拖）
            m_pSession->select(strHit, true);   // 20261019 ZJH 加减选
            m_eDrag = Drag::None;   // 20261019 ZJH 不拖
            emit selectionChanged();   // 20261019 ZJH 通知设计页
            m_pLayer->update();   // 20261019 ZJH 重画选择层
            return;   // 20261019 ZJH 不往下走
        }
        if (!m_pSession->isSelected(strHit)) {   // 20261019 ZJH 点没选中的：只选它
            m_pSession->select(strHit);   // 20261019 ZJH 只选它
            emit selectionChanged();   // 20261019 ZJH 通知设计页
        } else {
            m_strPressHit = strHit;   // 20261019 ZJH 点已选中的：可能要整群拖；松手没拖过就改成只选它
        }
        m_eDrag = Drag::Move;   // 20261019 ZJH 开始整群拖
        for (const QString& strId : m_pSession->selection()) {   // 20261019 ZJH 整群的起点
            if (const UiWidget* w = v.find(strId)) m_mapStart.insert(strId, w->rc);   // 20261019 ZJH 每个选中的起点
        }
        m_eHandle = UiHandle::None;   // 20261019 ZJH 不是改大小
        m_rcBand = QRect();   // 20261019 ZJH 不是拉框
        m_strGrab = strHit;   // 20261019 ZJH 抓的是哪一个（吸网格以它为准）
        m_pLayer->update();   // 20261019 ZJH 重画选择层
        return;   // 20261019 ZJH 等移动
    }
    if (!bCtrl) {   // 20261019 ZJH 空白处：清选中、开始拉框
        m_pSession->clearSelection();   // 20261019 ZJH 清选中
        emit selectionChanged();   // 20261019 ZJH 通知设计页
    }
    m_eDrag = Drag::Band;   // 20261019 ZJH 开始拉框
    m_rcBand = QRect(pt, QSize(1, 1));   // 20261019 ZJH 从按下点起
    m_pLayer->update();   // 20261019 ZJH 重画选择层
}

// 20261019 ZJH 移动：悬停换光标 / 拖动中只动预览（见头文件）
void UiDesignCanvas::mouseMoveEvent(QMouseEvent* pEvent) {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不处理
    const QPoint pt = pEvent->position().toPoint();   // 20261019 ZJH 鼠标此刻的位置
    if (m_eDrag == Drag::None) {   // 20261019 ZJH 没在拖：按悬停处换光标
        Qt::CursorShape eCursor = Qt::ArrowCursor;   // 20261019 ZJH 缺省箭头
        if (m_pSession->selection().size() == 1) {   // 20261019 ZJH 单选时才看手柄
            if (const UiWidget* w = m_pSession->currentView().find(m_pSession->primary())) {   // 20261019 ZJH 主控件
                switch (uiHandleAt(toScreen(w->rc), pt, kHandlePx)) {   // 20261019 ZJH 悬停在哪个手柄上
                case UiHandle::TopLeft: case UiHandle::BottomRight: eCursor = Qt::SizeFDiagCursor; break;   // 20261019 ZJH 左上 / 右下：斜向
                case UiHandle::TopRight: case UiHandle::BottomLeft: eCursor = Qt::SizeBDiagCursor; break;   // 20261019 ZJH 右上 / 左下：反斜向
                case UiHandle::Left: case UiHandle::Right: eCursor = Qt::SizeHorCursor; break;   // 20261019 ZJH 左 / 右：横向
                case UiHandle::Top: case UiHandle::Bottom: eCursor = Qt::SizeVerCursor; break;   // 20261019 ZJH 上 / 下：竖向
                case UiHandle::None: break;   // 20261019 ZJH 不在手柄上
                }
            }
        }
        if (eCursor == Qt::ArrowCursor && !m_pSession->widgetAt(toDesign(pt)).isEmpty()) eCursor = Qt::SizeAllCursor;   // 20261019 ZJH 控件上：可拖
        setCursor(eCursor);   // 20261019 ZJH 换光标
        return;   // 20261019 ZJH 悬停到此为止
    }
    if (!m_bDragStarted && (pt - m_ptPress).manhattanLength() < QApplication::startDragDistance()) return;   // 20261019 ZJH 还不算拖
    m_bDragStarted = true;   // 20261019 ZJH 过了拖动距离：算拖
    const QPoint ptScr = pt - m_ptPress;   // 20261019 ZJH 屏幕位移
    const double dS = m_dScale > 0 ? m_dScale : 1.0;   // 20261019 ZJH 缩放（不除零）
    const QPoint ptD(qRound(ptScr.x() / dS), qRound(ptScr.y() / dS));   // 20261019 ZJH 设计位移
    const UiView& v = m_pSession->currentView();   // 20261019 ZJH 当前视图
    if (m_eDrag == Drag::Resize && !m_mapStart.isEmpty()) {   // 20261019 ZJH 改大小：吸网格、最小尺寸、不出界（uiResizeRect）
        const QString strId = m_mapStart.constBegin().key();   // 20261019 ZJH 在改大小的那一个
        const UiWidget* w = v.find(strId);   // 20261019 ZJH 它的控件
        const UiKindSpec* pSpec = w ? uiKindSpec(w->strKind) : nullptr;   // 20261019 ZJH 种类规格
        const QSize szMin = pSpec ? pSpec->szMin : QSize(1, 1);   // 20261019 ZJH 最小尺寸
        // 20261110 ZJH S1：手柄管的边靠近别的控件的边 / 工作区四边时贴上去（优先于网格；按住 Alt 不贴），贴到的线记进 m_vecGuides 由选择层画
        const QRect rcLive = uiResizeRectSnapped(m_mapStart.value(strId), m_eHandle, ptD, szMin, v.sz, gridForDrag(), otherRects({strId}),
                                                 snapThresholdFor(pEvent->modifiers()), kUiPanelGap, &m_vecGuides);
        applyLiveRects({{strId, rcLive}});   // 20261019 ZJH 只动预览
        return;   // 20261019 ZJH 等下一次移动 / 松手
    }
    if (m_eDrag == Drag::Move && !m_mapStart.isEmpty()) {   // 20261019 ZJH 整群挪：抓的那个吸网格，其余跟着（uiMoveGroup）
        const QString& strGrab = m_strGrab;   // 20261019 ZJH 按下时抓的那个
        QStringList lstIds;   // 20261019 ZJH 在拖的编号（按选中顺序）
        QVector<QRect> vecStart;   // 20261019 ZJH 对应的起点
        for (const QString& strId : m_pSession->selection()) {   // 20261019 ZJH 按选中顺序
            if (!m_mapStart.contains(strId)) continue;   // 20261019 ZJH 没起点（不该有）：跳过
            lstIds << strId;   // 20261019 ZJH 记编号
            vecStart << m_mapStart.value(strId);   // 20261019 ZJH 记起点
        }
        const int nGrab = std::max(0, static_cast<int>(lstIds.indexOf(strGrab)));   // 20261019 ZJH 抓的那个排第几（找不到当第一个）
        // 20261110 ZJH S1：抓着的那个的边 / 整群外接框的边靠近别的控件的边 / 工作区四边时贴上去（优先于网格；按住 Alt 不贴；群内控件不当参照物）
        const QVector<QRect> vecOut = uiMoveGroupSnapped(vecStart, nGrab, ptD, v.sz, gridForDrag(), otherRects(lstIds),
                                                         snapThresholdFor(pEvent->modifiers()), kUiPanelGap, &m_vecGuides);   // 20261019 ZJH 整群挪：抓的那个吸网格，其余跟着
        QHash<QString, QRect> mapLive;   // 20261019 ZJH 拖动中的位置
        for (int i = 0; i < lstIds.size(); ++i) mapLive.insert(lstIds.at(i), vecOut.at(i));   // 20261019 ZJH 按编号收
        applyLiveRects(mapLive);   // 20261019 ZJH 只动预览
        return;   // 20261019 ZJH 等下一次移动 / 松手
    }
    if (m_eDrag == Drag::Band) {   // 20261019 ZJH 拉框
        m_rcBand = QRect(m_ptPress, pt).normalized();   // 20261019 ZJH 拉框矩形
        m_pLayer->update();   // 20261019 ZJH 重画选择层
    }
}

// 20261019 ZJH 松手：一次交会话（见头文件）
void UiDesignCanvas::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (!m_pSession || pEvent->button() != Qt::LeftButton) return;   // 20261019 ZJH 没会话 / 不是左键：不处理
    const Drag eDrag = m_eDrag;   // 20261019 ZJH 这次在做的拖动
    m_eDrag = Drag::None;   // 20261019 ZJH 不在拖了
    if (eDrag == Drag::Move || eDrag == Drag::Resize) {   // 20261019 ZJH 移动 / 改大小
        if (m_bDragStarted && !m_mapLive.isEmpty()) {   // 20261019 ZJH 拖过：一次交会话（一步撤销）
            const QHash<QString, QRect> mapCommit = m_mapLive;   // 20261019 ZJH 这次拖到的位置
            m_mapLive.clear();   // 20261019 ZJH 清掉拖动中的位置
            const bool bChanged = m_pSession->commitGeometry(mapCommit);   // 20261019 ZJH 一次交会话（一步撤销）
            if (!bChanged) placePreviews();   // 20261019 ZJH 原地放下：预览回到会话里的位置
            emitEdited(bChanged);   // 20261019 ZJH 改成了：通知设计页
        } else if (!m_strPressHit.isEmpty()) {   // 20261019 ZJH 点了已选中的、没拖：改成只选它
            m_pSession->select(m_strPressHit);   // 20261019 ZJH 只选它
            emit selectionChanged();   // 20261019 ZJH 通知设计页
        }
    } else if (eDrag == Drag::Band) {
        if (m_bDragStarted) {   // 20261019 ZJH 拉过框：框到的选上（Ctrl：加到已选里）
            const QRect rcD(toDesign(m_rcBand.topLeft()), toDesign(m_rcBand.bottomRight()));   // 20261019 ZJH 拉框换算成设计坐标
            QStringList lstIds = m_pSession->widgetsIn(rcD.normalized());   // 20261019 ZJH 与框相交的控件
            if (pEvent->modifiers() & Qt::ControlModifier) {   // 20261019 ZJH Ctrl：加到已选里
                QStringList lstAll = m_pSession->selection();   // 20261019 ZJH 原来选中的
                for (const QString& strId : lstIds) if (!lstAll.contains(strId)) lstAll << strId;   // 20261019 ZJH 加上框到的（不重复）
                lstIds = lstAll;   // 20261019 ZJH 换成合起来的
            }
            m_pSession->selectOnly(lstIds);   // 20261019 ZJH 选上
            emit selectionChanged();   // 20261019 ZJH 通知设计页
        }
        m_rcBand = QRect();   // 20261019 ZJH 不再画拉框
    }
    m_mapStart.clear();   // 20261019 ZJH 起点清掉
    m_strPressHit.clear();   // 20261019 ZJH 按下命中的清掉
    m_bDragStarted = false;   // 20261019 ZJH 不在拖了
    m_vecGuides.clear();   // 20261110 ZJH S1：松手，参考线消失
    m_pLayer->update();   // 20261019 ZJH 重画选择层
}

// 20261019 ZJH 右键菜单（见头文件）
QMenu* UiDesignCanvas::buildContextMenu(QWidget* pParent) {
    auto* pMenu = new QMenu(pParent);   // 20261019 ZJH 菜单（调用方负责删）
    m_pMenu = pMenu;   // 20261019 ZJH 记下：会话换了 / 设计页关了就把它关掉（评审 A-I1）
    if (!m_pSession) return pMenu;   // 20261019 ZJH 没会话：空菜单
    UiEditSession* s = m_pSession;   // 20261019 ZJH 会话
    const bool bSel = !s->selection().isEmpty();   // 20261019 ZJH 有没有选中
    const auto add = [this, pMenu](const QString& strText, bool bEnabled, const std::function<void()>& fn) {   // 20261019 ZJH 加一项：可不可点、点了做什么
        QAction* pAct = pMenu->addAction(strText);   // 20261019 ZJH 菜单项
        pAct->setEnabled(bEnabled);   // 20261019 ZJH 可不可点
        connect(pAct, &QAction::triggered, this, fn);   // 20261019 ZJH 点了做
        return pAct;   // 20261019 ZJH 交出去
    };
    // 20261019 ZJH 剪贴四项。动作一律现取 m_pSession 并判空，**不抓上面那个 s**：菜单 exec 期间事件循环照转，
    // PLC 远程换型会关设计页、删会话（RunWindow::closeUiDesigner），之后再点菜单项拿到的就是悬空指针
    add(QCoreApplication::translate("quartz::ui::UiDesignCanvas", "剪切"), bSel, [this] {   // 20261019 ZJH 剪切
        if (!m_pSession) return;   // 20261019 ZJH 会话已关：不做
        QString strWhy;            // 20261019 ZJH 被拒原因
        emitEdited(m_pSession->cutSelected(&strWhy), strWhy);   // 20261019 ZJH 剪成了 / 说原因
    });
    add(QCoreApplication::translate("quartz::ui::UiDesignCanvas", "复制"), bSel, [this] {   // 20261019 ZJH 复制
        if (!m_pSession) return;   // 20261019 ZJH 会话已关：不做
        if (m_pSession->copySelected()) {   // 20261019 ZJH 拷了：说拷了几个，「粘贴」可点
            emit statusMessage(QCoreApplication::translate("quartz::ui::UiDesignCanvas", "已复制 %1 个控件").arg(m_pSession->selection().size()));   // 20261019 ZJH 说拷了几个
            emit copied();   // 20261019 ZJH 评审 A-3：设计页刷工具条（右键菜单这一路）
        }
    });
    add(QCoreApplication::translate("quartz::ui::UiDesignCanvas", "粘贴"), s->canPaste(), [this] {   // 20261019 ZJH 粘贴（复制过才可点）
        if (!m_pSession) return;   // 20261019 ZJH 会话已关：不做
        QString strWhy;   // 20261019 ZJH 被拒 / 部分跳过的原因
        const bool bOk = m_pSession->paste(&strWhy);   // 20261019 ZJH 粘贴
        emitEdited(bOk, strWhy);   // 20261019 ZJH 改成了 / 被拒
        if (bOk && !strWhy.isEmpty()) emit statusMessage(strWhy);   // 20261019 ZJH 部分跳过：说哪些
    });
    add(QCoreApplication::translate("quartz::ui::UiDesignCanvas", "删除"), bSel, [this] {   // 20261019 ZJH 删除
        if (!m_pSession) return;   // 20261019 ZJH 会话已关：不做
        QString strWhy;            // 20261019 ZJH 被拒原因
        emitEdited(m_pSession->removeSelected(&strWhy), strWhy);   // 20261019 ZJH 删成了 / 说原因
    });
    pMenu->addSeparator();   // 20261019 ZJH 分隔
    // 20261019 ZJH 层次四种（R2）
    for (const auto& pr : QVector<QPair<QString, UiZOrder>>{   // 20261019 ZJH 四种：菜单字 + 操作
             {QCoreApplication::translate("quartz::ui::UiDesignCanvas", "上移一层"), UiZOrder::Raise},   // 20261019 ZJH 上移一层
             {QCoreApplication::translate("quartz::ui::UiDesignCanvas", "下移一层"), UiZOrder::Lower},   // 20261019 ZJH 下移一层
             {QCoreApplication::translate("quartz::ui::UiDesignCanvas", "置于顶层"), UiZOrder::Front},   // 20261019 ZJH 置于顶层
             {QCoreApplication::translate("quartz::ui::UiDesignCanvas", "置于底层"), UiZOrder::Back}}) {   // 20261019 ZJH 置于底层
        const UiZOrder eOp = pr.second;   // 20261019 ZJH 这一项的层次操作
        add(pr.first, bSel, [this, eOp] { if (m_pSession) emitEdited(m_pSession->zOrderSelected(eOp)); });   // 20261019 ZJH 会话还在才改
    }
    pMenu->addSeparator();   // 20261019 ZJH 分隔
    // 20261019 ZJH 群组对齐六种（两个以上才可点）
    QMenu* pAlign = pMenu->addMenu(QCoreApplication::translate("quartz::ui::UiDesignCanvas", "对齐"));
    pAlign->setEnabled(s->selection().size() >= 2);   // 20261019 ZJH 两个以上才可点
    const QVector<QPair<QString, UiAlign>> vecAlign = {   // 20261019 ZJH 六种对齐
        {QCoreApplication::translate("quartz::ui::UiDesignCanvas", "左对齐"), UiAlign::Left},   // 20261019 ZJH 左
        {QCoreApplication::translate("quartz::ui::UiDesignCanvas", "水平居中"), UiAlign::HCenter},   // 20261019 ZJH 水平居中
        {QCoreApplication::translate("quartz::ui::UiDesignCanvas", "右对齐"), UiAlign::Right},   // 20261019 ZJH 右
        {QCoreApplication::translate("quartz::ui::UiDesignCanvas", "顶对齐"), UiAlign::Top},   // 20261019 ZJH 顶
        {QCoreApplication::translate("quartz::ui::UiDesignCanvas", "垂直居中"), UiAlign::VCenter},   // 20261019 ZJH 垂直居中
        {QCoreApplication::translate("quartz::ui::UiDesignCanvas", "底对齐"), UiAlign::Bottom}};   // 20261019 ZJH 底
    for (const auto& pr : vecAlign) {   // 20261019 ZJH 逐项加进子菜单
        const UiAlign e = pr.second;   // 20261019 ZJH 这一项的对齐方式
        QAction* pAct = pAlign->addAction(pr.first);   // 20261019 ZJH 子菜单项
        connect(pAct, &QAction::triggered, this, [this, e] { if (m_pSession) emitEdited(m_pSession->alignSelected(e)); });   // 20261019 ZJH 点了就对齐（会话还在才对齐）
    }
    return pMenu;   // 20261019 ZJH 交出去
}

// 20261019 ZJH 右键：弹菜单
void UiDesignCanvas::contextMenuEvent(QContextMenuEvent* pEvent) {
    QMenu* pMenu = buildContextMenu(this);   // 20261019 ZJH 建菜单
    pMenu->exec(pEvent->globalPos());   // 20261019 ZJH 动作在 exec 期间触发（会话改完由设计页刷新）
    pMenu->deleteLater();               // 20261019 ZJH 不在它自己的信号里删
}

// 20261019 ZJH 拖进来：只收控件库的种类 MIME
void UiDesignCanvas::dragEnterEvent(QDragEnterEvent* pEvent) {
    if (pEvent->mimeData()->hasFormat(QLatin1String(kUiKindMime))) pEvent->acceptProposedAction();   // 20261019 ZJH 只收控件库拖来的
}

// 20261019 ZJH 拖动中：预示落点
void UiDesignCanvas::dragMoveEvent(QDragMoveEvent* pEvent) {
    if (!m_pSession || !pEvent->mimeData()->hasFormat(QLatin1String(kUiKindMime))) return;   // 20261019 ZJH 没会话 / 不是控件库来的：不收
    pEvent->acceptProposedAction();   // 20261019 ZJH 接受
    const QString strKind = QString::fromUtf8(pEvent->mimeData()->data(QLatin1String(kUiKindMime)));   // 20261019 ZJH 种类键
    // 20261110 ZJH S1：落点与真落下用同一份算法（dropRectFor：缺省尺寸、贴边优先于网格、夹进工作区；按住 Alt 不贴边），参考线一并更新
    const QRect rcD = dropRectFor(strKind, pEvent->position().toPoint(), pEvent->modifiers());
    m_rcDrop = toScreen(rcD);   // 20261019 ZJH 预示落下后的样子（与插入同一套吸附与夹边）
    m_pLayer->update();   // 20261019 ZJH 重画选择层
}

// 20261019 ZJH 拖出去：不再预示
void UiDesignCanvas::dragLeaveEvent(QDragLeaveEvent*) {
    m_rcDrop = QRect();   // 20261019 ZJH 拖出去了：不再预示
    m_vecGuides.clear();   // 20261110 ZJH S1：参考线也不画了
    m_pLayer->update();   // 20261019 ZJH 重画选择层
}

// 20261019 ZJH 落下：插入（见头文件）
void UiDesignCanvas::dropEvent(QDropEvent* pEvent) {
    m_rcDrop = QRect();   // 20261019 ZJH 不再预示
    m_pLayer->update();   // 20261019 ZJH 重画选择层
    if (!m_pSession || !pEvent->mimeData()->hasFormat(QLatin1String(kUiKindMime))) return;   // 20261019 ZJH 没会话 / 不是控件库来的：不收
    const QString strKind = QString::fromUtf8(pEvent->mimeData()->data(QLatin1String(kUiKindMime)));   // 20261019 ZJH 种类键
    QString strWhy;   // 20261019 ZJH 被拒原因
    // 20261110 ZJH S1：落点先由 dropRectFor 算好（贴边优先于网格），会话那头不再吸网格（bSnapGrid 假）——与预示的那一块是同一个矩形
    const QRect rcDrop = dropRectFor(strKind, pEvent->position().toPoint(), pEvent->modifiers());
    m_vecGuides.clear();   // 20261110 ZJH 落下了：参考线消失
    const QString strId = m_pSession->insertWidget(strKind, rcDrop.topLeft(), &strWhy, false);   // 20261019 ZJH 落在落点（吸网格、夹边）
    pEvent->acceptProposedAction();   // 20261019 ZJH 接受
    emitEdited(!strId.isEmpty(), strWhy);   // 20261019 ZJH 插上了：通知设计页；插不了：说原因
}

}
