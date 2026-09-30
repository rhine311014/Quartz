# 02引擎（quartz_vision）

<!-- 20260929 ZJH 规范审查 P2-a：原表列着 OpenCvBridge / HalconDlEngine / InferenceWorker / OnnxEngine 四组文件，
     目录里一个都没有——读者照着表去找只会以为仓库缺了文件。已落地的留在表里，规划中的挪到下一节并写明状态 -->

| 文件 | 放什么 |
|---|---|
| `HalconEngine.h/.cpp` | 进程内一次初始化与启动自检（授权、运行时）；每工位线程的 `thread_num` 预算；`HC_LARGE_IMAGES` ODR 哨兵；运行时与授权信息（`runtimeInfo`，关于框与启动日志共用）；临时内存缓存策略；实数 FFT 优化数据的生成与读取（`--optimize-fft`） |

## 规划中、尚未落地

| 名字 | 计划 | 现状 |
|---|---|---|
| `IInferenceEngine` | 推理引擎接口 | 已挪到 `01视觉内核/abi/IInferenceEngine.h`，`ToolContext` 持其指针；本目录没有实现 |
| `HalconDlEngine` | v1 唯一实现：HALCON DL 分类、异常检测、分割、检测 | 未实现 |
| `InferenceWorker` | 每模型一条常驻线程，请求队列 | 未实现 |
| `OnnxEngine` | ONNX 推理 | 未实现（S7） |
| `OpenCvBridge` | HImage 与 cv::Mat 互转（转换即拷贝），只在需要 OpenCV 算子的工具内部用 | 未实现；目前没有算子用 OpenCV |
