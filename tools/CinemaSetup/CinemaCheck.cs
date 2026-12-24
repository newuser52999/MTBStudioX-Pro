using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Linq;
using System.Management;
using System.Reflection;
using System.Security.Cryptography;
using System.Text;
using System.Text.RegularExpressions;
using Microsoft.Win32;

[assembly: AssemblyTitle("MTBStudioX • Install and test Cinema")]
[assembly: AssemblyProduct("MTBStudioX Cinema GPU Check")]
[assembly: AssemblyVersion(Package.Version)]

internal sealed class TestCase {
    public readonly string Key, Label;
    public readonly int Width, Height, Frames;
    public TestCase(string key, string title, int w, int h, int n) {
        Key = key; Label = title; Width = w; Height = h; Frames = n;
    }
    public static readonly TestCase[] Suite = {
        new TestCase("1080p","Full HD",1920,1080,216),
        new TestCase("1440p","QHD",2560,1440,216),
        new TestCase("4k","4K UHD",3840,2160,216),
        new TestCase("8k","8K UHD",7680,4320,24)
    };
}

internal sealed class Check {
    const string Editor = "MTBStudioX Editor.exe";
    static readonly string Local = Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData);
    public readonly string Folder = Path.Combine(Local,"MTBStudioX","GPU-Test-"+DateTime.Now.ToString("yyyyMMdd-HHmmss")+"-"+Guid.NewGuid().ToString("N").Substring(0,6));
    public string App = Path.Combine(Local,"Programs","MTBStudioX Pro Editor");
    public volatile bool Stop;
    public bool Installed;
    public int Passed;
    public readonly string[] Videos=new string[4];
    public Action<int,string,string> Update = delegate {};
    readonly List<string> notes = new List<string>();
    readonly List<string> files = new List<string>();
    public string Summary {get {return Path.Combine(Folder,"Results.txt");}}
    public string Report {get {return Path.Combine(Folder,"GPU-report.zip");}}
    public string EditorPath {get {return Path.Combine(App,Editor);}}

    static string Hash(string file) {
        using (var input = File.OpenRead(file))
        using (var sha = SHA256.Create())
            return BitConverter.ToString(sha.ComputeHash(input)).Replace("-","").ToLowerInvariant();
    }
    public static string Field(string text,string title) {
        var match=Regex.Match(text,"^"+Regex.Escape(title)+" (.*)$",RegexOptions.Multiline);
        return match.Success ? match.Groups[1].Value.Trim() : "";
    }
    public static bool IsGpu(string driver) {
        string s=driver.ToLowerInvariant();
        if(new[]{"llvmpipe","softpipe","swrast","software","swiftshader","basic render","warp","gdi generic","virtualbox","vmware","virgl"}.Any(s.Contains))return false;
        return new[]{"nvidia","geforce","quadro","radeon","amd","intel","arc(tm)","adreno"}.Any(s.Contains);
    }
    public static string Encoder(string codec) {
        switch(codec) {
            case "h264_nvenc":return "NVIDIA NVENC";
            case "h264_qsv":return "Intel Quick Sync";
            case "h264_amf":return "AMD AMF";
            case "libx264":return "CPU (libx264)";
            default:return "Unknown";
        }
    }
    static string Quote(string s){return "\""+s+"\"";}
    void Note(string text) {
        var user=Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        if(user.Length>1)text=Regex.Replace(text,Regex.Escape(user),"%USERPROFILE%",RegexOptions.IgnoreCase);
        notes.Add(text); File.WriteAllLines(Summary,notes,Encoding.UTF8);
    }
    void ZipResults(){
        using(var zip=ZipFile.Open(Report,ZipArchiveMode.Create)){
            zip.CreateEntryFromFile(Summary,"Results.txt");
            foreach(string key in files) {
                var entry=zip.CreateEntry(key+"/cinema-test.txt");
                var text=ReadLog(Path.Combine(Folder,key,"cinema-test.txt"));
                var user=Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
                if(user.Length>1)text=Regex.Replace(text,Regex.Escape(user),"%USERPROFILE%",RegexOptions.IgnoreCase);
                using(var w=new StreamWriter(entry.Open(),Encoding.UTF8))w.Write(text);
            }
        }
    }
    void Adapters(){
        try {
            using(var search=new ManagementObjectSearcher("SELECT Name,DriverVersion FROM Win32_VideoController")){
                search.Options.Timeout=TimeSpan.FromSeconds(10);
                using(var results=search.Get())
                    foreach(ManagementObject gpu in results)
                        Note("Display adapter    "+gpu["Name"]+"    Driver "+gpu["DriverVersion"]);
            }
        }catch(Exception){Note("Windows adapter information unavailable. See the film renderer for each test.");}
    }
    static readonly string[] Expected=ReadHashes();
    static string[] ReadHashes(){
        using(var r=new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream("Checksums")))
            return r.ReadToEnd().Split(new[]{'\n','\r'},StringSplitOptions.RemoveEmptyEntries);
    }
    public static bool ValidPackage(string folder) {
        foreach(var row in Expected){
            string path=Path.Combine(folder,row.Substring(66));
            if(!File.Exists(path)||Hash(path)!=row.Substring(0,64))return false;
        }
        return true;
    }
    static string ExistingPath(){
        const string key=@"Software\Microsoft\Windows\CurrentVersion\Uninstall\{6F0B5D7E-3C8A-4B71-9E52-5B2D2A9C7E11}_is1";
        using(var reg=Registry.CurrentUser.OpenSubKey(key)){
            if(reg==null)return "";
            Version version;
            string display=Convert.ToString(reg.GetValue("DisplayVersion",""));
            if(!Version.TryParse(display,out version)||version>new Version(Package.Version))
                throw new Exception("The installed editor is newer or has an unknown version. It was left unchanged. Use its Test Cinema GPU.cmd if available.");
            return Convert.ToString(reg.GetValue("InstallLocation","")).TrimEnd('\\');
        }
    }
    public static void ExtractInstaller(string target){
        using(var stream=Assembly.GetExecutingAssembly().GetManifestResourceStream("Setup"))
        using(var output=new FileStream(target,FileMode.CreateNew,FileAccess.Write,FileShare.None))
            stream.CopyTo(output);
        if(Hash(target)!=Package.SetupHash)throw new InvalidDataException("Installer checksum failed. Download a fresh copy.");
    }
    static bool LocalPath(string path){
        return Regex.IsMatch(path,@"^[A-Za-z]:[\\/].+")&&!path.Contains("\"");
    }
    void Install(){
        Update(-1,"Checking local files","Build "+Package.Version+"   /   Windows x64");
        string installed=ExistingPath();
        if(installed.Length!=0)App=installed;
        if(!LocalPath(App))throw new Exception("Choose a local installation on this PC.");
        if(ValidPackage(App)){
            Note("Installation    Verified existing build "+Package.Version);
            Installed=true;return;
        }
        if(installed.Length==0&&Directory.Exists(App)&&Directory.EnumerateFileSystemEntries(App).Any())
            throw new Exception("An unmanaged editor folder already exists. Move that folder before running setup.");
        if(!new DriveInfo(Path.GetPathRoot(App)).IsReady)throw new IOException("The installation drive is unavailable.");
        Update(-1,"Installing MTBStudioX","Editor, runtime, FFmpeg and ffprobe");
        string temp=Path.Combine(Path.GetTempPath(),"MTBSetup-"+Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(temp);
        string installer=Path.Combine(temp,"MTBStudioX-Editor.exe");
        try {
            ExtractInstaller(installer);
            var start=new ProcessStartInfo(installer,"/CURRENTUSER /SILENT /SP- /NORESTART /NOCLOSEAPPLICATIONS /NORESTARTAPPLICATIONS /DIR="+Quote(App));
            start.UseShellExecute=false;start.WorkingDirectory=temp;
            using(var p=Process.Start(start)){
                p.WaitForExit();
                if(p.ExitCode!=0)throw new Exception("Setup exited with code "+p.ExitCode+". Close any open MTBStudioX windows and retry.");
            }
        }finally{
            try{File.Delete(installer);Directory.Delete(temp);}catch(IOException){}
        }
        if(!ValidPackage(App))throw new Exception("The installed files did not match build "+Package.Version+". Close the editor and rerun setup.");
        Installed=true;
        Note("Installation    Installed and verified build "+Package.Version);
    }
    static string ReadLog(string path){
        try {
            using(var f=new FileStream(path,FileMode.Open,FileAccess.Read,FileShare.ReadWrite|FileShare.Delete))
            using(var r=new StreamReader(f))return r.ReadToEnd();
        }catch(IOException){return "";}
    }
    public static void VerifyStream(string data,TestCase t) {
        var values=data.Split(new[]{'\r','\n'},StringSplitOptions.RemoveEmptyEntries);
        string[] required={"codec_name=h264","width="+t.Width,"height="+t.Height,"pix_fmt=yuv420p","avg_frame_rate=24/1","nb_read_frames="+t.Frames,"duration="+(t.Frames/24)+".000000"};
        if(!required.All(values.Contains))throw new InvalidDataException("Decoded MP4 did not match the requested resolution, format or frame count.");
    }
    static string RunTool(string exe,string args){
        var info=new ProcessStartInfo(exe,args);
        info.UseShellExecute=false;info.CreateNoWindow=true;
        info.RedirectStandardOutput=true;info.RedirectStandardError=true;
        info.WorkingDirectory=Path.GetDirectoryName(exe);
        using(var p=Process.Start(info)){
            var output=p.StandardOutput.ReadToEndAsync();
            var errors=p.StandardError.ReadToEndAsync();
            if(!p.WaitForExit(180000)){p.Kill();throw new TimeoutException("Video decoding took longer than three minutes.");}
            if(p.ExitCode!=0||!String.IsNullOrWhiteSpace(errors.Result))
                throw new InvalidDataException(Path.GetFileName(exe)+" could not cleanly decode the exported MP4. "+errors.Result.Trim());
            return output.Result;
        }
    }
    static void VerifyPictures(string output,int count){
        var hashes=output.Split('\n').Where(x=>x.StartsWith("0,")).Select(x=>x.Split(',').Last().Trim()).ToArray();
        if(hashes.Length!=count||hashes.Distinct().Count()!=count)
            throw new InvalidDataException("The decoded film contained missing or duplicate frames.");
    }
    static string Probe(string dir,string media,TestCase t){
        string project=Path.Combine(dir,"Cinema","Export","Cinema");
        string[] videos=Directory.GetFiles(project,"preview.mp4",SearchOption.AllDirectories);
        if(videos.Length!=1)throw new InvalidDataException("Missing or unexpected exported film.");
        var data=RunTool(Path.Combine(media,"ffprobe.exe"),"-v error -threads 4 -count_frames -select_streams v:0 -show_entries stream=codec_name,width,height,pix_fmt,avg_frame_rate,nb_read_frames,duration -of default=nw=1 "+Quote(videos[0]));
        VerifyStream(data,t);
        var frames=RunTool(Path.Combine(media,"ffmpeg.exe"),"-nostdin -v error -xerror -threads 4 -i "+Quote(videos[0])+" -map 0:v:0 -f framemd5 -");
        VerifyPictures(frames,t.Frames);
        return videos[0];
    }
    void Render(int index, TestCase t, bool software){
        string dir=Path.Combine(Folder,t.Key),log=Path.Combine(dir,"cinema-test.txt");
        Note("\n"+t.Label+"    "+t.Width+" x "+t.Height+"    "+t.Frames+" frames at 24 fps");
        var start=new ProcessStartInfo(EditorPath,"--cinema-test-"+t.Key+" "+Quote(dir));
        start.UseShellExecute=false;start.WorkingDirectory=App;
        start.EnvironmentVariables["QT_QPA_PLATFORM"]="windows";
        start.EnvironmentVariables["QT_OPENGL"]=software?"software":"desktop";
        start.EnvironmentVariables.Remove("QT_PLUGIN_PATH");
        start.EnvironmentVariables.Remove("QT_QPA_PLATFORM_PLUGIN_PATH");
        var watch=Stopwatch.StartNew();
        Update(index,"Starting","Opening the Windows editor");
        int exit;
        using(var p=Process.Start(start)){
            string previous="";
            while(!p.WaitForExit(500)){
                if(watch.Elapsed.TotalMinutes>23){
                    p.CloseMainWindow();
                    if(!p.WaitForExit(15000))p.Kill();
                    throw new TimeoutException("The editor timed out.");
                }
                string recent=ReadLog(log);
                if(recent==previous)continue;
                previous=recent;
                string driver=Field(recent,"Renderer");
                string progress=recent.Split('\n').LastOrDefault(s=>s.StartsWith("Frame "));
                Update(index,progress==null?"Drawing":progress.Trim(),driver);
            }
            exit=p.ExitCode;
        }
        var text=ReadLog(log);
        var renderer=Field(text,"Film renderer");
        var codec=Field(text,"Encoder");
        Note("OpenGL    "+renderer+"\nH.264    "+Encoder(codec)+"\nTime    "+Field(text,"Render dialog elapsed"));
        var fallback=Field(text,"Encoder fallback");
        if(fallback.Length>0)Note("Hardware encoder retry    "+fallback);
        if(exit!=0||!Regex.IsMatch(text,@"(?m)^RESULT PASS\r?$")){
            if(text.Contains("OpenGL 3.3")||text.Contains("driver. GLB"))
                throw new Exception("Desktop OpenGL 3.3 unavailable. Update your GPU driver and run from your Windows desktop.");
            string failure=text.Split('\n').LastOrDefault(line=>line.StartsWith("FAIL "));
            throw new Exception("Editor exit "+exit+". "+(failure??"No completed report. Check the GPU driver and Windows Media Feature Pack."));
        }
        if(Field(text,"Resolution")!=t.Width+" x "+t.Height)
            throw new InvalidDataException("The editor did not report the requested resolution.");
        Update(index,"Verifying",renderer);
        Videos[index]=Probe(dir,Path.Combine(App,"media"),t);
        Note("Film    "+Videos[index].Substring(Folder.Length+1));
        Note("Verified duration and "+t.Frames+" distinct decoded frames.");
        if(software||!IsGpu(renderer))
            throw new Exception("Hardware rendering unconfirmed. Check Windows Graphics settings and the video driver.");
        Note("PASS    GPU render and decoded film verified.");
        Update(index,"Passed",Encoder(codec));
        ++Passed;
    }
    public int Run(string resolution=null, bool software=false){
        int total=resolution==null?TestCase.Suite.Length:1;
        int code=2;
        Directory.CreateDirectory(Folder);
        try {
            Note("MTBStudioX    |    Cinema GPU check    |    Build "+Package.Version+"\n"+DateTime.Now.ToString("yyyy-MM-dd HH:mm:ss")+"   Local time");
            if(new DriveInfo(Path.GetPathRoot(Local)).AvailableFreeSpace<2000000000L)throw new IOException("Free at least 2 GB on your Windows drive, then retry.");
            Install();
            Adapters();
            for(int i=0;i<TestCase.Suite.Length&&!Stop;i++){
                var t=TestCase.Suite[i];
                if(resolution!=null&&resolution!=t.Key)continue;
                try{Render(i,t,software);}
                catch(Exception e){ Note("FAILED    "+e.Message);Update(i,"Failed",e.Message); }
                finally{if(File.Exists(Path.Combine(Folder,t.Key,"cinema-test.txt")))files.Add(t.Key);}
            }
            code=Passed==total?0:1;
            Note("\n"+(Stop&&Passed!=total?"Stopped. ":"")+Passed+" of "+total+" GPU tests passed.");
            Note("CPU (libx264) describes video encoding. The OpenGL line identifies the scene renderer.");
            if(Passed!=total)Note("Use a current manufacturer driver. On hybrid PCs, set MTBStudioX Editor.exe to High performance under Windows Settings > System > Display > Graphics. On Windows N, check the Media Feature Pack. Review each cinema-test.txt for details.");
        }catch(Exception e){
            Note("SETUP ERROR    "+e.Message);
            Update(-1,"Setup needs attention",e.Message);
        }
        ZipResults();
        return code;
    }
}
