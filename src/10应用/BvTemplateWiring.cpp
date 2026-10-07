// 20261007 ZJH BV 对位复刻 P2-5a：按品种编辑模板的组合根钩子（说明见 BvTemplateWiring.h）
#include "BvTemplateWiring.h"

#include "BvImageTransfer.h"   // 20261007 ZJH bv::applyImageTransfer（HALCON 管线；组合根里唯一包含它的地方，TestSourceRules 例外清单）与 transferFromParams
#include "BvRoughModel.h"      // 20261007 ZJH 模板模型（末尾带进 BvFineModel.h：parseFineText / fineToJson）

#include <QCoreApplication>
#include <HalconCpp.h>

namespace quartz::app {

namespace bv = quartz::tools::bv;   // 20261007 ZJH 简写

namespace {

// 20261007 ZJH 节点参数里的软件 Gamma（缺键 1 = 不变换）
double gammaOfParams(const QVariantMap& p) { return p.value(QStringLiteral("gamma"), 1.0).toDouble(); }

}  // namespace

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
    h.fnStore = std::move(fnStore);                                                        // 20261007 ZJH 品种名与当前品种
    return h;                                                                              // 20261007 ZJH 交回
}

bool bvTransferActive(const QVariantMap& nodeParams) {
    const bv::BvImageTransfer t = bv::transferFromParams(nodeParams);                            // 20261007 ZJH 变换
    const double dGamma = gammaOfParams(nodeParams);                                       // 20261007 ZJH Gamma
    // 20261007 ZJH 任一步会改动像素：几何非恒等、解 Bayer、形态学、Gamma ≠ 1（≤0 按不变换，同 applySoftGamma）
    return !t.geometryIdentity() || t.bayer != bv::BvBayer::None || t.bPreProcess || (dGamma > 0.0 && dGamma != 1.0);  // 20261007 ZJH 有一步改动就算
}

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
