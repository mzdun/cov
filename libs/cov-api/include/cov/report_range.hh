// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/build_filter.hh>
#include <cov/format.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <cov/revparse.hh>
#include <memory>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace cov {
	// Files of a report, a build or a list of files; null, if they cannot be read
	ref_ptr<files> files_from(git::oid_view id, repository const& repo);

	// What is shown and what it is compared with. A single report is a range
	// starting at its parent. A build, or a list of files, has nothing to be
	// compared with.
	struct report_range {
		revs range{};
		// Only after select(): both ends of the range with only the selected
		// builds. There is nothing to compare with, if the older one is null
		ref_ptr<report> newer{};
		ref_ptr<report> older{};

		// Leaves newer as null without an error, if there are no such builds in it
		void select(build_filter const& filter, repository const& repo, std::error_code& ec);
		// Properties of all the builds in the newer report, each in a new line
		std::string list_builds(repository const& repo) const;

		std::vector<file_stats> diff(repository const& repo, std::error_code& ec) const;
		ref_ptr<files> newer_files(repository const& repo) const;
		ref_ptr<files> older_files(repository const& repo) const;
		std::unique_ptr<placeholder::object_facade> present_newer(repository const& repo) const;

	private:
		std::optional<git::oid> older_id(repository const& repo) const;
	};
}  // namespace cov
