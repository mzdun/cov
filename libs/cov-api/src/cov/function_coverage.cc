// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/memory.hh>
#include <cov/report.hh>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace cov {
	namespace {
		inline std::string S(std::string_view view) { return {view.data(), view.size()}; }

		struct entry_impl : cov::function_coverage::entry {
			entry_impl(std::string_view name,
			           std::string_view demangled_name,
			           uint32_t count,
			           io::v1::text_pos const& start,
			           io::v1::text_pos const& end)
			    : name_{S(name)}, demangled_name_{S(demangled_name)}, count_{count}, start_{start}, end_{end} {}

			~entry_impl() = default;

			std::string_view name() const noexcept override { return name_; };
			std::string_view demangled_name() const noexcept override { return demangled_name_; };
			uint32_t count() const noexcept override { return count_; };
			io::v1::text_pos const& start() const noexcept override { return start_; };
			io::v1::text_pos const& end() const noexcept override { return end_; };

		private:
			std::string name_{};
			std::string demangled_name_{};
			uint32_t count_{};
			io::v1::text_pos start_{};
			io::v1::text_pos end_{};
		};

		struct impl : counted_impl<cov::function_coverage> {
			explicit impl(std::vector<std::unique_ptr<entry>>&& files) : files_{std::move(files)} {}

			std::span<std::unique_ptr<entry> const> entries() const noexcept override { return files_; }

		private:
			std::vector<std::unique_ptr<entry>> files_{};
		};
	}  // namespace

	function_coverage::entry::~entry() {}

	struct simple_function_name {
		std::string_view link{};
		std::string_view demangled{};

		auto operator<=>(simple_function_name const&) const noexcept = default;
	};

	std::vector<function_coverage::function> function_coverage::merge_aliases() const {
		std::map<function_pos, std::map<simple_function_name, unsigned>> aliases{};

		for (auto const& entry : entries()) {
			function_pos pos{.start = entry->start(), .end = entry->end()};
			simple_function_name alias_name{.link = entry->name(), .demangled = entry->demangled_name()};
			auto& count = aliases[pos][alias_name];
			count = io::add_u32(count, entry->count());
		}

		std::vector<function> result{};
		result.reserve(aliases.size());

		for (auto const& [pos, names] : aliases) {
			result.push_back({.pos = pos, .count = 0});
			auto& call = result.back();
			call.names.reserve(names.size());
			for (auto const& [name, count] : names) {
				call.names.push_back({.count = count});
				auto& dst = call.names.back();
				dst.link.assign(name.link);
				dst.demangled.assign(name.demangled);
				call.count = io::add_u32(call.count, count);
			}
		}
		return result;
	}

	ref_ptr<function_coverage> function_coverage::hits() const {
		std::vector<builder::info> items{};
		items.reserve(entries().size());
		for (auto const& entry : entries()) {
			items.push_back({
			    .name = entry->name(),
			    .demangled_name = entry->demangled_name(),
			    .count = entry->count(),
			    .start = entry->start(),
			    .end = entry->end(),
			});
		}

		// The counts of repeated entries are added together, so this needs to be
		// done before they are lowered
		items = builder::sorted_and_merged(std::move(items));

		builder result{};
		result.reserve(items.size());
		for (auto& item : items) {
			item.count = std::min(item.count, 1u);
			result.add_nfo(item);
		}
		return result.extract();
	}

	ref_ptr<function_coverage> function_coverage::create(
	    std::vector<std::unique_ptr<function_coverage::entry>>&& entries) {
		return make_ref<impl>(std::move(entries));
	}

	function_coverage::builder& function_coverage::builder::add(std::unique_ptr<entry>&& entry) {
		entries_.push_back(std::move(entry));
		return *this;
	}

	function_coverage::builder& function_coverage::builder::add(std::string_view name,
	                                                            std::string_view demangled_name,
	                                                            uint32_t count,
	                                                            io::v1::text_pos const& start,
	                                                            io::v1::text_pos const& end) {
		return add(mk_unique<entry_impl>(name, demangled_name, count, start, end));
	}

	ref_ptr<function_coverage> function_coverage::builder::extract() { return function_coverage::create(release()); }

	std::vector<function_coverage::builder::info> function_coverage::builder::sorted_and_merged(
	    std::vector<info>&& items) {
		auto const key = [](auto const& item) {
			return std::tie(item.start, item.end, item.name, item.demangled_name);
		};
		std::sort(items.begin(), items.end(), [key](auto const& lhs, auto const& rhs) { return key(lhs) < key(rhs); });

		std::vector<info> result{};
		result.reserve(items.size());
		for (auto const& item : items) {
			if (!result.empty() && key(result.back()) == key(item)) {
				result.back().count = io::add_u32(result.back().count, item.count);
				continue;
			}
			result.push_back(item);
		}
		return result;
	}

	std::vector<std::unique_ptr<function_coverage::entry>> function_coverage::builder::release() {
		auto entries = std::move(entries_);
		entries_.clear();
		return entries;
	}
}  // namespace cov
