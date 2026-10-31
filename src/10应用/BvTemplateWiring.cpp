// 20261007 ZJH BV 对位复刻 P2-5a：按品种编辑模板的组合根钩子（说明见 BvTemplateWiring.h）
#include "BvTemplateWiring.h"

#include "AlignConfig.h"       // 20261007 ZJH P2-5a 评审 m1：BV 工位的对位形态（几 v 几）
#include "AlignDataStore.h"    // 20261007 ZJH P2-5a 评审 m1：品种表（对位方式、候补开关）
#include "AlignEngineTypes.h"  // 20261007 ZJH P2-5a 评审 m1：align::alignAuxMaskAt / alignAuxMaskText（与装配期、拍照请求同一函数）
#include "AlignProduct.h"      // 20261007 ZJH P2-5a 评审 m1：align::alignCandidateTryMask
#include "BvImageTransfer.h"   // 20261007 ZJH bv::applyImageTransfer（HALCON 管线；组合根里唯一包含它的地方，TestSourceRules 例外清单）与 transferFromParams
#include "BvRoughModel.h"      // 20261007 ZJH 模板模型（末尾带进 BvFineModel.h：parseFineText / fineToJson / auxCapabilityOfNodeParams）

#include <QCoreApplication>
#include <HalconCpp.h>
#include <memory>              // 20261007 ZJH 品种表快照（shared_ptr）

namespace quartz::app {

namespace bv = quartz::tools::bv;   // 20261007 ZJH 简写

namespace {

// 20261007 ZJH 节点参数里的软件 Gamma（缺键 1 = 不变换）
double gammaOfParams(const QVariantMap& p) { return p.value(QStringLiteral("gamma"), 1.0).toDouble(); }

}  // namespace

// 20261031 ZJH 组装模板设置窗口要的钩子：缺省模板、跨键校验、精定位规范化、辅助点缺口检查、取图变换
ui::BvTemplateHooks makeBvTemplateHooks(std::function<align::AlignDataStore*(const QString&)> fnStore) {
    ui::BvTemplateHooks h;                                                                 // 20261007 ZJH 输出
    // 20261007 ZJH 模板级全部键的 BV 新建缺省：插件的规格缺省与它逐键相同（TestBvRoughLocate「缺省参数 = 缺省模板」钉着）
    h.fnDefaultTemplate = [] { return bv::templateToParams(bv::BvRoughTemplate()); };               // 20261007 ZJH 缺省模板
    // 20261007 ZJH 跨键校验：插件 applyParams 用的就是这一个函数（训练角 / 搜索角 / 缩放上下限、训练框大小、工具类型、精定位逐项 validateFine）
    h.fnCheckTemplate = [](const QVariantMap& tpl, QString* pErr) {                                 // 20261007 ZJH 跨键校验
        bv::BvRoughTemplate t;                                                             // 20261007 ZJH 只用来接结果
        return bv::templateFromParams(tpl, &t, pErr);                                      // 20261007 ZJH 不过时 pErr 点名键
    };
    // 20261007 ZJH 精定位文本 → 全键 JSON：解析 + 校验（缺键取缺省、空 = 新建缺省），再按该工具类型写回全部用得到的键
    h.fnNormalizeFine = [](int nToolType, const QString& strFine, QJsonObject* pOut, QString* pErr) {  // 20261007 ZJH 精定位规范化
        if (!bv::isFineToolType(nToolType)) {   // 20261007 ZJH 101：没有精定位段
            if (pOut) *pOut = QJsonObject();                                               // 20261007 ZJH 空对象
            return true;                                                                   // 20261007 ZJH 不是错误
        }
        std::shared_ptr<const bv::BvFineConfig> pFine;                                     // 20261007 ZJH 解析结果
        if (!bv::parseFineText(nToolType, strFine, &pFine, pErr)) return false;            // 20261007 ZJH 坏文本：原因点名到 fine.…
        if (!pFine) {   // 20261007 ZJH 防御：精定位类型却没给结果
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::BvTemplateWiring", "精定位参数解析不出结果");  // 20261007 ZJH 交出原因（给人看的话）
            return false;                                                                           // 20261007 ZJH 失败
        }
        if (pOut) *pOut = bv::fineToJson(*pFine, nToolType);                               // 20261007 ZJH 全键
        return true;                                                                       // 20261007 ZJH 成功
    };
    // 20261007 ZJH P2-5a 评审 m1：改了模板之后这个位置在这个品种下还出不出得了对位方式要的辅助点——与装配期核对
    //（AlignAssembler 辅助点检查）同一套：要的 = align::alignAuxMaskAt，能出的 = bv::auxCapabilityOfNodeParams（只算引擎可能试到的候补）
    h.fnAuxShortfall = [fnStore](const QJsonObject& alignSegment, const QString& strWs, int nPos, bool bObjectSide, int nProduct,
                                 const QVariantMap& nodeParams) -> QString {
        if (!fnStore) return QString();                                                    // 20261007 ZJH 没接运行数据：不知道
        align::AlignConfig cfg;                                                            // 20261007 ZJH 结构配置
        QString strErr;                                                                    // 20261007 ZJH 解析原因（不报）
        if (!align::AlignConfig::fromJson(alignSegment, &cfg, &strErr)) return QString();  // 20261007 ZJH 段坏了：不知道
        const align::AlignWorkstationConfig* pWs = cfg.workstation(strWs);                 // 20261007 ZJH 这个 BV 工位
        if (!pWs) return QString();                                                        // 20261007 ZJH 没有：不知道
        align::AlignDataStore* pStore = fnStore(strWs);                                    // 20261007 ZJH 运行数据
        if (!pStore || !pStore->isLoaded()) return QString();                              // 20261007 ZJH 没装好：不知道
        const std::shared_ptr<const align::AlignProductTable> pTable = pStore->products();  // 20261007 ZJH 品种表快照
        if (!pTable || nProduct < 0 || nProduct >= pTable->vecProducts.size()) return QString();   // 20261007 ZJH 品种表里没有：不知道
        const align::AlignProduct& prod = pTable->vecProducts.at(nProduct);                // 20261007 ZJH 这个品种
        const int nNeed = align::alignAuxMaskAt(pWs->layout(), prod.solve, nPos);          // 20261007 ZJH 对位方式在这个位置要的辅助点
        if (nNeed == 0) return QString();                                                  // 20261007 ZJH 不要：不缺
        const int nCandMask = align::alignCandidateTryMask(bObjectSide ? prod.object : prod.target);   // 20261007 ZJH 这一侧引擎可能试到的候补
        int nCap = 0;                                                                      // 20261007 ZJH 能出的
        QString strDesc;                                                                   // 20261007 ZJH 各模板的工具类型
        if (!bv::auxCapabilityOfNodeParams(nodeParams, nProduct, nCandMask, &nCap, &strDesc)) return QString();   // 20261007 ZJH 不知道（没有能成功的模板）
        const int nMiss = nNeed & ~nCap;                                                   // 20261007 ZJH 要而出不了的
        if (nMiss == 0) return QString();                                                  // 20261007 ZJH 不缺
        // 20261031 ZJH 缺辅助点：点名品种、位置、要的与能出的，提示产线拍照会报错
        return QCoreApplication::translate("quartz::app::BvTemplateWiring", "品种 %1 的对位方式在位置 %2 要辅助点 %3，这个节点的模板（%4）只出 %5——产线拍照会报缺辅助点")
            .arg(nProduct + 1).arg(nPos + 1).arg(align::alignAuxMaskText(nNeed), strDesc,
                 nCap == 0 ? QCoreApplication::translate("quartz::app::BvTemplateWiring", "无辅助点") : align::alignAuxMaskText(nCap));   // 20261007 ZJH 点名
    };
    h.fnStore = std::move(fnStore);                                                        // 20261007 ZJH 品种名与当前品种
    // 20261007 ZJH P2 收口 M4：位置级取图变换的八个键（与插件、导入同一个 transferToParams）
    h.fnTransferKeys = [] { return bv::transferToParams(bv::BvImageTransfer()).keys(); };
    // 20261007 ZJH P2 收口 m1：取图变换会不会改动图像（模板设置窗口据此锁训练 / 掩模）
    h.fnTransferActive = [](const QVariantMap& nodeParams) { return bvTransferActive(nodeParams); };
    return h;                                                                              // 20261007 ZJH 交回
}

// 20261031 ZJH 判断节点的取图变换会不会改动像素
bool bvTransferActive(const QVariantMap& nodeParams) {
    const bv::BvImageTransfer t = bv::transferFromParams(nodeParams);                            // 20261007 ZJH 变换
    const double dGamma = gammaOfParams(nodeParams);                                       // 20261007 ZJH Gamma
    // 20261007 ZJH 任一步会改动像素：几何非恒等、解 Bayer、形态学、Gamma ≠ 1（≤0 按不变换，同 applySoftGamma）
    return !t.geometryIdentity() || t.bayer != bv::BvBayer::None || t.bPreProcess || (dGamma > 0.0 && dGamma != 1.0);  // 20261007 ZJH 有一步改动就算
}

// 20261031 ZJH 把在原图上点的坐标换算到节点取图变换之后的定位图坐标
QPointF bvPickToNodePoint(const QVariantMap& nodeParams, int nWidth, int nHeight, const QPointF& ptRaw) {
    const bv::BvImageTransfer t = bv::transferFromParams(nodeParams);   // 20261007 ZJH 节点的取图变换（与插件同一个解析）
    // 20261007 ZJH 不旋转不镜像（或图幅不明）：坐标不变（Gamma / Bayer / 形态学不动几何）
    if (t.geometryIdentity() || nWidth <= 0 || nHeight <= 0) {
        return ptRaw;  // 20261031 ZJH 几何不变，原坐标直接可用
    }
    return bv::transferPoint(t, nWidth, nHeight, ptRaw);   // 20261007 ZJH 原图 → 变换后（与插件、导入同一个函数）
}

// 20261031 ZJH 按节点的取图变换生成训练用的工作图，结果总是深拷贝
bool bvTransferWorkImage(const QVariantMap& nodeParams, const HalconCpp::HImage& hoIn, HalconCpp::HImage* pOut, QString* pErr) {
    try {                                                                                           // 20261007 ZJH HALCON 异常不外抛
        // 20261007 ZJH 不改动图像：原样深拷贝（调用方会跨帧持有，不能钉着相机池块）
        if (!bvTransferActive(nodeParams)) {                                                        // 20261007 ZJH 不改动图像
            *pOut = hoIn.CopyImage();                                                      // 20261007 ZJH 深拷贝
            return true;                                                                   // 20261007 ZJH 成功
        }
        HalconCpp::HImage hoT;                                                             // 20261007 ZJH 变换后
        // 20261007 ZJH 与节点 run 里同一条管线（Gamma → Bayer → 旋转 → 镜像 → 形态学，R-117）
        if (!bv::applyImageTransfer(hoIn, bv::transferFromParams(nodeParams), gammaOfParams(nodeParams), &hoT, nullptr, pErr)) return false;  // 20261007 ZJH 失败：原因已写
        *pOut = hoT.CopyImage();                                                           // 20261007 ZJH 深拷贝（形态学跳过时 hoT 可能就是原图句柄）
        return true;                                                                       // 20261007 ZJH 成功
    } catch (HalconCpp::HException& e) {                                                            // 20261007 ZJH HALCON 异常
        // 20261007 ZJH HALCON 异常不穿出界面槽
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::BvTemplateWiring", "取图变换失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));  // 20261007 ZJH 交出原因（给人看的话）
        return false;                                                                      // 20261007 ZJH 失败
    }
}

}  // namespace quartz::app
