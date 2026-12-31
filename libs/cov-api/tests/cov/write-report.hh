// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/git2/oid.hh>
#include <cov/io/types.hh>
#include <cov/report.hh>
#include <string_view>

namespace cov::testing {
	// Nothing was hit like this, but the hits cannot be missing
	inline git::oid any_hits() { return git::oid::from("91ec54e2634abb436583b0e27ceda44c9ae5820c"); }

	struct report_info {
		git::oid parent{};
		ref_ptr<commit_info> commit{};
		// Without it, there is no build in the report
		git::oid files_id{};
		sys_seconds added{};
		std::string_view props{};
		io::v1::coverage_stats stats{};
	};

	// Writes the commit, the build and the report. Database is anything with
	// write(id, object)
	template <typename Database>
	bool write_report(Database& db, git::oid& report_id, report_info const& info) {
		git::oid git_id{};
		if (!db.write(git_id, info.commit)) return false;

		cov::report::builder builds{};
		if (!info.files_id.is_zero()) {
			git::oid build_id{};
			auto const props = cov::report::builder::normalize(info.props);
			if (!db.write(build_id, cov::build::create({.git_id = git_id,
			                                            .files_id = info.files_id,
			                                            .hits = any_hits(),
			                                            .collect_time_utc = info.added,
			                                            .props_json = props,
			                                            .stats = info.stats})))
				return false;
			builds.add_nfo({.build_id = build_id,
			                .files_id = info.files_id,
			                .hits = any_hits(),
			                .props = props,
			                .stats = info.stats});
		}

		return db.write(
		    report_id,
		    cov::report::create(
		        {.parent_id = info.parent, .git_id = git_id, .add_time_utc = info.added, .stats = info.stats},
		        builds.release()));
	}
}  // namespace cov::testing
