// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <string>
#include <string_view>

namespace cov {
	bool is_utf8(std::string_view text) noexcept;

	// Encoding is a name from a git commit; if it is empty, or is not known,
	// the text is taken for UTF-8. The result is always a valid UTF-8, with
	// U+FFFD in place of anything, which could not be read.
	std::string to_utf8(std::string_view text, std::string_view encoding);
}  // namespace cov
