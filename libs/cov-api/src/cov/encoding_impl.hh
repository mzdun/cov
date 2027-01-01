// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace cov::platform {
	// nullopt, if the encoding is not known
	std::optional<std::string> to_utf8(std::string_view text, std::string const& encoding);
}  // namespace cov::platform
