#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260918 ZJH P3（用户 09-18 对照参考软件 XXVision 的 ImageTransform）：把图**重新摆一次**。
//
// 与 22几何校正 的分工必须说清楚，否则两个节点会互相抢活：
//   · 几何校正管的是「**跟着零件走**的几何」——摆正（用上游基准的逆把件搬回参考位姿）、
//     圆环展开、按 ROI 裁剪。它的每个几何参数都过 BaseTransform，会跟随基准。
//   · 本节点管的是「**与零件无关的、固定的**几何」——相机装反了要镜像、镜头转了 90° 要转回来、
//     图太大要整幅缩一半、工件斜着拍成梯形要拉成矩形。这些都是**装机时定一次、之后不再动**的量，
//     不跟基准走。
// 四种模式：
//   · rotate（旋转任意角）—— 几何校正的「摆正」只能转到基准指定的角度；相机装歪 30° 这种
//     固定偏差没有基准可依，就得在这里填一个死角度。
//   · mirror（镜像）—— 相机装在反射镜后面、或者从背面拍，图是左右颠倒的。这个项目此前
//     **一个镜像算子都没有**，遇上就只能改相机安装。
//   · resize（缩放到指定尺寸）—— 几何校正要缩放必须先裁一个框；整幅等比缩小（1.5 亿像素相机
//     先降到四分之一再跑粗定位）在那里表达不出来。
//   · projective（四点透视）—— 几何校正的头注里写明「v1 不做，因为要四组点对应或一份标定」。
//     这里做的正是前者：用户在图上点四个角，本节点把这个四边形拉成一个正矩形。梯形失真的
//     标签、斜着拍的屏幕、带角度的读码面，拉正之后下游的卡尺与 OCR 才站得住。
//     （标定那条路仍归标定线的 ICalibView，两者不冲突：一个是现场手点、一个是精密标定。）
//
// 插值方式三档在四种模式下都合法（zoom_image_size 不收 'bicubic'，所以不放它）。
class ImageTransformParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString imageFrom() const { return m_strImageFrom; }
    QString mode() const { return m_strMode; }
    QString interpolation() const { return m_strInterpolation; }
    double  angleDeg() const { return m_dAngleDeg; }
    bool    keepSize() const { return m_bKeepSize; }
    QString mirrorMode() const { return m_strMirrorMode; }
    int     outWidth() const { return m_nOutWidth; }
    int     outHeight() const { return m_nOutHeight; }
    QString imageFromB() const { return m_strImageFromB; }   // 20261021 ZJH Q16c-P4：拼接的第二张图
    bool    tileVertical() const { return m_bTileVertical; } // 20261021 ZJH 上下拼（假 = 左右）
    // 20260918 ZJH 四点透视的源四边形：**左上 → 右上 → 右下 → 左下**，与输出矩形的四角一一对应。
    // 顺序是本节点唯一的隐含约定，参数标签里写死了序号，界面上照着点就不会错
    double  srcRow(int nIdx) const { return m_arrSrcRow[nIdx]; }
    double  srcCol(int nIdx) const { return m_arrSrcCol[nIdx]; }

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    QString m_strMode = QStringLiteral("rotate");
    QString m_strInterpolation = QStringLiteral("bilinear");
    double  m_dAngleDeg = 90.0;
    bool    m_bKeepSize = true;
    QString m_strMirrorMode = QStringLiteral("column");
    int     m_nOutWidth = 512, m_nOutHeight = 512;
    QString m_strImageFromB;           // 20261021 ZJH Q16c-P4（缺省空 = 没接）
    bool    m_bTileVertical = false;
    double  m_arrSrcRow[4] = {0.0, 0.0, 511.0, 511.0};
    double  m_arrSrcCol[4] = {0.0, 511.0, 511.0, 0.0};
};

}   // namespace quartz::tools
