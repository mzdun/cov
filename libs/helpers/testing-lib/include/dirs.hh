// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>

// Directories of the build under test. They come from CMake and not from the
// location of the test binary, so the tests can be placed anywhere inside the
// build directory.
namespace testing::dirs {
	std::filesystem::path const& source();
	std::filesystem::path const& build();
	std::filesystem::path const& share();
	std::filesystem::path const& locale();
	std::filesystem::path const& mocks();
}  // namespace testing::dirs
