// PhotoLib single-file portable launcher.
// Self-contained Win32 + static zlib, no external DLL dependencies.
// Decompresses embedded ZIP payload once into %LOCALAPPDATA%\PhotoLib\runtime_<hash>,
// then starts inner PhotoLib.exe with --portable-root set to the outer exe directory.
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <shellapi.h>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#include "zlib.h"

extern "C" {
extern const unsigned char _binary_payload_zip_start[];
extern const unsigned char _binary_payload_zip_end[];
}

namespace {

std::wstring g_status = L"PhotoLib 首次启动，正在准备运行环境…";
HFONT g_font = nullptr;

uint16_t rd16(const unsigned char *p) { return uint16_t(p[0]) | (uint16_t(p[1]) << 8); }
uint32_t rd32(const unsigned char *p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

std::wstring fromUtf8(const unsigned char *p, size_t n) {
    if (!n) return L"";
    int len = MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char *>(p), int(n), nullptr, 0);
    if (len <= 0) return L"";
    std::wstring out(size_t(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, reinterpret_cast<const char *>(p), int(n), &out[0], len);
    return out;
}

std::wstring joinPath(const std::wstring &a, const std::wstring &b) {
    if (a.empty()) return b;
    if (b.empty()) return a;
    wchar_t sep = (a.back() == L'\\' || a.back() == L'/') ? L'\0' : L'\\';
    std::wstring r = a;
    if (sep) r.push_back(sep);
    r += b;
    for (auto &c : r) if (c == L'/') c = L'\\';
    return r;
}

std::wstring parentDir(const std::wstring &p) {
    size_t pos = p.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return L".";
    return p.substr(0, pos);
}

std::wstring getExePath() {
    std::vector<wchar_t> buf(32768, 0);
    DWORD n = GetModuleFileNameW(nullptr, buf.data(), DWORD(buf.size()));
    return std::wstring(buf.data(), n);
}

bool fileExists(const std::wstring &p) {
    DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

void createDirs(const std::wstring &dir) {
    std::wstring d = dir;
    for (auto &c : d) if (c == L'/') c = L'\\';
    for (size_t i = 3; i <= d.size(); ++i) {
        if (i == d.size() || d[i] == L'\\') {
            std::wstring sub = d.substr(0, i);
            CreateDirectoryW(sub.c_str(), nullptr);
        }
    }
}

void deleteDirTree(const std::wstring &dir) {
    DWORD a = GetFileAttributesW(dir.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) return;
    SHFILEOPSTRUCTW op{};
    std::wstring src = dir + L"\0\0";
    op.wFunc = FO_DELETE;
    op.pFrom = src.c_str();
    op.fFlags = FOF_SILENT | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_NORECURSION;
    SHFileOperationW(&op);
}

LRESULT CALLBACK splashProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        GetClientRect(hwnd, &rc);
        HBRUSH bg = CreateSolidBrush(RGB(30, 30, 34));
        FillRect(hdc, &rc, bg);
        DeleteObject(bg);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(245, 245, 247));
        SelectObject(hdc, g_font);
        RECT titleRc{24, 20, rc.right - 24, 56};
        DrawTextW(hdc, L"PhotoLib", -1, &titleRc, DT_LEFT | DT_SINGLELINE | DT_VCENTER);
        SetTextColor(hdc, RGB(180, 180, 188));
        DrawTextW(hdc, g_status.c_str(), -1, &rc, DT_CENTER | DT_VCENTER | DT_WORDBREAK);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_DESTROY:
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

HWND createSplash() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = splashProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = L"PhotoLibBootstrapSplash";
    RegisterClassExW(&wc);
    int w = 380, h = 120;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    HWND hwnd = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, wc.lpszClassName, L"PhotoLib",
                                WS_POPUP | WS_BORDER, x, y, w, h, nullptr, nullptr, wc.hInstance, nullptr);
    g_font = CreateFontW(15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                         DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    return hwnd;
}

void updateSplash(HWND hwnd, const std::wstring &text) {
    g_status = text;
    if (hwnd) {
        InvalidateRect(hwnd, nullptr, FALSE);
        MSG msg;
        while (PeekMessageW(&msg, hwnd, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    } else {
        MSG msg;
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
}

bool writeBinaryFile(const std::wstring &path, const void *data, size_t size) {
    createDirs(parentDir(path));
    HANDLE hf = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (hf == INVALID_HANDLE_VALUE) return false;
    size_t written = 0;
    bool ok = true;
    while (written < size) {
        DWORD chunk = (size - written > 8u * 1024u * 1024u) ? (8u * 1024u * 1024u) : DWORD(size - written);
        DWORD n = 0;
        if (!WriteFile(hf, static_cast<const unsigned char *>(data) + written, chunk, &n, nullptr) || n == 0) { ok = false; break; }
        written += n;
    }
    CloseHandle(hf);
    return ok;
}

bool extractZip(const unsigned char *zipData, size_t zipSize, const std::wstring &destDir, HWND splash) {
    if (zipSize < 22) return false;
    size_t minPos = (zipSize > 65557) ? zipSize - 65557 : 0;
    size_t eocd = SIZE_MAX;
    for (size_t p = zipSize - 22;; --p) {
        if (rd32(zipData + p) == 0x06054b50u) { eocd = p; break; }
        if (p == minPos) break;
    }
    if (eocd == SIZE_MAX) return false;
    const uint16_t count = rd16(zipData + eocd + 10);
    const uint32_t cdOff = rd32(zipData + eocd + 16);
    size_t pos = cdOff;

    for (uint16_t i = 0; i < count; ++i) {
        if (pos + 46 > zipSize || rd32(zipData + pos) != 0x02014b50u) return false;
        const uint16_t method = rd16(zipData + pos + 10);
        const uint32_t compSize = rd32(zipData + pos + 20);
        const uint32_t uncompSize = rd32(zipData + pos + 24);
        const uint16_t fnLen = rd16(zipData + pos + 28);
        const uint16_t exLen = rd16(zipData + pos + 30);
        const uint16_t cmLen = rd16(zipData + pos + 32);
        const uint32_t locOff = rd32(zipData + pos + 42);
        if (pos + 46ull + fnLen + exLen + cmLen > zipSize) return false;
        std::wstring name = fromUtf8(zipData + pos + 46, fnLen);
        pos += 46ull + fnLen + exLen + cmLen;

        if (name.empty() || name.back() == L'/' || name.back() == L'\\') continue;
        if (name.find(L"..") != std::wstring::npos || name.find(L":") != std::wstring::npos) return false;

        if (locOff + 30ull > zipSize || rd32(zipData + locOff) != 0x04034b50u) return false;
        const uint16_t lfn = rd16(zipData + locOff + 26);
        const uint16_t lex = rd16(zipData + locOff + 28);
        const size_t dataStart = size_t(locOff) + 30ull + lfn + lex;
        if (dataStart + compSize > zipSize) return false;

        std::vector<unsigned char> out;
        const unsigned char *bytes = nullptr;
        size_t byteLen = 0;
        if (method == 0) {
            bytes = zipData + dataStart;
            byteLen = compSize;
        } else if (method == 8) {
            out.resize(uncompSize > 0 ? uncompSize : 1);
            z_stream zs{};
            zs.next_in = const_cast<Bytef *>(reinterpret_cast<const Bytef *>(zipData + dataStart));
            zs.avail_in = compSize;
            zs.next_out = reinterpret_cast<Bytef *>(out.data());
            zs.avail_out = uncompSize;
            if (inflateInit2(&zs, -MAX_WBITS) != Z_OK) return false;
            int r = inflate(&zs, Z_FINISH);
            inflateEnd(&zs);
            if (r != Z_STREAM_END || zs.total_out != uncompSize) return false;
            bytes = out.data();
            byteLen = uncompSize;
        } else {
            return false;
        }

        const std::wstring fullPath = joinPath(destDir, name);
        if (!writeBinaryFile(fullPath, bytes, byteLen)) {
            updateSplash(splash, L"写入文件失败（请检查磁盘空间或权限）：\n" + fullPath);
            return false;
        }
        if (i % 25 == 0 || i + 1 == count) {
            wchar_t buf[160];
            swprintf(buf, 160, L"正在解压运行环境 (%d / %d)…", int(i + 1), int(count));
            updateSplash(splash, buf);
        }
    }
    return true;
}

std::wstring quoteArg(const std::wstring &a) {
    std::wstring out = L"\"";
    int backslashes = 0;
    for (wchar_t c : a) {
        if (c == L'\\') { ++backslashes; continue; }
        if (c == L'\"') { out.append(size_t(backslashes * 2 + 1), L'\\'); out.push_back(L'\"'); backslashes = 0; continue; }
        if (backslashes) { out.append(size_t(backslashes), L'\\'); backslashes = 0; }
        out.push_back(c);
    }
    if (backslashes) out.append(size_t(backslashes * 2), L'\\');
    out.push_back(L'\"');
    return out;
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    const unsigned char *payload = _binary_payload_zip_start;
    const size_t payloadSize = size_t(_binary_payload_zip_end - _binary_payload_zip_start);

    uint64_t hash = 1469598103934665603ull;
    for (size_t i = 0; i < payloadSize; ++i) { hash ^= payload[i]; hash *= 1099511628211ull; }
    wchar_t hexBuf[32];
    swprintf(hexBuf, 32, L"%016llx", static_cast<unsigned long long>(hash));
    const std::wstring tag = hexBuf;

    wchar_t localApp[MAX_PATH] = {0};
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", localApp, MAX_PATH);
    std::wstring base = (n > 0) ? std::wstring(localApp, n) : L"C:\\ProgramData";
    const std::wstring runtimeDir = joinPath(joinPath(base, L"PhotoLib"), L"runtime_" + tag);
    const std::wstring markerPath = joinPath(runtimeDir, L".complete");

    bool ready = false;
    if (fileExists(markerPath)) {
        HANDLE hf = CreateFileW(markerPath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (hf != INVALID_HANDLE_VALUE) {
            char buf[64] = {0};
            DWORD r = 0;
            ReadFile(hf, buf, 63, &r, nullptr);
            CloseHandle(hf);
            std::string s(buf, r);
            std::wstring ws(s.begin(), s.end());
            ready = (ws.find(std::wstring(tag.begin(), tag.end())) != std::wstring::npos);
        }
    }

    HWND splash = nullptr;
    if (!ready) {
        splash = createSplash();
        updateSplash(splash, L"PhotoLib 首次启动，正在解压运行环境（仅需一次）…");
        deleteDirTree(runtimeDir);
        createDirs(runtimeDir);
        bool ok = extractZip(payload, payloadSize, runtimeDir, splash);
        if (ok) {
            std::string m(tag.begin(), tag.end());
            ok = writeBinaryFile(markerPath, m.data(), m.size());
        }
        if (!ok) {
            updateSplash(splash, L"运行环境解压失败，请确保磁盘空间充足后重试。");
            MessageBoxW(splash, L"PhotoLib 运行环境解压失败。请检查磁盘空间与目录写入权限后重试。", L"PhotoLib", MB_OK | MB_ICONERROR);
            if (splash) DestroyWindow(splash);
            return 2;
        }
        DestroyWindow(splash);
        splash = nullptr;
    }

    const std::wstring innerExe = joinPath(runtimeDir, L"PhotoLib.exe");
    const std::wstring outerExe = getExePath();
    const std::wstring outerDir = parentDir(outerExe);

    std::wstring cmd = quoteArg(innerExe) + L" --portable-root " + quoteArg(outerDir);
    int argc = 0;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv) {
        for (int i = 1; i < argc; ++i) {
            cmd += L" ";
            cmd += quoteArg(argv[i]);
        }
        LocalFree(argv);
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> mutableCmd(cmd.begin(), cmd.end());
    mutableCmd.push_back(L'\0');
    if (!CreateProcessW(innerExe.c_str(), mutableCmd.data(), nullptr, nullptr, FALSE, 0, nullptr, runtimeDir.c_str(), &si, &pi)) {
        MessageBoxW(nullptr, (L"无法启动 PhotoLib 主程序：\n" + innerExe).c_str(), L"PhotoLib", MB_OK | MB_ICONERROR);
        return 3;
    }
    CloseHandle(pi.hThread);
    WaitForSingleObject(pi.hProcess, INFINITE);
    DWORD exitCode = 0;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hProcess);
    return int(exitCode);
}
