// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/io/line_coverage.hh>
#include <cov/io/types.hh>
#include <utility>
#include <vector>

namespace cov::io::handlers {
	namespace {
		struct impl : counted_impl<cov::line_coverage> {
			explicit impl(uint32_t line_count, std::vector<v1::coverage>&& lines)
			    : line_count_{line_count}, lines_{std::move(lines)} {}

			uint32_t line_count() const noexcept override { return line_count_; }
			std::span<io::v1::coverage const> coverage() const noexcept override { return lines_; }

		private:
			uint32_t line_count_{};
			std::vector<v1::coverage> lines_{};
		};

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
		// around to 2^32 - 1. Both functions below depend on that wrapping.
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

		std::vector<v1::coverage> to_v1(cov::line_coverage const& lines) {
			auto const items = lines.coverage();
			std::vector<v1::coverage> result{};
			result.reserve(items.size() + 3);

			uint32_t last_line{};
			uint32_t nulls{};
			auto first = true;
			for (auto const& item : items) {
				if (item.is_null) {
					nulls += item.value;
					continue;
				}
				last_line = add_u32(add_u32(last_line, nulls), 1);
				push_nulls(result, first ? nulls - 1 : nulls);
				result.push_back(item);
				first = false;
				nulls = 0;
			}

			auto const line_count = lines.line_count();
			auto const tail = line_count > last_line ? line_count - last_line : 0;
			push_nulls(result, first && tail ? tail - 1 : tail);
			return result;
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

	bool line_coverage::store(ref_ptr<counted> const& value, write_stream& out) const {
		auto const obj = as_a<cov::line_coverage>(static_cast<object const*>(value.get()));
		if (!obj) return false;
		auto const items = to_v1(*obj);
		v1::line_coverage hdr{.line_count = static_cast<uint32_t>(items.size())};
		if (!out.store(hdr)) return false;
		if (!out.store(std::span<v1::coverage const>{items})) return false;
		return true;
	}
}  // namespace cov::io::handlers

namespace cov {
	ref_ptr<line_coverage> line_coverage::create(uint32_t line_count, std::vector<io::v1::coverage>&& lines) {
		return make_ref<io::handlers::impl>(line_count, std::move(lines));
	}
}  // namespace cov
