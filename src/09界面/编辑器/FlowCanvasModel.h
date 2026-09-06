#pragma once
// 20260907 ZJH U1-b Task 2（设计 §9）：流程编辑器画布的纯模型层——只做数据变换（增删改节点/边、去重命名、
// 缺省参数填充、成环检测、自动布局、脏检查），不依赖 QGraphicsScene/QWidget 任何绘制设施，可在 QCoreApplication
// 下离屏单元测试。场景层 FlowCanvas（Task 3）拿本类当唯一数据源，每次用户操作（拖入/连线/拖动/改名/删除）
// 都转调本类对应方法，再按返回结果决定要不要真的改场景图形——接口签名是与 Task 3 的契约，不能改
#include "Flow.h"
#include "ToolRegistry.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace quartz::ui {

class FlowCanvasModel {
public:
    // 20260907 ZJH 载入草稿并记基线；若所有节点都没坐标（dPosX==0 且 dPosY==0，典型场景是旧方案文件从未在
    // 画布上摆放过、或纯手写 JSON 导入）且节点数 >= 2，先 autoLayout() 写回坐标再记基线——这样自动布局产生的
    // 坐标变化不会被 dirty() 误判成"用户已经动过这份草稿"
    void load(const vision::Flow& flow, const vision::ToolRegistry& registry);
    const vision::Flow& flow() const;   // 当前草稿（只读）
    bool dirty() const;                 // 草稿是否偏离基线：m_flow.toJson() != m_baseline（含坐标，Flow::toJson 已核实序列化 pos）
    void markApplied();                 // 应用成功后把当前草稿的 toJson() 设为新基线
    // 20260907 ZJH 返回去重后的真实节点名：名字取 strDisplay，已被占用则依次尝试追加 " 2"/" 3"…直到唯一；
    // 参数按 ToolRegistry::paramSpecs(strType) 逐条填入缺省值（varDefault），Button 类型不是参数、跳过
    QString addNode(const QString& strType, const QString& strDisplay, double dX, double dY);
    bool removeNode(const QString& strName);   // 连带删除所有以它为端点（from 或 to）的边；节点不存在返回 false
    // 20260907 ZJH 空名/重名（改成一个别的现存节点已占用的名字）都拒绝并回填 pErr；成功后所有边的 strFrom/strTo
    // 里等于 strOld 的都同步改成 strNew。strNew == strOld 视为无操作，直接成功（不算重名冲突）
    bool renameNode(const QString& strOld, const QString& strNew, QString* pErr);
    // 20260907 ZJH 自环（strFrom == strTo）、重复连线（已存在同方向同端点的边）、成环三种情况拒绝且不写入。
    // 成环判定：试着把边加进去后用 Flow::topoOrder 检查拓扑序节点数是否等于节点总数，不等就说明有环；
    // 此时会把试加的边撤回，并且——如果调用方要——用模型自己独立做的 Kahn 剪枝（反复摘掉入度为 0 的节点及其
    // 出边，摘不掉的剩余节点就是环上及其下游）算出 pCycleNodes，供画布高亮，不依赖 topoOrder 失败时的错误文案
    bool connect(const QString& strFrom, const QString& strTo, QString* pErr, QStringList* pCycleNodes = nullptr);
    bool disconnect(const QString& strFrom, const QString& strTo);   // 精确匹配 (strFrom,strTo) 这一条边；不存在返回 false
    void moveNode(const QString& strName, double dX, double dY);     // 节点不存在则安静地什么都不做
    // 20260907 ZJH 按拓扑深度分层摆放：depth(n) = 所有前驱 depth 的最大值 + 1（无前驱为 0，按 topoOrder 顺序
    // 递推，保证算 depth(n) 时前驱已经算好）；同一 depth 内按 topoOrder 出现顺序编 row 号（0,1,2…）；
    // dPosX = 40 + depth*200，dPosY = 40 + row*120。若当前图成环（topoOrder 节点数对不上）则安静跳过——
    // 正常操作路径下 connect() 已经挡住了成环，这里只是防御外部直接塞进来的非法 Flow
    void autoLayout();
    bool validate(QString* pErr) const;   // 结构 + 类型：转调 Flow::validate(m_flow, m_pRegistry, pErr)，有注册表就顺带查类型是否已登记

private:
    vision::Flow                m_flow;               // 当前草稿（编辑器里正在被改的那一份，尚未提交给 Solution）
    QJsonObject                 m_baseline;            // dirty() 的比较基准：上一次 load()/markApplied() 时刻的 m_flow.toJson()
    const vision::ToolRegistry* m_pRegistry = nullptr;   // 查 paramSpecs()/has() 用；不持有所有权，调用方（组合根）保证其生命周期覆盖本对象
};

}
