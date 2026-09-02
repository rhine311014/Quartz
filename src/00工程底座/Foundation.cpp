#include "Foundation.h"
#include <string>
namespace quartz::foundation {
const char* versionString() {
    // 20260902 ZJH 唯一真值是头文件里的两个常量；S0-b 的插件指纹按字符串精确比对，绝不能手写第二份
    static const std::string s_strVersion = std::to_string(kVersionMajor) + "." + std::to_string(kVersionMinor);
    return s_strVersion.c_str();
}
}
