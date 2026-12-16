// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#include "directstudio/kitty_preview.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <fstream>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "directcut/room_io.hpp"
#include "directstudio/tela_runtime.hpp"

namespace fs = std::filesystem;

namespace directstudio {

namespace {

std::string lower_ascii(std::string s) {
    for (char& c : s) {
        if (static_cast<unsigned char>(c) < 0x80) {
            c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        }
    }
    return s;
}

bool env_non_empty(const char* name) {
#ifdef _WIN32
    if (!name) return false;
    const int wn = MultiByteToWideChar(CP_UTF8, 0, name, -1, nullptr, 0);
    if (wn <= 1) return false;
    std::wstring wname(static_cast<size_t>(wn), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, name, -1, wname.data(), wn);
    return GetEnvironmentVariableW(wname.c_str(), nullptr, 0) > 0;
#else
    const char* v = std::getenv(name);
    return v != nullptr && *v != '\0';
#endif
}

std::string read_env_lower(const char* name) {
#ifdef _WIN32
    if (!name) return {};
    const int wn = MultiByteToWideChar(CP_UTF8, 0, name, -1, nullptr, 0);
    if (wn <= 1) return {};
    std::wstring wname(static_cast<size_t>(wn), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, name, -1, wname.data(), wn);
    const DWORD len = GetEnvironmentVariableW(wname.c_str(), nullptr, 0);
    if (len == 0) return {};
    std::wstring wval(static_cast<size_t>(len), L'\0');
    const DWORD got = GetEnvironmentVariableW(wname.c_str(), wval.data(), len);
    if (got == 0) return {};
    wval.resize(got);
    const int n = WideCharToMultiByte(CP_UTF8, 0, wval.data(), static_cast<int>(wval.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string out(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wval.data(), static_cast<int>(wval.size()), out.data(), n, nullptr, nullptr);
    return lower_ascii(out);
#else
    const char* v = std::getenv(name);
    return v ? lower_ascii(std::string(v)) : std::string{};
#endif
}

std::string trim_ws(std::string_view sv) {
    size_t b = 0;
    while (b < sv.size() && (sv[b] == ' ' || sv[b] == '\t' || sv[b] == '\r' || sv[b] == '\n')) ++b;
    size_t e = sv.size();
    while (e > b && (sv[e - 1] == ' ' || sv[e - 1] == '\t' || sv[e - 1] == '\r' || sv[e - 1] == '\n')) --e;
    return std::string(sv.substr(b, e - b));
}

std::vector<uint8_t> read_binary_file(const fs::path& p) {
    std::ifstream ifs(p, std::ios::binary | std::ios::ate);
    if (!ifs.is_open()) return {};
    const auto sz = ifs.tellg();
    if (sz <= 0) return {};
    std::vector<uint8_t> buf(static_cast<size_t>(sz));
    ifs.seekg(0, std::ios::beg);
    ifs.read(reinterpret_cast<char*>(buf.data()), sz);
    return buf;
}

} // namespace

std::string base64_encode(const std::vector<uint8_t>& bytes) {
    static constexpr char kTab[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    for (size_t i = 0; i < bytes.size(); i += 3) {
        const uint32_t b0 = bytes[i];
        const uint32_t b1 = (i + 1 < bytes.size()) ? bytes[i + 1] : 0u;
        const uint32_t b2 = (i + 2 < bytes.size()) ? bytes[i + 2] : 0u;
        const uint32_t n = (b0 << 16) | (b1 << 8) | b2;
        out.push_back(kTab[(n >> 18) & 0x3F]);
        out.push_back(kTab[(n >> 12) & 0x3F]);
        out.push_back((i + 1 < bytes.size()) ? kTab[(n >> 6) & 0x3F] : '=');
        out.push_back((i + 2 < bytes.size()) ? kTab[n & 0x3F] : '=');
    }
    return out;
}

std::vector<uint8_t> base64_decode(std::string_view text) {
    static const std::array<int, 256> kDec = []() {
        std::array<int, 256> t{};
        t.fill(-1);
        const char* chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; ++i) t[static_cast<unsigned char>(chars[i])] = i;
        return t;
    }();
    std::vector<uint8_t> out;
    out.reserve((text.size() * 3) / 4);
    uint32_t val = 0;
    int valb = -8;
    for (unsigned char c : text) {
        if (c == '=' || c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            if (c == '=') break;
            continue;
        }
        const int d = kDec[c];
        if (d == -1) continue;
        val = (val << 6) + static_cast<uint32_t>(d);
        valb += 6;
        if (valb >= 0) {
            out.push_back(static_cast<uint8_t>((val >> valb) & 0xFF));
            valb -= 8;
        }
    }
    return out;
}

KittyEncodeResult encode_png_to_kitty_graphics(
    const std::vector<uint8_t>& png_bytes,
    const KittyPreviewOptions& opts) {
    KittyEncodeResult res;
    if (png_bytes.empty()) {
        res.error = "Empty PNG input";
        return res;
    }

    const std::string b64 = base64_encode(png_bytes);
    res.raw_png_bytes = png_bytes.size();

    constexpr size_t kChunkSize = 4096;
    const size_t total = b64.size();
    res.sequence.reserve(total + 512);

    std::string first_hdr = "a=T,f=100";
    if (opts.quiet) first_hdr += ",q=2";
    if (opts.cols > 0) first_hdr += ",c=" + std::to_string(opts.cols);
    if (opts.rows > 0) first_hdr += ",r=" + std::to_string(opts.rows);

    size_t offset = 0;
    int chunks = 0;
    while (offset < total) {
        const size_t len = std::min(kChunkSize, total - offset);
        const bool more = (offset + len) < total;
        res.sequence.append("\x1b_G");
        if (chunks == 0) {
            res.sequence.append(first_hdr);
            res.sequence.append(more ? ",m=1;" : ",m=0;");
        } else {
            res.sequence.append(more ? "m=1;" : "m=0;");
        }
        res.sequence.append(b64.data() + offset, len);
        res.sequence.append("\x1b\\");
        offset += len;
        ++chunks;
    }

    res.chunk_count = chunks;
    res.ok = (chunks > 0);
    return res;
}

KittyEncodeResult encode_file_to_kitty_graphics(
    const std::string& media_path,
    const KittyPreviewOptions& opts) {
    KittyEncodeResult res;
    const fs::path src = directcut::utf8_to_path(media_path);
    std::error_code ec;
    if (media_path.empty() || !fs::exists(src, ec)) {
        res.error = "Media file does not exist: " + media_path;
        return res;
    }

    const std::string ext = lower_ascii(directcut::path_to_utf8(src.extension()));
    const bool is_png = (ext == ".png");
    const bool needs_resample = !is_png || opts.max_width > 0 || std::abs(opts.scale - 1.0) > 0.01;

    if (!needs_resample) {
        const auto bytes = read_binary_file(src);
        if (!bytes.empty()) {
            return encode_png_to_kitty_graphics(bytes, opts);
        }
    }

    const fs::path tmp_png = fs::temp_directory_path(ec) / ("ds_kitty_" + directcut::generate_uuid().substr(0, 8) + ".png");
    std::vector<std::string> fargs = {"-y", "-i", media_path, "-vframes", "1"};
    std::string vf;
    if (opts.max_width > 0) {
        vf = "scale='min(" + std::to_string(opts.max_width) + ",iw)':-2";
    } else if (std::abs(opts.scale - 1.0) > 0.01) {
        const double sc = std::clamp(opts.scale, 0.25, 4.0);
        vf = "scale=trunc(iw*" + std::to_string(sc) + "/2)*2:-2";
    }
    if (!vf.empty()) {
        fargs.insert(fargs.end(), {"-vf", vf});
    }
    fargs.push_back(directcut::path_to_utf8(tmp_png));

    const ProcessRunResult fr = run_external_process(resolve_ffmpeg_executable(), fargs, {}, {}, 30, nullptr);
    if (fr.exit_code == 0 && fs::exists(tmp_png, ec)) {
        const auto bytes = read_binary_file(tmp_png);
        fs::remove(tmp_png, ec);
        if (!bytes.empty()) {
            return encode_png_to_kitty_graphics(bytes, opts);
        }
    }
    fs::remove(tmp_png, ec);

    if (is_png) {
        const auto bytes = read_binary_file(src);
        if (!bytes.empty()) {
            return encode_png_to_kitty_graphics(bytes, opts);
        }
    }
    res.error = "Failed converting media to PNG for Kitty preview: " + fr.output;
    return res;
}

bool detect_kitty_terminal_support() {
    if (env_non_empty("KITTY_WINDOW_ID") || env_non_empty("WEZTERM_PANE") || env_non_empty("GHOSTTY_RESOURCES_DIR")) {
        return true;
    }
    const std::string term = read_env_lower("TERM");
    if (term.find("kitty") != std::string::npos || term.find("ghostty") != std::string::npos || term.find("wezterm") != std::string::npos) {
        return true;
    }
    const std::string prog = read_env_lower("TERM_PROGRAM");
    if (prog.find("wezterm") != std::string::npos || prog.find("ghostty") != std::string::npos) {
        return true;
    }
    const std::string proto = read_env_lower("TELA_PREVIEW_PROTO");
    return proto == "kitty";
}

std::string strip_kitty_and_ansi(std::string_view raw) {
    std::string out;
    out.reserve(raw.size());
    size_t i = 0;
    while (i < raw.size()) {
        if (raw[i] == '\x1b') {
            if (i + 2 < raw.size() && raw[i + 1] == '_' && raw[i + 2] == 'G') {
                const size_t end = raw.find("\x1b\\", i + 3);
                if (end != std::string_view::npos) {
                    i = end + 2;
                    continue;
                }
            }
            if (i + 1 < raw.size() && raw[i + 1] == '[') {
                size_t j = i + 2;
                while (j < raw.size() && ((raw[j] >= '0' && raw[j] <= '9') || raw[j] == ';' || raw[j] == '?')) {
                    ++j;
                }
                if (j < raw.size() && ((raw[j] >= 'A' && raw[j] <= 'Z') || (raw[j] >= 'a' && raw[j] <= 'z'))) {
                    i = j + 1;
                    continue;
                }
            }
        }
        out.push_back(raw[i]);
        ++i;
    }
    return out;
}

KittyStreamParser::KittyStreamParser(std::string proto) {
    reset(std::move(proto));
}

void KittyStreamParser::reset(std::string proto) {
    snap_ = LivePreviewSnapshot{};
    snap_.proto = proto.empty() ? "kitty" : std::move(proto);
    stream_buf_.clear();
    pending_b64_.clear();
    pending_format_ = 100;
    hud_line_buf_.clear();
}

LivePreviewSnapshot KittyStreamParser::snapshot() const {
    return snap_;
}

void KittyStreamParser::handle_kitty_apc(std::string_view body) {
    const size_t sc = body.find(';');
    const std::string_view hdr = (sc == std::string_view::npos) ? std::string_view{} : body.substr(0, sc);
    const std::string_view payload = (sc == std::string_view::npos) ? body : body.substr(sc + 1);

    int more = 0;
    if (!hdr.empty()) {
        size_t pos = 0;
        while (pos < hdr.size()) {
            size_t comma = hdr.find(',', pos);
            if (comma == std::string_view::npos) comma = hdr.size();
            const std::string_view kv = hdr.substr(pos, comma - pos);
            const size_t eq = kv.find('=');
            if (eq != std::string_view::npos) {
                const std::string_view k = kv.substr(0, eq);
                const std::string_view v = kv.substr(eq + 1);
                if (k == "m") {
                    more = (v == "1") ? 1 : 0;
                } else if (k == "f") {
                    try {
                        pending_format_ = std::stoi(std::string(v));
                    } catch (...) {
                        pending_format_ = 100;
                    }
                }
            }
            pos = comma + 1;
        }
    }

    pending_b64_.append(payload);
    if (more == 0) {
        if (!pending_b64_.empty() && pending_format_ == 100) {
            snap_.frame_data_url = "data:image/png;base64," + pending_b64_;
            ++snap_.kitty_frame_count;
            snap_.proto = "kitty";
        }
        pending_b64_.clear();
        pending_format_ = 100;
    }
}

void KittyStreamParser::handle_hud_text(std::string_view text) {
    const std::string clean = strip_kitty_and_ansi(text);
    for (char c : clean) {
        if (c == '\r' || c == '\n') {
            const std::string line = trim_ws(hud_line_buf_);
            hud_line_buf_.clear();
            if (line.empty()) continue;
            const std::string low = lower_ascii(line);
            if (low.find("loading") != std::string::npos) {
                snap_.stage = "loading";
                snap_.step_text = line;
            } else if (low.find("encode") != std::string::npos) {
                snap_.stage = "encode";
                snap_.step_text = line;
            } else if (low.find("sample") != std::string::npos || low.find("dit") != std::string::npos || low.find("step ") != std::string::npos) {
                snap_.stage = "sample";
                snap_.step_text = line;
            } else if (low.find("decode") != std::string::npos || low.find("vae") != std::string::npos) {
                snap_.stage = "decode";
                snap_.step_text = line;
            } else if (low.find("vram") != std::string::npos) {
                snap_.vram_text = line;
            } else if (low.find("compute") != std::string::npos || low.find("tops") != std::string::npos) {
                snap_.compute_text = line;
            } else if (low.find("[tela:perf]") != std::string::npos) {
                snap_.stage = "done";
                snap_.step_text = line;
            }
        } else {
            hud_line_buf_.push_back(c);
        }
    }
}

void KittyStreamParser::feed(std::string_view chunk) {
    if (chunk.empty()) return;
    stream_buf_.append(chunk);

    while (!stream_buf_.empty()) {
        const size_t apc_start = stream_buf_.find("\x1b_G");
        if (apc_start == std::string::npos) {
            // Retain trailing "\x1b" or "\x1b_" if split across pipe read boundary
            size_t safe_len = stream_buf_.size();
            if (safe_len >= 2 && stream_buf_[safe_len - 2] == '\x1b' && stream_buf_[safe_len - 1] == '_') {
                safe_len -= 2;
            } else if (safe_len >= 1 && stream_buf_[safe_len - 1] == '\x1b') {
                safe_len -= 1;
            }
            if (safe_len > 0) {
                handle_hud_text(std::string_view(stream_buf_).substr(0, safe_len));
                stream_buf_.erase(0, safe_len);
            }
            break;
        }
        if (apc_start > 0) {
            handle_hud_text(std::string_view(stream_buf_).substr(0, apc_start));
            stream_buf_.erase(0, apc_start);
        }
        const size_t apc_end = stream_buf_.find("\x1b\\", 3);
        if (apc_end == std::string::npos) {
            break; // wait for next pipe read
        }
        handle_kitty_apc(std::string_view(stream_buf_).substr(3, apc_end - 3));
        stream_buf_.erase(0, apc_end + 2);
    }
}

} // namespace directstudio
