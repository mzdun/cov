// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <git2/sys/errors.h>
#include <algorithm>
#include <cov/app/raw_object.hh>
#include <cov/git2/error.hh>
#include <cov/report.hh>
#include <cov/revparse.hh>
#include <cstdio>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace cov::app {
	namespace {
		using namespace std::literals;

#ifdef _WIN32
		class binary_mode {
		public:
			explicit binary_mode(FILE* out) : out_{out} {
				std::fflush(out_);
				previous_ = _setmode(_fileno(out_), _O_BINARY);
			}
			~binary_mode() {
				std::fflush(out_);
				if (previous_ != -1) _setmode(_fileno(out_), previous_);
			}
			binary_mode(binary_mode const&) = delete;
			binary_mode& operator=(binary_mode const&) = delete;

		private:
			FILE* out_;
			int previous_;
		};
#endif

		enum class kind { unknown, build, git, files, lines, functions, blob };

		// Types in both the current and the old format
		kind kind_from(std::string_view type) {
			static constexpr std::pair<std::string_view, kind> kinds[] = {
			    {"build"sv, kind::build},    {"bld"sv, kind::build},           {"git"sv, kind::git},
			    {"files"sv, kind::files},    {"list"sv, kind::files},          {"lines"sv, kind::lines},
			    {"lnes"sv, kind::lines},     {"functions"sv, kind::functions}, {"blob"sv, kind::blob},
			    {"fnct"sv, kind::functions},
			};
			for (auto const& [name, result] : kinds) {
				if (name == type) return result;
			}
			return kind::unknown;
		}

		git::oid const* part_of(file_coverage const& file, kind wanted) {
			switch (wanted) {
				case kind::lines:
					return file.lines_id();
				case kind::functions:
					return file.functions_id();
				case kind::blob:
					return file.contents_id();
				default:             // GCOV_EXCL_LINE -- see is_part()
					return nullptr;  // GCOV_EXCL_LINE
			}
		}

		bool is_part(kind wanted) { return wanted == kind::lines || wanted == kind::functions || wanted == kind::blob; }

		// Builds can share the objects, so there can be just one of them, even if
		// there are many builds
		class unique_ids {
		public:
			void add(git::oid const* id) {
				if (!id || id->is_zero() || std::find(ids_.begin(), ids_.end(), *id) != ids_.end()) return;
				ids_.push_back(*id);
			}
			std::vector<git::oid> const& get() const noexcept { return ids_; }

		private:
			std::vector<git::oid> ids_{};
		};

		unique_ids files_from(cov::repository const& repo, ref_ptr<object> const& start, std::error_code& ec) {
			unique_ids result{};
			if (auto const list = as_a<cov::files>(start); list) result.add(&list->oid());
			if (auto const build = as_a<cov::build>(start); build) result.add(build->files_id());
			if (auto const report = as_a<cov::report>(start); report) {
				for (auto const& entry : report->entries()) {
					if (entry->files_id()) {
						result.add(entry->files_id());
						continue;
					}
					// the old reports do not have it
					auto const build = repo.lookup<cov::build>(entry->build_id(), ec);
					if (ec) return {};
					result.add(build->files_id());
				}
			}
			return result;
		}

		unique_ids from_path(cov::repository const& repo,
		                     unique_ids const& lists,
		                     std::string_view path,
		                     kind wanted,
		                     std::error_code& ec) {
			unique_ids result{};
			for (auto const& id : lists.get()) {
				auto const list = repo.lookup<cov::files>(id, ec);
				if (ec) return {};
				auto const* entry = list->by_path(path);
				if (!entry) continue;
				if (!is_part(wanted)) {
					// there is no such object in the old format
					result.add(entry->coverage_id());
					continue;
				}
				auto const file = entry->coverage(repo, ec);
				if (ec) return {};
				result.add(part_of(*file, wanted));
			}
			return result;
		}

		std::optional<raw_object> find_start(cov::repository const& repo, std::string_view name, std::error_code& ec) {
			git::oid id{};
			auto length = git::hex_size(repo.oid_type());

			ec = revs::parse_single(repo, name, id);
			if (ec == git::errc::notfound) {
				// The revisions need an object, which can be decoded, and know
				// nothing about the blobs
				if (name.size() <= length && !git_oid_from_prefix(&id.id, name.data(), name.size(), repo.oid_type())) {
					length = name.size();
					ec.clear();
				}
			} else if (!ec && id.is_zero()) {
				// "HEAD~10" in a shorter history
				ec = git::make_error_code(git::errc::notfound);
			}

			if (ec) return std::nullopt;
			return repo.load_raw(id, length, ec);
		}

		std::optional<raw_object> find(cov::repository const& repo,
		                               std::string_view name,
		                               std::string_view type,
		                               std::error_code& ec) {
			auto const colon = name.find(':');
			auto const has_path = colon != std::string_view::npos;

			auto result = find_start(repo, name.substr(0, colon), ec);
			if (!result) return std::nullopt;
			if (!has_path && (type.empty() || type == result->type)) return result;

			auto const start = repo.lookup<object>(result->id, ec);
			if (!has_path && !start) {
				// it is of some other type and there is nowhere to go from there
				ec.clear();
				return result;
			}
			if (ec) return std::nullopt;

			auto const wanted = kind_from(type);
			auto const report = as_a<cov::report>(start);
			auto const build = as_a<cov::build>(start);
			auto const file = as_a<file_coverage>(start);

			unique_ids found{};
			if (has_path) {
				auto const path = name.substr(colon + 1);
				found = files_from(repo, start, ec);
				if (!ec && !path.empty()) found = from_path(repo, found, path, wanted, ec);
			} else if (wanted == kind::files && (report || build)) {
				found = files_from(repo, start, ec);
			} else if (wanted == kind::git && (report || build)) {
				found.add(report ? report->git_id() : build->git_id());
			} else if (wanted == kind::build && report) {
				for (auto const& entry : report->entries())
					found.add(&entry->build_id());
			} else if (is_part(wanted) && file) {
				found.add(part_of(*file, wanted));
			} else {
				return result;
			}

			auto const& ids = found.get();
			if (!ec && ids.empty()) ec = git::make_error_code(git::errc::notfound);
			if (!ec && ids.size() > 1) ec = make_error_code(errc::ambiguous_build);
			if (ec) return std::nullopt;
			return repo.load_raw(ids.front(), ids.front().hex_size(), ec);
		}
	}  // namespace

	std::optional<raw_object> find_raw_object(cov::repository const& repo,
	                                          std::string_view name,
	                                          std::string_view type,
	                                          std::error_code& ec) {
		auto result = find(repo, name, type, ec);
		// what is left there is about the last database looked at
		if (ec == git::errc::notfound) git_error_clear();
		return result;
	}

	bool write_raw_object(raw_object const& object, FILE* out) {
#ifdef _WIN32
		binary_mode const binary{out};
#endif
		auto const& contents = object.contents;
		auto const written = std::fwrite(contents.data(), 1, contents.size(), out);
		return written == contents.size() && !std::fflush(out);
	}
}  // namespace cov::app
