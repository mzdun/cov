// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/io/lines.hh>
#include <cov/io/types.hh>
#include <string>
#include <utility>
#include <vector>
#include "binary.hh"

namespace cov::io::handlers {
	namespace {
		constexpr uint32_t null_bit = 1u << 31;
		constexpr uint32_t max_run = null_bit - 1;

		void put_nulls(std::string& out, uint64_t nulls) {
			while (nulls) {
				auto const chunk = static_cast<uint32_t>(std::min<uint64_t>(max_run, nulls));
				nulls -= chunk;
				put_u32(out, chunk | null_bit);
			}
		}
	}  // namespace

	ref_ptr<counted> lines::load(git::oid_view, git::bytes payload, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);
		if (payload.empty() || payload.size() % u32_size) return {};

		auto const line_count = get_u32(payload, 0);
		auto const count = payload.size() / u32_size - 1;

		std::vector<v1::coverage> items{};
		items.reserve(count);

		// Only the shortest way of writing the lines is valid, because equal
		// lines must have equal ids
		uint64_t last_line{};
		auto expect_run = true;
		for (size_t index = 1; index <= count; ++index) {
			auto const item = get_u32(payload, index);
			auto const value = item & max_run;
			auto const is_null = (item & null_bit) != 0;

			if (is_null && (!value || !expect_run)) return {};
			expect_run = !is_null || value == max_run;

			last_line += is_null ? value : 1;
			items.push_back({.value = value, .is_null = is_null ? 1u : 0u});
		}

		if (last_line > line_count) return {};
		if (!items.empty() && items.back().is_null) return {};

		ec.clear();
		return cov::line_coverage::create(line_count, std::move(items));
	}

	bool lines::store(ref_ptr<counted> const& value, std::string& payload) const {
		auto const obj = as_a<cov::line_coverage>(static_cast<object const*>(value.get()));
		if (!obj) return false;

		auto const items = obj->coverage();
		payload.reserve(payload.size() + (items.size() + 1) * u32_size);
		put_u32(payload, obj->line_count());

		uint64_t last_line{};
		uint64_t nulls{};
		for (auto const& item : items) {
			if (item.is_null) {
				nulls += item.value;
				continue;
			}
			put_nulls(payload, nulls);
			put_u32(payload, item.value);
			last_line += nulls + 1;
			nulls = 0;
		}

		return last_line <= obj->line_count();
	}
}  // namespace cov::io::handlers
