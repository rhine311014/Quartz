// 20260913 ZJH Quartz 宿主接口的 C# 最小示例。
// 用法：Sample <Quartz 的 bin 目录> <方案.json> [工位名]
//
// 走一遍完整流程：设搜索路径 → 建实例 → 开方案 → 启动 → 触发三次 →
// 打印判定与检查项 → 把显示图存成 bmp → 停止 → 销毁。
//
// **本示例一个 NuGet 包都不引**。显示图存成 24 位 BMP 而不是 png，是因为
// 接口交出来的就是 BGR888 紧凑像素，而 24 位 BMP 的行数据格式**恰好就是 BGR**——
// 不用 System.Drawing（那是 Windows 专属的额外包）就能落盘。
// 要 Bitmap 对象的话见 QuartzHost.GetDisplayImage 的注释，一行就能包。
using System;
using System.IO;
using Quartz;

internal static class Program
{
    private static int Main(string[] args)
    {
        if (args.Length < 2)
        {
            Console.WriteLine("用法：Sample <Quartz 的 bin 目录> <方案.json> [工位名]");
            return 2;
        }
        string strBinDir = args[0];
        string strRecipe = args[1];

        // 20260913 ZJH 必须在第一次调接口**之前**告诉 Windows 去哪儿找 DLL 及其依赖
        //（Qt、HALCON 都在同一个目录）。少了这一步，第一次 P/Invoke 就是 DllNotFoundException
        QuartzHost.SetNativeSearchPath(strBinDir);
        Console.WriteLine($"VERSION={QuartzHost.Version()}");

        try
        {
            // 20260913 ZJH using 保证 Dispose 一定跑到：它同步等 Quartz 自己的线程退出。
            // 不等就卸载 DLL 的话，线程还在跑，必崩
            using var host = new QuartzHost(strBinDir);
            Console.WriteLine("CREATE=ok");

            host.OpenRecipe(strRecipe);
            Console.WriteLine($"OPEN=ok RECIPE={host.RecipePath()}");

            string[] stations = host.StationNames();
            Console.WriteLine($"STATIONS={string.Join(",", stations)}");
            if (stations.Length == 0)
            {
                Console.WriteLine("方案里没有本地工位，没什么可跑的");
                return 1;
            }
            string strStation = args.Length >= 3 ? args[2] : stations[0];

            host.Start();
            Console.WriteLine($"START=ok RUNNING={(host.IsRunning ? 1 : 0)}");

            for (int i = 0; i < 3; ++i)
            {
                host.Trigger(strStation);

                // 20260913 ZJH **拉模式**：触发之后自己来问，不等回调。
                // 有意不做回调——回调会发生在 Quartz 自己的线程上，
                // 在那里直接碰 WinForms 控件就崩，而崩的栈毫无指向性
                QzResultInfo? r = host.PollResult(5000);
                if (r == null)
                {
                    Console.WriteLine("POLL=timeout");
                    continue;
                }

                try
                {
                    Console.WriteLine($"RESULT={r.RunId} station={r.Station} ok={(r.Ok ? 1 : 0)} " +
                                      $"items={r.ItemCount} frame={r.FrameId}");
                    for (int k = 0; k < r.ItemCount; ++k)
                    {
                        QzItemInfo? it = host.Item(r.RunId, k);
                        if (it == null) continue;
                        string strMin = QzItemInfo.Unlimited(it.Min) ? "-" : it.Min.ToString("F3");
                        string strMax = QzItemInfo.Unlimited(it.Max) ? "-" : it.Max.ToString("F3");
                        Console.WriteLine($"  ITEM {it.Node}.{it.Name} = {it.Value:F4}{it.Unit} " +
                                          $"[{strMin}, {strMax}] ok={(it.Ok ? 1 : 0)}");
                    }

                    if (host.GetDisplayImage(r.RunId, out int w, out int h, out int stride,
                                             out byte[] bgr))
                    {
                        string strOut = Path.Combine(Path.GetTempPath(), $"quartz_{r.RunId}.bmp");
                        WriteBmp24(strOut, w, h, stride, bgr);
                        Console.WriteLine($"  IMAGE {w}x{h} -> {strOut}");
                    }
                }
                finally
                {
                    // 20260913 ZJH 一定要放。每条结果都钉着一块帧池块，
                    // 不放的话队列很快满，后来的结果会被挤掉
                    host.ReleaseResult(r.RunId);
                }
            }

            host.Stop();
            Console.WriteLine($"STOP=ok RUNNING={(host.IsRunning ? 1 : 0)}");
            return 0;
        }
        catch (Exception e)
        {
            Console.WriteLine($"ERROR={e.Message}");
            return 3;
        }
    }

    /// <summary>
    /// 写一张 24 位 BMP。接口给的显示图就是 BGR888 紧凑像素，而 BMP 的行数据
    /// **恰好也是 BGR**，所以一个字节都不用换——这正是接口选 BGR 而不是 RGB 的理由。
    /// 只需处理两件 BMP 自己的事：每行补齐到 4 字节，以及**行序自下而上**。
    /// </summary>
    private static void WriteBmp24(string strPath, int nWidth, int nHeight, int nStride,
                                   byte[] bgr)
    {
        int nRowSize  = (nWidth * 3 + 3) & ~3;          // BMP 每行补齐到 4 字节
        int nDataSize = nRowSize * nHeight;
        const int kHeader = 14 + 40;                    // 文件头 + 信息头

        using var fs = new FileStream(strPath, FileMode.Create, FileAccess.Write);
        using var bw = new BinaryWriter(fs);
        bw.Write((byte)'B'); bw.Write((byte)'M');
        bw.Write(kHeader + nDataSize);                  // 文件总长
        bw.Write(0);                                    // 保留
        bw.Write(kHeader);                              // 像素数据偏移
        bw.Write(40);                                   // 信息头长度
        bw.Write(nWidth);
        bw.Write(nHeight);                              // 正数 = 自下而上
        bw.Write((short)1);                             // 平面数
        bw.Write((short)24);                            // 每像素位数
        bw.Write(0);                                    // 不压缩
        bw.Write(nDataSize);
        bw.Write(2835); bw.Write(2835);                 // 分辨率 72 dpi
        bw.Write(0); bw.Write(0);                       // 调色板

        var padding = new byte[nRowSize - nWidth * 3];
        for (int r = nHeight - 1; r >= 0; --r)          // 自下而上
        {
            bw.Write(bgr, r * nStride, nWidth * 3);
            if (padding.Length > 0) bw.Write(padding);
        }
    }
}
