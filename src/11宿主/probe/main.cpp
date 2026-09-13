// 20260913 ZJH quartz_host_probe：宿主接口的 C++ 示例，同时是自动化用例的载体。
// 用法：quartz_host_probe <root> <recipe.json> [--trigger N] [--image] [--param 工位/节点/键=值]
// 每个动作打一行 KEY=VALUE 到 stdout，供 TestHostApi.cpp 断言。
//
// **本程序有意不创建任何 Qt 对象、不 include 任何 Qt 头**——它模拟的是真实上位机：
// 一个不知道 Qt 存在的宿主。示例里出现 Qt 就等于在骗客户「你也得用 Qt」。
//
// 输出全走 stdout 的原始字节。字符串出参本来就是 UTF-8，管道里原样流过去，
// 控制台代码页对不对不影响被重定向时的字节内容。
#include "quartz_host.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

// 20260913 ZJH 字符串出参的标准用法：先 cap=0 探长度，再按长度取。
// 这是本接口所有字符串函数的通用套路，客户照抄即可。
// 拆成两个重载而不是套模板：qz_version 不吃句柄（版本号在 create 之前就该问得到），
// 其余都吃句柄，两种签名凑不到一个函数指针类型里去
std::string getStr(int (*fn)(char*, int)) {
    const int nNeed = fn(nullptr, 0);
    if (nNeed <= 0) return std::string();
    std::vector<char> buf(static_cast<size_t>(nNeed));
    if (fn(buf.data(), nNeed) != nNeed) return std::string();
    return std::string(buf.data());
}

std::string getStr(int (*fn)(QzInstance*, char*, int), QzInstance* h) {
    const int nNeed = fn(h, nullptr, 0);
    if (nNeed <= 0) return std::string();
    std::vector<char> buf(static_cast<size_t>(nNeed));
    if (fn(h, buf.data(), nNeed) != nNeed) return std::string();
    return std::string(buf.data());
}

}   // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: quartz_host_probe <root> <recipe.json> [--trigger N] [--image] [--param 工位/节点/键=值]\n");
        return 2;
    }

    // 20260913 ZJH 错误缓冲给 1 KB。接口保证「宁可截断也写进去」，且不会从汉字中间劈开
    char err[1024] = {0};

    // 20260913 ZJH ① 建实例。返回空指针就看 err——本进程已有 Qt 应用实例、
    // HALCON 起不来、插件目录不对，都在这一步说清楚
    QzInstance* h = qz_create(argv[1], err, sizeof(err));
    if (!h) {
        std::printf("CREATE=fail %s\n", err);
        return 3;
    }
    std::printf("CREATE=ok\n");
    std::printf("VERSION=%s\n", getStr(qz_version).c_str());

    // 20260913 ZJH ② 开方案。换型就是再调一次这个函数，不必销毁重建实例
    if (qz_open_recipe(h, argv[2], err, sizeof(err)) != QZ_OK) {
        std::printf("OPEN=fail %s\n", err);
        qz_destroy(h);
        return 4;
    }
    std::printf("OPEN=ok\n");
    std::printf("RECIPE=%s\n", getStr(qz_recipe_path, h).c_str());
    // 20260913 ZJH 工位名换行分隔。这里把换行换成逗号只是为了让输出保持一行好断言，
    // 真实上位机应当按 '\n' 切开填进下拉框
    std::string strStations = getStr(qz_station_names, h);
    for (char& c : strStations) {
        if (c == '\n') c = ',';
    }
    std::printf("STATIONS=%s\n", strStations.c_str());

    // 20260913 ZJH ③ 启动。相机开始取流、工位线程开始跑
    if (qz_start(h, err, sizeof(err)) != QZ_OK) {
        std::printf("START=fail %s\n", err);
        qz_destroy(h);
        return 5;
    }
    std::printf("START=ok RUNNING=%d\n", qz_running(h));

    /* 后续任务在这里追加 --trigger / --image / --param 的处理 */

    // 20260913 ZJH ④ 停。stop 之后还能再 start，不必重建实例
    qz_stop(h);
    std::printf("STOP=ok RUNNING=%d\n", qz_running(h));

    // 20260913 ZJH ⑤ 销毁。这一步**同步等** Qt 线程退出才返回；
    // 上位机若在此之前就卸载 DLL，线程还在跑，必崩
    qz_destroy(h);
    std::printf("DESTROY=ok\n");
    return 0;
}
