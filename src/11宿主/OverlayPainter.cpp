// 20260913 ZJH 烧叠加图的实现。
#include "OverlayPainter.h"

#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <cstring>

namespace quartz::host {

namespace {

// 20260913 ZJH 语义色。取值抄自 src/09界面/主题/Theme.cpp 的浅色令牌
// （colorOk #1A9B4B / colorNg #C62839 / colorAccent #1F7FE0）。
// 抄而不是复用：Theme 长在 quartz_ui 里，本 DLL 不能依赖界面层，
// 而把颜色表下沉到 abi 是跨线改动，要界面线点头。改主题色时两处一起改
QColor colorOf(abi::OverlayColor color) {
    // 20261031 ZJH 按语义色选颜色：合格走绿系，不合格走红系，参考信息跳出后返回强调色
    switch (color) {
    case abi::OverlayColor::Ok: return QColor(0x1A, 0x9B, 0x4B);   // 合格：绿系
    case abi::OverlayColor::Ng: return QColor(0xC6, 0x28, 0x39);   // 不合格：红系
    case abi::OverlayColor::Info: break;                           // 参考信息：强调色
    }
    return QColor(0x1F, 0x7F, 0xE0);  // 20261031 ZJH 参考信息（Info）走到这里：返回强调色
}

// 20260913 ZJH 图元坐标是**原图像素坐标，col = x、row = y**（见 abi/Overlay.h）。
// 把这个换算收在一处，免得每种图元各写一遍、其中一处把行列写反——
// 那种错在正方形 ROI 上完全看不出来
QPointF toXy(double dRow, double dCol) { return QPointF(dCol, dRow); }

}   // namespace

// 20261031 ZJH 把叠加图元烧进底图，产出 RGB888 格式的图。底图或通道数不合法时返回空图
QImage bakeOverlay(const BaseImage& base, const QVector<abi::OverlayItem>& overlays) {
    if (!base.pData || base.nWidth <= 0 || base.nHeight <= 0) return QImage();  // 20261031 ZJH 没有像素或宽高非正：返回空图
    if (base.nChannels != 1 && base.nChannels != 3) return QImage();            // 20261031 ZJH 只认 1 或 3 通道，其余返回空图

    QImage img(base.nWidth, base.nHeight, QImage::Format_RGB888);               // 20261031 ZJH 新建 RGB888 的目标图，宽高同底图
    if (img.isNull()) return img;  // 20261031 ZJH 目标图分配失败：把这张空图原样返回

    // 20260913 ZJH 铺底图。逐行走：QImage 自己的 bytesPerLine 有 4 字节对齐填充，
    // 与源的 nStride 不是一回事，一次 memcpy 拷整幅会错位
    for (int r = 0; r < base.nHeight; ++r) {
        uchar*               pDst = img.scanLine(r);  // 20261031 ZJH 目标图第 r 行的首地址
        const unsigned char* pSrc = base.pData + static_cast<size_t>(r) * base.nStride;  // 20261031 ZJH 底图第 r 行的首地址（按源行距定位）
        // 20261031 ZJH 按底图通道数分两路：灰度要铺成三通道，彩色整行直接拷
        if (base.nChannels == 1) {
            // 20260913 ZJH 灰度铺成三通道：三个分量同值。不这么做就没法在上面画彩色叠加
            for (int c = 0; c < base.nWidth; ++c) {
                pDst[c * 3 + 0] = pSrc[c];  // 20261031 ZJH R 分量取灰度值
                pDst[c * 3 + 1] = pSrc[c];  // 20261031 ZJH G 分量取灰度值
                pDst[c * 3 + 2] = pSrc[c];  // 20261031 ZJH B 分量取灰度值
            }
        } else {  // 20261031 ZJH 三通道底图：次序已经是 RGB
            std::memcpy(pDst, pSrc, static_cast<size_t>(base.nWidth) * 3);  // 20261031 ZJH 整行直接拷，共图宽乘 3 个字节
        }
    }

    if (overlays.isEmpty()) return img;  // 20261031 ZJH 没有叠加图元：直接返回铺好的底图

    QPainter p(&img);                    // 20261031 ZJH 绘制器，直接画在目标图上
    // 20260913 ZJH 开抗锯齿：这张图的唯一用途就是给人看。量测用的精确坐标走的是检查项，
    // 不靠数这张图上的像素，所以这里可以为好看让步
    p.setRenderHint(QPainter::Antialiasing, true);
    // 20260913 ZJH 一律只描边不填充。填充会把被测特征盖住——叠加是用来指认的，不是用来涂的
    p.setBrush(Qt::NoBrush);

    // 20261031 ZJH 逐个叠加图元绘制
    for (const abi::OverlayItem& it : overlays) {
        QPen pen(colorOf(it.color));  // 20261031 ZJH 按语义色建画笔
        pen.setWidth(1);              // 20261031 ZJH 线宽 1 像素
        // 20260913 ZJH 余弦线宽关掉：线宽跟着缩放变会让不同图幅上的叠加粗细不一
        pen.setCosmetic(false);
        p.setPen(pen);                // 20261031 ZJH 启用这支画笔

        // 20261031 ZJH 按图元种类分别绘制
        switch (it.kind) {
        case abi::OverlayKind::Polyline:  // 20261031 ZJH 折线
            if (it.pts.size() >= 2) p.drawPolyline(QPolygonF(it.pts));  // 20261031 ZJH 至少 2 个顶点才画折线
            break;
        case abi::OverlayKind::Circle:    // 20261031 ZJH 圆
            p.drawEllipse(toXy(it.dRow, it.dCol), it.dRadius, it.dRadius);  // 20261031 ZJH 以圆心（列、行）和半径画圆，两个半径相同
            break;
        case abi::OverlayKind::Rect:      // 20261031 ZJH 矩形（四个角点）
            // 20260913 ZJH 四个角点（左上、右上、右下、左下），画成**闭合**多边形。
            // 用 drawPolyline 会缺最后一条边——旋转矩形上一眼就看得出来
            if (it.pts.size() >= 4) p.drawPolygon(QPolygonF(it.pts));
            break;
        case abi::OverlayKind::Text:  // 20261031 ZJH 文字
            // 20260913 ZJH 画文字要字体数据库，而字体数据库要平台插件。
            // 本 DLL 在 HostCore 里已把 QT_QPA_PLATFORM 设成 offscreen 并部署了插件，
            // 所以在 DLL 里跑得通；直接编进测试目标时（只有 QCoreApplication）跑不通，
            // 所以 TestOverlayPainter.cpp 里没有文字用例，文字由探针子进程覆盖
            if (!it.strText.isEmpty() && !it.pts.isEmpty()) {
                p.drawText(it.pts.front(), it.strText);  // 20261031 ZJH 在锚点处写文字
            }
            break;
        }
    }
    return img;  // 20261031 ZJH 返回烧好叠加的图
}

}   // namespace quartz::host
