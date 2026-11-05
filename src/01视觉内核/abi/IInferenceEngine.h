#pragma once
#include "Frame.h"
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <future>
#include <HalconCpp.h>

namespace quartz::abi {

struct ModelDesc    { QString strId; QString strPath; QString strKind; int nVersion = 0; };   // kind: classify / anomaly / segment / detect
struct InferRequest { FramePtr frame; HalconCpp::HRegion hoRoi; QString strModelId; int nTimeoutMs = 0; };  // 20261031 ZJH 一次推理请求：帧、感兴趣区、模型号、超时毫秒（0 为不限）
struct InferResult  { bool bOk = false; QString strError; QVariantMap values; HalconCpp::HRegion hoRegion; qint64 nUs = 0; };  // 20261031 ZJH 推理结果：成败与原因、数值结果、分割区域、耗时微秒

// 20260902 ZJH 推理引擎接口：submit 不阻塞工位线程，结果经 future 回来。HalconDlEngine 在 S6，OnnxEngine 在 S7
class IInferenceEngine {
public:
    virtual ~IInferenceEngine() = default;  // 20261031 ZJH 虚析构：经接口指针销毁实现类
    virtual bool loadModel(const ModelDesc& desc, QString* pErr) = 0;  // 20261031 ZJH 按描述加载一个模型，失败写原因返回假
    virtual void unloadModel(const QString& strId) = 0;                // 20261031 ZJH 卸掉指定编号的模型
    virtual std::future<InferResult> submit(const InferRequest& req) = 0;  // 20261031 ZJH 异步提交推理，结果经 future 取回，不阻塞调用线程
    virtual QStringList loadedModels() const = 0;                      // 20261031 ZJH 当前已加载的模型编号列表
    // 新虚函数只准追加在末尾
};

}
