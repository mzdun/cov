// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "json_report.hh"
#include <fmt/format.h>
#include <cerrno>
#include <cov/error.hh>
#include <cov/git2/blob.hh>
#include <cov/hash/match.hh>
#include <cov/io/file.hh>
#include <cov/report.hh>
#include <cstdio>
#include <native/path.hh>
#include <native/str.hh>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

using namespace std::literals;

namespace cov::app::report_export {
	namespace {
		std::string digest_of(cov::repository const& repo, git::bytes data) {
			auto const type = repo.oid_type() == GIT_OID_SHA256 ? hash::algorithm::sha256 : hash::algorithm::sha1;
			return hash::digest_of(type, data);
		}

		json::node from_lines(cov::line_coverage const& coverage) {
			json::map result{};
			size_t line{1};
			for (auto const& item : coverage.coverage()) {
				if (item.is_null) {
					line += item.value;
					continue;
				}
				result.set(to_u8s(fmt::format("{}", line)), static_cast<long long>(item.value));
				++line;
			}
			return {std::move(result)};
		}

		json::node from_functions(cov::function_coverage const& coverage) {
			json::array result{};
			result.reserve(coverage.entries().size());
			for (auto const& entry : coverage.entries()) {
				json::map function{{u8"name"s, to_u8s(entry->name())}};

				auto const set_known = [&function](std::u8string const& key, std::uint32_t value) {
					if (value) function.set(key, static_cast<long long>(value));
				};

				if (!entry->demangled_name().empty()) function.set(u8"demangled"s, to_u8s(entry->demangled_name()));
				function.set(u8"count"s, static_cast<long long>(entry->count()));
				function.set(u8"start_line"s, static_cast<long long>(entry->start().line));
				set_known(u8"start_column"s, entry->start().column);
				set_known(u8"end_line"s, entry->end().line);
				set_known(u8"end_column"s, entry->end().column);
				result.emplace_back(std::move(function));
			}
			return {std::move(result)};
		}

		json::node from_props(std::string_view props) {
			json::map result{};
			for (auto const& [key, property] : cov::report::build::properties(props)) {
				result.set(to_u8s(key), std::visit(
				                            []<typename Value>(Value const& value) -> json::node {
					                            if constexpr (std::is_same_v<Value, std::string>)
						                            return {to_u8s(value)};
					                            else
						                            return {value};
				                            },
				                            property));
			}
			return {std::move(result)};
		}

		// The contents as stored and not as checked out, which is what
		// entry.get_contents() returns. Otherwise, the digest would depend on
		// the core.autocrlf
		std::string contents_digest(cov::files::entry const& entry, cov::repository const& repo, std::error_code& ec) {
			auto const coverage = entry.coverage(repo, ec);
			if (ec) return {};
			auto const* id = coverage->contents_id();
			auto const contents = repo.lookup<cov::blob>(id ? *id : git::oid{}, ec);
			if (ec) return {};
			return digest_of(repo, contents->peek().raw());
		}

		json::node from_file(cov::files::entry const& entry, cov::repository const& repo, std::error_code& ec) {
			auto const digest = contents_digest(entry, repo, ec);
			if (ec) return {};
			auto const lines = entry.load_lines(repo, ec);
			if (ec) return {};
			auto const functions = entry.load_functions(repo, ec);
			if (ec) return {};

			json::map result{
			    {u8"name"s, to_u8s(entry.path())},
			    {u8"digest"s, to_u8s(digest)},
			    {u8"line_coverage"s, lines ? from_lines(*lines) : json::node{json::map{}}},
			};
			if (functions && !functions->entries().empty()) result.set(u8"functions"s, from_functions(*functions));
			return {std::move(result)};
		}

		std::error_code store(std::filesystem::path const& filename, std::string_view text) {
			errno = 0;
			auto const out = io::fopen(filename, "wb");
			if (out && out.store(text.data(), text.size()) == text.size()) return {};
			auto const error = errno;
			return std::make_error_code(error ? static_cast<std::errc>(error) : std::errc::io_error);
		}
	}  // namespace

	void json_report::initialize(report_range const& range, std::error_code& ec) {
		auto const generic = repo_.lookup<cov::object>(range.range.to, ec);
		if (ec) return;

		auto const report = range.newer ? range.newer : as_a<cov::report>(generic);
		auto const build = as_a<cov::build>(generic);
		auto const commit = report  ? report->git(repo_, ec)
		                    : build ? build->git(repo_, ec)
		                            : ref_ptr<cov::commit_info>{};
		if (ec) return;
		if (!commit) {
			ec = make_error_code(cov::errc::wrong_object_type);
			return;
		}
		commit_ = commit->commit_id();
		branch_.assign(commit->branch());

		if (build) {
			builds_.push_back({.id = build->oid(), .props = std::string{build->props_json()}});
			return;
		}

		builds_.reserve(report->entries().size());
		for (auto const& entry : report->entries())
			builds_.push_back({.id = entry->build_id(), .props = std::string{entry->props_json()}});
	}

	std::filesystem::path json_report::filename(size_t position) const {
		if (position >= builds_.size()) return index_;
		auto name = index_.stem();
		name += fmt::format("-{:03}.json", position + 1);
		return index_.parent_path() / name;
	}

	void json_report::write(size_t position, std::error_code& ec) {
		auto const is_index = position >= builds_.size();
		auto const node = is_index ? index_node() : build_node(builds_[position], ec);
		if (ec) return;

		json::string u8text{};
		json::write_json(u8text, node);
		u8text.push_back(u8'\n');
		auto const text = from_u8s(u8text);

		ec = store(filename(position), text);
		if (!is_index) builds_[position].digest = digest_of(repo_, git::bytes{std::string_view{text}});
	}

	json::node json_report::git_node() const {
		return {json::map{{u8"branch"s, to_u8s(branch_)}, {u8"head"s, to_u8s(commit_.str())}}};
	}

	json::node json_report::index_node() const {
		json::array builds{};
		builds.reserve(builds_.size());
		for (size_t position = 0; position < builds_.size(); ++position) {
			auto const& info = builds_[position];
			builds.emplace_back(json::map{
			    {u8"name"s, to_u8s(get_u8path(filename(position).filename()))},
			    {u8"digest"s, to_u8s(info.digest)},
			    {u8"props"s, from_props(info.props)},
			});
		}
		return {json::map{{u8"git"s, git_node()}, {u8"builds"s, std::move(builds)}}};
	}

	json::node json_report::build_node(build_info const& info, std::error_code& ec) const {
		auto const build = repo_.lookup<cov::build>(info.id, ec);
		if (ec) return {};
		auto const list = build->files(repo_, ec);
		if (ec) return {};

		json::array files{};
		files.reserve(list->entries().size());
		for (auto const& entry : list->entries()) {
			files.push_back(from_file(*entry, repo_, ec));
			if (ec) return {};
		}
		return {json::map{{u8"git"s, git_node()}, {u8"files"s, std::move(files)}}};
	}
}  // namespace cov::app::report_export
