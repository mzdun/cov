// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/strings.hh>
#include <cov/io/types.hh>
#include <cov/io/v1/function_coverage.hh>
#include <utility>
#include <vector>

namespace cov::io::v1::handlers {
	namespace {
		// v1 files count the lines from 0 and cannot tell the first line from
		// a missing one. The start is always there, so an end on the first
		// line, before the line with the start, is a missing one.
		bool end_is_missing(v1::function_coverage::entry const& entry) {
			return entry.end.line == 0 && entry.start.line > 0;
		}

		io::v1::text_pos from_v1(io::v1::text_pos const& pos) {
			return {.line = add_u32(pos.line, 1), .column = pos.column};
		}

	}  // namespace

	ref_ptr<counted> function_coverage::load(uint32_t,
	                                         uint32_t,
	                                         git::oid_view,
	                                         read_stream& in,
	                                         std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);
		v1::function_coverage header{};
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

		std::vector<cov::function_coverage::builder::info> items{};
		std::vector<std::byte> buffer{};

		auto const entry_size = header.entries.size * sizeof(uint32_t);
		for (uint32_t index = 0; index < header.entries.count; ++index) {
			if (!in.load(buffer, entry_size)) {
				return {};
			}
			auto const& entry = *reinterpret_cast<v1::function_coverage::entry const*>(buffer.data());

			if (!strings.is_valid(entry.name) || !strings.is_valid(entry.demangled_name) ||
			    (!end_is_missing(entry) && (entry.start > entry.end))) {
				return {};
			}

			items.push_back({
			    .name = strings.at(entry.name),
			    .demangled_name = strings.at(entry.demangled_name),
			    .count = entry.count,
			    .start = from_v1(entry.start),
			    .end = end_is_missing(entry) ? io::v1::text_pos{} : from_v1(entry.end),
			});
		}

		ec.clear();

		// Entries in v1 files can be in any order and can be repeated
		cov::function_coverage::builder builder{};
		builder.reserve(items.size());
		for (auto const& item : cov::function_coverage::builder::sorted_and_merged(std::move(items)))
			builder.add_nfo(item);
		return builder.extract();
	}

}  // namespace cov::io::v1::handlers
