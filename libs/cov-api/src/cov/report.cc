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
#include "report_impl.hh"

namespace cov {
	namespace {
		std::string S(std::string_view value) { return {value.data(), value.size()}; }

		struct person_impl {
			std::string name;
			std::string email;
			sys_seconds date;
			std::chrono::minutes utc_offset;

			static person_impl from(cov::commit_info::person const& value) {
				return {
				    .name = S(value.name),
				    .email = S(value.email),
				    .date = value.date,
				    .utc_offset = value.utc_offset,
				};
			}

			cov::commit_info::person view() const noexcept {
				return {.name = name, .email = email, .date = date, .utc_offset = utc_offset};
			}
		};

		struct commit_impl : counted_impl<cov::commit_info> {
			commit_impl(git::oid_view commit,
			            std::string_view branch,
			            cov::commit_info::person const& author,
			            cov::commit_info::person const& committer,
			            std::string_view encoding,
			            std::string_view message)
			    : commit_{commit.oid()}
			    , branch_{S(branch)}
			    , author_{person_impl::from(author)}
			    , committer_{person_impl::from(committer)}
			    , encoding_{S(encoding)}
			    , message_{S(message)} {}

			git::oid const* oid() const noexcept override { return nullptr; }
			git::oid const& commit_id() const noexcept override { return commit_; }
			std::string_view branch() const noexcept override { return branch_; }
			cov::commit_info::person author() const noexcept override { return author_.view(); }
			cov::commit_info::person committer() const noexcept override { return committer_.view(); }
			std::string_view encoding() const noexcept override { return encoding_; }
			std::string_view message() const noexcept override { return message_; }

		private:
			git::oid commit_{};
			std::string branch_{};
			person_impl author_{};
			person_impl committer_{};
			std::string encoding_{};
			std::string message_{};
		};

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

		json::node node(std::string_view value) {
			if (value.empty()) return json::string{};
			if (value.front() == '\'') {
				value = value.substr(1);
				if (!value.empty() && value.back() == '\'') value = value.substr(0, value.size() - 1);
				return to_u8s(value);
			}
			if (value.front() == '"') {
				value = value.substr(1);
				if (!value.empty() && value.back() == '"') value = value.substr(0, value.size() - 1);
				return to_u8s(value);
			}
			if (value == "true"sv || value == "on"sv) return true;
			if (value == "false"sv || value == "off"sv) return false;

			long long result{};
			auto const begin = value.data();
			auto const end = begin + value.size();
			auto const [ptr, err] = std::from_chars(begin, end, result);
			if (ptr == end && err == std::errc{}) return result;

			return to_u8s(value);
		}

		std::string escape_dict(json::node const& data) {
			if (!std::holds_alternative<json::map>(data)) return {};
			json::string result;
			json::write_json(result, data, json::concise);
			auto view = std::basic_string_view{result};
			if (!view.empty() && view.front() == u8'{') {
				view = view.substr(1, view.size() - 2);
			}
			return from_u8s(view);
		}
	}  // namespace

	ref_ptr<commit_info> commit_info::create(git::oid_view commit,
	                                         std::string_view branch,
	                                         person const& author,
	                                         person const& committer,
	                                         std::string_view encoding,
	                                         std::string_view message) {
		return make_ref<commit_impl>(commit, branch, author, committer, encoding, message);
	}

	report::build::~build() {}

	ref_ptr<report> report::create(git::oid_view oid,
	                               git::oid_view parent,
	                               ref_ptr<commit_info> const& commit,
	                               sys_seconds add_time_utc,
	                               io::v1::coverage_stats const& stats,
	                               std::vector<std::unique_ptr<build>>&& builds) {
		return make_ref<report_impl>(oid, parent, commit, add_time_utc, stats, std::move(builds));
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
		return add(mk_unique<report_build_impl>(build_id, files_id, props, stats));
	}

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
		json::map result{};
		for (auto const& prop : propset) {
			auto const property = strip(prop);
			auto const pos = property.find('=');
			if (pos == std::string_view::npos) {
				result.set(to_u8s(property), json::string{});
				continue;
			}
			auto const name = strip(property.substr(0, pos));
			auto const value = strip(property.substr(pos + 1));
			result.set(to_u8s(name), node(value));
		}
		return escape_dict(result);
	}

	std::string report::builder::normalize(std::string_view props) {
		props = strip(props);
		if (props.empty()) return {};

		std::string text{};
		if (props.front() != '{') {
			text.reserve(props.size() + 2);
			text.push_back('{');
			text.append(props);
			text.push_back('}');
			props = text;
		}

		auto const node = json::read_json(to_u8s(props));
		return escape_dict(node);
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
