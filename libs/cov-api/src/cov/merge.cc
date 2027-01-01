// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/git2/blob.hh>
#include <cov/memory.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace cov {
	using namespace std::literals;

	namespace {
		constexpr std::uint32_t max_u31 = (1u << 31) - 1;

		// The same file from more than one list
		struct merged_entry : cov::files::entry {
			// Keeps the list alive, as it is the owner of the entry
			struct source {
				ref_ptr<cov::files> owner{};
				cov::files::entry const* entry{};
			};

			merged_entry(std::vector<source>&& sources, git::oid const* contents)
			    : sources_{std::move(sources)}
			    , stats_{sources_.front().entry->stats()}
			    , contents_{contents ? *contents : git::oid{}} {}

			std::string_view path() const noexcept override { return sources_.front().entry->path(); }
			io::v1::coverage_stats const& stats() const noexcept override { return stats_; }
			git::oid const* coverage_id() const noexcept override { return nullptr; }
			ref_ptr<file_coverage> coverage(repository const&, std::error_code&) const override {
				// The lines and functions are not in the database
				return file_coverage::create(stats_, contents_, git::oid{}, git::oid{}, git::oid{});
			}
			ref_ptr<line_coverage> load_lines(repository const& repo, std::error_code& ec) const override {
				return load<line_coverage>([&](cov::files::entry const& entry) { return entry.load_lines(repo, ec); },
				                           ec);
			}
			ref_ptr<function_coverage> load_functions(repository const& repo, std::error_code& ec) const override {
				return load<function_coverage>(
				    [&](cov::files::entry const& entry) { return entry.load_functions(repo, ec); }, ec);
			}
			git::oid const* recount_functions_id() const noexcept override { return nullptr; }
			std::vector<std::byte> get_contents(repository const& repo, std::error_code& ec) const noexcept override {
				return sources_.front().entry->get_contents(repo, ec);
			}

			void calc_stats(repository const& repo, std::error_code& ec) {
				auto const lines = load_lines(repo, ec);
				if (ec) return;
				auto const functions = load_functions(repo, ec);
				if (ec) return;

				std::uint32_t lines_total{};
				for (auto const& [_, entry] : sources_)
					lines_total = std::max(lines_total, entry->stats().lines_total);
				stats_ = io::v1::coverage_stats::init();
				stats_.lines_total = lines_total;
				if (lines) stats_.lines = lines->stats();
				if (functions) stats_.functions = functions->stats();
			}

		private:
			template <typename Object>
			ref_ptr<Object> load(auto const& loader, std::error_code& ec) const {
				std::vector<ref_ptr<Object>> objects{};
				objects.reserve(sources_.size());
				for (auto const& [_, entry] : sources_) {
					auto object = loader(*entry);
					if (ec) return {};
					if (object) objects.push_back(std::move(object));
				}
				if (objects.empty()) return {};
				return Object::merge(objects);
			}

			std::vector<source> sources_{};
			io::v1::coverage_stats stats_{};
			git::oid contents_{};
		};

		// The file is only in one of the lists
		struct borrowed_entry : cov::files::entry {
			explicit borrowed_entry(merged_entry::source const& source) : source_{source} {}

			std::string_view path() const noexcept override { return source_.entry->path(); }
			io::v1::coverage_stats const& stats() const noexcept override { return source_.entry->stats(); }
			git::oid const* coverage_id() const noexcept override { return source_.entry->coverage_id(); }
			ref_ptr<file_coverage> coverage(repository const& repo, std::error_code& ec) const override {
				return source_.entry->coverage(repo, ec);
			}
			ref_ptr<line_coverage> load_lines(repository const& repo, std::error_code& ec) const override {
				return source_.entry->load_lines(repo, ec);
			}
			ref_ptr<function_coverage> load_functions(repository const& repo, std::error_code& ec) const override {
				return source_.entry->load_functions(repo, ec);
			}
			git::oid const* recount_functions_id() const noexcept override {
				return source_.entry->recount_functions_id();
			}
			std::vector<std::byte> get_contents(repository const& repo, std::error_code& ec) const noexcept override {
				return source_.entry->get_contents(repo, ec);
			}

		private:
			merged_entry::source source_{};
		};

		bool same_id(git::oid const* lhs, git::oid const* rhs) noexcept {
			return lhs && rhs ? *lhs == *rhs : lhs == rhs;
		}

		bool same_text(std::string_view lhs, std::string_view rhs) noexcept {
			auto const next = [](std::string_view& text) {
				if (text.starts_with("\r\n"sv)) text.remove_prefix(1);
				auto const result = text.front();
				text.remove_prefix(1);
				return result;
			};
			while (!lhs.empty() && !rhs.empty()) {
				if (next(lhs) != next(rhs)) return false;
			}
			return lhs.empty() && rhs.empty();
		}

		// A file from the work directory is stored with the line endings it had
		// there, so the same file could have a different id on another system
		bool same_contents(git::oid const* lhs, git::oid const* rhs, repository const& repo) {
			if (same_id(lhs, rhs)) return true;
			if (!lhs || !rhs) return false;

			std::error_code ec{};
			auto const left = repo.lookup<blob>(*lhs, ec);
			if (!left || ec) return false;
			auto const right = repo.lookup<blob>(*rhs, ec);
			if (!right || ec) return false;

			auto const text = [](ref_ptr<blob> const& object) {
				auto const bytes = object->peek().raw();
				return std::string_view{reinterpret_cast<char const*>(bytes.data()), bytes.size()};
			};
			return same_text(text(left), text(right));
		}
	}  // namespace

	io::v1::stats line_coverage::stats() const noexcept {
		auto result = io::v1::stats::init();
		for (auto const& line : coverage()) {
			if (line.is_null) continue;
			io::inc_u32(result.relevant);
			if (line.value) io::inc_u32(result.visited);
		}
		return result;
	}

	io::v1::stats function_coverage::stats() const {
		auto result = io::v1::stats::init();
		for (auto const& function : merge_aliases()) {
			io::inc_u32(result.relevant);
			if (function.count) io::inc_u32(result.visited);
		}
		return result;
	}

	ref_ptr<line_coverage> line_coverage::merge(std::span<ref_ptr<line_coverage> const> sources) {
		std::uint32_t line_count{};
		std::map<std::uint64_t, std::uint32_t> counts{};
		for (auto const& source : sources) {
			line_count = std::max(line_count, source->line_count());
			std::uint64_t line{1};
			for (auto const& item : source->coverage()) {
				if (item.is_null) {
					line += item.value;
					continue;
				}
				auto& count = counts[line];
				count = std::min(max_u31, io::add_u32(count, item.value));
				++line;
			}
		}

		std::vector<io::v1::coverage> result{};
		std::uint64_t next_line{1};
		for (auto const& [line, count] : counts) {
			while (next_line < line) {
				auto const run = static_cast<std::uint32_t>(std::min<std::uint64_t>(max_u31, line - next_line));
				result.push_back({.value = run, .is_null = 1});
				next_line += run;
			}
			result.push_back({.value = count, .is_null = 0});
			++next_line;
		}
		return create(line_count, std::move(result));
	}

	ref_ptr<function_coverage> function_coverage::merge(std::span<ref_ptr<function_coverage> const> sources) {
		std::vector<builder::info> items{};
		for (auto const& source : sources) {
			for (auto const& entry : source->entries()) {
				items.push_back({
				    .name = entry->name(),
				    .demangled_name = entry->demangled_name(),
				    .count = entry->count(),
				    .start = entry->start(),
				    .end = entry->end(),
				});
			}
		}

		builder result{};
		items = builder::sorted_and_merged(std::move(items));
		result.reserve(items.size());
		for (auto const& item : items)
			result.add_nfo(item);
		return result.extract();
	}

	ref_ptr<files> files::merge(std::span<ref_ptr<files> const> lists,
	                            repository const& repo,
	                            std::error_code& ec,
	                            std::string* mismatched) {
		ec.clear();
		if (lists.size() == 1) return lists.front();

		std::map<std::string_view, std::vector<merged_entry::source>> by_path{};
		for (auto const& list : lists) {
			for (auto const& entry : list->entries())
				by_path[entry->path()].push_back({.owner = list, .entry = entry.get()});
		}

		builder result{};
		for (auto& [path, sources] : by_path) {
			if (sources.size() == 1) {
				result.add(mk_unique<borrowed_entry>(sources.front()));
				continue;
			}

			auto const first = sources.front().entry->coverage(repo, ec);
			if (ec) return {};

			auto const* first_id = sources.front().entry->coverage_id();
			auto same_coverage = first_id != nullptr;
			for (auto const& [_, entry] : sources) {
				if (first_id && same_id(first_id, entry->coverage_id())) continue;
				same_coverage = false;

				auto const coverage = entry->coverage(repo, ec);
				if (ec) return {};
				if (!same_contents(first->contents_id(), coverage->contents_id(), repo)) {
					if (mismatched) mismatched->assign(path);
					ec = make_error_code(errc::different_contents);
					return {};
				}
			}

			auto entry = mk_unique<merged_entry>(std::move(sources), first->contents_id());
			// Adding the same counts does not change what was visited
			if (!same_coverage) entry->calc_stats(repo, ec);
			if (ec) return {};
			result.add(std::move(entry));
		}
		return result.extract(git::oid{});
	}
}  // namespace cov
