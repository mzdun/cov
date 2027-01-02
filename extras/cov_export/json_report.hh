// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/report_range.hh>
#include <cov/repository.hh>
#include <filesystem>
#include <json/json.hpp>
#include <string>
#include <system_error>
#include <vector>

namespace cov::app::report_export {
	// Writes each of the builds as a separate report (see report-schema.json)
	// and a list of them (see builds-schema.json)
	class json_report {
	public:
		json_report(std::filesystem::path const& index, cov::repository const& repo) : index_{index}, repo_{repo} {}

		// Finds the builds to write; anything without a commit, e.g. a list of
		// files, is a wrong_object_type
		void initialize(report_range const& range, std::error_code& ec);

		// All the builds and the index, which needs to be the last one
		size_t size() const noexcept { return builds_.size() + 1; }
		std::filesystem::path filename(size_t position) const;
		void write(size_t position, std::error_code& ec);

	private:
		struct build_info {
			git::oid id{};
			std::string props{};
			std::string digest{};
		};

		json::node git_node() const;
		json::node index_node() const;
		json::node build_node(build_info const& info, std::error_code& ec) const;

		std::filesystem::path index_;
		cov::repository const& repo_;
		std::string branch_{};
		git::oid commit_{};
		std::vector<build_info> builds_{};
	};
}  // namespace cov::app::report_export
