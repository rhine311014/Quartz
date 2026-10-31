// 20260913 ZJH 传输接口里唯一有实现的东西：状态名。放 .cpp 而不是 header-only 的 inline，
// 是为了让日志与界面链接到同一份字面量，改文案只改一处
#include "ITransport.h"

namespace quartz::comm {

// 20261031 ZJH 把链路状态枚举转成英文状态名，日志与界面共用这一份
const char* linkStateName(LinkState state) {
    switch (state) {  // 20261031 ZJH 三种状态逐一给名字
        case LinkState::Offline:    return "Offline";  // 20261031 ZJH 没连上，也不在重连
        case LinkState::Connecting: return "Connecting";  // 20261031 ZJH 正在退避重连
        case LinkState::Connected:  return "Connected";   // 20261031 ZJH 已连通
    }
    return "Offline";   // 20260913 ZJH 兜底：三个枚举值上面已全覆盖，这行只为消掉 /W4 的「不是所有路径都返回值」
}

}   // namespace quartz::comm
