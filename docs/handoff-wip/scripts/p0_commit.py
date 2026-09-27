# -*- coding: utf-8 -*-
import io, subprocess
t = subprocess.check_output(["date", "+%H:%M"]).decode().strip()
io.open(".tmp_test/dl_p0.md", "w", encoding="utf-8").write(u'''### %s - 主站通道停线后能再启动
- **修改文件**: `src/04通信/MasterChannel.h/.cpp`, `src/04通信/CommPool.cpp`, `src/tests/TestCommInjection.cpp`
- **修改类型**: 修改
- **修改内容**: 对照猫头鹰改进 ③ 的前置（③-P0，原任务卡片 task_44875ed9 已不在队列、main 上未修）。主站通道的传输与协议在第一次 start 时交给工作线程、stop 时随线程销毁，第二次 start 报「已停止过，不能重复启动」，通道池整体回滚——含主站通道的方案在运行画面点「停止」再点「启动」必然失败（只有经「应用到运行」重新 build 才起得来）。MasterChannel 加 setRestartFactories，start 发现手里的已交出去就用工厂现造，重连计数清零；CommPool::build 按值捕获每条通道配置给工厂。工位与件号源只持池不持通道指针，通道对象不换，对它们透明。直接构造、不给工厂的通道保持一次性旧行为。新用例用假 PLC 做对端，停前停后各写一次都落地（修前第二次 startAll 失败）
- **关联功能**: 通信 / 产线启停
''' % t)
io.open(".tmp_test/msg_p0.txt", "w", encoding="utf-8").write(u'''fix(通信): 主站通道停线之后能再启动——运行画面「停止」再「启动」不再必然失败

主站通道的传输与协议在第一次 start 时交给工作线程，stop 时随线程一起销毁；第二次 start 找不到它们，
报「通道 X 已停止过，不能重复启动」，CommPool::startAll 随之整体回滚。于是含主站通道的方案在运行画面
点「停止」再点「启动」必然失败，只有走「应用到运行」（重新 build）才起得来。现有「起停一轮」用例只用了
从站通道，没照到。

- MasterChannel::setRestartFactories：start 发现手里的已经交出去了，就用工厂现造一份新的传输与协议；
  新一轮连接的重连计数清零。直接构造、不给工厂的通道保持一次性的旧行为（既有用例不动）。
- CommPool::build 给每条主站通道设工厂，按值捕获该通道的配置。工位与件号源只持有通道池、按名字寻址，
  不持通道指针，通道对象本身不换，停线再启动对它们透明。

这是猫头鹰对照改进 ③（试跑真发开关）的前置：开关要求先停线，停了起不来这个功能就没法用。

验证：TestCommInjection 新用例以假 PLC 为对端，起 → 写 → 停 → 再起 → 再写，两次写都落到寄存器上；
修之前第二次 startAll 失败（RED 已复现）。通信相关 38 例全绿。

Co-Authored-By: Claude Opus 5.5 <noreply@anthropic.com>
''')
print(t)
