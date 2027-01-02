// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/coverage.hh>
#include <string>
#include <string_view>
#include "text.hh"

namespace cov::io::handlers {
	using namespace std::literals;

	namespace {
		constexpr auto BLOB = "blob"sv;
		constexpr auto STATS = "stats"sv;
		constexpr auto LINES = "lines"sv;
		constexpr auto FUNCTIONS = "functions"sv;
		constexpr auto BRANCHES = "branches"sv;

		constexpr std::string_view keys[] = {BLOB, STATS, LINES, FUNCTIONS, BRANCHES};
	}  // namespace

	ref_ptr<counted> coverage::load(git::oid_view id, git::bytes payload, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);

		auto const values = text::read_keys(payload, keys);
		if (!values) return {};
		auto const& [blob, stats, lines, functions, branches] = *values;
		if (!blob || !stats || !lines) return {};

		auto const stats_value = text::parse_stats(*stats);
		if (!stats_value) return {};

		auto valid = true;
		auto const contents_id = text::parse_optional_oid(blob, id.type(), valid);
		auto const lines_id = text::parse_optional_oid(lines, id.type(), valid);
		auto const functions_id = text::parse_optional_oid(functions, id.type(), valid);
		auto const branches_id = text::parse_optional_oid(branches, id.type(), valid);
		if (!valid) return {};

		ec.clear();
		return cov::file_coverage::create(id, *stats_value, contents_id, lines_id, functions_id, branches_id);
	}

	bool coverage::store(ref_ptr<counted> const& value, std::string& payload) const {
		auto const obj = as_a<cov::file_coverage>(static_cast<object const*>(value.get()));
		if (!obj || !obj->contents_id() || !obj->lines_id()) return false;

		text::put_line(payload, BLOB, obj->contents_id()->str());
		text::put_line(payload, STATS, text::to_string(obj->stats()));
		text::put_line(payload, LINES, obj->lines_id()->str());
		if (auto const* id = obj->functions_id()) text::put_line(payload, FUNCTIONS, id->str());
		if (auto const* id = obj->branches_id()) text::put_line(payload, BRANCHES, id->str());
		return true;
	}
}  // namespace cov::io::handlers
