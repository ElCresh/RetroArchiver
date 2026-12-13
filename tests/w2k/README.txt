Windows 2000 SP4 export list (w2k-sp4-exports.txt)

Made by make_exports.sh from the DLLs in tests/w2k/dll/ (not committed:
see .gitignore), copied from %SystemRoot%\system32 with rr_pull (RetroRemote)
on 2026-12-13.

Machine: VM "Widows 2000 Professional" (Hyper-V, machine name w2k in
RetroRemote), Windows 2000 Professional 5.00.2195, Service Pack 4, plain:
HKLM\SOFTWARE\Microsoft\Updates\Windows 2000 has only "SP4" (no Update
Rollup 1, no hotfixes), no $NtUninstall* folders in C:\WINNT.
(The physical ThinkPad 380Z has many hotfixes, so it was not used.)

File versions of the DLLs that matter:
  kernel32  5.0.2195.6688    user32    5.0.2195.6688
  ntdll     5.0.2195.6685    advapi32  5.0.2195.6710
  msvcrt    6.1.9844.0       shlwapi   5.0.3502.6601
  shell32   5.0.3700.6705    ole32     5.0.2195.6692
  setupapi  5.0.2195.6622    imagehlp  5.0.2195.6613
  comctl32  5.81.3502.6601   ws2_32    5.0.2195.6601

DLLs: advapi32 comctl32 comdlg32 crypt32 gdi32 imagehlp kernel32 msvcrt
ntdll ole32 oleaut32 psapi setupapi shell32 shlwapi user32 version winmm
ws2_32 wsock32 (all present; none missing).

Note: msvcrt.dll lacks _strtoi64 and _strtoui64 (src/core/crt64.c).
Only the exports by name are listed, as for the XP list.
