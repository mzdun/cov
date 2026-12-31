// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/io/types.hh>
#include <cov/io/v1/line_coverage.hh>
#include <utility>
#include <vector>

namespace cov::io::v1::handlers {
	namespace {
		void push_nulls(std::vector<v1::coverage>& out, uint32_t nulls) {
			static constexpr auto max_u31 = (1u << 31) - 1;
			while (nulls) {
				auto const chunk = std::min(max_u31, nulls);
				nulls -= chunk;
				out.push_back({.value = chunk & max_u31, .is_null = 1u});
			}
		}

		// The lines in v1 files are counted from 0, but the first run of nulls
		// was calculated as if they were counted from 1. It is one line too
		// short and, if the very first line is relevant, the length wraps
		// around to 2^32 - 1. This function depends on that wrapping.
		ref_ptr<cov::line_coverage> from_v1(std::vector<v1::coverage> const& items) {
			std::vector<v1::coverage> lines{};
			lines.reserve(items.size() + 1);

			uint32_t line_count{};
			uint32_t nulls{1};
			for (auto const& item : items) {
				if (item.is_null) {
					nulls += item.value;
					continue;
				}
				push_nulls(lines, nulls);
				lines.push_back(item);
				line_count = add_u32(add_u32(line_count, nulls), 1);
				nulls = 0;
			}

			return cov::line_coverage::create(add_u32(line_count, nulls), std::move(lines));
		}

	}  // namespace

	ref_ptr<counted> line_coverage::load(uint32_t,
	                                     uint32_t,
	                                     git::oid_view,
	                                     read_stream& in,
	                                     std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);
		uint32_t count{0};
		if (!in.load(count)) return {};
		std::vector<v1::coverage> result{};
		if (!in.load(result, count)) return {};
		ec.clear();
		return from_v1(result);
	}

}  // namespace cov::io::v1::handlers
