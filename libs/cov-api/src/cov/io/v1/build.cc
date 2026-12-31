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
		return cov::build::create(id, build.file_list.sha1(), build.added.to_seconds(), propset, build.stats);
	}

	bool build::store(ref_ptr<counted> const& value, write_stream& out) const {
		auto const obj = as_a<cov::build>(static_cast<object const*>(value.get()));
		if (!obj) return false;
		auto stg = [obj] {
			strings_builder strings{};
			strings.insert(obj->props_json());
			return strings.build();
		}();

		auto const locate = [&, size = stg.size()](std::string_view value) {
			auto const offset = stg.locate_or(value, size + 1);
			auto const offset32 = static_cast<uint32_t>(offset);
			if (offset != offset32) throw false;
			return static_cast<io::str>(offset32);
		};

		auto const time_stamp = [](sys_seconds time) {
			timestamp ts{};
			ts = time;
			return ts;
		};

		auto const* files_id = obj->files_id();

		v1::build report{
		    .strings = stg.after<v1::build>(),
		    .file_list = files_id ? files_id->id : git::oid{}.id,
		    .added = time_stamp(obj->collect_time_utc()),
		    .propset = locate(obj->props_json()),
		    .stats = obj->stats(),
		};

		if (!out.store(report)) return false;
		if (!out.store({stg.data(), stg.size()})) return false;

		return true;
	}
}  // namespace cov::io::v1::handlers
