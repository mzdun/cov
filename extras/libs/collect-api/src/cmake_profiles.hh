// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

namespace cov::app::cmake {
	std::optional<std::string> get_binary_dir(std::filesystem::path const& source_dir, std::string_view config_preset);
}  // namespace cov::app::cmake
