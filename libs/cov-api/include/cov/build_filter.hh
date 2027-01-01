// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/report.hh>
#include <cov/repository.hh>
#include <map>
#include <span>
#include <string>
#include <system_error>
#include <vector>

namespace cov {
	// Builds having all of the properties, each written as "<name>=<value>", the
	// same as for report::builder::properties
	class build_filter {
	public:
		// What to do with a name used more than once, with different values
		enum class repeated {
			any,  // the build needs to have one of the values
			all,  // as no build has two values, nothing will match
		};

		build_filter(std::span<std::string const> props, repeated policy);

		bool matches(report::build const& build) const;

		// For showing only: a copy of the report with nothing but the matching
		// builds and with the stats of those builds. It keeps the oid of the
		// report, but must not be written. The result is null without an error,
		// if there are no such builds
		ref_ptr<report> select(ref_ptr<report> const& from, repository const& repo, std::error_code& ec) const;

	private:
		std::map<std::string, std::vector<report::property>> expected_{};
		repeated policy_;
	};
}  // namespace cov
