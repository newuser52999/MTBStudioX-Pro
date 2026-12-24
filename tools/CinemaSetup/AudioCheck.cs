using System;
using System.Diagnostics;
using System.IO;
using System.IO.Compression;
using System.Text;
using System.Text.RegularExpressions;

// The installed editor owns playback. Its offline mixer can pass on a silent
// host, so require both a running device and a listener for an audible result.
internal sealed class AudioCheck {
    public bool EditorPassed, Timeline, Voice, Output;
    public bool? Heard;
    public string Status {
        get {
            if(!Timeline)return "Timeline check incomplete";
            if(!Output)return "No live audio output";
            if(!Heard.HasValue)return "Listening check skipped";
            return Heard.Value?"Tone heard":"Tone not heard";
        }
    }

    public static AudioCheck Parse(string text,string version,int exitCode){
        var check=new AudioCheck();
        if(!text.StartsWith("MTBStudioX Pro Editor self-test "+version+" (",StringComparison.Ordinal))
            throw new InvalidDataException("The audio report is missing or belongs to another build.");
        var log=text.Replace("\r\n","\n");
        check.EditorPassed=exitCode==0 && log.TrimEnd().EndsWith("\nRESULT PASS",StringComparison.Ordinal);
        var movie=Regex.Match(log,@"(?m)^Movie: [^\n]*audio clip ok, played to [0-9.]+ s, [1-9]\d* stream\(s\), output (.+)$");
        check.Timeline=movie.Success && log.Contains("\nPASS workspace 7 Movie Studio\n");
        var device=movie.Groups[1].Value.Trim();
        check.Output=check.Timeline && device.Length!=0 &&
            !device.StartsWith("none (",StringComparison.Ordinal) && !device.Contains("offline mix peak");
        check.Voice=log.Contains("\nPASS workspace 8 Voice Studio\n") &&
            Regex.IsMatch(log,@"(?m)^Voice: line ok, [1-9]\d* local voices, speech WAV [1-9]\d* bytes ");
        return check;
    }

    public static AudioCheck Run(string editor,string version){
        // --self-test recreates its destination. Only pass a fresh private
        // subfolder, never a user's project, settings or report directory.
        string temp=Path.Combine(Path.GetTempPath(),"MTBAudio-"+Guid.NewGuid().ToString("N"));
        string test=Path.Combine(temp,"Audio check");
        Directory.CreateDirectory(temp);
        try {
            var start=new ProcessStartInfo(editor,"--self-test \""+test+"\"");
            start.UseShellExecute=false;
            start.WorkingDirectory=Path.GetDirectoryName(editor);
            start.EnvironmentVariables["TEMP"]=temp;
            start.EnvironmentVariables["TMP"]=temp;
            start.EnvironmentVariables["QT_QPA_PLATFORM"]="windows";
            start.EnvironmentVariables.Remove("QT_PLUGIN_PATH");
            using(var process=Process.Start(start)){
                if(!process.WaitForExit(180000)){
                    process.Kill();
                    process.WaitForExit(5000);
                    throw new TimeoutException("The editor did not complete its audio check within three minutes.");
                }
                var report=Path.Combine(test,"editor-self-test.txt");
                if(!File.Exists(report))throw new IOException("The editor did not produce a test report.");
                return Parse(File.ReadAllText(report,Encoding.UTF8),version,process.ExitCode);
            }
        } finally {
            try{ Directory.Delete(temp,true); }
            catch(IOException){}
            catch(UnauthorizedAccessException){}
        }
    }

    public string Summary(string version){
        return "MTBStudioX Pro "+version+"\r\n"+
            "Editor self-test: "+(EditorPassed?"PASS":"incomplete")+"\r\n"+
            "Movie Studio timeline: "+(Timeline?"PASS":"incomplete")+"\r\n"+
            "Voice Studio WAV: "+(Voice?"created":"unverified")+"\r\n"+
            "Live audio output: "+(Output?"opened":"unconfirmed")+"\r\n"+
            "Listening result: "+Status+"\r\n";
    }

    // Preserve the GPU-only report and its exact schema. Only include the
    // original text entries and a small audio summary in the combined ZIP.
    public void Save(string gpuReport,string version){
        string path=Path.Combine(Path.GetDirectoryName(gpuReport),"PC-report.zip");
        string temp=path+"."+Guid.NewGuid().ToString("N");
        try {
            File.Copy(gpuReport,temp);
            using(var zip=ZipFile.Open(temp,ZipArchiveMode.Update))
            using(var writer=new StreamWriter(zip.CreateEntry("Audio.txt").Open(),Encoding.UTF8))
                writer.Write(Summary(version));
            if(File.Exists(path))File.Replace(temp,path,null);
            else File.Move(temp,path);
        } finally {
            if(File.Exists(temp))File.Delete(temp);
        }
    }
}
