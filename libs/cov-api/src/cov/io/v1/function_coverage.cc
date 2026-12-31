// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/io/strings.hh>
#include <cov/io/types.hh>
#include <cov/io/v1/function_coverage.hh>
#include <limits>
#include <tuple>
#include <utility>
#include <vector>

namespace cov::io::v1::handlers {
	namespace {
		constexpr uint32_t uint_32(size_t value) {
			return static_cast<uint32_t>(value & std::numeric_limits<uint32_t>::max());
		}
		static_assert(sizeof(1ull) > 4);
		static_assert(uint_32(std::numeric_limits<size_t>::max()) == 0xFFFF'FFFF);

		// v1 files count the lines from 0 and cannot tell the first line from
		// a missing one. The start is always there, so an end on the first
		// line, before the line with the start, is a missing one.
		bool end_is_missing(v1::function_coverage::entry const& entry) {
			return entry.end.line == 0 && entry.start.line > 0;
		}

		io::v1::text_pos from_v1(io::v1::text_pos const& pos) {
			return {.line = add_u32(pos.line, 1), .column = pos.column};
		}

		io::v1::text_pos to_v1(io::v1::text_pos const& pos) {
			return {.line = pos.line ? pos.line - 1 : 0, .column = pos.column};
		}

		// Entries in v1 files can be in any order and can be repeated
		ref_ptr<cov::function_coverage> sorted_and_merged(std::vector<cov::function_coverage::builder::info>&& items) {
			auto const key = [](auto const& item) {
				return std::tie(item.start, item.end, item.name, item.demangled_name);
			};
			std::sort(items.begin(), items.end(),
			          [key](auto const& lhs, auto const& rhs) { return key(lhs) < key(rhs); });

			cov::function_coverage::builder builder{};
			builder.reserve(items.size());
			for (auto it = items.begin(); it != items.end();) {
				auto merged = *it++;
				while (it != items.end() && key(*it) == key(merged)) {
					merged.count = add_u32(merged.count, it->count);
					++it;
				}
				builder.add_nfo(merged);
			}
			return builder.extract();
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
		return sorted_and_merged(std::move(items));
	}

	bool function_coverage::store(ref_ptr<counted> const& value, write_stream& out) const {
		auto const obj = as_a<cov::function_coverage>(static_cast<object const*>(value.get()));
		if (!obj) return false;
		auto entries = obj->entries();

		auto stg = [&] {
			strings_builder strings{};
			for (auto const& entry_ptr : entries) {
				auto& entry = *entry_ptr;
				strings.insert(entry.name());
				strings.insert(entry.demangled_name());
			}

			return strings.build();
		}();

		auto const locate = [&, size = stg.size()](std::string_view value) {
			auto const offset = stg.locate_or(value, size + 1);
			auto const offset32 = uint_32(offset);
			if (offset != offset32) throw false;
			return static_cast<io::str>(offset32);
		};

		v1::function_coverage hdr{
		    .strings = stg.after<v1::function_coverage>(),
		    .entries = stg.align_array<v1::function_coverage, v1::function_coverage::entry>(entries.size()),
		};

		if (!out.store(hdr)) {
			return false;
		}
		if (!out.store({stg.data(), stg.size()})) {
			return false;
		}

		for (auto const& entry_ptr : entries) {
			auto& in = *entry_ptr;

			if (!out.store(v1::function_coverage::entry{
			        .name = locate(in.name()),
			        .demangled_name = locate(in.demangled_name()),
			        .count = in.count(),
			        .start = to_v1(in.start()),
			        .end = to_v1(in.end()),
			    }))
				return false;
		}

		return true;
	}
}  // namespace cov::io::v1::handlers
