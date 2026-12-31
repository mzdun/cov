// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/functions.hh>
#include <cov/io/strings.hh>
#include <cov/io/types.hh>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>
#include "binary.hh"

namespace cov::io::handlers {
	namespace {
		using info = cov::function_coverage::builder::info;

		// in uint32_t's
		constexpr size_t header_size = 5;
		constexpr size_t entry_size = 7;

		struct strings_ref : strings_view_base {
			explicit strings_ref(git::bytes data) noexcept {
				update(reinterpret_cast<char const*>(data.data()), data.size());
			}
		};
	}  // namespace

	ref_ptr<counted> functions::load(git::oid_view, git::bytes payload, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);

		auto const payload_size = payload.size() / u32_size;
		if (payload.size() % u32_size || payload_size < header_size) return {};

		// The header and the entries can be longer than what is known here and
		// there can be something between the strings and the entries
		uint64_t const strings_offset = get_u32(payload, 0);
		uint64_t const strings_size = get_u32(payload, 1);
		uint64_t const entries_offset = get_u32(payload, 2);
		uint64_t const stride = get_u32(payload, 3);
		uint64_t const count = get_u32(payload, 4);

		if (strings_offset < header_size || stride < entry_size) return {};
		if (strings_offset + strings_size > entries_offset || entries_offset > payload_size) return {};
		if (count > (payload_size - entries_offset) / stride) return {};

		auto const string_bytes = payload.subview(static_cast<size_t>(strings_offset) * u32_size,
		                                          static_cast<size_t>(strings_size) * u32_size);
		if (!string_bytes.empty() && string_bytes.end()[-1] != std::byte{}) return {};
		auto const strings = strings_ref{string_bytes};

		auto const key = [](info const& item) {
			return std::tie(item.start, item.end, item.name, item.demangled_name);
		};

		cov::function_coverage::builder builder{};
		builder.reserve(static_cast<size_t>(count));
		info previous{};
		for (size_t index = 0; index < count; ++index) {
			auto const field = [&, first = static_cast<size_t>(entries_offset + index * stride)](size_t offset) {
				return get_u32(payload, first + offset);
			};

			if (!strings.is_valid(field(0)) || !strings.is_valid(field(1))) return {};

			info const item{
			    .name = strings.at(field(0)),
			    .demangled_name = strings.at(field(1)),
			    .count = field(2),
			    .start = {.line = field(3), .column = field(4)},
			    .end = {.line = field(5), .column = field(6)},
			};

			if (!item.start.line || (index && key(previous) >= key(item))) return {};
			builder.add_nfo(item);
			previous = item;
		}

		ec.clear();
		return builder.extract();
	}

	bool functions::store(ref_ptr<counted> const& value, std::string& payload) const {
		auto const obj = as_a<cov::function_coverage>(static_cast<object const*>(value.get()));
		// no functions means no object
		if (!obj || obj->entries().empty()) return false;

		std::vector<info> items{};
		items.reserve(obj->entries().size());
		strings_builder names{};
		for (auto const& entry : obj->entries()) {
			if (!entry->start().line) return false;
			names.insert(entry->name()).insert(entry->demangled_name());
			items.push_back({
			    .name = entry->name(),
			    .demangled_name = entry->demangled_name(),
			    .count = entry->count(),
			    .start = entry->start(),
			    .end = entry->end(),
			});
		}
		items = cov::function_coverage::builder::sorted_and_merged(std::move(items));

		auto const strings = names.build();
		auto const strings_size = strings.size() / u32_size;
		auto const size = header_size + strings_size + items.size() * entry_size;
		if (!fits_u32(strings.size()) || !fits_u32(size)) return false;  // GCOV_EXCL_LINE

		payload.reserve(payload.size() + size * u32_size);
		for (auto const field : {header_size, strings_size, header_size + strings_size, entry_size, items.size()})
			put_u32(payload, static_cast<uint32_t>(field));
		payload.append(strings.data(), strings.size());

		for (auto const& item : items) {
			for (auto const name : {item.name, item.demangled_name}) {
				auto const offset = strings.locate(name);
				if (offset >= strings.size()) return false;  // GCOV_EXCL_LINE
				put_u32(payload, static_cast<uint32_t>(offset));
			}
			for (auto const field : {item.count, item.start.line, item.start.column, item.end.line, item.end.column})
				put_u32(payload, field);
		}

		return true;
	}
}  // namespace cov::io::handlers
