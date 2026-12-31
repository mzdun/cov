// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/strings.hh>
#include <cov/io/types.hh>
#include <cov/io/v1/files.hh>
#include <cov/repository.hh>
#include <utility>
#include <vector>

namespace cov::io::v1::handlers {
	ref_ptr<counted> files::load(uint32_t, uint32_t, git::oid_view oid, read_stream& in, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);
		v1::files header{};
		if (!in.load(header)) {
			return {};
		}

		if (!io::header_valid(header)) {
			return {};
		}

		if (!in.skip((header.strings.offset * sizeof(uint32_t)) - sizeof(header))) {
			return {};
		}
		strings_view strings{};
		if (!strings.load_from(in, header.strings)) {
			return {};
		}

		if (!in.skip((header.entries.offset - (header.strings.offset + header.strings.size)) * sizeof(uint32_t))) {
			return {};
		}

		cov::files::builder builder{};
		std::vector<std::byte> buffer{};

		static const git::oid zero_id{};

		auto const entry_size = header.entries.size * sizeof(uint32_t);
		for (uint32_t index = 0; index < header.entries.count; ++index) {
			if (!in.load(buffer, entry_size)) {
				return {};
			}
			auto const& entry_v0 = *reinterpret_cast<v1::files::basic const*>(buffer.data());

			if (!strings.is_valid(entry_v0.path)) {
				return {};
			}

			if (entry_size < sizeof(v1::files::ext)) {
				builder.add(
				    strings.at(entry_v0.path),
				    {entry_v0.lines_total, entry_v0.lines.summary, io::v1::stats::init(), io::v1::stats::init()},
				    entry_v0.contents.sha1(), entry_v0.lines.details.sha1(), zero_id, zero_id);
			} else {
				auto const& entry_v1 = *reinterpret_cast<v1::files::ext const*>(buffer.data());
				builder.add(strings.at(entry_v1.path),
				            {entry_v1.lines_total, entry_v1.lines.summary, entry_v1.functions.summary,
				             entry_v1.branches.summary},
				            entry_v1.contents.sha1(), entry_v1.lines.details.sha1(), entry_v1.functions.details.sha1(),
				            entry_v1.branches.details.sha1());
			}
		}

		ec.clear();
		return builder.extract(oid);
	}

}  // namespace cov::io::v1::handlers
