// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/report.hh>
#include <cov/repository.hh>
#include <string>
#include <system_error>
#include <vector>

namespace cov {
	// The set of builds of an existing report, to be written as its replacement.
	// Everything is in the new format: if the report is an old one, its commit
	// and all the builds taken from it are written again.
	class report_update {
	public:
		report_update(ref_ptr<report> const& current, repository& repo) : current_{current}, repo_{&repo} {}

		// The commit and branch of the report; a build with any other does not
		// belong here
		git::oid git_id(std::error_code& ec);

		// Takes a build over from the current report
		void keep(report::build const& build, std::error_code& ec);
		void add(report::builder::info const& build);

		// The id of the new report. The path of the file is set only for
		// errc::different_contents
		git::oid write(sys_seconds update_time_utc, std::error_code& ec, std::string* mismatched = nullptr);

		size_t file_count() const noexcept { return file_count_; }

	private:
		report::builder::info rewrite(report::build const& build, std::error_code& ec);

		ref_ptr<report> current_;
		repository* repo_;
		git::oid git_id_{};
		std::vector<report::builder::info> builds_{};
		size_t file_count_{};
	};
}  // namespace cov
