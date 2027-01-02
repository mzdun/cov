// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/io/report.hh>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "text.hh"

namespace cov::io::handlers {
	using namespace std::literals;

	namespace {
		constexpr auto PARENT = "parent"sv;
		constexpr auto GIT = "git"sv;
		constexpr auto STATS = "stats"sv;
		constexpr auto ADDED = "added"sv;
		constexpr auto UPDATED = "updated"sv;
		constexpr auto BUILD = "build"sv;
		constexpr auto PROPS = "props"sv;
		constexpr auto FILES = "files"sv;
		constexpr auto HITS = "hits"sv;

		// "- build {oid}" and the rest of its keys below, all of them aligned
		constexpr auto ITEM = "- "sv;
		constexpr auto INDENT = "  "sv;

		constexpr std::string_view report_keys[] = {PARENT, GIT, STATS, ADDED, UPDATED};
		constexpr std::string_view build_keys[] = {BUILD, STATS, PROPS, FILES, HITS};

		using build_reader = text::key_reader<std::size(build_keys)>;

		std::optional<cov::report::builder::info> build_from(build_reader const& reader, git_oid_t type) {
			auto const& [build, stats, props, files, hits] = reader.values();
			if (!build || !stats || !files || !hits) return std::nullopt;
			if (props && !text::is_valid_props(*props)) return std::nullopt;

			auto const build_id = text::parse_oid(*build, type);
			auto const stats_value = text::parse_stats(*stats);
			auto const files_id = text::parse_oid(*files, type);
			auto const hits_value = text::parse_hits(*hits, type);
			if (!build_id || !stats_value || !files_id || !hits_value) return std::nullopt;

			return cov::report::builder::info{
			    .build_id = *build_id,
			    .files_id = *files_id,
			    .hits = *hits_value,
			    .props = props.value_or(std::string_view{}),
			    .stats = *stats_value,
			};
		}
	}  // namespace

	ref_ptr<counted> report::load(git::oid_view id, git::bytes payload, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);

		text::key_reader<std::size(report_keys)> header{report_keys};
		std::vector<build_reader> build_readers{};

		text::line_reader lines{payload};
		while (!lines.empty()) {
			auto line = lines.next();
			if (!line) return {};

			if (line->starts_with(ITEM)) {
				line->remove_prefix(ITEM.size());
				if (line->substr(0, line->find(' ')) != BUILD) return {};
				header.close();
				build_readers.emplace_back(build_keys);
				if (!build_readers.back().add(*line)) return {};
			} else if (line->starts_with(INDENT)) {
				line->remove_prefix(INDENT.size());
				if (build_readers.empty() || !build_readers.back().add(*line)) return {};
			} else if (!header.add(*line)) {
				return {};
			}
		}

		auto const& [parent, git, stats, added, updated] = header.values();
		if (!git || !stats || !added) return {};

		auto valid = true;
		auto const parent_id = text::parse_optional_oid(parent, id.type(), valid);
		auto const git_id = text::parse_oid(*git, id.type());
		auto const stats_value = text::parse_stats(*stats);
		auto const add_time = text::parse_time(*added);
		auto const update_time = updated ? text::parse_time(*updated) : std::nullopt;
		if (!valid || !git_id || !stats_value || !add_time || (updated && !update_time)) return {};

		cov::report::builder builder{};
		std::optional<std::string_view> previous{};
		for (auto const& reader : build_readers) {
			auto const build = build_from(reader, id.type());
			if (!build || (previous && build->props <= *previous)) return {};
			builder.add_nfo(*build);
			previous = build->props;
		}

		ec.clear();
		return cov::report::create(id,
		                           {
		                               .parent_id = parent_id,
		                               .git_id = *git_id,
		                               .add_time_utc = *add_time,
		                               .update_time_utc = update_time,
		                               .stats = *stats_value,
		                           },
		                           builder.release());
	}

	bool report::store(ref_ptr<counted> const& value, std::string& payload) const {
		auto const obj = as_a<cov::report>(static_cast<object const*>(value.get()));
		if (!obj || !obj->git_id()) return false;

		auto const added = text::time_to_string(obj->add_time_utc());
		auto const update_time = obj->update_time_utc();
		auto const updated = update_time ? text::time_to_string(*update_time) : std::nullopt;
		if (!added || (update_time && !updated)) return false;

		std::vector<cov::report::build const*> builds{};
		builds.reserve(obj->entries().size());
		for (auto const& build : obj->entries()) {
			if (build->build_id().is_zero() || !build->files_id() || !build->hits()) return false;
			if (!build->props_json().empty() && !text::is_valid_props(build->props_json())) return false;
			builds.push_back(build.get());
		}

		std::sort(builds.begin(), builds.end(),
		          [](auto const* lhs, auto const* rhs) { return lhs->props_json() < rhs->props_json(); });
		auto const same_props = [](auto const* lhs, auto const* rhs) { return lhs->props_json() == rhs->props_json(); };
		if (std::adjacent_find(builds.begin(), builds.end(), same_props) != builds.end()) return false;

		if (auto const* parent = obj->parent_id()) text::put_line(payload, PARENT, parent->str());
		text::put_line(payload, GIT, obj->git_id()->str());
		text::put_line(payload, STATS, text::to_string(obj->stats()));
		text::put_line(payload, ADDED, *added);
		if (updated) text::put_line(payload, UPDATED, *updated);

		for (auto const* build : builds) {
			auto const put = [&payload](std::string_view indent, std::string_view key, std::string_view value) {
				payload.append(indent);
				text::put_line(payload, key, value);
			};
			put(ITEM, BUILD, build->build_id().str());
			put(INDENT, STATS, text::to_string(build->stats()));
			if (!build->props_json().empty()) put(INDENT, PROPS, build->props_json());
			put(INDENT, FILES, build->files_id()->str());
			put(INDENT, HITS, text::hits_to_string(*build->hits()));
		}

		return true;
	}
}  // namespace cov::io::handlers
