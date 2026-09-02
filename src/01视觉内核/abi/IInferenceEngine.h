#pragma once
#include "Frame.h"
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <future>
#include <HalconCpp.h>

namespace quartz::abi {

struct ModelDesc    { QString strId; QString strPath; QString strKind; int nVersion = 0; };   // kind: classify / anomaly / segment / detect
struct InferRequest { FramePtr frame; HalconCpp::HRegion hoRoi; QString strModelId; int nTimeoutMs = 0; };
struct InferResult  { bool bOk = false; QString strError; QVariantMap values; HalconCpp::HRegion hoRegion; qint64 nUs = 0; };

// 20260902 ZJH 推理引擎接口：submit 不阻塞工位线程，结果经 future 回来。HalconDlEngine 在 S6，OnnxEngine 在 S7
class IInferenceEngine {
public:
    virtual ~IInferenceEngine() = default;
    virtual bool loadModel(const ModelDesc& desc, QString* pErr) = 0;
    virtual void unloadModel(const QString& strId) = 0;
    virtual std::future<InferResult> submit(const InferRequest& req) = 0;
    virtual QStringList loadedModels() const = 0;
    // 新虚函数只准追加在末尾
};

}
