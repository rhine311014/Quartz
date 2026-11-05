// 20261021 ZJH Q16c-P1（设计 R1，取舍 C-a / C-b / C-c）：颜色识别的参数——多个颜色类（U / V 两维高斯，存在 classes 里），
// 一个框按格等分，每格判一种颜色（MERLIC Recognize Color）
#pragma once
#include "ColorClasses.h"   // 20261021 ZJH 颜色模型（abi 下的纯头文件，取样模块也用这一份）
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::tools {

// 20261021 ZJH 读码框同款的轴对齐框（placeRect1Roi 只认这四个成员）
struct ColorRect1 {
    double dR1 = 0.0, dC1 = 0.0, dR2 = 100.0, dC2 = 100.0;   // 20261021 ZJH 缺省同 specs()
};

// 20260903 ZJH 参数声明与「ParamSet 到成员」的映射单独一对文件（06检测工具 README 的分工）：算法文件里不出现字符串键
class ColorRecognizeParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr, QStringList* pCorrections = nullptr);  // 20261031 ZJH 校验并装入参数，可选收钳位记录
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 参数写成 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回，走同一条校验
    QString imageFrom() const { return m_strImageFrom; }                 // 20261021 ZJH 输入图键（要三通道）
    const ColorRect1& roi() const { return m_roi; }                      // 20261021 ZJH 识别框（跟随基准）
    int cells() const { return m_nCells; }                               // 20261021 ZJH 等分几格
    bool cellsAlongRows() const { return m_bAlongRows; }                 // 20261021 ZJH 假 = 沿列向分格（横排），真 = 沿行向（竖排）
    QString teachName() const { return m_strTeachName; }                 // 20261021 ZJH 取样教的颜色名（工具自己不读，界面读）
    const QVector<abi::ColorClass>& classes() const { return m_vecClasses; }   // 20261021 ZJH 已教的颜色类
    QString classesJson() const { return m_strClasses; }                 // 20261021 ZJH 原文（存盘原样写回）
    double minScore() const { return m_dMinScore; }                      // 20261021 ZJH 像素分数下限（0–1）
    double minRatio() const { return m_dMinRatio; }                      // 20261021 ZJH 归类像素占比下限（0–1）
    double noiseAug() const { return m_dNoiseAug; }                      // 20261021 ZJH 噪声扩展（U / V 灰度单位）
    bool showName() const { return m_bShowName; }                        // 20261021 ZJH 叠加里写颜色名
    QStringList expect() const { return m_lstExpect; }                   // 20261021 ZJH 期望（一格一个，* = 不管；空 = 只要求不 unknown）
private:
    QString m_strImageFrom = QStringLiteral("图像源.image");                // 20261031 ZJH 输入图键，缺省接图像源的图
    ColorRect1 m_roi;  // 20261031 ZJH 识别框
    int     m_nCells = 1;  // 20261031 ZJH 格数，缺省 1
    bool    m_bAlongRows = false;  // 20261031 ZJH 缺省横排（沿列向分格）
    QString m_strTeachName = QStringLiteral("颜色1");  // 20261031 ZJH 取样教的颜色名，缺省「颜色1」
    QString m_strClasses;          // 20261031 ZJH 颜色类的 JSON 原文
    QVector<abi::ColorClass> m_vecClasses;           // 20261031 ZJH 解析好的颜色类
    double  m_dMinScore = 0.01;                      // 20261031 ZJH 像素分数下限，缺省 0.01
    double  m_dMinRatio = 0.5;                       // 20261031 ZJH 归类占比下限，缺省 0.5
    double  m_dNoiseAug = 0.0;                       // 20261031 ZJH 噪声扩展，缺省 0
    bool    m_bShowName = true;                      // 20261031 ZJH 图上写颜色名，缺省写
    QString m_strExpect;  // 20261031 ZJH 期望颜色原文
    QStringList m_lstExpect;  // 20261031 ZJH 期望颜色按逗号拆开的列表
};

}
