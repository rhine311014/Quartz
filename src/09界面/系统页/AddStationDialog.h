#pragma once
// ============================================================================
// 20261024 ZJH P2-a3 「加工位」小框（第 2 级，从调机态左栏「＋ 加工位」开；原型 v13 stationDialog）。
// 20261103 ZJH P5：对位另选工艺模板、运控平台（照原型 stationDialog；建好后在六步页里照样能改）。
// 一行：检测 / 对位、名字；检测填相机（20261026 ZJH P2-c4：多台用顿号隔开、每台一个图像源；20261103 ZJH 另有台数框，补的自动起名），
// 对位选对位方式 + Mark 数 + 相机台数（20261107 ZJH S1，原来填拍照位置数）、相机自动挑空闲的、Mark 按相机轮流分。
// 规则与「新建方案」框的一行同一套（NewSolution.h：nextFreeName / autoAlignCameras / newStationRowProblem）。
// 「加工位」= 交给开框的人（fnCreate：组合根过产线闸、改方案、重装、重铺），拒了写红字、框不关；回车不等于「加工位」。
// 原型的「照抄某工位的工具」「触发方式」a3 不做（新检测工位只带图像源、连续采集；触发在图像源里改）
// ============================================================================
#include "NewSolution.h"   // NewStationRow：交出去的一行

#include <QDialog>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include <functional>

class QComboBox;  // 20261031 ZJH 前置声明：只用指针，免得头文件拖进整套控件头
class QFormLayout;  // 20261103 ZJH 前置声明：表单（整行显隐）
class QLabel;     // 20261031 ZJH 前置声明：标签
class QLineEdit;  // 20261031 ZJH 前置声明：单行输入框
class QPushButton;  // 20261031 ZJH 前置声明：按钮
class QSpinBox;     // 20261031 ZJH 前置声明：整数调整框

namespace quartz::ui {

// 20261031 ZJH 「加工位」小框：选检测或对位、填名字与相机或拍照位置数，落进方案交给开框的人
class AddStationDialog : public QDialog {
    Q_OBJECT
public:
    // 20261024 ZJH 交回真 = 已进方案（*pErr 非空时是附带的告警，框照样关）；假 = 没加、*pErr 写原因（红字、框不关）
    using CreateFn = std::function<bool(const NewStationRow& row, QString* pErr)>;

    // 20261024 ZJH oCameraCatalog = 当前方案的相机段；lstTakenNames = 已有的工位名（缺省名避开）；lstTakenCameras = 已有工位用着的相机（缺省相机、对位分相机避开）
    AddStationDialog(const QJsonObject& oCameraCatalog, const QStringList& lstTakenNames, const QStringList& lstTakenCameras, CreateFn fnCreate,
                     QWidget* pParent = nullptr);

    QString warning() const { return m_strWarning; }   // 20261024 ZJH 加成了但有告警（重装没成）：开框的人摆到底栏

    // 20261024 ZJH 用例入口
    QComboBox*   kindCombo() const { return m_pKind; }
    QLineEdit*   nameEdit() const { return m_pName; }  // 20261031 ZJH 名字输入框
    QComboBox*   cameraCombo() const { return m_pCamera; }  // 20261031 ZJH 检测工位的相机下拉框
    QSpinBox*    cameraCountSpin() const { return m_pCamCount; }      // 20261103 ZJH 检测工位的相机台数
    QLabel*      inspectionCamerasLabel() const { return m_pInspectCams; }   // 20261103 ZJH 检测工位多台时列出的全部相机
    // 20261107 ZJH S1：对位工位的「拍照位置数」换成对位方式 + Mark 数 + 相机台数（positionsSpin 撤了）
    QComboBox*   alignModeCombo() const { return m_pAlignMode; }        // 20261107 ZJH 对位方式（数据 = ref / fixture / other）
    QSpinBox*    marksSpin() const { return m_pMarks; }                  // 20261107 ZJH Mark 数
    QSpinBox*    alignCameraCountSpin() const { return m_pAlignCamCount; }   // 20261107 ZJH 相机台数（没改过时跟着 Mark 数）
    QComboBox*   templateCombo() const { return m_pTemplate; }   // 20261103 ZJH P5 对位工位的工艺模板
    QComboBox*   platformCombo() const { return m_pPlatform; }   // 20261103 ZJH P5 对位工位的运控平台
    QLabel*      alignCamerasLabel() const { return m_pAlignCams; }  // 20261031 ZJH 对位工位分到的相机那行字
    QLabel*      errorLabel() const { return m_pError; }             // 20261031 ZJH 拒绝原因的红字标签
    QPushButton* createButton() const { return m_pCreate; }          // 20261031 ZJH 「加工位」按钮
    QPushButton* cancelButton() const { return m_pCancel; }          // 20261031 ZJH 「取消」按钮
    // 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件，没办法像检测一样选自己的文件」）：图像来源（同新建方案框）
    QComboBox*   sourceCombo() const { return m_pSource; }           // 20261104 ZJH 0 相机 / 1 图片文件夹 / 2 单张图片
    QString      sourcePath() const { return m_strSourcePath; }      // 20261104 ZJH 选好的路径（相机来源不用）
    // 20261104 ZJH 用例口子：换掉选路径的真框（bFolder 真 = 选目录；交回路径，取消交回空）
    void setPickPathFn(std::function<QString(bool bFolder, const QString& strStart)> fn) { m_fnPickPath = std::move(fn); }

private:
    void syncSourcePath();  // 20261104 ZJH P5-5 来源一行：相机藏路径、读盘的写选了什么
    void pickSourcePath();  // 20261104 ZJH P5-5 选文件夹 / 图片（换成读盘来源时当场弹，「选…」再弹）
    void onKindChanged();   // 20261024 ZJH 切检测 / 对位：格子显隐、没改过的缺省名跟着换
    void syncAlign();       // 20261024 ZJH 对位：重分相机（20261107 ZJH S1 按相机台数）
    QStringList alignCameras() const;   // 20261024 ZJH 对位：分到的相机（20261107 ZJH S1 按相机台数挑，Mark 按它们轮流分）
    void syncInspect();     // 20261103 ZJH 检测：按台数重列相机
    QStringList inspectionCameras() const;   // 20261103 ZJH 检测：相机格按台数补齐后的全部相机
    void onCreate();        // 20261024 ZJH 「加工位」

    QStringList m_lstKnownCameras;   // 20261024 ZJH 方案里的相机名
    QStringList m_lstTakenNames;     // 20261024 ZJH 已有的工位名
    QStringList m_lstTakenCameras;   // 20261024 ZJH 已有工位用着的相机
    CreateFn    m_fnCreate;          // 20261024 ZJH 落进方案（开框的人给）
    QString     m_strAutoName;       // 20261024 ZJH 给的缺省名（没改过时换类型跟着换）
    QString     m_strWarning;        // 20261024 ZJH 加成了的附带告警
    QComboBox*   m_pKind = nullptr;        // 20261024 ZJH 检测 / 对位
    QLineEdit*   m_pName = nullptr;        // 20261024 ZJH 名字
    QLabel*      m_pCameraLabel = nullptr;  // 20261024 ZJH 「相机」标签（对位时藏）
    QComboBox*   m_pCamera = nullptr;      // 20261024 ZJH 检测：相机
    QSpinBox*    m_pCamCount = nullptr;    // 20261103 ZJH 检测：相机台数
    QWidget*     m_pCameraBox = nullptr;   // 20261103 ZJH 检测：相机格 + 台数那一块（对位时藏）
    QLabel*      m_pInspectCams = nullptr; // 20261103 ZJH 检测：多台时列出的全部相机
    QFormLayout* m_pForm = nullptr;        // 20261103 ZJH 表单（整行显隐）
    QComboBox*   m_pAlignMode = nullptr;   // 20261107 ZJH S1 对位：对位方式（替代原来的拍照位置数）
    QSpinBox*    m_pMarks = nullptr;       // 20261107 ZJH S1 对位：Mark 数
    QSpinBox*    m_pAlignCamCount = nullptr;   // 20261107 ZJH S1 对位：相机台数
    QWidget*     m_pMarkBox = nullptr;     // 20261107 ZJH S1 对位：Mark 数 + 相机台数那一块（整行显隐）
    bool         m_bCamTouched = false;    // 20261107 ZJH S1 用户亲手改过相机台数（之后不再跟着 Mark 数）
    bool         m_bCamSyncing = false;    // 20261107 ZJH S1 程序化改相机台数（不算用户改过）
    QLabel*      m_pAlignCams = nullptr;   // 20261024 ZJH 对位：按点分到的相机
    QComboBox*   m_pTemplate = nullptr;    // 20261103 ZJH P5 对位：工艺模板（引导对位 / 贴装 / 只拾取）
    QComboBox*   m_pPlatform = nullptr;    // 20261103 ZJH P5 对位：运控平台（XYθ / UVW / θXY / 机械手；这个版本不支持的灰着）
    QLabel*      m_pError = nullptr;       // 20261024 ZJH 拒绝原因（红字）
    QPushButton* m_pCancel = nullptr;      // 20261024 ZJH 取消
    QPushButton* m_pCreate = nullptr;      // 20261024 ZJH 加工位
    QComboBox*   m_pSource = nullptr;      // 20261104 ZJH P5-5 图像来源
    QPushButton* m_pSourcePick = nullptr;  // 20261104 ZJH P5-5 「选…」
    QLabel*      m_pSourcePath = nullptr;  // 20261104 ZJH P5-5 选好的路径（中间省略）
    QString      m_strSourcePath;          // 20261104 ZJH P5-5 选好的路径全文
    std::function<QString(bool, const QString&)> m_fnPickPath;   // 20261104 ZJH P5-5 用例换掉真框（空 = 弹系统文件框）
};

}  // namespace quartz::ui
