// 20260913 ZJH quartz_host_probe：宿主接口的 C++ 示例，同时是自动化用例的载体。
// 用法：quartz_host_probe <root> <recipe.json> [--trigger N] [--flood N] [--image raw|display|both] [--use-after-release] [--param-flip] [--param-bad]
// 每个动作打一行 KEY=VALUE 到 stdout，供 TestHostApi.cpp 断言。
//
// **本程序有意不创建任何 Qt 对象、不 include 任何 Qt 头**——它模拟的是真实上位机：
// 一个不知道 Qt 存在的宿主。示例里出现 Qt 就等于在骗客户「你也得用 Qt」。
//
// 输出全走 stdout 的原始字节。字符串出参本来就是 UTF-8，管道里原样流过去，
// 控制台代码页对不对不影响被重定向时的字节内容。
#include "quartz_host.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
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

// 20260913 ZJH 取第一个工位名（工位名以换行分隔）。示例里只用第一个工位，
// 真实上位机应当把整串按 '\n' 切开填进下拉框
std::string firstStation(QzInstance* h) {
    const std::string s = getStr(qz_station_names, h);
    const size_t      n = s.find('\n');
    return n == std::string::npos ? s : s.substr(0, n);
}

// 20260913 ZJH 取一张图并打印它的形状与内容校验和。
// **图像一律拷进调用方自己的缓冲**——接口绝不交出内部指针，理由见 quartz_host.h 的约定 ③
void dumpImage(QzInstance* h, long long nRunId, int nKind, const char* szTag) {
    QzImage info;
    const int nRc = qz_image_info(h, nRunId, nKind, &info);
    if (nRc != QZ_OK) {
        std::printf("IMAGE_%s=fail rc=%d\n", szTag, nRc);
        return;
    }
    std::printf("IMAGE_%s=%dx%dx%d stride=%d bytes=%d\n", szTag, info.width, info.height,
                info.channels, info.stride, info.bytes);

    std::vector<unsigned char> buf(static_cast<size_t>(info.bytes));
    const int nCopied = qz_image_copy(h, nRunId, nKind, buf.data(), static_cast<int>(buf.size()));
    if (nCopied != info.bytes) {
        std::printf("IMAGE_%s_COPIED=fail rc=%d\n", szTag, nCopied);
        return;
    }
    // 20260913 ZJH 校验和不是装饰：字节数对而内容错（行间距按宽度算、彩色图只拷了第一个平面）
    // 是最典型的两种缺陷，只判 bytes 一个数照不出来，只有内容的和照得出
    long long nSum = 0;
    for (unsigned char b : buf) nSum += b;
    std::printf("IMAGE_%s_COPIED=%d sum=%lld\n", szTag, nCopied, nSum);
}

// 20260913 ZJH 打印一条结果连同它的全部检查项，然后**放掉**。
// release 是必须的：每条结果都钉着一块帧池块，不放的话上位机会白白丢掉后来的结果
void printResultAndRelease(QzInstance* h, const QzResult& r, bool bImage, bool bDisplay,
                           bool bAfterRelease) {
    std::printf("RESULT=%lld station=%s ok=%d items=%d part=%lld frame=%lld\n",
                r.run_id, r.station, r.ok, r.item_count, r.part_no, r.frame_id);
    for (int i = 0; i < r.item_count; ++i) {
        QzItem it;
        if (qz_item(h, r.run_id, i, &it) != QZ_OK) {
            std::printf("ITEM=%d fail\n", i);
            continue;
        }
        std::printf("ITEM=%d node=%s name=%s value=%.4f min=%.4f max=%.4f unit=%s ok=%d\n",
                    i, it.node, it.name, it.value, it.min, it.max, it.unit, it.ok);
    }
    if (bImage) dumpImage(h, r.run_id, QZ_IMAGE_RAW, "RAW");
    // 20260913 ZJH 显示图是**烧好叠加**的那一张，恒三通道 BGR，可直接贴到 PictureBox 上。
    // 第一次问它时才现烧，之后同一条 run_id 复用缓存
    if (bDisplay) dumpImage(h, r.run_id, QZ_IMAGE_DISPLAY, "DISPLAY");

    qz_release_result(h, r.run_id);

    if (bAfterRelease) {
        // 20260913 ZJH 放掉之后再来要图：必须**明确报找不到**，绝不能崩，也不能交出已经还给池的内存。
        // 上位机把 run_id 存进变量里过一会儿再用，是最自然不过的写法
        QzImage   info;
        const int nRc = qz_image_info(h, r.run_id, QZ_IMAGE_RAW, &info);
        std::printf("AFTER_RELEASE=%d\n", nRc);
        QzItem it;
        std::printf("AFTER_RELEASE_ITEM=%d\n", qz_item(h, r.run_id, 0, &it));
    }
}

}   // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: quartz_host_probe <root> <recipe.json> [--trigger N] [--flood N] [--image raw|display|both] [--use-after-release] [--param-flip] [--param-bad]\n");
        return 2;
    }

    // 20260913 ZJH 命令行只认两个可选动作，先扫一遍
    int  nTrigger        = 0;
    int  nFlood          = 0;
    bool bImageRaw       = false;
    bool bImageDisplay   = false;
    bool bUseAfterRelease = false;
    bool bParamFlip      = false;
    bool bParamBad       = false;
    for (int i = 3; i < argc; ++i) {
        if (std::strcmp(argv[i], "--trigger") == 0 && i + 1 < argc) nTrigger = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--flood") == 0 && i + 1 < argc) nFlood = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--image") == 0 && i + 1 < argc) {
            ++i;
            // 20260913 ZJH both 是给用例用的：一次跑里同时拿到两档，
            // 才判得了「显示图确实与原图不同」——只看显示图自己的话，
            // 实现里偷懒把原图原样交出去也照样通过
            const bool bBoth = (std::strcmp(argv[i], "both") == 0);
            bImageRaw        = bBoth || (std::strcmp(argv[i], "raw") == 0);
            bImageDisplay    = bBoth || (std::strcmp(argv[i], "display") == 0);
        }
        else if (std::strcmp(argv[i], "--use-after-release") == 0) bUseAfterRelease = true;
        else if (std::strcmp(argv[i], "--param-flip") == 0) bParamFlip = true;
        else if (std::strcmp(argv[i], "--param-bad") == 0) bParamBad = true;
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
    std::string strStations = getStr(qz_station_names, h);
    for (char& c : strStations) {
        if (c == '\n') c = ',';   // 只为让输出保持一行好断言
    }
    std::printf("STATIONS=%s\n", strStations.c_str());

    // 20260913 ZJH ③ 启动。相机开始取流、工位线程开始跑
    if (qz_start(h, err, sizeof(err)) != QZ_OK) {
        std::printf("START=fail %s\n", err);
        qz_destroy(h);
        return 5;
    }
    std::printf("START=ok RUNNING=%d\n", qz_running(h));

    const std::string strStation = firstStation(h);

    // 20260913 ZJH ④ 触发并取结果。**拉模式**：触发之后自己来问，不等回调。
    // 有意不做回调——回调会发生在 Quartz 自己的线程上，C# 那边直接碰界面控件就崩
    for (int i = 0; i < nTrigger; ++i) {
        if (qz_trigger(h, strStation.c_str(), err, sizeof(err)) != QZ_OK) {
            std::printf("TRIGGER=fail %s\n", err);
            qz_stop(h);
            qz_destroy(h);
            return 6;
        }
        QzResult r;
        // 20260913 ZJH 超时给 5 秒。返回 1 = 取到、0 = 这段时间里没有结果、负数 = 出错
        const int nRc = qz_poll_result(h, &r, 5000);
        if (nRc != 1) {
            std::printf("POLL=fail rc=%d\n", nRc);
            qz_stop(h);
            qz_destroy(h);
            return 7;
        }
        printResultAndRelease(h, r, bImageRaw, bImageDisplay, bUseAfterRelease);
    }

    // 20260913 ZJH ⑤ 在线改参：不停机改一个判定上限，下一轮就生效。
    // 这是换型之外最常用的动作——产线上调公差不该要求停线
    if (bParamFlip) {
        QzResult r;
        // 先跑一轮，看当前判定
        if (qz_trigger(h, strStation.c_str(), err, sizeof(err)) == QZ_OK
            && qz_poll_result(h, &r, 5000) == 1) {
            std::printf("OK_BEFORE=%d\n", r.ok);
            qz_release_result(h, r.run_id);
        }

        // 20260913 ZJH 先读回来看看当前值，再改。读回来这一步是示例的一部分——
        // 上位机的参数界面开机时要用它填初值
        std::printf("PARAM_BEFORE=%s\n", [&] {
            char buf[128] = {0};
            const int n = qz_param_get(h, strStation.c_str(), "浓淡", "valueMax", buf,
                                       static_cast<int>(sizeof(buf)));
            return n > 0 ? std::string(buf) : std::string("<fail>");
        }().c_str());

        // 20260913 ZJH 把上限压到量到的均值以下，这一件本来合格的就该变成不合格
        const int nSet = qz_param_set(h, strStation.c_str(), "浓淡", "valueMax", "10", err,
                                      sizeof(err));
        std::printf("PARAM_SET=%d\n", nSet);

        if (qz_trigger(h, strStation.c_str(), err, sizeof(err)) == QZ_OK
            && qz_poll_result(h, &r, 5000) == 1) {
            std::printf("OK_AFTER=%d\n", r.ok);
            qz_release_result(h, r.run_id);
        }
    }

    // 20260913 ZJH ⑥ 名字写错时必须报「找不到」，而不是悄悄存下一个算子不读的键——
    // 那种「设置成功了但没生效」是最难查的一类
    if (bParamBad) {
        char buf[64] = {0};
        std::printf("PARAM_BAD_NODE=%d\n",
                    qz_param_set(h, strStation.c_str(), "不存在的节点", "valueMax", "10", err,
                                 sizeof(err)));
        std::printf("PARAM_BAD_KEY=%d\n",
                    qz_param_set(h, strStation.c_str(), "浓淡", "不存在的键", "10", err, sizeof(err)));
        std::printf("PARAM_BAD_STATION=%d\n",
                    qz_param_set(h, "不存在的工位", "浓淡", "valueMax", "10", err, sizeof(err)));
        std::printf("PARAM_GET_BAD_KEY=%d\n",
                    qz_param_get(h, strStation.c_str(), "浓淡", "不存在的键", buf,
                                 static_cast<int>(sizeof(buf))));
    }

    // 20260913 ZJH ⑦ 灌满队列，验「满了丢最旧」。这一段是用例专用，不是给客户看的用法。
    // 触发之间要隔一下：不隔的话上游的工位帧队列（同样是定长丢最旧）会先丢帧，
    // 那样丢掉的就不是「结果队列挤掉的」，用例照的东西就变了
    if (nFlood > 0) {
        for (int i = 0; i < nFlood; ++i) {
            if (qz_trigger(h, strStation.c_str(), err, sizeof(err)) != QZ_OK) {
                std::printf("TRIGGER=fail %s\n", err);
                qz_stop(h);
                qz_destroy(h);
                return 6;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(150));
        }

        // 20260913 ZJH 排空。能排出来的条数就是队列容量，而**首条的 run_id 大于 1**
        // 正是「丢的是最旧那几条」的证据——若策略写反成丢最新，首条会是 1
        long long nFirst = 0, nLast = 0;
        int       nDrained = 0;
        while (true) {
            QzResult r;
            if (qz_poll_result(h, &r, 200) != 1) break;
            if (nDrained == 0) nFirst = r.run_id;
            nLast = r.run_id;
            ++nDrained;
            qz_release_result(h, r.run_id);
        }
        std::printf("FLOOD_DRAINED=%d FLOOD_FIRST=%lld FLOOD_LAST=%lld\n", nDrained, nFirst, nLast);

        // 20260913 ZJH 灌满之后**还能继续出结果**——这条才是丢最旧策略存在的理由：
        // 上位机拉得慢只该丢结果，绝不该把采集侧饿死
        if (qz_trigger(h, strStation.c_str(), err, sizeof(err)) == QZ_OK) {
            QzResult r;
            if (qz_poll_result(h, &r, 5000) == 1) {
                std::printf("FLOOD_AFTER=ok run=%lld\n", r.run_id);
                qz_release_result(h, r.run_id);
            } else {
                std::printf("FLOOD_AFTER=fail\n");
            }
        } else {
            std::printf("FLOOD_AFTER=fail %s\n", err);
        }
    }

    // 20260913 ZJH ⑧ 停。stop 之后还能再 start，不必重建实例
    qz_stop(h);
    std::printf("STOP=ok RUNNING=%d\n", qz_running(h));

    // 20260913 ZJH ⑨ 销毁。这一步**同步等** Qt 线程退出才返回；
    // 上位机若在此之前就卸载 DLL，线程还在跑，必崩
    qz_destroy(h);
    std::printf("DESTROY=ok\n");
    return 0;
}
