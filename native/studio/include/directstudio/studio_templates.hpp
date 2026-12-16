// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

#pragma once

#include <optional>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "directstudio/studio_types.hpp"

namespace directstudio {

struct StudioTemplateInfo {
    std::string id;
    std::string name;
    std::string category;     // short-drama | comic-drama | music-mv | commercial | motion-ref | ab-test
    std::string aspect_ratio; // 9:16 | 16:9
    std::string resolution;   // 544p | 768p
    int shot_count = 0;
    std::string description;
    std::vector<std::string> tags;
};

nlohmann::json to_json(const StudioTemplateInfo& info);

/// Lists all 6 built-in local Tela production templates.
std::vector<StudioTemplateInfo> list_studio_templates();

/// Instantiates a fresh StudioProject from a built-in template ID.
std::optional<StudioProject> instantiate_studio_template(
    const std::string& template_id,
    const std::string& project_name = {});

} // namespace directstudio
