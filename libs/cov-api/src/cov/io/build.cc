// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/build.hh>
#include <string>
#include <string_view>
#include "text.hh"

namespace cov::io::handlers {
	using namespace std::literals;

	namespace {
		constexpr auto GIT = "git"sv;
		constexpr auto STATS = "stats"sv;
		constexpr auto PROPS = "props"sv;
		constexpr auto COLLECTED = "collected"sv;
		constexpr auto FILES = "files"sv;
		constexpr auto HITS = "hits"sv;

		constexpr std::string_view keys[] = {GIT, STATS, PROPS, COLLECTED, FILES, HITS};
	}  // namespace

	ref_ptr<counted> build::load(git::oid_view id, git::bytes payload, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);

		auto const values = text::read_keys(payload, keys);
		if (!values) return {};
		auto const& [git, stats, props, collected, files, hits] = *values;
		if (!git || !stats || !collected || !files || !hits) return {};
		if (props && !text::is_valid_props(*props)) return {};

		auto const git_id = text::parse_oid(*git, id.type());
		auto const stats_value = text::parse_stats(*stats);
		auto const collect_time = text::parse_time(*collected);
		auto const files_id = text::parse_oid(*files, id.type());
		auto const hits_value = text::parse_hits(*hits, id.type());
		if (!git_id || !stats_value || !collect_time || !files_id || !hits_value) return {};

		ec.clear();
		return cov::build::create(id, {
		                                  .git_id = *git_id,
		                                  .files_id = *files_id,
		                                  .hits = *hits_value,
		                                  .collect_time_utc = *collect_time,
		                                  .props_json = props.value_or(std::string_view{}),
		                                  .stats = *stats_value,
		                              });
	}

	bool build::store(ref_ptr<counted> const& value, std::string& payload) const {
		auto const obj = as_a<cov::build>(static_cast<object const*>(value.get()));
		if (!obj || !obj->git_id() || !obj->files_id() || !obj->hits()) return false;

		auto const collected = text::time_to_string(obj->collect_time_utc());
		auto const props = obj->props_json();
		if (!collected || (!props.empty() && !text::is_valid_props(props))) return false;

		text::put_line(payload, GIT, obj->git_id()->str());
		text::put_line(payload, STATS, text::to_string(obj->stats()));
		if (!props.empty()) text::put_line(payload, PROPS, props);
		text::put_line(payload, COLLECTED, *collected);
		text::put_line(payload, FILES, obj->files_id()->str());
		text::put_line(payload, HITS, text::hits_to_string(*obj->hits()));
		return true;
	}
}  // namespace cov::io::handlers
