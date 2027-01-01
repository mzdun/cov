// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/repository.hh>
#include <cstdio>
#include <optional>
#include <string_view>
#include <system_error>

namespace cov::app {
	// Takes anything, which can be a revision, or an id of any object, including
	// the blobs; the id can be abbreviated
	std::optional<raw_object> find_raw_object(cov::repository const& repo, std::string_view name, std::error_code& ec);

	// Writes the contents byte by byte, also on Windows
	bool write_raw_object(raw_object const& object, FILE* out);
}  // namespace cov::app
