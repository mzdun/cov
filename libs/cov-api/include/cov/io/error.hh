// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include <system_error>

namespace cov::io {
	enum class errc : int {
		bad_syntax = 1,
		unknown_magic,
		unsupported_version,
		unknown_type,
	};

	std::error_category const& category();

	inline std::error_code make_error_code(errc git_error) {
		return std::error_code(static_cast<int>(git_error), cov::io::category());
	}
	inline std::error_condition make_error_condition(errc git_error) {
		return std::error_condition(static_cast<int>(git_error), cov::io::category());
	}
}  // namespace cov::io

namespace std {
	template <>
	struct is_error_condition_enum<cov::io::errc> : public std::true_type {};
}  // namespace std
