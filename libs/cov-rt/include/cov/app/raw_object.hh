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
	// the blobs; the id can be abbreviated. With ":path" after that, this is the
	// coverage of a file.
	//
	// If the type is not empty and the object is of another type, follows the
	// references from the object to get to the right one. The result is still of
	// another type, if it cannot be reached from there, or if it is stored in the
	// old format. The ambiguous_build error means each of the builds leads to
	// something else.
	std::optional<raw_object> find_raw_object(cov::repository const& repo,
	                                          std::string_view name,
	                                          std::string_view type,
	                                          std::error_code& ec);

	// Writes the contents byte by byte, also on Windows
	bool write_raw_object(raw_object const& object, FILE* out);
}  // namespace cov::app
