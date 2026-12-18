// SPDX-License-Identifier: GPL-2.0-or-later
using System;
using System.IO;
using System.ComponentModel;
using Microsoft.Win32.SafeHandles;
using System.Runtime.InteropServices;
using System.Collections.Generic;
using System.Reflection;
using System.Linq;

internal sealed class Plugin : IDisposable
{
    const uint Read = 0x80000000, Write = 0x40000000, Delete = 0x10000;
    const uint OpenExisting = 3, CreateNew = 1, OpenReparse = 0x200000, Backup = 0x2000000;
    [StructLayout(LayoutKind.Sequential)]
    struct Info
    {
        internal FileAttributes Attributes;
        internal System.Runtime.InteropServices.ComTypes.FILETIME Created, Accessed, Written;
        internal uint Serial, High, Low, Links, IndexHigh, IndexLow;
    }

    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    static extern SafeFileHandle CreateFile(string name, uint access, FileShare share, IntPtr security, uint creation, uint flags, IntPtr template);
    [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
    static extern bool CreateDirectory(string path, IntPtr security);
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern bool GetFileInformationByHandle(SafeFileHandle file, out Info info);
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern bool SetFileInformationByHandle(SafeFileHandle file, int kind, ref int value, uint size);
    [DllImport("kernel32.dll", SetLastError=true)]
    static extern bool SetFileInformationByHandle(SafeFileHandle file, int kind, byte[] value, uint size);

    static void Publish(SafeFileHandle staged, string destination)
    {
        // x64 FILE_RENAME_INFO. Zero flags forbid replacement. RootDirectory is NULL.
        byte[] name = System.Text.Encoding.Unicode.GetBytes(destination);
        var info = new byte[24 + name.Length];
        BitConverter.GetBytes(name.Length).CopyTo(info,16);
        name.CopyTo(info,20);
        if (!SetFileInformationByHandle(staged,3,info,(uint)info.Length)) throw new Win32Exception();
    }

    readonly Stack<SafeFileHandle> pins = new Stack<SafeFileHandle>();
    public void Dispose() { while (pins.Count > 0) pins.Pop().Dispose(); }

    static void Verify(SafeFileHandle handle, bool directory)
    {
        Info info;
        if (!GetFileInformationByHandle(handle, out info)) throw new Win32Exception();
        if ((info.Attributes & FileAttributes.ReparsePoint) != 0 ||
            info.Attributes.HasFlag(FileAttributes.Directory) != directory ||
            (!directory && info.Links != 1))
            throw new InvalidDataException();
    }

    // An indexer can briefly hold a new directory or DLL open. Retry only
    // sharing violations, keeping the same access, flags and pinned ancestors.
    SafeFileHandle OpenChecked(string path, uint access, FileShare share, uint flags, out int error)
    {
        for (int attempt = 0; ; ++attempt)
        {
            var handle = CreateFile(path, access, share, IntPtr.Zero, OpenExisting, flags, IntPtr.Zero);
            error = handle.IsInvalid ? Marshal.GetLastWin32Error() : 0;
            if (error != 32 || attempt == 4) return handle;
            handle.Dispose();
#if SETUP_TEST
            if (DuringRetry != null) DuringRetry();
#endif
            System.Threading.Thread.Sleep(8 << attempt);
        }
    }

    // Keep every ancestor open until the final handle is closed. Do not follow links.
    bool Pin(string path, bool create, bool exclusive = false, bool publishHere = false)
    {
        if (create && !CreateDirectory(path, IntPtr.Zero))
        {
            int error = Marshal.GetLastWin32Error();
            if (error != 183) throw new Win32Exception(error);
        }
        // FILE_LIST_DIRECTORY participates in sharing checks. Attributes alone do not.
        // Refuse other list handles on keyveil. FileRenameInfo needs write sharing
        // on its immediate parent. No directory handle permits delete sharing.
        var share = exclusive ? FileShare.None : FileShare.Read;
        if (publishHere) share |= FileShare.Write;
        int errorCode;
        var handle = OpenChecked(path, 0x81u, share, Backup | OpenReparse, out errorCode);
        if (handle.IsInvalid)
        {
            handle.Dispose();
            if (!create && (errorCode == 2 || errorCode == 3)) return false;
            throw new Win32Exception(errorCode);
        }
        pins.Push(handle);
        Verify(handle, true);
        return true;
    }

    static void MarkForDeletion(SafeFileHandle file)
    {
        int enabled = 1;
        if (!SetFileInformationByHandle(file, 4, ref enabled, 4)) throw new Win32Exception();
    }

    bool OtherLayoutPresent(string folder, bool modern)
    {
        if (modern)
        {
            folder = Path.Combine(folder,"bin");
            if (!Pin(folder,false)) return false;
            folder = Path.Combine(folder,"64bit");
            if (!Pin(folder,false)) return false;
        }
        using (var file = CreateFile(Path.Combine(folder,"keyveil.dll"),0x80,FileShare.Read,
            IntPtr.Zero,OpenExisting,OpenReparse,IntPtr.Zero))
        {
            if (!file.IsInvalid) return true;
            int error = Marshal.GetLastWin32Error();
            if (error == 2) return false;
            throw new Win32Exception(error);
        }
    }

    static byte[] Payload()
    {
        using (var stream = Assembly.GetExecutingAssembly().GetManifestResourceStream("keyveil.dll"))
        using (var reader = new BinaryReader(stream))
            return reader.ReadBytes(checked((int)stream.Length));
    }

    internal static readonly Version Minimum = new Version(30,2,3);
    internal static bool Modern(Version version) => version != null && version.Major >= 33;
    internal static string Relative(bool modern) => @"obs-studio\plugins\keyveil\" +
        (modern ? "" : @"bin\64bit\") + "keyveil.dll";

#if SETUP_TEST
    internal Action DuringWrite { get; set; }
    internal Action DuringRetry { get; set; }
    internal readonly string Root;
    internal Plugin(string scratch) { Root = scratch; }
#else
    internal readonly string Root = Environment.GetFolderPath(Environment.SpecialFolder.CommonApplicationData);
#endif

    internal enum Result { Installed, Present, Removed, Missing, Conflict, OtherLayout }
    internal Result Apply(bool modern, bool remove)
    {
        string drive = Path.GetPathRoot(Root);
        if (drive.Length != 3 || new DriveInfo(drive).DriveType != DriveType.Fixed ||
            Path.GetFullPath(Root) != Root || Root.Length <= 3) throw new InvalidDataException();
        string path = drive;
        foreach (var part in Root.Substring(3).Split('\\'))
        {
            path = Path.Combine(path, part);
            if (!Pin(path, false)) throw new DirectoryNotFoundException();
        }
        foreach (var part in Path.GetDirectoryName(Relative(modern)).Split('\\'))
        {
            path = Path.Combine(path, part);
            bool publishHere = !remove && part == (modern ? "keyveil" : "64bit");
            if (!Pin(path, !remove, part == "keyveil", publishHere)) return Result.Missing;
            if (part == "keyveil" && !remove)
            {
                if (OtherLayoutPresent(path,modern)) return Result.OtherLayout;
                Pin(Path.Combine(path, "data"), true);
            }
        }

        byte[] bytes = Payload();
        string file = Path.Combine(path, "keyveil.dll");
        int openError;
        using (var existing = OpenChecked(file, Read | (remove ? Delete : 0), FileShare.None, OpenReparse, out openError))
        {
            if (!existing.IsInvalid)
            {
                Verify(existing, false);
                using (var stream = new FileStream(existing, FileAccess.Read))
                using (var reader = new BinaryReader(stream))
                {
                    if (stream.Length != bytes.Length || !reader.ReadBytes(bytes.Length).SequenceEqual(bytes))
                        return Result.Conflict;
                    if (!remove) return Result.Present;
                    MarkForDeletion(existing);
                    return Result.Removed;
                }
            }
            if (openError != 2) throw new Win32Exception(openError);
            if (remove) return Result.Missing;
        }

        string stage = Path.Combine(path, "keyveil-" + Guid.NewGuid().ToString("N") + ".tmp");
        using (var created = CreateFile(stage, Write | Delete, FileShare.None, IntPtr.Zero, CreateNew, OpenReparse, IntPtr.Zero))
        {
            if (created.IsInvalid) throw new Win32Exception();
            using (var stream = new FileStream(created, FileAccess.Write))
            {
                try
                {
                    Verify(created, false);
                    int offset = 0;
#if SETUP_TEST
                    if (DuringWrite != null)
                    {
                        offset = bytes.Length / 2;
                        stream.Write(bytes,0,offset);
                        stream.Flush(true);
                        DuringWrite();
                    }
#endif
                    stream.Write(bytes, offset, bytes.Length-offset);
                    stream.Flush(true);
                    Publish(created,file);
                }
                catch { MarkForDeletion(created); throw; }
            }
        }
        return Result.Installed;
    }
}
