/* Pitchuragi per-user installer / uninstaller (no admin needed).
 * The viewer exe is appended to this exe by build_setup.ps1: [setup stub][payload][u64 size]["PITCHPL1"].
 * Flags: /S silent install, /uninstall (used by the copy placed in the install dir). */
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <objbase.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define APP      L"Pitchuragi"
#define PROGID   L"Pitchuragi.Image"
#define VERSION  L"1.0.0"
#define UNKEY    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Pitchuragi"

/* default-able types first, rest are "Open with" candidates only */
static const wchar_t *CORE_EXTS[] = { L".basis", L".ktx2", L".dds", NULL };
static const wchar_t *MORE_EXTS[] = { L".png", L".jpg", L".jpeg", L".bmp", L".tga", L".gif", L".psd", L".hdr", L".pic", L".ppm", L".pgm", L".pnm", NULL };

static int g_silent;

static void msg(const wchar_t *text, UINT flags) { if (!g_silent) MessageBoxW(NULL, text, APP L" Setup", flags); }

static int reg_str(HKEY root, const wchar_t *key, const wchar_t *name, const wchar_t *val) {
    HKEY k;
    if (RegCreateKeyExW(root, key, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return 0;
    LONG r = RegSetValueExW(k, name, 0, REG_SZ, (const BYTE *)val, (DWORD)((wcslen(val) + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
    return r == ERROR_SUCCESS;
}
static void reg_dword(HKEY root, const wchar_t *key, const wchar_t *name, DWORD v) {
    HKEY k;
    if (RegCreateKeyExW(root, key, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) != ERROR_SUCCESS) return;
    RegSetValueExW(k, name, 0, REG_DWORD, (const BYTE *)&v, sizeof v);
    RegCloseKey(k);
}

static unsigned char *read_all(const wchar_t *path, size_t *n) {
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz);
    unsigned char *b = (unsigned char *)malloc((size_t)sz.QuadPart);
    DWORD got = 0; size_t off = 0;
    while (off < (size_t)sz.QuadPart && ReadFile(h, b + off, (DWORD)min((size_t)sz.QuadPart - off, 1u << 24), &got, NULL) && got) off += got;
    CloseHandle(h);
    if (off != (size_t)sz.QuadPart) { free(b); return NULL; }
    *n = off;
    return b;
}
static int write_all(const wchar_t *path, const void *data, size_t n) {
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    const unsigned char *p = (const unsigned char *)data; size_t off = 0; DWORD w;
    while (off < n && WriteFile(h, p + off, (DWORD)min(n - off, 1u << 24), &w, NULL) && w) off += w;
    CloseHandle(h);
    return off == n;
}

static int make_shortcut(const wchar_t *lnk, const wchar_t *target, const wchar_t *workdir) {
    IShellLinkW *sl = NULL; IPersistFile *pf = NULL; int ok = 0;
    if (FAILED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) return 0;
    IShellLinkW_SetPath(sl, target);
    IShellLinkW_SetWorkingDirectory(sl, workdir);
    IShellLinkW_SetDescription(sl, L"Image viewer");
    if (SUCCEEDED(IShellLinkW_QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
        ok = SUCCEEDED(IPersistFile_Save(pf, lnk, TRUE));
        IPersistFile_Release(pf);
    }
    IShellLinkW_Release(sl);
    return ok;
}

static void paths(wchar_t *dir, wchar_t *exe, wchar_t *unexe, wchar_t *lnk) {
    wchar_t la[MAX_PATH], sm[MAX_PATH];
    SHGetFolderPathW(NULL, CSIDL_LOCAL_APPDATA, NULL, 0, la);
    SHGetFolderPathW(NULL, CSIDL_PROGRAMS, NULL, 0, sm);
    swprintf(dir, MAX_PATH, L"%ls\\Programs\\%ls", la, APP);
    swprintf(exe, MAX_PATH, L"%ls\\pitchuragi.exe", dir);
    swprintf(unexe, MAX_PATH, L"%ls\\uninstall.exe", dir);
    swprintf(lnk, MAX_PATH, L"%ls\\%ls.lnk", sm, APP);
}

static void assoc_ext(const wchar_t *ext, int make_default_candidate) {
    wchar_t key[512];
    swprintf(key, 512, L"Software\\Classes\\%ls\\OpenWithProgids", ext);
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
        RegSetValueExW(k, PROGID, 0, REG_NONE, NULL, 0);
        RegCloseKey(k);
    }
    if (make_default_candidate) {
        /* capability entry: lets Settings > Default apps list us for this extension */
        reg_str(HKEY_CURRENT_USER, L"Software\\Pitchuragi\\Capabilities\\FileAssociations", ext, PROGID);
        /* also claim the class default if nobody has one (a user-chosen UserChoice always wins) */
        swprintf(key, 512, L"Software\\Classes\\%ls", ext);
        wchar_t cur[256]; DWORD sz = sizeof cur; HKEY kk;
        int has = 0;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ, &kk) == ERROR_SUCCESS) {
            has = RegQueryValueExW(kk, NULL, NULL, NULL, (BYTE *)cur, &sz) == ERROR_SUCCESS && cur[0];
            RegCloseKey(kk);
        }
        if (!has) reg_str(HKEY_CURRENT_USER, key, NULL, PROGID);
    }
}

static int install(void) {
    wchar_t self[MAX_PATH], dir[MAX_PATH], exe[MAX_PATH], unexe[MAX_PATH], lnk[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    paths(dir, exe, unexe, lnk);

    size_t n; unsigned char *all = read_all(self, &n);
    if (!all || n < 16 || memcmp(all + n - 8, "PITCHPL1", 8) != 0) { msg(L"Installer payload missing.", MB_ICONERROR); free(all); return 1; }
    unsigned long long psz; memcpy(&psz, all + n - 16, 8);
    if (psz == 0 || psz > n - 16) { msg(L"Installer payload corrupt.", MB_ICONERROR); free(all); return 1; }
    size_t stub = n - 16 - (size_t)psz;

    if (!g_silent) {
        wchar_t q[MAX_PATH + 200];
        swprintf(q, MAX_PATH + 200, L"Install Pitchuragi image viewer to:\n%ls\n\nIt will be registered for .basis, .ktx2 and .dds and offered for other image types.", dir);
        if (MessageBoxW(NULL, q, APP L" Setup", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) { free(all); return 2; }
    }

    SHCreateDirectoryExW(NULL, dir, NULL);
    if (!write_all(exe, all + stub, (size_t)psz)) { msg(L"Cannot write pitchuragi.exe (is it running?).", MB_ICONERROR); free(all); return 1; }
    write_all(unexe, all, stub);   /* stub only = uninstaller */
    free(all);

    wchar_t cmd[MAX_PATH + 16], icon[MAX_PATH + 8];
    swprintf(cmd, MAX_PATH + 16, L"\"%ls\" \"%%1\"", exe);
    swprintf(icon, MAX_PATH + 8, L"%ls,0", exe);

    reg_str(HKEY_CURRENT_USER, L"Software\\Classes\\" PROGID, NULL, L"Pitchuragi Image");
    reg_str(HKEY_CURRENT_USER, L"Software\\Classes\\" PROGID L"\\DefaultIcon", NULL, icon);
    reg_str(HKEY_CURRENT_USER, L"Software\\Classes\\" PROGID L"\\shell\\open", L"FriendlyAppName", APP);
    reg_str(HKEY_CURRENT_USER, L"Software\\Classes\\" PROGID L"\\shell\\open\\command", NULL, cmd);

    reg_str(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\pitchuragi.exe", L"FriendlyAppName", APP);
    reg_str(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\pitchuragi.exe\\shell\\open\\command", NULL, cmd);

    reg_str(HKEY_CURRENT_USER, L"Software\\Pitchuragi\\Capabilities", L"ApplicationName", APP);
    reg_str(HKEY_CURRENT_USER, L"Software\\Pitchuragi\\Capabilities", L"ApplicationDescription", L"Fast image viewer for PNG, JPG, DDS, Basis Universal and KTX2");
    for (int i = 0; CORE_EXTS[i]; i++) {
        assoc_ext(CORE_EXTS[i], 1);
        wchar_t k[256]; swprintf(k, 256, L"Software\\Classes\\Applications\\pitchuragi.exe\\SupportedTypes");
        reg_str(HKEY_CURRENT_USER, k, CORE_EXTS[i], L"");
    }
    for (int i = 0; MORE_EXTS[i]; i++) {
        assoc_ext(MORE_EXTS[i], 1);   /* listed in Default apps, but never overrides an existing default */
        reg_str(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\pitchuragi.exe\\SupportedTypes", MORE_EXTS[i], L"");
    }
    reg_str(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", APP, L"Software\\Pitchuragi\\Capabilities");

    wchar_t unstr[MAX_PATH + 32];
    swprintf(unstr, MAX_PATH + 32, L"\"%ls\" /uninstall", unexe);
    reg_str(HKEY_CURRENT_USER, UNKEY, L"DisplayName", APP);
    reg_str(HKEY_CURRENT_USER, UNKEY, L"DisplayVersion", VERSION);
    reg_str(HKEY_CURRENT_USER, UNKEY, L"Publisher", APP);
    reg_str(HKEY_CURRENT_USER, UNKEY, L"InstallLocation", dir);
    reg_str(HKEY_CURRENT_USER, UNKEY, L"DisplayIcon", icon);
    reg_str(HKEY_CURRENT_USER, UNKEY, L"UninstallString", unstr);
    reg_dword(HKEY_CURRENT_USER, UNKEY, L"NoModify", 1);
    reg_dword(HKEY_CURRENT_USER, UNKEY, L"NoRepair", 1);

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    make_shortcut(lnk, exe, dir);
    CoUninitialize();

    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);

    if (!g_silent) {
        if (MessageBoxW(NULL,
                L"Installed.\n\nWindows only lets you pick default apps yourself.\n"
                L"Open Default apps now and choose Pitchuragi for .basis, .ktx2 and .dds?",
                APP L" Setup", MB_YESNO | MB_ICONINFORMATION) == IDYES) {
            ShellExecuteW(NULL, L"open", L"ms-settings:defaultapps?registeredAppUser=" APP, NULL, NULL, SW_SHOWNORMAL);
        }
    }
    return 0;
}

static void reg_del_tree(const wchar_t *key) { RegDeleteTreeW(HKEY_CURRENT_USER, key); }

static int uninstall(void) {
    wchar_t dir[MAX_PATH], exe[MAX_PATH], unexe[MAX_PATH], lnk[MAX_PATH];
    paths(dir, exe, unexe, lnk);
    if (!g_silent && MessageBoxW(NULL, L"Remove Pitchuragi and its file associations?", APP L" Uninstall", MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return 2;

    const wchar_t **lists[2] = { CORE_EXTS, MORE_EXTS };
    for (int l = 0; l < 2; l++)
        for (int i = 0; lists[l][i]; i++) {
            wchar_t key[512]; HKEY k;
            swprintf(key, 512, L"Software\\Classes\\%ls\\OpenWithProgids", lists[l][i]);
            if (RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ | KEY_WRITE, &k) == ERROR_SUCCESS) {
                DWORD nvals = 1;
                RegDeleteValueW(k, PROGID);
                RegQueryInfoKeyW(k, NULL, NULL, NULL, NULL, NULL, NULL, &nvals, NULL, NULL, NULL, NULL);
                RegCloseKey(k);
                if (nvals == 0) RegDeleteKeyW(HKEY_CURRENT_USER, key);   /* only if nobody else is listed */
            }
            /* drop class default only if it is ours */
            swprintf(key, 512, L"Software\\Classes\\%ls", lists[l][i]);
            wchar_t cur[256]; DWORD sz = sizeof cur;
            if (RegOpenKeyExW(HKEY_CURRENT_USER, key, 0, KEY_READ | KEY_WRITE, &k) == ERROR_SUCCESS) {
                if (RegQueryValueExW(k, NULL, NULL, NULL, (BYTE *)cur, &sz) == ERROR_SUCCESS && wcscmp(cur, PROGID) == 0) RegDeleteValueW(k, NULL);
                DWORD nv = 1, ns = 1;
                RegQueryInfoKeyW(k, NULL, NULL, NULL, &ns, NULL, NULL, &nv, NULL, NULL, NULL, NULL);
                RegCloseKey(k);
                if (nv == 0 && ns == 0) RegDeleteKeyW(HKEY_CURRENT_USER, key);   /* only if fully empty */
            }
        }
    reg_del_tree(L"Software\\Classes\\" PROGID);
    reg_del_tree(L"Software\\Classes\\Applications\\pitchuragi.exe");
    reg_del_tree(L"Software\\Pitchuragi");
    reg_del_tree(UNKEY);
    HKEY k;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\RegisteredApplications", 0, KEY_WRITE, &k) == ERROR_SUCCESS) { RegDeleteValueW(k, APP); RegCloseKey(k); }

    DeleteFileW(lnk);
    DeleteFileW(exe);
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, NULL, NULL);

    /* we are running from the install dir: delete ourselves and the folder after exit */
    wchar_t cmd[MAX_PATH * 3];
    swprintf(cmd, MAX_PATH * 3, L"cmd.exe /c ping 127.0.0.1 -n 3 >nul & del /f /q \"%ls\" & rmdir \"%ls\"", unexe, dir);
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi;
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW | DETACHED_PROCESS, NULL, NULL, &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    msg(L"Pitchuragi was removed.", MB_ICONINFORMATION);
    return 0;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE hp, LPWSTR cmdline, int show) {
    (void)hi; (void)hp; (void)show;
    int un = 0;
    if (wcsstr(cmdline, L"/S") || wcsstr(cmdline, L"/s")) g_silent = 1;
    if (wcsstr(cmdline, L"/uninstall")) un = 1;
    return un ? uninstall() : install();
}
