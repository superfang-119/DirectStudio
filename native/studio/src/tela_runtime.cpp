// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/tela_runtime.hpp"
#include "directstudio/prompt_compiler.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string_view>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#endif

#include "directcut/room_io.hpp"

namespace fs = std::filesystem;

namespace directstudio {

namespace {

#ifdef _WIN32
std::wstring utf8_to_wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return {};
    std::wstring out(static_cast<size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

std::string wide_to_utf8(const std::wstring& ws) {
    if (ws.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, ws.data(), static_cast<int>(ws.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring quote_win_arg(const std::wstring& arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos) {
        return arg;
    }
    std::wstring out = L"\"";
    for (auto it = arg.begin();; ++it) {
        size_t backslashes = 0;
        while (it != arg.end() && *it == L'\\') {
            ++it;
            ++backslashes;
        }
        if (it == arg.end()) {
            out.append(backslashes * 2, L'\\');
            break;
        }
        if (*it == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(backslashes, L'\\');
            out.push_back(*it);
        }
    }
    out.push_back(L'"');
    return out;
}

std::wstring build_env_block(const std::map<std::string, std::string>& overrides) {
    struct WCaseLess {
        bool operator()(const std::wstring& a, const std::wstring& b) const {
            return _wcsicmp(a.c_str(), b.c_str()) < 0;
        }
    };
    std::map<std::wstring, std::wstring, WCaseLess> merged;
    if (LPWCH raw = GetEnvironmentStringsW()) {
        for (const wchar_t* p = raw; *p; p += wcslen(p) + 1) {
            std::wstring entry(p);
            const size_t eq = entry.find(L'=');
            if (eq != std::wstring::npos && eq > 0) {
                merged[entry.substr(0, eq)] = entry.substr(eq + 1);
            }
        }
        FreeEnvironmentStringsW(raw);
    }
    for (const auto& [k, v] : overrides) {
        if (!v.empty()) {
            merged[utf8_to_wide(k)] = utf8_to_wide(v);
        }
    }
    std::wstring block;
    for (const auto& [k, v] : merged) {
        block += k;
        block.push_back(L'=');
        block += v;
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

std::string format_win_err(DWORD err) {
    LPSTR buf = nullptr;
    const DWORD len = FormatMessageA(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, err, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPSTR>(&buf), 0, nullptr);
    std::string msg = len && buf ? std::string(buf, len) : ("WinError " + std::to_string(err));
    if (buf) LocalFree(buf);
    while (!msg.empty() && (msg.back() == '\r' || msg.back() == '\n' || msg.back() == ' ')) msg.pop_back();
    return msg;
}
#endif

std::string read_env_str(const char* name) {
#ifdef _WIN32
    const std::wstring wname = utf8_to_wide(name ? name : "");
    if (wname.empty()) return {};
    const DWORD needed = GetEnvironmentVariableW(wname.c_str(), nullptr, 0);
    if (needed == 0) return {};
    std::wstring buf(needed, L'\0');
    const DWORD got = GetEnvironmentVariableW(wname.c_str(), buf.data(), needed);
    if (got == 0) return {};
    buf.resize(got);
    return wide_to_utf8(buf);
#else
    if (const char* v = std::getenv(name); v && *v) return std::string(v);
    return {};
#endif
}

std::string find_in_kv(const std::string& line, const std::string& key) {
    const std::string pat = key + "=";
    const size_t pos = line.find(pat);
    if (pos == std::string::npos) return {};
    size_t start = pos + pat.size();
    size_t end = line.find_first_of(" \t\r\n,", start);
    if (end == std::string::npos) end = line.size();
    return line.substr(start, end - start);
}

HttpResponse winhttp_request(
    const std::string& method,
    const std::string& url,
    const std::string* body,
    const std::map<std::string, std::string>& headers,
    int timeout_ms) {
    HttpResponse res;
#ifndef _WIN32
    (void)method; (void)url; (void)body; (void)headers; (void)timeout_ms;
    res.error = "HTTP client currently implemented for Windows WinHTTP.";
    return res;
#else
    const std::wstring wurl = utf8_to_wide(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    wchar_t host_buf[256]{};
    wchar_t path_buf[2048]{};
    uc.lpszHostName = host_buf;
    uc.dwHostNameLength = static_cast<DWORD>(std::size(host_buf));
    uc.lpszUrlPath = path_buf;
    uc.dwUrlPathLength = static_cast<DWORD>(std::size(path_buf));

    if (!WinHttpCrackUrl(wurl.c_str(), static_cast<DWORD>(wurl.size()), 0, &uc)) {
        res.error = "Invalid URL: " + url;
        return res;
    }

    HINTERNET hSession = WinHttpOpen(L"DirectStudio/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!hSession) {
        res.error = "WinHttpOpen failed: " + format_win_err(GetLastError());
        return res;
    }
    WinHttpSetTimeouts(hSession, timeout_ms, timeout_ms, timeout_ms, timeout_ms);

    HINTERNET hConnect = WinHttpConnect(hSession, host_buf, uc.nPort, 0);
    if (!hConnect) {
        res.error = "WinHttpConnect failed: " + format_win_err(GetLastError());
        WinHttpCloseHandle(hSession);
        return res;
    }

    const DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
    const std::wstring wmethod = utf8_to_wide(method);
    const std::wstring wpath = path_buf[0] ? std::wstring(path_buf) : std::wstring(L"/");
    HINTERNET hReq = WinHttpOpenRequest(hConnect, wmethod.c_str(), wpath.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!hReq) {
        res.error = "WinHttpOpenRequest failed: " + format_win_err(GetLastError());
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return res;
    }

    std::wstring hdr_str;
    for (const auto& [k, v] : headers) {
        hdr_str += utf8_to_wide(k + ": " + v + "\r\n");
    }
    const LPVOID body_ptr = (body && !body->empty()) ? const_cast<char*>(body->data()) : WINHTTP_NO_REQUEST_DATA;
    const DWORD body_len = (body && !body->empty()) ? static_cast<DWORD>(body->size()) : 0;

    BOOL sent = WinHttpSendRequest(
        hReq,
        hdr_str.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr_str.c_str(),
        hdr_str.empty() ? 0 : static_cast<DWORD>(hdr_str.size()),
        body_ptr,
        body_len,
        body_len,
        0);

    if (!sent || !WinHttpReceiveResponse(hReq, nullptr)) {
        res.error = format_win_err(GetLastError());
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConnect);
        WinHttpCloseHandle(hSession);
        return res;
    }

    DWORD status = 0;
    DWORD status_sz = sizeof(status);
    WinHttpQueryHeaders(hReq, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_sz, WINHTTP_NO_HEADER_INDEX);
    res.status_code = static_cast<int>(status);

    DWORD avail = 0;
    while (WinHttpQueryDataAvailable(hReq, &avail) && avail > 0) {
        std::string chunk(avail, '\0');
        DWORD read = 0;
        if (!WinHttpReadData(hReq, chunk.data(), avail, &read) || read == 0) break;
        chunk.resize(read);
        res.body += chunk;
    }

    WinHttpCloseHandle(hReq);
    WinHttpCloseHandle(hConnect);
    WinHttpCloseHandle(hSession);
    return res;
#endif
}

std::string format_wall_sec_2(double v) {
    std::ostringstream oss;
    oss.setf(std::ios::fixed);
    oss.precision(2);
    oss << v;
    return oss.str();
}

std::string base64_encode_bytes(const std::string& raw) {
    static constexpr char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((raw.size() + 2) / 3) * 4);
    size_t i = 0;
    while (i < raw.size()) {
        const uint32_t a = static_cast<uint8_t>(raw[i++]);
        const bool has_b = i < raw.size();
        const uint32_t b = has_b ? static_cast<uint8_t>(raw[i++]) : 0;
        const bool has_c = i < raw.size();
        const uint32_t c = has_c ? static_cast<uint8_t>(raw[i++]) : 0;
        const uint32_t triple = (a << 16) | (b << 8) | c;
        out.push_back(kB64[(triple >> 18) & 0x3F]);
        out.push_back(kB64[(triple >> 12) & 0x3F]);
        out.push_back(has_b ? kB64[(triple >> 6) & 0x3F] : '=');
        out.push_back(has_c ? kB64[triple & 0x3F] : '=');
    }
    return out;
}

std::string read_image_data_uri(const std::string& file_path) {
    if (file_path.empty()) return {};
    std::error_code ec;
    const fs::path p = directcut::utf8_to_path(file_path);
    if (!fs::exists(p, ec) || !fs::is_regular_file(p, ec)) return {};
    std::ifstream ifs(p, std::ios::binary);
    if (!ifs.is_open()) return {};
    std::string bytes((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (bytes.empty()) return {};
    std::string ext = directcut::path_to_utf8(p.extension());
    for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const std::string mime = (ext == ".jpg" || ext == ".jpeg") ? "image/jpeg"
        : (ext == ".webp") ? "image/webp" : "image/png";
    return "data:" + mime + ";base64," + base64_encode_bytes(bytes);
}

bool write_binary_atomic(const std::string& utf8_path, const void* data, size_t size) {
    if (!data || size == 0 || utf8_path.empty()) return false;
    std::error_code ec;
    const fs::path p = directcut::utf8_to_path(utf8_path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    const fs::path tmp = directcut::utf8_to_path(utf8_path + ".tmp_" + directcut::generate_uuid().substr(0, 8));
    {
        std::ofstream ofs(tmp, std::ios::binary);
        if (!ofs.is_open()) return false;
        ofs.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
        ofs.flush();
        if (!ofs.good()) {
            ofs.close();
            fs::remove(tmp, ec);
            return false;
        }
    }
    fs::rename(tmp, p, ec);
    if (ec) {
        fs::remove(p, ec);
        ec.clear();
        fs::rename(tmp, p, ec);
        if (ec) {
            fs::remove(tmp, ec);
            return false;
        }
    }
    return true;
}

double parse_rate_str(const std::string& r) {
    if (r.empty()) return 0.0;
    const auto slash = r.find('/');
    try {
        if (slash == std::string::npos) return std::stod(r);
        const double num = std::stod(r.substr(0, slash));
        const double den = std::stod(r.substr(slash + 1));
        return den > 0.0 ? (num / den) : 0.0;
    } catch (...) {
        return 0.0;
    }
}

std::string resolve_ffmpeg_tool(const char* name_exe, const char* env_var) {
    std::error_code ec;
    if (const std::string ev = read_env_str(env_var);
        !ev.empty() && fs::exists(directcut::utf8_to_path(ev), ec)) {
        return ev;
    }
    ec.clear();
#ifdef _WIN32
    wchar_t mod_buf[MAX_PATH]{};
    if (GetModuleFileNameW(nullptr, mod_buf, MAX_PATH) > 0) {
        fs::path cur = fs::path(mod_buf).parent_path();
        for (int i = 0; i < 6; ++i) {
            const fs::path bundled = cur / "third_party" / "ffmpeg" / "bin" / name_exe;
            if (fs::exists(bundled, ec)) return directcut::path_to_utf8(bundled);
            ec.clear();
            const fs::path res_native = cur / "resources" / "native" / name_exe;
            if (fs::exists(res_native, ec)) return directcut::path_to_utf8(res_native);
            ec.clear();
            const fs::path res_ffmpeg = cur / "resources" / "ffmpeg" / "bin" / name_exe;
            if (fs::exists(res_ffmpeg, ec)) return directcut::path_to_utf8(res_ffmpeg);
            ec.clear();
            const fs::path sibling = cur / name_exe;
            if (fs::exists(sibling, ec)) return directcut::path_to_utf8(sibling);
            ec.clear();
            if (!cur.has_parent_path()) break;
            cur = cur.parent_path();
        }
    }
#endif
    return name_exe;
}

ProcessRunResult exec_win_process(
    const std::string& exe_path,
    const std::vector<std::string>& args,
    const std::map<std::string, std::string>& env_overrides,
    const std::string& log_path,
    int timeout_sec,
    const std::atomic<bool>* cancel_flag,
    std::function<void(std::string_view)> on_chunk = nullptr) {
    ProcessRunResult res;
#ifndef _WIN32
    (void)exe_path; (void)args; (void)env_overrides; (void)log_path; (void)timeout_sec; (void)cancel_flag;
    res.error = "Process runner requires Windows.";
    return res;
#else
    std::wstring cmd = quote_win_arg(utf8_to_wide(exe_path));
    for (const auto& a : args) {
        cmd.push_back(L' ');
        cmd += quote_win_arg(utf8_to_wide(a));
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE read_pipe = nullptr;
    HANDLE write_pipe = nullptr;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
        res.error = "CreatePipe failed: " + format_win_err(GetLastError());
        return res;
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

    HANDLE nul_in = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = nul_in != INVALID_HANDLE_VALUE ? nul_in : nullptr;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;

    HANDLE hJob = CreateJobObjectW(nullptr, nullptr);
    if (hJob) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
    }

    std::wstring env_block = build_env_block(env_overrides);
    PROCESS_INFORMATION pi{};
    const auto t0 = std::chrono::steady_clock::now();

    // Passing nullptr lpApplicationName lets Windows resolve PATH executables (e.g. ffmpeg.exe) as well as full paths.
    BOOL ok = CreateProcessW(
        nullptr,
        cmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED,
        env_block.data(),
        nullptr,
        &si,
        &pi);

    CloseHandle(write_pipe);
    if (nul_in != INVALID_HANDLE_VALUE) CloseHandle(nul_in);

    if (!ok) {
        res.error = "CreateProcessW failed: " + format_win_err(GetLastError());
        CloseHandle(read_pipe);
        if (hJob) CloseHandle(hJob);
        return res;
    }

    if (hJob) AssignProcessToJobObject(hJob, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    std::string captured;
    std::thread reader([&]() {
        char buf[4096];
        DWORD read = 0;
        while (ReadFile(read_pipe, buf, sizeof(buf), &read, nullptr) && read > 0) {
            if (on_chunk) {
                on_chunk(std::string_view(buf, read));
            }
            captured.append(buf, read);
        }
        CloseHandle(read_pipe);
    });

    while (true) {
        const DWORD wait_rc = WaitForSingleObject(pi.hProcess, 100);
        if (wait_rc == WAIT_OBJECT_0) break;
        if (cancel_flag && cancel_flag->load(std::memory_order_acquire)) {
            res.cancelled = true;
            TerminateProcess(pi.hProcess, 130);
            break;
        }
        const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        if (timeout_sec > 0 && elapsed > static_cast<double>(timeout_sec)) {
            res.timed_out = true;
            TerminateProcess(pi.hProcess, 124);
            break;
        }
    }

    WaitForSingleObject(pi.hProcess, 3000);
    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    if (reader.joinable()) reader.join();
    if (hJob) CloseHandle(hJob);

    res.exit_code = static_cast<int>(exit_code);
    res.wall_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    res.output = strip_kitty_and_ansi(captured);
    res.perf = parse_tela_perf(res.output);

    if (!log_path.empty()) {
        const fs::path lp = directcut::utf8_to_path(log_path);
        if (lp.has_parent_path()) {
            std::error_code ec;
            fs::create_directories(lp.parent_path(), ec);
        }
        std::ofstream ofs(lp, std::ios::binary | std::ios::trunc);
        if (ofs.is_open()) {
            ofs << "EXIT=" << res.exit_code << " WALL_S=" << res.wall_sec << "\n" << res.output;
        }
    }
    return res;
#endif
}

} // namespace

std::string resolve_tela_executable(const std::string& preferred) {
    std::error_code ec;
    if (!preferred.empty() && fs::exists(directcut::utf8_to_path(preferred), ec)) {
        return preferred;
    }
    ec.clear();
    if (const std::string env_exe = read_env_str("DIRECTSTUDIO_TELA_EXE");
        !env_exe.empty() && fs::exists(directcut::utf8_to_path(env_exe), ec)) {
        return env_exe;
    }
    ec.clear();
    const char* defaults[] = {
        R"(E:\ai\tela\v0.5.23\bin\tela.exe)",
        R"(E:\ai\tela\v0.5.21\bin\tela.exe)",
        R"(E:\ai\tela\bin\tela.exe)",
        R"(C:\tela\bin\tela.exe)"
    };
    for (const char* cand : defaults) {
        if (fs::exists(directcut::utf8_to_path(cand), ec)) return cand;
        ec.clear();
    }
    return preferred.empty() ? "tela.exe" : preferred;
}

ExecutionPlan plan_execution(const TelaHardwareInfo& hw) {
    ExecutionPlan p;
    const int vram = hw.total_vram_mib > 0 ? hw.total_vram_mib : hw.free_vram_mib;
    if (vram >= 48 * 1024) {
        p.mode = "high_vram_split_workers";
        p.recommended_vram_budget = "auto";
        p.allow_concurrent_serve_and_upscale = true;
        p.allow_pixel_upscaler_in_serve = false;
        p.rationale = "VRAM >= 48 GiB: keep generator resident in tela serve (no upscaler in serve requests to avoid deloading 32B TE), run pixel upscalers via isolated CLI worker or use --latent-upscaler.";
    } else if (vram >= 24 * 1024) {
        p.mode = "balanced_split";
        p.recommended_vram_budget = "auto";
        p.allow_concurrent_serve_and_upscale = false;
        p.allow_pixel_upscaler_in_serve = false;
        p.rationale = "24-48 GiB VRAM: keep single primary model resident in serve and run upscaling serially.";
    } else {
        p.mode = "low_vram_serial_budget";
        p.recommended_vram_budget = (vram > 0 && vram < 7 * 1024) ? "3gb" : "6gb";
        p.allow_concurrent_serve_and_upscale = false;
        p.allow_pixel_upscaler_in_serve = false;
        p.rationale = "VRAM < 24 GiB: enforce serial execution with adaptive --vram-budget streaming.";
    }
    return p;
}

TelaPerfStats parse_tela_perf(const std::string& text) {
    TelaPerfStats st;
    if (text.find("upscaler deloaded base generator") != std::string::npos) {
        st.deload_detected = true;
    }
    std::istringstream iss(text);
    std::string line;
    while (std::getline(iss, line)) {
        if (line.find("[tela:perf]") != std::string::npos) {
            st.raw_line = line;
            if (auto v = find_in_kv(line, "load"); !v.empty()) st.load_s = v;
            if (auto v = find_in_kv(line, "enc"); !v.empty()) st.enc_s = v;
            if (auto v = find_in_kv(line, "dit"); !v.empty()) st.dit_s = v;
            if (auto v = find_in_kv(line, "vae"); !v.empty()) st.vae_s = v;
            if (auto v = find_in_kv(line, "total"); !v.empty()) st.total_s = v;
            if (auto v = find_in_kv(line, "peak_vram"); !v.empty()) st.peak_vram = v;
            if (auto v = find_in_kv(line, "streamed_blocks"); !v.empty()) st.streamed_blocks = v;
        }
    }
    return st;
}

std::string resolve_ffmpeg_executable() {
    return resolve_ffmpeg_tool("ffmpeg.exe", "DIRECTCUT_FFMPEG");
}

std::string resolve_ffprobe_executable() {
    return resolve_ffmpeg_tool("ffprobe.exe", "DIRECTCUT_FFPROBE");
}

ProcessRunResult run_external_process(
    const std::string& exe_path,
    const std::vector<std::string>& args,
    const std::map<std::string, std::string>& env_overrides,
    const std::string& log_path,
    int timeout_sec,
    const std::atomic<bool>* cancel_flag) {
    return exec_win_process(exe_path, args, env_overrides, log_path, timeout_sec, cancel_flag);
}

MediaProbeInfo probe_media_file(const std::string& path, bool run_xerror_check) {
    MediaProbeInfo info;
    std::error_code ec;
    const fs::path fp = directcut::utf8_to_path(path);
    if (path.empty() || !fs::exists(fp, ec) || !fs::is_regular_file(fp, ec)) {
        info.error = "Media file does not exist: " + path;
        return info;
    }

    const uintmax_t fsize = fs::file_size(fp, ec);
    if (ec) ec.clear();
    const auto fmt = fs::last_write_time(fp, ec);
    const int64_t mtime_ticks = ec ? -1 : static_cast<int64_t>(fmt.time_since_epoch().count());
    ec.clear();

    struct ProbeCacheEntry {
        uintmax_t size = 0;
        int64_t mtime_ticks = -1;
        MediaProbeInfo info;
    };
    static std::mutex s_probe_mu;
    static std::unordered_map<std::string, ProbeCacheEntry> s_probe_cache;

    if (!run_xerror_check && mtime_ticks >= 0) {
        std::lock_guard<std::mutex> lk(s_probe_mu);
        auto it = s_probe_cache.find(path);
        if (it != s_probe_cache.end() && it->second.size == fsize && it->second.mtime_ticks == mtime_ticks) {
            return it->second.info;
        }
    }

    const std::string ffprobe = resolve_ffprobe_executable();
    const ProcessRunResult pr = exec_win_process(
        ffprobe,
        {"-v", "error", "-show_format", "-show_streams", "-of", "json", path},
        {}, {}, 30, nullptr);
    if (pr.exit_code != 0) {
        info.error = pr.output.empty() ? pr.error : pr.output;
        return info;
    }

    try {
        const auto j = nlohmann::json::parse(pr.output);
        double v_dur = 0.0;
        double a_dur = -1.0;
        if (j.contains("format") && j.at("format").is_object()) {
            const auto& fm = j.at("format");
            if (fm.contains("duration") && fm.at("duration").is_string()) {
                try { info.duration_sec = std::stod(fm.at("duration").get<std::string>()); } catch (...) {}
            }
        }
        if (j.contains("streams") && j.at("streams").is_array()) {
            for (const auto& s : j.at("streams")) {
                const std::string ctype = s.value("codec_type", "");
                if (ctype == "video" && info.width == 0) {
                    info.width = s.value("width", 0);
                    info.height = s.value("height", 0);
                    info.codec_name = s.value("codec_name", "");
                    if (s.contains("nb_frames") && s.at("nb_frames").is_string()) {
                        try { info.nb_frames = std::stoi(s.at("nb_frames").get<std::string>()); } catch (...) {}
                    }
                    info.fps = parse_rate_str(s.value("r_frame_rate", ""));
                    if (info.fps <= 0.0) info.fps = parse_rate_str(s.value("avg_frame_rate", ""));
                    if (s.contains("duration") && s.at("duration").is_string()) {
                        try { v_dur = std::stod(s.at("duration").get<std::string>()); } catch (...) {}
                    }
                    if (v_dur <= 0.0) v_dur = info.duration_sec;
                } else if (ctype == "audio" && !info.has_audio) {
                    info.has_audio = true;
                    if (s.contains("sample_rate") && s.at("sample_rate").is_string()) {
                        try { info.audio_sr = std::stoi(s.at("sample_rate").get<std::string>()); } catch (...) {}
                    }
                    if (s.contains("duration") && s.at("duration").is_string()) {
                        try { a_dur = std::stod(s.at("duration").get<std::string>()); } catch (...) {}
                    }
                }
            }
        }
        if (v_dur > 0.0) info.duration_sec = v_dur;
        if (info.has_audio && v_dur > 0.0 && a_dur >= 0.0) {
            info.av_drift_ms = std::round(std::abs(v_dur - a_dur) * 1000.0 * 1000.0) / 1000.0;
        }
        info.ok = (info.width > 0 || info.has_audio);
    } catch (const std::exception& e) {
        info.error = std::string("Failed parsing ffprobe JSON: ") + e.what();
        return info;
    }

    if (run_xerror_check && info.ok) {
        const std::string ffmpeg = resolve_ffmpeg_executable();
        const ProcessRunResult xr = exec_win_process(
            ffmpeg,
            {"-v", "error", "-xerror", "-i", path, "-f", "null", "-"},
            {}, {}, 60, nullptr);
        info.decode_xerror_ok = (xr.exit_code == 0 && xr.output.find_first_not_of(" \t\r\n") == std::string::npos);
        if (!info.decode_xerror_ok && !xr.output.empty()) {
            info.error = xr.output;
        }
    }
    if (!run_xerror_check && info.ok && mtime_ticks >= 0) {
        std::lock_guard<std::mutex> lk(s_probe_mu);
        if (s_probe_cache.size() >= 1024) s_probe_cache.clear();
        s_probe_cache[path] = ProbeCacheEntry{fsize, mtime_ticks, info};
    }
    return info;
}

HttpResponse http_get(const std::string& url, const std::map<std::string, std::string>& headers, int timeout_ms) {
    return winhttp_request("GET", url, nullptr, headers, timeout_ms);
}

HttpResponse http_post_json(const std::string& url, const nlohmann::json& body, const std::map<std::string, std::string>& headers, int timeout_ms) {
    auto hdrs = headers;
    if (!hdrs.count("Content-Type")) hdrs["Content-Type"] = "application/json";
    const std::string payload = body.dump();
    return winhttp_request("POST", url, &payload, hdrs, timeout_ms);
}

struct TelaRuntime::WorkerEntry {
    ServeWorkerStatus status;
    std::string api_key;
#ifdef _WIN32
    HANDLE process = nullptr;
    HANDLE job = nullptr;
    HANDLE log_file = INVALID_HANDLE_VALUE;
#endif
};

TelaRuntime::TelaRuntime(TelaConfig config) : config_(std::move(config)) {
    config_.tela_exe = resolve_tela_executable(config_.tela_exe);
}

TelaRuntime::~TelaRuntime() {
    stop_all_workers();
}

void TelaRuntime::set_config(TelaConfig cfg) {
    cfg.tela_exe = resolve_tela_executable(cfg.tela_exe);
    {
        std::lock_guard<std::mutex> lk(mu_);
        config_ = std::move(cfg);
    }
    std::lock_guard<std::mutex> dlk(doctor_mu_);
    cached_doctor_.reset();
}

std::map<std::string, std::string> TelaRuntime::build_child_env() const {
    std::map<std::string, std::string> env;
    if (!config_.models_dir.empty()) env["TELA_MODELS"] = config_.models_dir;
    if (!config_.comfyui_models_dir.empty()) env["COMFYUI_MODELS"] = config_.comfyui_models_dir;
    if (!config_.preview_proto.empty() && config_.preview_proto != "off") {
        env["TELA_PREVIEW_PROTO"] = config_.preview_proto;
    }
    env["TELA_OVERWRITE"] = "1";
    return env;
}

LivePreviewSnapshot TelaRuntime::live_preview() const {
    std::lock_guard<std::mutex> lk(preview_mu_);
    return live_preview_;
}

TelaHardwareInfo TelaRuntime::run_doctor(bool force_refresh) const {
    if (!force_refresh) {
        std::lock_guard<std::mutex> dlk(doctor_mu_);
        if (cached_doctor_.has_value() && cached_doctor_->ok) {
            const auto age = std::chrono::steady_clock::now() - cached_doctor_at_;
            if (age < std::chrono::seconds(30)) {
                return *cached_doctor_;
            }
        }
    }

    TelaHardwareInfo info;
    const ProcessRunResult r = run_render_cli({"__RAW_SUBCOMMAND__", "doctor", "--json"}, {}, 30, nullptr);
    info.raw_json = r.output;
    if (r.output.empty()) {
        info.error = r.error.empty() ? "tela doctor produced no output" : r.error;
        return info;
    }

    const size_t lb = r.output.find('{');
    const size_t rb = r.output.rfind('}');
    if (lb == std::string::npos || rb == std::string::npos || rb < lb) {
        info.error = "Failed to locate JSON object in tela doctor output";
        return info;
    }

    try {
        const nlohmann::json j = nlohmann::json::parse(r.output.substr(lb, rb - lb + 1));
        if (j.contains("version") && j.at("version").is_string()) {
            info.tela_version = j.at("version").get<std::string>();
        }
        if (j.contains("gpu") && j.at("gpu").is_object()) {
            const auto& g = j.at("gpu");
            if (g.contains("name") && g.at("name").is_string()) info.gpu_name = g.at("name").get<std::string>();
            if (g.contains("vram_total_mb") && g.at("vram_total_mb").is_number_integer()) info.total_vram_mib = g.at("vram_total_mb").get<int>();
            if (g.contains("vram_free_mb") && g.at("vram_free_mb").is_number_integer()) info.free_vram_mib = g.at("vram_free_mb").get<int>();
            if (g.contains("cc") && g.at("cc").is_number_integer()) info.sm_arch = g.at("cc").get<int>();
            if (g.contains("ok") && g.at("ok").is_boolean()) info.ok = g.at("ok").get<bool>();
        }
        if (j.contains("models") && j.at("models").is_object()) {
            const auto& m = j.at("models");
            if (m.contains("missing_components") && m.at("missing_components").is_array()) {
                info.missing_components = m.at("missing_components").get<std::vector<std::string>>();
            }
            if (m.contains("checkpoints") && m.at("checkpoints").is_array()) {
                for (const auto& ck : m.at("checkpoints")) {
                    if (!ck.is_object()) continue;
                    if (ck.value("upscaler", false)) continue;
                    DiscoveredModelInfo dm;
                    dm.name = ck.value("name", "");
                    dm.source = ck.value("source", "");
                    dm.family = ck.value("family", "");
                    if (ck.contains("bytes") && ck.at("bytes").is_number()) {
                        dm.size_mb = ck.at("bytes").get<double>() / (1024.0 * 1024.0);
                    }
                    if (ck.contains("capabilities") && ck.at("capabilities").is_object()) {
                        const auto& caps = ck.at("capabilities");
                        dm.can_image = caps.value("image", false);
                        dm.can_video = caps.value("video", false);
                    }
                    if (dm.name == "Ideogram" && !config_.ideogram_checkpoint.empty()) {
                        dm.path = config_.ideogram_checkpoint;
                    } else if (dm.source == "tela" && !config_.models_dir.empty()) {
                        dm.path = directcut::path_to_utf8(directcut::utf8_to_path(config_.models_dir) / "diffusion_models" / directcut::utf8_to_path(dm.name));
                    } else if (dm.source == "comfyui" && !config_.comfyui_models_dir.empty()) {
                        dm.path = directcut::path_to_utf8(directcut::utf8_to_path(config_.comfyui_models_dir) / "diffusion_models" / directcut::utf8_to_path(dm.name));
                    } else {
                        dm.path = dm.name;
                    }
                    if (!dm.name.empty()) {
                        info.discovered_checkpoints.push_back(std::move(dm));
                    }
                }
            }
            if (m.contains("loras") && m.at("loras").is_array()) {
                for (const auto& lr : m.at("loras")) {
                    if (!lr.is_string()) continue;
                    const std::string lname = lr.get<std::string>();
                    if (lname.empty()) continue;
                    DiscoveredModelInfo dm;
                    dm.name = lname;
                    dm.path = lname;
                    dm.family = "lora";
                    dm.can_image = true;
                    dm.can_video = true;
                    info.discovered_loras.push_back(std::move(dm));
                }
            }
        }
        if (!info.ok && j.contains("ok") && j.at("ok").is_boolean()) {
            info.ok = j.at("ok").get<bool>();
        }
    } catch (const std::exception& e) {
        info.error = std::string("Failed parsing tela doctor JSON: ") + e.what();
    }
    if (info.ok) {
        std::lock_guard<std::mutex> dlk(doctor_mu_);
        cached_doctor_ = info;
        cached_doctor_at_ = std::chrono::steady_clock::now();
    }
    return info;
}

ProcessRunResult TelaRuntime::run_render_cli(
    const std::vector<std::string>& args,
    const std::string& log_path,
    int timeout_sec,
    const std::atomic<bool>* cancel_flag) const {
    std::string exe_path;
    std::map<std::string, std::string> env_map;
    std::string proto_snap;
    {
        std::lock_guard<std::mutex> lk(mu_);
        exe_path = config_.tela_exe;
        env_map = build_child_env();
        proto_snap = config_.preview_proto;
    }

    const bool is_raw_cmd = !args.empty() && args.front() == "__RAW_SUBCOMMAND__";
    std::vector<std::string> full_args;
    if (is_raw_cmd) {
        full_args.assign(args.begin() + 1, args.end());
        return exec_win_process(exe_path, full_args, env_map, log_path, timeout_sec, cancel_flag);
    }

    full_args.push_back("render");
    full_args.insert(full_args.end(), args.begin(), args.end());

    KittyStreamParser parser(proto_snap.empty() ? "kitty" : proto_snap);
    {
        std::lock_guard<std::mutex> lk(preview_mu_);
        live_preview_ = LivePreviewSnapshot{};
        live_preview_.active = true;
        live_preview_.stage = "starting";
        live_preview_.proto = proto_snap.empty() ? "kitty" : proto_snap;
    }

    auto cb = [&](std::string_view chunk) {
        parser.feed(chunk);
        LivePreviewSnapshot next = parser.snapshot();
        next.active = true;
        std::lock_guard<std::mutex> lk(preview_mu_);
        live_preview_ = std::move(next);
    };

    const ProcessRunResult rr = exec_win_process(exe_path, full_args, env_map, log_path, timeout_sec, cancel_flag, cb);
    {
        std::lock_guard<std::mutex> lk(preview_mu_);
        live_preview_.active = false;
        if (live_preview_.stage.empty() || live_preview_.stage == "starting") {
            live_preview_.stage = (rr.exit_code == 0) ? "done" : "failed";
        }
    }
    return rr;
}

bool TelaRuntime::start_serve_worker(
    const std::string& worker_id,
    const std::string& model_label,
    int port,
    const std::vector<std::string>& serve_args,
    const std::string& api_key,
    const std::string& log_path,
    std::string& out_error) {
    stop_serve_worker(worker_id);
#ifndef _WIN32
    (void)model_label; (void)port; (void)serve_args; (void)api_key; (void)log_path;
    out_error = "tela serve worker requires Windows.";
    return false;
#else
    std::string exe_path;
    std::map<std::string, std::string> env_map;
    {
        std::lock_guard<std::mutex> lk(mu_);
        exe_path = config_.tela_exe;
        env_map = build_child_env();
    }

    std::wstring cmd = quote_win_arg(utf8_to_wide(exe_path))
        + L" serve --listen " + utf8_to_wide("127.0.0.1:" + std::to_string(port));
    if (!api_key.empty()) {
        cmd += L" --api-key " + quote_win_arg(utf8_to_wide(api_key));
    }
    for (const auto& a : serve_args) {
        cmd.push_back(L' ');
        cmd += quote_win_arg(utf8_to_wide(a));
    }

    const fs::path lp = directcut::utf8_to_path(log_path);
    if (lp.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(lp.parent_path(), ec);
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;
    HANDLE hLog = CreateFileW(lp.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE hNul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = hNul != INVALID_HANDLE_VALUE ? hNul : nullptr;
    si.hStdOutput = hLog != INVALID_HANDLE_VALUE ? hLog : nullptr;
    si.hStdError = hLog != INVALID_HANDLE_VALUE ? hLog : nullptr;

    HANDLE hJob = CreateJobObjectW(nullptr, nullptr);
    if (hJob) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(hJob, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
    }

    std::wstring env_block = build_env_block(env_map);
    PROCESS_INFORMATION pi{};
    BOOL ok = CreateProcessW(
        utf8_to_wide(exe_path).c_str(),
        cmd.data(),
        nullptr,
        nullptr,
        TRUE,
        CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | CREATE_SUSPENDED,
        env_block.data(),
        nullptr,
        &si,
        &pi);
    if (hNul != INVALID_HANDLE_VALUE) CloseHandle(hNul);

    if (!ok) {
        out_error = "Failed starting tela serve: " + format_win_err(GetLastError());
        if (hLog != INVALID_HANDLE_VALUE) CloseHandle(hLog);
        if (hJob) CloseHandle(hJob);
        return false;
    }

    if (hJob) AssignProcessToJobObject(hJob, pi.hProcess);
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    auto entry = std::make_unique<WorkerEntry>();
    entry->status = {worker_id, model_label, port, true, false, log_path};
    entry->api_key = api_key;
    entry->process = pi.hProcess;
    entry->job = hJob;
    entry->log_file = hLog;

    {
        std::lock_guard<std::mutex> lk(mu_);
        workers_[worker_id] = std::move(entry);
    }
    return true;
#endif
}

bool TelaRuntime::stop_serve_worker(const std::string& worker_id) {
    std::unique_ptr<WorkerEntry> removed;
    {
        std::lock_guard<std::mutex> lk(mu_);
        auto it = workers_.find(worker_id);
        if (it == workers_.end()) return false;
        removed = std::move(it->second);
        workers_.erase(it);
    }
#ifdef _WIN32
    if (removed) {
        if (removed->process) {
            TerminateProcess(removed->process, 0);
            WaitForSingleObject(removed->process, 3000);
            CloseHandle(removed->process);
        }
        if (removed->job) CloseHandle(removed->job);
        if (removed->log_file != INVALID_HANDLE_VALUE) CloseHandle(removed->log_file);
    }
#endif
    return true;
}

void TelaRuntime::stop_all_workers() {
    std::vector<std::string> ids;
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (const auto& [k, _] : workers_) ids.push_back(k);
    }
    for (const auto& id : ids) stop_serve_worker(id);
}

std::vector<ServeWorkerStatus> TelaRuntime::list_workers() const {
    std::vector<ServeWorkerStatus> out;
    std::lock_guard<std::mutex> lk(mu_);
    for (const auto& [_, w] : workers_) {
        ServeWorkerStatus st = w->status;
#ifdef _WIN32
        DWORD code = 0;
        if (w->process && GetExitCodeProcess(w->process, &code)) {
            st.running = (code == STILL_ACTIVE);
        }
#endif
        if (st.running) {
            const HttpResponse hr = http_get("http://127.0.0.1:" + std::to_string(st.port) + "/health", {}, 1000);
            if (hr.ok()) {
                try {
                    const auto j = nlohmann::json::parse(hr.body);
                    st.ready = (j.value("status", "") == "ok" && j.value("ready", true));
                } catch (...) {
                }
            }
        }
        out.push_back(std::move(st));
    }
    return out;
}

std::optional<std::pair<ServeWorkerStatus, std::string>> TelaRuntime::find_ready_worker(const std::string& model_label) const {
    std::optional<std::pair<ServeWorkerStatus, std::string>> cand;
    {
        std::lock_guard<std::mutex> lk(mu_);
        for (const auto& [_, w] : workers_) {
            if (w->status.model_label != model_label) continue;
            ServeWorkerStatus st = w->status;
#ifdef _WIN32
            DWORD code = 0;
            if (w->process && GetExitCodeProcess(w->process, &code)) {
                st.running = (code == STILL_ACTIVE);
            }
#endif
            if (st.running) {
                cand = {st, w->api_key};
                break;
            }
        }
    }
    if (!cand.has_value()) return std::nullopt;
    const HttpResponse hr = http_get("http://127.0.0.1:" + std::to_string(cand->first.port) + "/health", {}, 1000);
    if (!hr.ok()) return std::nullopt;
    try {
        const auto j = nlohmann::json::parse(hr.body);
        if (j.value("status", "") == "ok" && j.value("ready", true)) {
            cand->first.ready = true;
            return cand;
        }
    } catch (...) {
    }
    return std::nullopt;
}

bool TelaRuntime::try_render_image_via_serve(
    const StudioShot& shot,
    const std::string& output_path,
    ProcessRunResult& out_res,
    std::string& out_worker_id) const {
    if (shot.mode != ShotMode::Image) return false;
    if (shot.image_model != "ideogram_4_6") return false;
    if (!shot.image_task.empty() && shot.image_task != "t2i") return false;
    if (!shot.lora_path.empty() || !shot.refs.empty() || shot.cfg_scale > 0.0 || !shot.sampler.empty()) return false;

    const auto worker = find_ready_worker("ideogram");
    if (!worker.has_value()) return false;

    const ServePayloadResult sp = build_serve_payload_safe(shot, false);
    if (!sp.ok) return false;

    const auto t0 = std::chrono::steady_clock::now();
    std::map<std::string, std::string> hdrs;
    if (!worker->second.empty()) {
        hdrs["Authorization"] = "Bearer " + worker->second;
    }
    const std::string url = "http://127.0.0.1:" + std::to_string(worker->first.port) + "/v1/images/generations";
    const HttpResponse hr = http_post_json(url, sp.payload, hdrs, 180000);
    if (!hr.ok()) return false;

    try {
        const auto j = nlohmann::json::parse(hr.body);
        if (!j.contains("data") || !j.at("data").is_array() || j.at("data").empty()) return false;
        const std::string b64 = j.at("data").at(0).value("b64_json", "");
        if (b64.empty()) return false;
        const std::vector<uint8_t> png = base64_decode(b64);
        if (png.size() < 64 || !write_binary_atomic(output_path, png.data(), png.size())) return false;

        const double wall_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        out_worker_id = worker->first.worker_id;
        out_res = ProcessRunResult{};
        out_res.exit_code = 0;
        out_res.wall_sec = wall_sec;
        out_res.perf.total_s = format_wall_sec_2(wall_sec) + "s";
        out_res.perf.raw_line = "[tela:serve] worker=" + out_worker_id + " total=" + out_res.perf.total_s;
        return true;
    } catch (...) {
        return false;
    }
}

bool TelaRuntime::try_render_video_via_serve(
    const StudioShot& shot,
    QualityTier tier,
    const std::vector<StudioAsset>& assets,
    const std::string& compiled_prompt,
    const std::string& output_path,
    ProcessRunResult& out_res,
    std::string& out_worker_id,
    const std::atomic<bool>* cancel_flag) const {
    if (tier != QualityTier::Draft) return false;
    if (shot.mode != ShotMode::T2VA && shot.mode != ShotMode::I2VA) return false;
    if (shot.last_frame_asset_id.has_value() && !shot.last_frame_asset_id->empty()) return false;
    if (!shot.refs.empty() || !shot.dials.empty()) return false;

    const auto worker = find_ready_worker("h3_fl2va");
    if (!worker.has_value()) return false;

    std::string input_ref_uri;
    if (shot.mode == ShotMode::I2VA) {
        if (!shot.first_frame_asset_id.has_value() || shot.first_frame_asset_id->empty()) return false;
        std::string ff_path;
        for (const auto& a : assets) {
            if (a.id == *shot.first_frame_asset_id) {
                ff_path = a.file_path;
                break;
            }
        }
        input_ref_uri = read_image_data_uri(ff_path);
        if (input_ref_uri.empty()) return false;
    }

    const auto [rw, rh] = compute_video_render_dims(shot, tier);
    const int frames = align_h3_frames(shot.frames);
    nlohmann::json opts = nlohmann::json::array({"cfg=1.0", "shift=12/3"});
    if (shot.spark) opts.push_back("spark=on");
    opts.push_back(shot.generate_audio ? "audio=generate" : "audio=none");

    // Never include pixel `upscaler` in serve payloads (prevents 20s 32B TE deload).
    nlohmann::json payload = {
        {"prompt", compiled_prompt.empty() ? shot.prompt : compiled_prompt},
        {"size", std::to_string(rw) + "x" + std::to_string(rh)},
        {"frames", frames},
        {"steps", 4},
        {"seed", shot.seed},
        {"options", std::move(opts)}
    };
    if (!input_ref_uri.empty()) {
        payload["input_reference"] = std::move(input_ref_uri);
    }

    std::map<std::string, std::string> hdrs;
    if (!worker->second.empty()) {
        hdrs["Authorization"] = "Bearer " + worker->second;
    }
    const std::string base = "http://127.0.0.1:" + std::to_string(worker->first.port);
    const auto t0 = std::chrono::steady_clock::now();
    const HttpResponse post_res = http_post_json(base + "/v1/videos", payload, hdrs, 15000);
    if (!post_res.ok()) return false;

    std::string vid_id;
    try {
        const auto pj = nlohmann::json::parse(post_res.body);
        vid_id = pj.value("id", "");
    } catch (...) {
        return false;
    }
    if (vid_id.empty()) return false;

    bool completed = false;
    for (int i = 0; i < 900; ++i) {
        if (cancel_flag && cancel_flag->load(std::memory_order_acquire)) {
            out_res.cancelled = true;
            return false;
        }
        const HttpResponse st_res = http_get(base + "/v1/videos/" + vid_id, hdrs, 5000);
        if (st_res.ok()) {
            try {
                const auto sj = nlohmann::json::parse(st_res.body);
                const std::string st = sj.value("status", "");
                if (st == "completed") {
                    completed = true;
                    break;
                }
                if (st == "failed" || st == "error" || st == "cancelled") {
                    return false;
                }
            } catch (...) {
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
    }
    if (!completed) return false;

    const HttpResponse dl = http_get(base + "/v1/videos/" + vid_id + "/content", hdrs, 30000);
    if (!dl.ok() || dl.body.size() < 256 || !write_binary_atomic(output_path, dl.body.data(), dl.body.size())) {
        return false;
    }

    const double wall_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    out_worker_id = worker->first.worker_id;
    out_res = ProcessRunResult{};
    out_res.exit_code = 0;
    out_res.wall_sec = wall_sec;
    out_res.perf.total_s = format_wall_sec_2(wall_sec) + "s";
    out_res.perf.raw_line = "[tela:serve] worker=" + out_worker_id + " total=" + out_res.perf.total_s;
    return true;
}

struct RenderJobQueue::PendingJob {
    RenderJobRecord record;
    std::vector<std::string> render_args;
    FastExecutor fast_executor;
    std::atomic<bool> cancel_flag{false};
};

RenderJobQueue::RenderJobQueue(TelaRuntime& runtime) : runtime_(runtime) {
    worker_ = std::thread([this]() { worker_loop(); });
}

RenderJobQueue::~RenderJobQueue() {
    {
        std::lock_guard<std::mutex> lk(mu_);
        stopping_ = true;
        for (const auto& j : all_jobs_) j->cancel_flag.store(true, std::memory_order_release);
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void RenderJobQueue::set_on_complete(CompletionCallback cb) {
    std::lock_guard<std::mutex> lk(mu_);
    on_complete_ = std::move(cb);
}

std::string RenderJobQueue::enqueue_cli_job(
    const std::string& shot_id,
    const std::string& label,
    QualityTier tier,
    const std::vector<std::string>& render_args,
    const std::string& output_path,
    const std::string& log_path,
    std::string input_fingerprint,
    FastExecutor fast_executor) {
    auto pj = std::make_shared<PendingJob>();
    pj->record.job_id = directcut::generate_uuid();
    pj->record.shot_id = shot_id;
    pj->record.label = label;
    pj->record.tier = tier;
    pj->record.status = JobStatus::Queued;
    pj->record.output_path = output_path;
    pj->record.log_path = log_path;
    pj->record.input_fingerprint = std::move(input_fingerprint);
    pj->render_args = render_args;
    pj->fast_executor = std::move(fast_executor);

    const std::string id = pj->record.job_id;
    {
        std::lock_guard<std::mutex> lk(mu_);
        queue_.push_back(pj);
        all_jobs_.push_back(pj);
    }
    cv_.notify_one();
    return id;
}

bool RenderJobQueue::cancel_job(const std::string& job_id) {
    std::lock_guard<std::mutex> lk(mu_);
    for (auto& j : all_jobs_) {
        if (j->record.job_id == job_id) {
            j->cancel_flag.store(true, std::memory_order_release);
            if (j->record.status == JobStatus::Queued) {
                j->record.status = JobStatus::Cancelled;
            }
            return true;
        }
    }
    return false;
}

std::optional<RenderJobRecord> RenderJobQueue::get_job(const std::string& job_id) const {
    std::lock_guard<std::mutex> lk(mu_);
    for (const auto& j : all_jobs_) {
        if (j->record.job_id == job_id) return j->record;
    }
    return std::nullopt;
}

std::vector<RenderJobRecord> RenderJobQueue::list_jobs() const {
    std::lock_guard<std::mutex> lk(mu_);
    std::vector<RenderJobRecord> out;
    out.reserve(all_jobs_.size());
    for (const auto& j : all_jobs_) out.push_back(j->record);
    return out;
}

void RenderJobQueue::wait_all() {
    std::unique_lock<std::mutex> lk(mu_);
    cv_.wait(lk, [&]() {
        for (const auto& j : all_jobs_) {
            if (j->record.status == JobStatus::Queued || j->record.status == JobStatus::Running) {
                return false;
            }
        }
        return true;
    });
}

void RenderJobQueue::worker_loop() {
    while (true) {
        std::shared_ptr<PendingJob> next;
        {
            std::unique_lock<std::mutex> lk(mu_);
            cv_.wait(lk, [&]() { return stopping_ || !queue_.empty(); });
            if (stopping_ && queue_.empty()) break;
            next = queue_.front();
            queue_.erase(queue_.begin());
            if (next->record.status == JobStatus::Cancelled || next->cancel_flag.load()) {
                next->record.status = JobStatus::Cancelled;
                cv_.notify_all();
                continue;
            }
            next->record.status = JobStatus::Running;
        }

        ProcessRunResult rr;
        bool fast_ok = false;
        if (next->fast_executor) {
            try {
                fast_ok = next->fast_executor(rr, &next->cancel_flag);
            } catch (...) {
                fast_ok = false;
            }
        }
        if (!fast_ok && !next->cancel_flag.load(std::memory_order_acquire)) {
            rr = runtime_.run_render_cli(next->render_args, next->record.log_path, 480, &next->cancel_flag);
        }
        RenderJobRecord snapshot;
        CompletionCallback cb;
        JobStatus final_status = JobStatus::Failed;
        std::string final_err;
        if (rr.cancelled) {
            final_status = JobStatus::Cancelled;
        } else if (rr.exit_code == 0 && fs::exists(directcut::utf8_to_path(next->record.output_path))) {
            final_status = JobStatus::Completed;
        } else {
            final_status = JobStatus::Failed;
            final_err = rr.error.empty() ? ("tela exited with code " + std::to_string(rr.exit_code)) : rr.error;
        }
        {
            std::lock_guard<std::mutex> lk(mu_);
            next->record.wall_sec = rr.wall_sec;
            next->record.perf = rr.perf;
            next->record.error = final_err;
            // Populate snapshot with intended final status for callback before waking wait_all()
            snapshot = next->record;
            snapshot.status = final_status;
            cb = on_complete_;
        }
        if (cb) {
            try { cb(snapshot); } catch (...) {}
        }
        {
            std::lock_guard<std::mutex> lk(mu_);
            next->record.status = final_status;
        }
        cv_.notify_all();
    }
}

} // namespace directstudio
