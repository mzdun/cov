// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <fmt/format.h>
#include <cov/app/path.hh>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

namespace cov::app::collect::testing {
	// Fresh directory under the system temp dir; removed with all its
	// contents when the object goes out of scope.
	class temp_dir {
	public:
		explicit temp_dir(std::string_view name) {
			std::error_code ec{};
			auto const base = std::filesystem::temp_directory_path(ec) / "cov-collect-api-tests";
			root_ = base / make_u8path(name);
			std::filesystem::remove_all(root_, ec);
			std::filesystem::create_directories(root_, ec);
			root_ = std::filesystem::weakly_canonical(root_, ec);
		}

		~temp_dir() {
			std::error_code ignore{};
			std::filesystem::remove_all(root_, ignore);
		}

		temp_dir(temp_dir const&) = delete;
		temp_dir& operator=(temp_dir const&) = delete;

		std::filesystem::path const& root() const noexcept { return root_; }
		std::filesystem::path operator/(std::string_view rel) const { return root_ / make_u8path(rel); }

		// creates the file (and its parent directories) at `rel`
		std::filesystem::path write(std::string_view rel, std::string_view contents = {}) const {
			auto const path = *this / rel;
			std::error_code ec{};
			std::filesystem::create_directories(path.parent_path(), ec);
			std::ofstream{path, std::ios::binary}.write(contents.data(), static_cast<std::streamsize>(contents.size()));
			return path;
		}

		void mkdir(std::string_view rel) const {
			std::error_code ec{};
			std::filesystem::create_directories(*this / rel, ec);
		}

	private:
		std::filesystem::path root_{};
	};

	// native, preferred-separator string, as the collectors produce them
	inline std::string native(std::filesystem::path const& path) { return get_u8path(path); }
}  // namespace cov::app::collect::testing
