# Exercise only the editor instance launched by the Windows verification job.
param([Parameter(Mandatory)][System.Diagnostics.Process]$Editor)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class SparringCheck {
    const string UI = "user32.dll";
    [DllImport(UI)] static extern IntPtr GetMenu(IntPtr w);
    [DllImport(UI)] static extern uint GetMenuState(IntPtr m, uint id, uint flags);
    [DllImport(UI)] static extern IntPtr GetDlgItem(IntPtr w, int id);
    [DllImport(UI)] static extern bool IsWindowEnabled(IntPtr w);
    [DllImport(UI)] static extern bool IsWindow(IntPtr w);
    [DllImport(UI)] static extern IntPtr GetWindow(IntPtr w, uint command);
    [DllImport(UI)] static extern uint GetWindowThreadProcessId(IntPtr w, out uint id);
    [DllImport(UI, CharSet=CharSet.Unicode)]
    static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string type, string text);
    [DllImport(UI, CharSet=CharSet.Unicode)]
    static extern IntPtr SendMessageTimeout(IntPtr w, uint msg, IntPtr key, IntPtr arg, uint flags, uint ms, out IntPtr result);
    static void Send(IntPtr w, uint msg, int key) {
        IntPtr result;
        if (SendMessageTimeout(w,msg,(IntPtr)key,IntPtr.Zero,2,10000,out result)==IntPtr.Zero)
            throw new Exception("Editor not responding");
    }
    static void CheckPreview(IntPtr owner, uint pid, int command, string title, int action) {
        if(GetMenuState(GetMenu(owner),(uint)command,0)==uint.MaxValue)
            throw new Exception("Missing "+title);
        Send(owner,0x111,command);
        IntPtr panel=IntPtr.Zero;
        uint actual;
        while((panel=FindWindowEx(IntPtr.Zero,panel,"MTBGamePreview","MTBStudioX Pro - "+title))!=IntPtr.Zero) {
            GetWindowThreadProcessId(panel,out actual);
            if(actual==pid && GetWindow(panel,4)==owner)break;
        }
        if(panel==IntPtr.Zero)throw new Exception("Cannot open "+title);
        Send(panel,0x100,action);
        Send(panel,0x100,'P');
        System.Threading.Thread.Sleep(250);
        Send(panel,0x100,'N');
        Send(panel,0x100,27);
        if(IsWindow(panel))throw new Exception("Cannot close "+title);
    }
    public static void Verify(IntPtr owner, uint pid) {
        uint actual;
        GetWindowThreadProcessId(owner,out actual);
        IntPtr toggle=GetDlgItem(owner,142);
        if(actual!=pid || !IsWindowEnabled(toggle) || GetMenuState(GetMenu(owner),251,0)==uint.MaxValue)
            throw new Exception("Missing sparring command or preview control");
        Send(owner,0x111,251);
        IntPtr panel=IntPtr.Zero;
        while((panel=FindWindowEx(IntPtr.Zero,panel,"MTBSparring",null))!=IntPtr.Zero) {
            GetWindowThreadProcessId(panel,out actual);
            if(actual==pid && GetWindow(panel,4)==owner)break;
        }
        if(panel==IntPtr.Zero || IsWindowEnabled(toggle))throw new Exception("Cannot isolate AI opponent");
        Send(panel,0x100,'P');
        System.Threading.Thread.Sleep(300);
        Send(panel,0x100,'R');
        Send(panel,0x100,27);
        if(IsWindow(panel)||!IsWindowEnabled(toggle))throw new Exception("Preview control did not return");
        CheckPreview(owner,pid,252,"AI racing",'A');
        CheckPreview(owner,pid,253,"NPC navigation",'F');
    }
}
'@
[SparringCheck]::Verify($Editor.MainWindowHandle,$Editor.Id)
Write-Host 'AI sparring opened, restarted, closed and restored Fighting test.'
Write-Host 'AI racing and NPC navigation launched and closed in the editor.'
