#pragma once
// 20261012 ZJH Q9a 文本通道的结束符。配置（CommConfig）与通道（TextChannel）共用；单独成头，配置层不必拉进通道线程的头
namespace quartz::comm {

enum class TextTerminator : int {
    CrLf = 0,   // 20261012 ZJH 发 \r\n；收的时候以 \n 断行、去掉行尾 \r（缺省）
    Cr = 1,     // 20261012 ZJH 发 \r；收的时候以 \r 断行（\n 当空白丢掉）
    Lf = 2,     // 20261012 ZJH 发 \n；收的时候以 \n 断行、去掉行尾 \r
};

}   // namespace quartz::comm
