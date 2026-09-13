// 20260913 ZJH Quartz 宿主接口的 C# 包装。把 quartz_host.dll 的 C ABI 包成一个 IDisposable 的类。
//
// 【本文件刻意不引用 System.Drawing】那是个 Windows 专属的 NuGet 包，不该由包装层替客户决定。
// 显示图以「BGR 字节数组 + 宽高行距」交出来，客户想要 Bitmap 的话一行就能包（见 GetDisplayImage 的注释）。
//
// 【三条必须照做的编组约定，任一条写错都是中文乱码或读越界】
//   ① 字符串一律走 byte[]（自己 UTF8 编码并补 0），**绝不用 string + CharSet.Ansi**——
//      后者按本机 ANSI 代码页转，中文工位名直接乱码；
//   ② 定长字符数组用 ByValArray 收成 byte[]，再自己按 UTF-8 解到第一个 0 为止，
//      不能整段 GetString（结尾 0 之后是垃圾字节）；
//   ③ 调用约定是 Cdecl。写成默认的 StdCall 在 x64 上碰巧也能跑，
//      将来换编译器或加参数时才炸，是最难查的一类。
using System;
using System.Runtime.InteropServices;
using System.Text;

namespace Quartz
{
    /// <summary>一条运行结果的摘要。</summary>
    public sealed class QzResultInfo
    {
        public long   RunId;
        public string Station = "";
        public long   PartNo;
        public bool   Ok;
        public long   FrameId;
        public long   DoneTsUs;
        public int    ItemCount;
    }

    /// <summary>一条检查项。</summary>
    public sealed class QzItemInfo
    {
        public string Node = "";
        public string Name = "";
        public string Unit = "";
        public double Value;
        public double Min;
        public double Max;
        public bool   Ok;

        /// <summary>±1e9 是「不限」的哨兵，不是真的限值。界面上该显示成空，不是 1000000000。</summary>
        public static bool Unlimited(double d) => d <= -1e9 || d >= 1e9;
    }

    /// <summary>接口返回的错误码。负数一律是错误，非负数是结果本身。</summary>
    public static class QzError
    {
        public const int Ok       = 0;
        public const int Arg      = -1;
        public const int State    = -2;
        public const int QtExists = -3;
        public const int NotFound = -4;
        public const int Failed   = -5;
        public const int Internal = -6;
    }

    public sealed class QuartzHost : IDisposable
    {
        private const int ImageRaw     = 0;
        private const int ImageDisplay = 1;

        private IntPtr m_handle;

        #region 原生声明

        [StructLayout(LayoutKind.Sequential)]
        private struct QzResultNative
        {
            public long run_id;
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 64)] public byte[] station;
            public long part_no;
            public int  ok;
            public long frame_id;
            public long done_ts_us;
            public int  item_count;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct QzItemNative
        {
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 64)] public byte[] node;
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 64)] public byte[] name;
            [MarshalAs(UnmanagedType.ByValArray, SizeConst = 16)] public byte[] unit;
            public double value;
            public double min;
            public double max;
            public int    ok;
        }

        [StructLayout(LayoutKind.Sequential)]
        private struct QzImageNative
        {
            public int width;
            public int height;
            public int channels;
            public int stride;
            public int bytes;
        }

        private const string Dll = "quartz_host.dll";
        private const CallingConvention Cc = CallingConvention.Cdecl;

        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_version(byte[]? buf, int cap);
        [DllImport(Dll, CallingConvention = Cc)] private static extern IntPtr qz_create(byte[]? root, byte[] err, int errcap);
        [DllImport(Dll, CallingConvention = Cc)] private static extern void   qz_destroy(IntPtr h);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_open_recipe(IntPtr h, byte[] path, byte[] err, int errcap);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_recipe_path(IntPtr h, byte[]? buf, int cap);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_station_names(IntPtr h, byte[]? buf, int cap);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_start(IntPtr h, byte[] err, int errcap);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_stop(IntPtr h);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_running(IntPtr h);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_trigger(IntPtr h, byte[] station, byte[] err, int errcap);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_poll_result(IntPtr h, out QzResultNative outResult, int timeoutMs);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_item(IntPtr h, long runId, int index, out QzItemNative outItem);
        [DllImport(Dll, CallingConvention = Cc)] private static extern void   qz_release_result(IntPtr h, long runId);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_image_info(IntPtr h, long runId, int kind, out QzImageNative outImage);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_image_copy(IntPtr h, long runId, int kind, byte[] buf, int cap);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_param_get(IntPtr h, byte[] station, byte[] node, byte[] key, byte[]? buf, int cap);
        [DllImport(Dll, CallingConvention = Cc)] private static extern int    qz_param_set(IntPtr h, byte[] station, byte[] node, byte[] key, byte[] value, byte[] err, int errcap);

        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
        private static extern bool SetDllDirectoryW(string? lpPathName);

        #endregion

        /// <summary>
        /// 告诉 Windows 去哪里找 quartz_host.dll 及其依赖（Qt、HALCON 等）。
        /// **必须在第一次调用任何接口之前调**。用 SetDllDirectory 而不是把路径拼进 DllImport，
        /// 是因为这样连 quartz_host.dll 自己的依赖也一起找得到——只按全路径加载它本身的话，
        /// 它依赖的 Qt6Core.dll 照样找不着。
        /// </summary>
        public static void SetNativeSearchPath(string dir) => SetDllDirectoryW(dir);

        /// <summary>接口版本串。可以在 create 之前调。</summary>
        public static string Version()
        {
            int need = qz_version(null, 0);
            if (need <= 0) return "";
            var buf = new byte[need];
            return qz_version(buf, need) == need ? FromUtf8(buf) : "";
        }

        /// <param name="root">Quartz 根目录（下有 plugins/ recipes/ logs/）。传 null 用 DLL 所在目录。</param>
        /// <exception cref="InvalidOperationException">
        /// 本进程已存在 Qt 应用实例时抛出。这不是可以重试的错误——
        /// 一个进程只能有一个 Qt 应用实例，要么本进程不用 Qt，要么把 Quartz 放进独立进程。
        /// </exception>
        public QuartzHost(string? root = null)
        {
            var err = new byte[1024];
            m_handle = qz_create(root == null ? null : ToUtf8(root), err, err.Length);
            if (m_handle == IntPtr.Zero) throw new InvalidOperationException(FromUtf8(err));
        }

        public void Dispose()
        {
            if (m_handle == IntPtr.Zero) return;
            // 20260913 ZJH 这一步**同步等** Quartz 自己的线程退出才返回。别在它之前卸载 DLL
            qz_destroy(m_handle);
            m_handle = IntPtr.Zero;
        }

        public void OpenRecipe(string path)
        {
            var err = new byte[1024];
            if (qz_open_recipe(Handle, ToUtf8(path), err, err.Length) != QzError.Ok)
                throw new InvalidOperationException(FromUtf8(err));
        }

        public string RecipePath() => GetString((b, c) => qz_recipe_path(Handle, b, c));

        /// <summary>工位名列表。原生接口以换行分隔，这里切成数组。</summary>
        public string[] StationNames()
        {
            string s = GetString((b, c) => qz_station_names(Handle, b, c));
            return string.IsNullOrEmpty(s) ? Array.Empty<string>()
                                           : s.Split('\n', StringSplitOptions.RemoveEmptyEntries);
        }

        public void Start()
        {
            var err = new byte[1024];
            if (qz_start(Handle, err, err.Length) != QzError.Ok)
                throw new InvalidOperationException(FromUtf8(err));
        }

        public void Stop() => qz_stop(Handle);

        /// <summary>方案有没有在跑（不是「DLL 活没活」）。</summary>
        public bool IsRunning => qz_running(Handle) == 1;

        /// <summary>软触发一个工位。只对 trigger.mode = Software 的工位有效。</summary>
        public void Trigger(string station)
        {
            var err = new byte[1024];
            if (qz_trigger(Handle, ToUtf8(station), err, err.Length) != QzError.Ok)
                throw new InvalidOperationException(FromUtf8(err));
        }

        /// <summary>
        /// 拉一条结果。超时内没有结果返回 null（**不是异常**——空转是正常状态，不是错误）。
        /// 拿到之后务必在用完时调 ReleaseResult：每条结果都钉着一块帧池块。
        /// </summary>
        public QzResultInfo? PollResult(int timeoutMs)
        {
            int rc = qz_poll_result(Handle, out QzResultNative n, timeoutMs);
            if (rc == 0) return null;
            if (rc < 0) throw new InvalidOperationException($"qz_poll_result 失败：{rc}");
            return new QzResultInfo
            {
                RunId     = n.run_id,
                Station   = FromUtf8(n.station),
                PartNo    = n.part_no,
                Ok        = n.ok == 1,
                FrameId   = n.frame_id,
                DoneTsUs  = n.done_ts_us,
                ItemCount = n.item_count,
            };
        }

        public QzItemInfo? Item(long runId, int index)
        {
            if (qz_item(Handle, runId, index, out QzItemNative n) != QzError.Ok) return null;
            return new QzItemInfo
            {
                Node  = FromUtf8(n.node),
                Name  = FromUtf8(n.name),
                Unit  = FromUtf8(n.unit),
                Value = n.value,
                Min   = n.min,
                Max   = n.max,
                Ok    = n.ok == 1,
            };
        }

        public void ReleaseResult(long runId) => qz_release_result(Handle, runId);

        /// <summary>
        /// 取烧好叠加的显示图。像素是 **BGR888、紧凑排列**，正好对上 GDI+ 的 Format24bppRgb：
        /// <code>
        /// var gc = GCHandle.Alloc(bgr, GCHandleType.Pinned);
        /// var bmp = new Bitmap(w, h, stride, PixelFormat.Format24bppRgb, gc.AddrOfPinnedObject());
        /// </code>
        /// （Bitmap 不拷贝像素，所以 GCHandle 要留到 Bitmap 用完再 Free。）
        /// 取原图裸像素用 GetRawImage——那一档是**相机原序**，彩色时是 RGB，别拿去直接贴。
        /// </summary>
        public bool GetDisplayImage(long runId, out int width, out int height, out int stride,
                                    out byte[] bgr) =>
            GetImage(runId, ImageDisplay, out width, out height, out stride, out _, out bgr);

        /// <summary>取原图裸像素。channels = 1 时是灰度，= 3 时是相机原序的 RGB。</summary>
        public bool GetRawImage(long runId, out int width, out int height, out int stride,
                                out int channels, out byte[] pixels) =>
            GetImage(runId, ImageRaw, out width, out height, out stride, out channels, out pixels);

        public string? ParamGet(string station, string node, string key)
        {
            byte[] s = ToUtf8(station), nd = ToUtf8(node), k = ToUtf8(key);
            int    need = qz_param_get(Handle, s, nd, k, null, 0);
            if (need <= 0) return null;   // 负数是错误码，0 不可能（至少有结尾 0）
            var buf = new byte[need];
            return qz_param_get(Handle, s, nd, k, buf, need) == need ? FromUtf8(buf) : null;
        }

        /// <returns>QzError.Ok / NotFound（名字写错，重试没用）/ Failed（值不合法，换个值再来）。</returns>
        public int ParamSet(string station, string node, string key, string value, out string error)
        {
            var err = new byte[1024];
            int rc  = qz_param_set(Handle, ToUtf8(station), ToUtf8(node), ToUtf8(key), ToUtf8(value),
                                   err, err.Length);
            error = rc == QzError.Ok ? "" : FromUtf8(err);
            return rc;
        }

        #region 私有助手

        private IntPtr Handle =>
            m_handle != IntPtr.Zero ? m_handle : throw new ObjectDisposedException(nameof(QuartzHost));

        private bool GetImage(long runId, int kind, out int width, out int height, out int stride,
                              out int channels, out byte[] pixels)
        {
            width = height = stride = channels = 0;
            pixels = Array.Empty<byte>();
            if (qz_image_info(Handle, runId, kind, out QzImageNative info) != QzError.Ok) return false;

            var buf = new byte[info.bytes];
            // 20260913 ZJH 返回的是**实际拷进去的字节数**，等于 info.bytes 才算成功。
            // 缓冲不够时它返回所需字节数且一个字节都不写，所以这个相等判断也顺带挡住了那种情况
            if (qz_image_copy(Handle, runId, kind, buf, buf.Length) != info.bytes) return false;

            width    = info.width;
            height   = info.height;
            stride   = info.stride;
            channels = info.channels;
            pixels   = buf;
            return true;
        }

        // 20260913 ZJH 字符串出参的通用套路：先 cap = 0 探长度，再按长度取
        private static string GetString(Func<byte[]?, int, int> fn)
        {
            int need = fn(null, 0);
            if (need <= 0) return "";
            var buf = new byte[need];
            return fn(buf, need) == need ? FromUtf8(buf) : "";
        }

        private static byte[] ToUtf8(string s)
        {
            byte[] raw = Encoding.UTF8.GetBytes(s);
            var    buf = new byte[raw.Length + 1];   // 补结尾 0
            Array.Copy(raw, buf, raw.Length);
            return buf;
        }

        // 20260913 ZJH 解到**第一个 0 为止**。整段 GetString 会把结尾 0 之后的垃圾字节也解进来，
        // 表现是字符串后面挂一串方块
        private static string FromUtf8(byte[] buf)
        {
            int n = Array.IndexOf(buf, (byte)0);
            if (n < 0) n = buf.Length;
            return Encoding.UTF8.GetString(buf, 0, n);
        }

        #endregion
    }
}
