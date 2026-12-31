// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/strings.hh>
#include <cov/io/types.hh>
#include <cov/io/v1/build.hh>

namespace cov::io::v1::handlers {
	ref_ptr<counted> build::load(uint32_t, uint32_t, git::oid_view id, read_stream& in, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);
		v1::build build{};
		if (!in.load(build)) {
			return {};
		}
		if (build.strings.offset < (sizeof(build) / sizeof(uint32_t))) {
			return {};
		}

		if (!in.skip((build.strings.offset * sizeof(uint32_t)) - sizeof(build))) {
			return {};
		}
		strings_view strings{};
		if (!strings.load_from(in, build.strings)) {
			return {};
		}

		if (!strings.is_valid(build.propset)) {
			return {};
		}
		auto propset = strings.at(build.propset);

		ec.clear();
		return cov::build::create(id, {
		                                  .files_id = git::oid{build.file_list.sha1()},
		                                  .collect_time_utc = build.added.to_seconds(),
		                                  .props_json = propset,
		                                  .stats = build.stats,
		                              });
	}

}  // namespace cov::io::v1::handlers
