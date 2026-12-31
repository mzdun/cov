// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/coverage.hh>
#include <optional>
#include <string>
#include <string_view>
#include "text.hh"

namespace cov::io::handlers {
	using namespace std::literals;

	namespace {
		constexpr auto CONTENTS = "contents"sv;
		constexpr auto STATS = "stats"sv;
		constexpr auto LINES = "lines"sv;
		constexpr auto FUNCTIONS = "functions"sv;
		constexpr auto BRANCHES = "branches"sv;

		constexpr std::string_view keys[] = {CONTENTS, STATS, LINES, FUNCTIONS, BRANCHES};
	}  // namespace

	ref_ptr<counted> coverage::load(git::oid_view id, git::bytes payload, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);

		auto const values = text::read_keys(payload, keys);
		if (!values) return {};
		auto const& [contents, stats, lines, functions, branches] = *values;
		if (!contents || !stats || !lines) return {};

		auto const stats_value = text::parse_stats(*stats);
		if (!stats_value) return {};

		// A zero oid means there is no such data
		auto valid = true;
		auto const oid_from = [&valid](std::optional<std::string_view> const& value) {
			if (!value) return git::oid{};
			auto const parsed = text::parse_oid(*value);
			if (!parsed) valid = false;
			return parsed.value_or(git::oid{});
		};
		auto const contents_id = oid_from(contents);
		auto const lines_id = oid_from(lines);
		auto const functions_id = oid_from(functions);
		auto const branches_id = oid_from(branches);
		if (!valid) return {};

		ec.clear();
		return cov::file_coverage::create(id, *stats_value, contents_id, lines_id, functions_id, branches_id);
	}

	bool coverage::store(ref_ptr<counted> const& value, std::string& payload) const {
		auto const obj = as_a<cov::file_coverage>(static_cast<object const*>(value.get()));
		if (!obj || !obj->contents_id() || !obj->lines_id()) return false;

		text::put_line(payload, CONTENTS, obj->contents_id()->str());
		text::put_line(payload, STATS, text::to_string(obj->stats()));
		text::put_line(payload, LINES, obj->lines_id()->str());
		if (auto const* id = obj->functions_id()) text::put_line(payload, FUNCTIONS, id->str());
		if (auto const* id = obj->branches_id()) text::put_line(payload, BRANCHES, id->str());
		return true;
	}
}  // namespace cov::io::handlers
