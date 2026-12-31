// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <charconv>
#include <cov/memory.hh>
#include <cov/report.hh>
#include <json/json.hpp>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "io/text.hh"
#include "report_impl.hh"

namespace cov {
	namespace {
		std::string_view strip(std::string_view str) {
			while (!str.empty() && std::isspace(static_cast<unsigned char>(str.front())))
				str = str.substr(1);
			while (!str.empty() && std::isspace(static_cast<unsigned char>(str.back())))
				str = str.substr(0, str.size() - 1);
			return str;
		}

		json::string to_u8s(std::string_view view) {
			return {reinterpret_cast<char8_t const*>(view.data()), view.size()};
		}

		std::string from_u8s(std::u8string_view view) {
			return {reinterpret_cast<char const*>(view.data()), view.size()};
		}

		report::property property_from(std::string_view value) {
			if (value.empty()) return std::string{};
			if (value.front() == '\'') {
				value = value.substr(1);
				if (!value.empty() && value.back() == '\'') value = value.substr(0, value.size() - 1);
				return std::string{value};
			}
			if (value.front() == '"') {
				value = value.substr(1);
				if (!value.empty() && value.back() == '"') value = value.substr(0, value.size() - 1);
				return std::string{value};
			}
			if (value == "true"sv || value == "on"sv) return true;
			if (value == "false"sv || value == "off"sv) return false;

			long long result{};
			auto const begin = value.data();
			auto const end = begin + value.size();
			auto const [ptr, err] = std::from_chars(begin, end, result);
			if (ptr == end && err == std::errc{}) return result;

			return std::string{value};
		}

		std::string to_string(std::map<std::string, report::property> const& props) {
			std::string result{};
			for (auto const& [key, value] : props) {
				if (!result.empty()) result.append(", "sv);
				io::text::put_json_string(result, key);
				result.push_back(':');
				if (auto const* text = std::get_if<std::string>(&value))
					io::text::put_json_string(result, *text);
				else if (auto const* number = std::get_if<long long>(&value))
					result.append(std::to_string(*number));
				else
					result.append(std::get<bool>(value) ? "true"sv : "false"sv);
			}
			return result;
		}
	}  // namespace

	report::build::~build() {}

	ref_ptr<report> report::create(git::oid_view oid, info const& nfo, std::vector<std::unique_ptr<build>>&& builds) {
		return make_ref<report_impl>(oid, nfo, ref_ptr<commit_info>{}, std::move(builds));
	}

	ref_ptr<report> report::create(git::oid_view oid,
	                               git::oid_view parent,
	                               ref_ptr<commit_info> const& commit,
	                               sys_seconds add_time_utc,
	                               io::v1::coverage_stats const& stats,
	                               std::vector<std::unique_ptr<build>>&& builds) {
		auto const* git_id = commit ? commit->oid() : nullptr;
		info const nfo{
		    .parent_id = parent.oid(),
		    .git_id = git_id ? *git_id : git::oid{},
		    .add_time_utc = add_time_utc,
		    .stats = stats,
		};
		return make_ref<report_impl>(oid, nfo, commit, std::move(builds));
	}

	report::builder& report::builder::add(std::unique_ptr<build>&& entry) {
		auto props = normalize(entry->props_json());
		entries_[std::move(props)] = std::move(entry);
		return *this;
	}

	report::builder& report::builder::add(git::oid_view build_id,
	                                      git::oid_view files_id,
	                                      std::string_view props,
	                                      io::v1::coverage_stats stats) {
		return add_nfo({.build_id = build_id.oid(), .files_id = files_id.oid(), .props = props, .stats = stats});
	}

	report::builder& report::builder::add_nfo(info const& nfo) { return add(mk_unique<report_build_impl>(nfo)); }

	bool report::builder::remove(std::string_view props_json) {
		auto const props = normalize(props_json);
		auto it = entries_.find(props);
		if (it == entries_.end()) return false;
		entries_.erase(it);
		return true;
	}

	std::vector<std::unique_ptr<report::build>> report::builder::release() {
		std::vector<std::unique_ptr<report::build>> entries{};
		entries.reserve(entries_.size());
		std::transform(std::move_iterator(entries_.begin()), std::move_iterator(entries_.end()),
		               std::back_inserter(entries), [](auto&& pair) { return std::move(pair.second); });
		entries_.clear();
		return entries;
	}

	std::string report::builder::properties(std::span<std::string const> const& propset) {
		std::map<std::string, property> result{};
		for (auto const& prop : propset) {
			auto const text = strip(prop);
			auto const pos = text.find('=');
			auto const name = strip(text.substr(0, pos));
			auto const value = pos == std::string_view::npos ? std::string_view{} : strip(text.substr(pos + 1));
			result.insert_or_assign(std::string{name}, property_from(value));
		}
		return to_string(result);
	}

	std::string report::builder::normalize(std::string_view props) {
		return to_string(report::build::properties(strip(props)));
	}

	std::map<std::string, report::property> report::build::properties(std::string_view props) {
		std::map<std::string, property> result{};

		if (props.empty()) return result;

		std::string text{};
		if (props.front() != '{') {
			text.reserve(props.size() + 2);
			text.push_back('{');
			text.append(props);
			text.push_back('}');
			props = text;
		}

		auto const node = json::read_json(to_u8s(props));
		auto const map = json::cast<json::map>(node);
		if (!map) return {};

		for (auto const& [key, value] : map->items()) {
			if (auto const str = json::cast<json::string>(value); str) {
				result[from_u8s(key)] = from_u8s(*str);
			} else if (auto const b = json::cast<bool>(value); b) {
				result[from_u8s(key)] = *b;
			} else if (auto const num = json::cast<long long>(value); num) {
				result[from_u8s(key)] = *num;
			}
		}
		return result;
	}
}  // namespace cov
