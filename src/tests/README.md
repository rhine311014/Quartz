# tests（quartz_tests.exe）

底座与内核用 doctest 单头文件，界面用 QtTest。判据是通过条数不是退出码。

| 文件 | 放什么 |
|---|---|
| `Test*.cpp` | 每个类一份测试 |
| `FakeTools.h/.cpp` | 可注入失败、超时、缺值的假算子 |
| `FakeCamera.h` | 按脚本产帧或不产帧的假相机 |
| `FakeTransport.h` | 假传输，回放金标准字节串 |
| `FakeLink.h` | 双端内存链路，测主从不用两台机 |
| `FakePlugin/` | 两个测试用 DLL：正常的空算子插件、指纹故意不符的插件，钉住插件宿主的加载与跳过 |

必钉住的单测见设计文档 §13。
