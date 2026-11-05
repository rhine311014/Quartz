#pragma once
// ============================================================================
// 20261024 ZJH P2-a4「新建配方」小框（第 2 级，从顶栏配方下拉的「＋ 新建配方…」开；原型 v13 recipeDialog）。
// 名字（缺省避开已有的）、起点（照抄当前配方 / 全部用缺省——各工具标「本配方尚未设定」）、PLC 怎么按号换到它（组合根按机器配置给那句话）。
// 「建好并换过去」= 交给开框的人（fnCreate：再核权限、产线闸，写配方文件），拒了写红字不关框；切过去也由开框的人做（recipePath / start）。
// 回车不等于「建好并换过去」（会停线换型）
// ============================================================================
#include "RecipeManager.h"   // vision::RecipeManager::RecipeStart

#include <QDialog>
#include <QString>
#include <QStringList>

#include <functional>

class QLabel;  // 20261031 ZJH 前置声明：标签
class QLineEdit;  // 20261031 ZJH 前置声明：单行输入框
class QPushButton;  // 20261031 ZJH 前置声明：按钮
class QRadioButton;  // 20261031 ZJH 前置声明：单选按钮

namespace quartz::ui {

// 20261031 ZJH 「新建配方」小框：填名字、选起点，交给开框的人写配方文件，建成后由开框的人切过去
class NewRecipeDialog : public QDialog {
    Q_OBJECT
public:
    using RecipeStart = vision::RecipeManager::RecipeStart;  // 20261031 ZJH 起点：照抄当前配方，或全部用缺省
    // 20261024 ZJH 交回真 = 配方文件已写好，*pPath 是它（*pErr 非空时是附带的告警）；假 = 没写、*pErr 写原因（红字、框不关）
    using CreateFn = std::function<bool(const QString& strName, RecipeStart eStart, QString* pPath, QString* pErr)>;

    // 20261024 ZJH strCurrentRecipe = 开着的那份配方的名字（「照抄当前配方『X』」）；lstTakenNames = 方案库里已有的配方名（缺省名避开）；
    // nStations = 方案里的工位数（「不用动：N 个工位……」）；strPlcHow = PLC 怎么按号换到新配方（组合根给，空 = 不说）
    NewRecipeDialog(const QString& strCurrentRecipe, const QStringList& lstTakenNames, int nStations, const QString& strPlcHow, CreateFn fnCreate,
                    QWidget* pParent = nullptr);

    QString recipePath() const { return m_strPath; }      // 20261024 ZJH 建成后的配方文件
    RecipeStart start() const;                             // 20261024 ZJH 选的起点
    QString warning() const { return m_strWarning; }       // 20261024 ZJH 建成了但有告警（资产没拷全）

    // 20261024 ZJH 用例入口
    QLineEdit*    nameEdit() const { return m_pName; }
    QRadioButton* copyRadio() const { return m_pCopy; }  // 20261031 ZJH 「照抄当前配方」单选
    QRadioButton* defaultsRadio() const { return m_pDefaults; }  // 20261031 ZJH 「全部用缺省」单选
    QLabel*       plcLabel() const { return m_pPlc; }            // 20261031 ZJH PLC 换型那句话（没给时为空指针）
    QLabel*       errorLabel() const { return m_pError; }        // 20261031 ZJH 拒绝原因的红字标签
    QPushButton*  createButton() const { return m_pCreate; }     // 20261031 ZJH 「建好并换过去」按钮
    QPushButton*  cancelButton() const { return m_pCancel; }     // 20261031 ZJH 「取消」按钮

private:
    void onCreate();   // 20261024 ZJH 「建好并换过去」

    CreateFn      m_fnCreate;              // 20261024 ZJH 写配方（开框的人给）
    QString       m_strPath;               // 20261024 ZJH 建成的配方文件
    QString       m_strWarning;            // 20261024 ZJH 附带告警
    QLineEdit*    m_pName = nullptr;       // 20261024 ZJH 名字
    QRadioButton* m_pCopy = nullptr;       // 20261024 ZJH 照抄当前
    QRadioButton* m_pDefaults = nullptr;   // 20261024 ZJH 全部用缺省
    QLabel*       m_pPlc = nullptr;        // 20261024 ZJH PLC 怎么换到它
    QLabel*       m_pError = nullptr;      // 20261024 ZJH 拒绝原因（红字）
    QPushButton*  m_pCancel = nullptr;     // 20261024 ZJH 取消
    QPushButton*  m_pCreate = nullptr;     // 20261024 ZJH 建好并换过去
};

}  // namespace quartz::ui
