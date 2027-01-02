// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/io/files.hh>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "text.hh"

namespace cov::io::handlers {
	ref_ptr<counted> files::load(git::oid_view id, git::bytes payload, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);

		cov::files::builder builder{};
		std::string previous{};

		text::line_reader lines{payload};
		while (!lines.empty()) {
			// "{oid} {stats}\t{name}"
			auto const line = lines.next();
			if (!line) return {};
			auto const space = line->find(' ');
			auto const tab = line->find('\t');
			if (space == std::string_view::npos || tab == std::string_view::npos || tab < space) return {};

			auto const coverage_id = text::parse_oid(line->substr(0, space), id.type());
			auto const stats = text::parse_stats(line->substr(space + 1, tab - space - 1));
			auto name = text::parse_name(line->substr(tab + 1));
			// the names are never empty, so this works for the first one, too
			if (!coverage_id || !stats || !name || *name <= previous) return {};

			builder.add(*name, *stats, *coverage_id);
			previous = std::move(*name);
		}

		ec.clear();
		return builder.extract(id);
	}

	bool files::store(ref_ptr<counted> const& value, std::string& payload) const {
		auto const obj = as_a<cov::files>(static_cast<object const*>(value.get()));
		if (!obj) return false;

		std::vector<cov::files::entry const*> entries{};
		entries.reserve(obj->entries().size());
		for (auto const& entry : obj->entries()) {
			// the coverage must be already written
			if (!entry->coverage_id() || entry->path().empty()) return false;
			entries.push_back(entry.get());
		}

		std::sort(entries.begin(), entries.end(),
		          [](auto const* lhs, auto const* rhs) { return lhs->path() < rhs->path(); });
		auto const same_path = [](auto const* lhs, auto const* rhs) { return lhs->path() == rhs->path(); };
		if (std::adjacent_find(entries.begin(), entries.end(), same_path) != entries.end()) return false;

		for (auto const* entry : entries) {
			payload.append(entry->coverage_id()->str());
			payload.push_back(' ');
			payload.append(text::to_string(entry->stats()));
			payload.push_back('\t');
			text::put_name(payload, entry->path());
			payload.push_back('\n');
		}

		return true;
	}
}  // namespace cov::io::handlers
