# 02引擎（quartz_vision）

| 文件 | 放什么 |
|---|---|
| `HalconEngine.h/.cpp` | 进程内一次初始化，每工位线程的 `thread_num` 预算，`HC_LARGE_IMAGES` ODR 哨兵 |
| `OpenCvBridge.h/.cpp` | HImage 与 cv::Mat 互转，转换即拷贝，只在需要 OpenCV 算子的工具内部使用 |
| `IInferenceEngine.h` | 推理引擎接口：加载、卸载、提交返回 future |
| `HalconDlEngine.h/.cpp` | v1 唯一实现：HALCON DL 分类、异常检测、分割、检测 |
| `InferenceWorker.h/.cpp` | 每模型一条常驻线程，请求队列 |
| `OnnxEngine.h` | 占位头文件，S7 再实现 |
