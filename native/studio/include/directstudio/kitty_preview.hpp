// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace directstudio {

struct KittyPreviewOptions {
    int cols = 0;       // Terminal column span (0 = auto)
    int rows = 0;       // Terminal row span (0 = auto)
    double scale = 1.0; // Output pixel scale factor when encoding via FFmpeg
    int max_width = 0;  // Optional max width cap in pixels (0 = original)
    bool quiet = true;  // Emit q=2 to suppress terminal response noise
};

struct KittyEncodeResult {
    bool ok = false;
    std::string sequence;
    size_t raw_png_bytes = 0;
    int chunk_count = 0;
    std::string error;
};

struct LivePreviewSnapshot {
    bool active = false;
    std::string stage;
    std::string step_text;
    std::string vram_text;
    std::string compute_text;
    std::string proto = "kitty";
    int kitty_frame_count = 0;
    std::string frame_data_url;
};

/// Base64 encodes raw bytes cleanly without line breaks.
std::string base64_encode(const std::vector<uint8_t>& bytes);

/// Base64 decodes standard base64 text (ignoring ASCII whitespace).
std::vector<uint8_t> base64_decode(std::string_view text);

/// Encodes raw PNG bytes into chunked Kitty Terminal Graphics Protocol (`\x1b_G...;\x1b\\`).
KittyEncodeResult encode_png_to_kitty_graphics(
    const std::vector<uint8_t>& png_bytes,
    const KittyPreviewOptions& opts = {});

/// Encodes a local image or video frame into Kitty Graphics Protocol escape sequence.
KittyEncodeResult encode_file_to_kitty_graphics(
    const std::string& media_path,
    const KittyPreviewOptions& opts = {});

/// Detects whether current terminal environment advertises Kitty Graphics Protocol support.
bool detect_kitty_terminal_support();

/// Strips Kitty Graphics APC sequences and ANSI CSI escape codes for clean logs.
std::string strip_kitty_and_ansi(std::string_view raw);

/// Incremental stream parser for Tela `--preview` + Kitty Graphics Protocol output.
class KittyStreamParser {
public:
    explicit KittyStreamParser(std::string proto = "kitty");

    void reset(std::string proto = "kitty");
    void feed(std::string_view chunk);
    LivePreviewSnapshot snapshot() const;

private:
    void handle_kitty_apc(std::string_view body);
    void handle_hud_text(std::string_view text);

    LivePreviewSnapshot snap_;
    std::string stream_buf_;
    std::string pending_b64_;
    int pending_format_ = 100;
    std::string hud_line_buf_;
};

} // namespace directstudio
