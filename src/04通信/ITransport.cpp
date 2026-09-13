// 20260913 ZJH 传输接口里唯一有实现的东西：状态名。放 .cpp 而不是 header-only 的 inline，
// 是为了让日志与界面链接到同一份字面量，改文案只改一处
#include "ITransport.h"

namespace quartz::comm {

const char* linkStateName(LinkState state) {
    switch (state) {
        case LinkState::Offline:    return "Offline";
        case LinkState::Connecting: return "Connecting";
        case LinkState::Connected:  return "Connected";
    }
    return "Offline";   // 20260913 ZJH 兜底：三个枚举值上面已全覆盖，这行只为消掉 /W4 的「不是所有路径都返回值」
}

}   // namespace quartz::comm
