// Windows PowerShell 5.1 / .NET Framework. Bind one signed INF to one present NIC.
// No wildcard installation and no global driver-store deletion.
using System;
using System.IO;
using System.ComponentModel;
using System.Text;
using System.Net;
using System.Net.Sockets;
using System.Threading.Tasks;
using System.Diagnostics;
using System.Runtime.InteropServices;
namespace Kwifi {
public static class DriverApi {
    // Read the profile name from WLAN rather than guessing it from the SSID.
    [DllImport("wlanapi.dll")] static extern uint WlanOpenHandle(uint version,IntPtr reserved,out uint negotiated,out IntPtr handle);
    [DllImport("wlanapi.dll")] static extern uint WlanCloseHandle(IntPtr handle,IntPtr reserved);
    [DllImport("wlanapi.dll")] static extern uint WlanQueryInterface(IntPtr handle,ref Guid guid,uint op,IntPtr reserved,out int size,out IntPtr buffer,IntPtr type);
    [DllImport("wlanapi.dll")] static extern void WlanFreeMemory(IntPtr memory);
    [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]
    struct Connection {
        public uint State,Mode;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] public string Profile;
        public uint SsidSize;
        [MarshalAs(UnmanagedType.ByValArray,SizeConst=32)] public byte[] Ssid;
        public uint BssType;
        [MarshalAs(UnmanagedType.ByValArray,SizeConst=6)] public byte[] Bssid;
        public uint Phy,PhyIndex,Quality,Rx,Tx;
    }
    public class Wifi { public string Profile; public uint Signal,Receive,Transmit,Channel,Error; }
    public static Wifi Wireless(Guid guid) {
        Wifi result=new Wifi();
        IntPtr handle,buf; uint v; int size;
        result.Error=WlanOpenHandle(2,IntPtr.Zero,out v,out handle);
        if(result.Error!=0) return result;
        try {
            result.Error=WlanQueryInterface(handle,ref guid,7,IntPtr.Zero,out size,out buf,IntPtr.Zero);
            if(result.Error!=0) return result;
            try {
                if(size<Marshal.SizeOf(typeof(Connection))) throw new InvalidDataException("WLAN details truncated");
                Connection info=(Connection)Marshal.PtrToStructure(buf,typeof(Connection));
                result.Profile=info.Profile;
                result.Signal=info.Quality;
                result.Receive=info.Rx;
                result.Transmit=info.Tx;
            } finally { WlanFreeMemory(buf); }
            if(WlanQueryInterface(handle,ref guid,8,IntPtr.Zero,out size,out buf,IntPtr.Zero)==0) {
                try { if(size>=4) result.Channel=(uint)Marshal.ReadInt32(buf); }
                finally { WlanFreeMemory(buf); }
            }
            return result;
        } finally { WlanCloseHandle(handle,IntPtr.Zero); }
    }
    public class Connectivity {
        public bool Dns, Tcp, Internet, Portal;
        public string Http="unavailable";
        public long Ms;
    }
    static bool Connect(string source) {
        using(var c=new TcpClient(new IPEndPoint(IPAddress.Parse(source),0))) {
            return c.ConnectAsync(IPAddress.Parse("223.5.5.5"),443).Wait(2200) && c.Connected;
        }
    }
    static string Fetch(string source,string uri) {
        var req=(HttpWebRequest)WebRequest.Create(uri);
        req.Proxy=null;
        req.AllowAutoRedirect=false;
        req.KeepAlive=false;
        req.Timeout=3500;
        req.ReadWriteTimeout=2200;
        req.ConnectionGroupName=source;
        req.ServicePoint.BindIPEndPointDelegate=(sp,remote,retry) =>
            remote.AddressFamily==AddressFamily.InterNetwork && retry==0 ?
            new IPEndPoint(IPAddress.Parse(source),0) : throwAddress();
        using(var resp=(HttpWebResponse)req.GetResponse()) {
            var code=(int)resp.StatusCode;
            if(code>=300 && code<400) return "redirect";
            if(code==204 && uri.EndsWith("/generate_204")) return "online";
            if(code!=200) return "unknown";
            using(var reader=new StreamReader(resp.GetResponseStream())) {
                var data=new char[2048];
                string body=new string(data,0,reader.ReadBlock(data,0,data.Length)).Trim();
                if(uri.StartsWith("http://")) {
                    if (body=="Microsoft Connect Test") return "direct";
                    string html=body.ToLowerInvariant();
                    if (html.Contains("srun") || html.Contains("eportal") || html.Contains("location.href") ||
                        html.Contains("password")) return "portal";
                } else if (uri.EndsWith("success.html") && body.ToLowerInvariant().Contains("<body>success</body>")) return "online";
                return "unexpected";
            }
        }
    }
    static IPEndPoint throwAddress() { throw new InvalidOperationException("No matching IPv4 binding"); }
    static T Read<T>(Task<T> task,T fallback) {
        return task.Status==TaskStatus.RanToCompletion ? task.Result : fallback;
    }
    public static Connectivity ProbeNetwork(string source) {
        var result=new Connectivity();
        var timer=Stopwatch.StartNew();
        var tcp=Task.Run(()=>Connect(source));
        var dns=Dns.GetHostAddressesAsync("www.msftconnecttest.com");
        var http=Task.Run(()=>Fetch(source,"http://www.msftconnecttest.com/connecttest.txt"));
        var primary=Task.Run(()=>Fetch(source,"https://connectivitycheck.platform.hicloud.com/generate_204"));
        var secondary=Task.Run(()=>Fetch(source,"https://www.apple.com/library/test/success.html"));
        try { Task.WaitAll(new Task[]{tcp,dns,http,primary,secondary},5500); }
        catch(AggregateException) { /* Individual failures are reflected below. */ }
        result.Http=Read(http,"unavailable");
        result.Internet=Read(primary,"")=="online" || Read(secondary,"")=="online";
        result.Portal=!result.Internet && (result.Http=="redirect" || result.Http=="portal");
        result.Dns=Read(dns,new IPAddress[0]).Length>0 || result.Internet || result.Http=="direct";
        result.Tcp=Read(tcp,false) || result.Internet;
        result.Ms=timer.ElapsedMilliseconds;
        return result;
    }
    const string Setup = "setupapi.dll";
    const uint SingleInf = 0x10000, Quiet = 0x800000, Compatible = 2;
    static readonly Guid NetClass = new Guid("4d36e972-e325-11ce-bfc1-08002be10318");
    [StructLayout(LayoutKind.Sequential)]
    struct Device {
        public int Size;
        public Guid ClassGuid;
        public uint DevInst;
        public UIntPtr Reserved;
    }
    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    struct Params {
        public int Size;
        public uint Flags, FlagsEx;
        public IntPtr Parent, Handler, Context, Queue, Reserved;
        public uint Spare;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)] public string Path;
    }
    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    struct Driver {
        public int Size;
        public uint Type;
        public UIntPtr Reserved;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] public string Description;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] public string Vendor;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] public string Provider;
        public uint DateLow, DateHigh;
        public ulong Version;
    }
    [StructLayout(LayoutKind.Sequential, CharSet=CharSet.Unicode)]
    struct Detail {
        public int Size;
        public uint Low,High,Offset,Length;
        public UIntPtr Reserved;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] public string Section;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)] public string Inf;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=256)] public string Description;
        public ushort HardwareId;
    }
    [StructLayout(LayoutKind.Sequential)]
    struct InstallParams {
        public int Size;
        public uint Rank,Flags;
        public UIntPtr Private;
        public uint Reserved;
    }
    [DllImport(Setup,SetLastError=true)] static extern IntPtr SetupDiCreateDeviceInfoList(IntPtr cls, IntPtr parent);
    [DllImport(Setup,SetLastError=true,CharSet=CharSet.Unicode)] static extern bool SetupDiOpenDeviceInfoW(IntPtr h,string id,IntPtr parent,uint flags,ref Device d);
    [DllImport(Setup,SetLastError=true,CharSet=CharSet.Unicode)] static extern bool SetupDiGetDeviceInstallParamsW(IntPtr h,ref Device d,ref Params p);
    [DllImport(Setup,SetLastError=true,CharSet=CharSet.Unicode)] static extern bool SetupDiSetDeviceInstallParamsW(IntPtr h,ref Device d,ref Params p);
    [DllImport(Setup,SetLastError=true)] static extern bool SetupDiBuildDriverInfoList(IntPtr h,ref Device d,uint type);
    [DllImport(Setup,SetLastError=true,CharSet=CharSet.Unicode)] static extern bool SetupDiEnumDriverInfoW(IntPtr h,ref Device d,uint type,uint index,ref Driver driver);
    [DllImport(Setup,SetLastError=true,CharSet=CharSet.Unicode)] static extern bool SetupDiGetDriverInfoDetailW(IntPtr h,ref Device d,ref Driver driver,IntPtr detail,int size,out int required);
    [DllImport(Setup,SetLastError=true,CharSet=CharSet.Unicode)] static extern bool SetupDiGetDriverInstallParamsW(IntPtr h,ref Device d,ref Driver driver,ref InstallParams p);
    [DllImport(Setup)] static extern bool SetupDiDestroyDeviceInfoList(IntPtr h);
    [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]
    struct Signer {
        public int Size;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)] public string Catalog;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)] public string Name;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=260)] public string Version;
        public uint Score;
    }
    [DllImport(Setup,SetLastError=true,CharSet=CharSet.Unicode)] static extern bool SetupVerifyInfFileW(string file,IntPtr platform,ref Signer info);
    [DllImport(Setup,SetLastError=true,CharSet=CharSet.Unicode)] static extern bool SetupCopyOEMInfW(string file,string media,uint type,uint style,StringBuilder dest,int size,IntPtr required,IntPtr component);
    [DllImport("newdev.dll",SetLastError=true)] static extern bool DiInstallDevice(IntPtr parent,IntPtr h,ref Device d,ref Driver driver,uint flags,out bool reboot);
    static void Check(bool ok,string op) {
        if (!ok) {
            int code=Marshal.GetLastWin32Error();
            throw new InvalidOperationException(op+" (0x"+code.ToString("X8")+"): "+new Win32Exception(code).Message);
        }
    }
    public class Candidate {
        public string Inf, Hardware, Provider, Version;
        public uint Rank;
        public bool Reboot;
    }
    public static void Verify(string inf) {
        Signer info=new Signer{Size=Marshal.SizeOf(typeof(Signer))};
        Check(SetupVerifyInfFileW(inf,IntPtr.Zero,ref info),"INF catalog signature");
        if (String.IsNullOrEmpty(info.Catalog) || !File.Exists(Path.Combine(Path.GetDirectoryName(inf),Path.GetFileName(info.Catalog))))
            throw new InvalidDataException("Package catalog missing");
    }
    public static Candidate Probe(string instance,string inf,string version,string[] hardware) {
        return Select(instance,inf,version,hardware,false);
    }
    public static Candidate Apply(string instance,string inf,string version,string[] hardware) {
        if (Probe(instance,inf,version,hardware)==null) throw new InvalidOperationException("Driver mismatch");
        Verify(inf);
        StringBuilder dest=new StringBuilder(260);
        Check(SetupCopyOEMInfW(inf,null,1,0,dest,dest.Capacity,IntPtr.Zero,IntPtr.Zero),"Stage driver");
        string staged=dest.ToString();
        if (!String.Equals(Path.GetDirectoryName(staged),Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows),"INF"),StringComparison.OrdinalIgnoreCase))
            throw new InvalidOperationException("Unexpected staged path");
        var applied=Select(instance,staged,version,hardware,true);
        if (applied==null) throw new InvalidOperationException("Staged driver mismatch");
        return applied;
    }
    static Candidate Select(string instance,string inf,string version,string[] hardware,bool install) {
        if (inf.Length>=260 || !Path.IsPathRooted(inf) || !File.Exists(inf))
            throw new ArgumentException("Invalid INF path");
        IntPtr h=SetupDiCreateDeviceInfoList(IntPtr.Zero,IntPtr.Zero);
        Check(h!=new IntPtr(-1),"Device list");
        try {
            Device d=new Device{Size=Marshal.SizeOf(typeof(Device))};
            Check(SetupDiOpenDeviceInfoW(h,instance,IntPtr.Zero,0,ref d),"Open adapter");
            if(d.ClassGuid!=NetClass) throw new InvalidOperationException("Not a network adapter");
            Params p=new Params{Size=Marshal.SizeOf(typeof(Params))};
            Check(SetupDiGetDeviceInstallParamsW(h,ref d,ref p),"Get parameters");
            p.Flags|=SingleInf|Quiet;
            p.Path=inf;
            Check(SetupDiSetDeviceInstallParamsW(h,ref d,ref p),"Set parameters");
            Check(SetupDiBuildDriverInfoList(h,ref d,Compatible),"Build compatible list");
            Candidate selected=null;
            Driver chosen=new Driver();
            for (uint index=0;;index++) {
                Driver driver=new Driver{Size=Marshal.SizeOf(typeof(Driver))};
                if(!SetupDiEnumDriverInfoW(h,ref d,Compatible,index,ref driver)) {
                    if(Marshal.GetLastWin32Error()==259) break;
                    Check(false,"Enumerate driver");
                }
                ulong v=driver.Version;
                string actual=String.Format("{0}.{1}.{2}.{3}",v>>48,(v>>32)&65535,(v>>16)&65535,v&65535);
                if (actual!=version) continue;
                int size;
                SetupDiGetDriverInfoDetailW(h,ref d,ref driver,IntPtr.Zero,0,out size);
                if (size<Marshal.SizeOf(typeof(Detail)) || size>1048576) throw new InvalidDataException("Bad INF detail size");
                IntPtr buffer=Marshal.AllocHGlobal(size);
                string id;
                try {
                    Marshal.WriteInt32(buffer,Marshal.SizeOf(typeof(Detail)));
                    Check(SetupDiGetDriverInfoDetailW(h,ref d,ref driver,buffer,size,out size),"Driver detail");
                    id=Marshal.PtrToStringUni(IntPtr.Add(buffer,Marshal.OffsetOf(typeof(Detail),"HardwareId").ToInt32()));
                } finally { Marshal.FreeHGlobal(buffer); }
                if (String.IsNullOrEmpty(id) || !Array.Exists(hardware,x=>String.Equals(x,id,StringComparison.OrdinalIgnoreCase))) continue;
                if (instance.IndexOf("&SUBSYS_",StringComparison.OrdinalIgnoreCase)>=0 && id.IndexOf("&SUBSYS_",StringComparison.OrdinalIgnoreCase)<0) continue;
                InstallParams ip=new InstallParams{Size=Marshal.SizeOf(typeof(InstallParams))};
                Check(SetupDiGetDriverInstallParamsW(h,ref d,ref driver,ref ip),"Driver rank");
                if (selected!=null && selected.Rank<=ip.Rank) continue;
                selected=new Candidate{Version=actual,Provider=driver.Provider,Hardware=id,Rank=ip.Rank,Inf=inf};
                chosen=driver;
            }
            if (install && selected!=null)
                Check(DiInstallDevice(IntPtr.Zero,h,ref d,ref chosen,0,out selected.Reboot),"Install on selected adapter");
            return selected;
        } finally { SetupDiDestroyDeviceInfoList(h); }
    }
}
}
