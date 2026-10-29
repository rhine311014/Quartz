// 20260913 ZJH quartz_host_probe：宿主接口的 C++ 示例，同时是自动化用例的载体。
// 用法：quartz_host_probe <root> <recipe.json> [--trigger N] [--flood N] [--image raw|display|both] [--use-after-release] [--param-flip] [--param-bad] [--raw-lock]
// 20261029 ZJH 审核 A4-4：加 --raw-lock（量取原图时结果队列锁被占多久，用例专用）
// 每个动作打一行 KEY=VALUE 到 stdout，供 TestHostApi.cpp 断言。
//
// **本程序有意不创建任何 Qt 对象、不 include 任何 Qt 头**——它模拟的是真实上位机：
// 一个不知道 Qt 存在的宿主。示例里出现 Qt 就等于在骗客户「你也得用 Qt」。
//
// 输出全走 stdout 的原始字节。字符串出参本来就是 UTF-8，管道里原样流过去，
// 控制台代码页对不对不影响被重定向时的字节内容。
#include "quartz_host.h"

#include <algorithm>   // 20261029 ZJH 审核 A4-4：--raw-lock 给等待时长排序取中位数
#include <atomic>      // 20261029 ZJH 审核 A4-4：--raw-lock 两个线程之间的停止标志与计数
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <windows.h>   // 20260929 ZJH 规范审查 P0-7：--print-qpa-env 读系统层环境变量（GetEnvironmentVariableA）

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

// 20261029 ZJH 审核 A4-4：取原图时结果队列的锁被占多久。拷图线程不停地整幅取原图（QZ_IMAGE_RAW），主线程同时反复调 qz_item——
// 它只拿一下同一把队列锁——量每次等了多久。工位线程发布结果（入队）拿的也是这把锁，qz_item 的等待就是它的替身。
// 修复前 RAW 在队列锁里整幅拷像素，qz_item 每次都要等上大半次拷图；修复后锁里只取帧指针，几乎不等。
// 打一行 RAWLOCK=ok copies=<拷了几次> copy_avg_us=<一次拷图平均微秒> wait_median_us=<qz_item 等待中位数> wait_max_us=<最大> probes=<量了几次>。
// 这一段是用例专用，不是给客户看的用法
void rawLockProbe(QzInstance* h, long long nRunId) {
    QzImage info;   // 20261029 ZJH 原图的形状（定缓冲大小）
    // 20261029 ZJH 先问形状：问不到就没法往下量
    if (qz_image_info(h, nRunId, QZ_IMAGE_RAW, &info) != QZ_OK) {
        std::printf("RAWLOCK=fail info\n");
        return;   // 20261029 ZJH 用例看到 fail 当场红
    }
    std::vector<unsigned char> buf(static_cast<size_t>(info.bytes));   // 20261029 ZJH 拷图线程的目标缓冲（只它一个线程写）
    std::atomic<bool>      bStop{false};       // 20261029 ZJH 主线程量完置真，拷图线程看到就退
    std::atomic<bool>      bCopyFailed{false}; // 20261029 ZJH 拷图失败过（用例据此红，不当成「不等」）
    std::atomic<long long> nCopies{0};         // 20261029 ZJH 拷了几次
    std::atomic<long long> nCopyUs{0};         // 20261029 ZJH 拷图总耗时（微秒）
    // 20261029 ZJH 拷图线程：一刻不停地整幅取原图，让队列锁（修复前）几乎一直被它占着
    std::thread thr([&] {
        // 20261029 ZJH 一直拷到主线程量完
        while (!bStop.load()) {
            const auto t0 = std::chrono::steady_clock::now();   // 20261029 ZJH 这一次拷图的起点
            const int nRc = qz_image_copy(h, nRunId, QZ_IMAGE_RAW, buf.data(), static_cast<int>(buf.size()));
            // 20261029 ZJH 拷出的字节数不对：记失败并停
            if (nRc != info.bytes) {
                bCopyFailed.store(true);
                bStop.store(true);
                break;   // 20261029 ZJH 不再拷
            }
            nCopyUs.fetch_add(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
            nCopies.fetch_add(1);   // 20261029 ZJH 又拷完一次
        }
    });
    // 20261029 ZJH 等拷图线程拷完两次（进入稳态）再量；它失败了就别等
    while (nCopies.load() < 2 && !bStop.load()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    std::vector<long long> vecWaitUs;   // 20261029 ZJH 每次 qz_item 的耗时（微秒）
    // 20261029 ZJH 量 100 次，每次之间歇 2 ms（让拷图线程重新占住锁）
    for (int i = 0; i < 100 && !bStop.load(); ++i) {
        QzItem it;   // 20261029 ZJH 出参（结果不看：只量它在锁上等了多久）
        const auto t0 = std::chrono::steady_clock::now();   // 20261029 ZJH 这一次的起点
        (void)qz_item(h, nRunId, 0, &it);
        vecWaitUs.push_back(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    bStop.store(true);   // 20261029 ZJH 量完：叫拷图线程停
    thr.join();
    // 20261029 ZJH 拷图失败或一次都没量到：照实报失败
    if (bCopyFailed.load() || vecWaitUs.empty() || nCopies.load() == 0) {
        std::printf("RAWLOCK=fail copy copies=%lld probes=%d\n", nCopies.load(), static_cast<int>(vecWaitUs.size()));
        return;   // 20261029 ZJH 用例看到 fail 当场红
    }
    std::sort(vecWaitUs.begin(), vecWaitUs.end());   // 20261029 ZJH 排序取中位数与最大值（中位数不受偶发调度抖动影响）
    std::printf("RAWLOCK=ok copies=%lld copy_avg_us=%lld wait_median_us=%lld wait_max_us=%lld probes=%d\n",
                nCopies.load(), nCopyUs.load() / nCopies.load(), vecWaitUs[vecWaitUs.size() / 2], vecWaitUs.back(),
                static_cast<int>(vecWaitUs.size()));
}

// 20260929 ZJH 规范审查 P0-7：宿主 DLL 不该改上位机进程的环境变量（上位机后面起的子进程、它自己若也用 Qt 都会被带偏）。
// 两层都查：C 运行库那份（_dupenv_s；std::getenv 在 MSVC 下报 C4996）与系统那份（GetEnvironmentVariableA），没设就打 <unset>
void printQpaEnv(const char* szName) {
    char*  pCrt = nullptr;   // C 运行库层（_dupenv_s 分配，用完 free）
    size_t nCrt = 0;
    const bool bCrt = (_dupenv_s(&pCrt, &nCrt, szName) == 0) && pCrt != nullptr;
    const std::string strCrt = bCrt ? std::string(pCrt) : std::string("<unset>");
    std::free(pCrt);
    char        szOs[1024] = {0};   // 系统层
    const DWORD nOs = ::GetEnvironmentVariableA(szName, szOs, static_cast<DWORD>(sizeof(szOs)));
    std::printf("QPA_ENV %s CRT=%s OS=%s\n", szName, strCrt.c_str(),
                (nOs > 0 && nOs < sizeof(szOs)) ? szOs : "<unset>");
}

// 20260929 ZJH 规范审查 P0-2：启动超时之后的重试。用例用环境变量把上限收紧、把启动拖慢（只慢第一次），
// 第一次 qz_create 应当超时失败；此后每 250 ms 重试一次，最多 30 秒——原来超时时被弃掉的线程醒来后会写已释放的内存，
// 再起一套事件循环常驻不退，重试永远被「本进程已存在 Qt 应用实例」拒绝。返回进程退出码
int retryAfterTimeout(const char* szRoot) {
    char err[1024] = {0};
    QzInstance* h1 = qz_create(szRoot, err, sizeof(err));
    if (h1) {
        std::printf("CREATE1=ok (没有超时，用例前提不成立)\n");
        qz_destroy(h1);
        return 8;
    }
    std::printf("CREATE1=fail %s\n", err);
    const auto  t0 = std::chrono::steady_clock::now();   // 开始重试的时刻
    std::string strLast;                                  // 上一次失败的原因（变了才打印，免得刷屏）
    while (std::chrono::steady_clock::now() - t0 < std::chrono::seconds(30)) {
        err[0] = '\0';
        QzInstance* h2 = qz_create(szRoot, err, sizeof(err));
        if (h2) {
            const long long nMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
            std::printf("CREATE2=ok after_ms=%lld\n", nMs);
            qz_destroy(h2);
            std::printf("DESTROY2=ok\n");
            return 0;
        }
        if (strLast != err) {
            std::printf("RETRY=%s\n", err);
            strLast = err;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    std::printf("CREATE2=fail %s\n", strLast.c_str());
    return 9;
}

}   // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::printf("usage: quartz_host_probe <root> <recipe.json> [--trigger N] [--flood N] [--image raw|display|both] [--use-after-release] [--param-flip] [--param-bad] [--raw-lock]\n");   // 20261029 ZJH 审核 A4-4：加 --raw-lock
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
    bool bPrintQpaEnv    = false;   // 20260929 ZJH 规范审查 P0-7
    bool bRawLock        = false;   // 20261029 ZJH 审核 A4-4：量取原图时队列锁被占多久
    for (int i = 3; i < argc; ++i) {
        // 20260929 ZJH 规范审查 P0-2：这个模式不走下面的建实例 → 开方案流程，单独跑完就退
        if (std::strcmp(argv[i], "--retry-after-timeout") == 0) return retryAfterTimeout(argv[1]);
        if (std::strcmp(argv[i], "--print-qpa-env") == 0) { bPrintQpaEnv = true; continue; }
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
        else if (std::strcmp(argv[i], "--raw-lock") == 0) bRawLock = true;   // 20261029 ZJH 审核 A4-4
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
    if (bPrintQpaEnv) {
        printQpaEnv("QT_QPA_PLATFORM");               // 20260929 ZJH 规范审查 P0-7：建完实例看宿主改没改环境
        printQpaEnv("QT_QPA_PLATFORM_PLUGIN_PATH");
    }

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

    // 20261029 ZJH 审核 A4-4：取一条结果，量取原图时队列锁被占多久（见 rawLockProbe），量完放掉
    if (bRawLock) {
        QzResult r;   // 20261029 ZJH 这一轮的结果
        // 20261029 ZJH 触发并取到结果才量；任何一步不成照实打 fail
        if (qz_trigger(h, strStation.c_str(), err, sizeof(err)) == QZ_OK && qz_poll_result(h, &r, 5000) == 1) {
            rawLockProbe(h, r.run_id);
            qz_release_result(h, r.run_id);   // 20261029 ZJH 放掉钉着的帧池块
        } else {
            std::printf("RAWLOCK=fail trigger %s\n", err);
        }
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
