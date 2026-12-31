// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/strings.hh>
#include <cov/io/types.hh>
#include <cov/io/v1/report.hh>
#include <cov/memory.hh>
#include <cov/repository.hh>
#include <utility>
#include <vector>
#include "../../report_impl.hh"

namespace cov::io::v1::handlers {
	namespace {
		// The list of files is stored in the report and not in its builds. If there
		// is no single build to ask, only the report itself knows where the list is.
		struct impl : report_impl {
			template <typename... Args>
			explicit impl(git::oid_view file_list, Args&&... args)
			    : report_impl{std::forward<Args>(args)...}, file_list_{file_list.oid()} {}

			ref_ptr<cov::files> files(repository const& repo, std::error_code& ec) const override {
				if (single_build()) return report_impl::files(repo, ec);
				return repo.lookup<cov::files>(file_list_, ec);
			}

		private:
			git::oid file_list_{};
		};

		bool load_resources(std::vector<std::unique_ptr<cov::report::build>>& builds,
		                    read_stream& in,
		                    strings_view_base const& strings,
		                    git::oid_view file_list,
		                    uint32_t entry_size,
		                    uint32_t entry_count) {
			std::vector<std::byte> buffer{};
			builds.reserve(entry_count);

			// v1 entries do not have the list of files, but a single build has the same list as its report
			auto const files_id = entry_count == 1 ? file_list.oid() : git::oid{};

			for (uint32_t index = 0; index < entry_count; ++index) {
				if (!in.load(buffer, entry_size)) return {};
				auto const& entry = *reinterpret_cast<v1::report::entry const*>(buffer.data());

				if (!strings.is_valid(entry.propset)) return false;

				builds.push_back(mk_unique<report_build_impl>(cov::report::builder::info{
				    .build_id = git::oid{entry.build.sha1()},
				    .files_id = files_id,
				    .props = strings.at(entry.propset),
				    .stats = entry.stats,
				}));
			}

			return true;
		}
	}  // namespace

	ref_ptr<counted> report::load(uint32_t, uint32_t, git::oid_view id, read_stream& in, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);
		v1::report header{};
		if (!in.load(header)) {
			return {};
		}

		if (!io::header_valid(header)) {
			return {};
		}

		if (!in.skip((header.strings.offset * sizeof(uint32_t)) - sizeof(header))) {
			return {};
		}
		strings_view strings{};
		if (!strings.load_from(in, header.strings)) {
			return {};
		}

		if (!strings.is_valid(header.git.branch) || !strings.is_valid(header.git.author.name) ||
		    !strings.is_valid(header.git.author.email) || !strings.is_valid(header.git.committer.name) ||
		    !strings.is_valid(header.git.committer.email) || !strings.is_valid(header.git.message)) {
			return {};
		}

		auto const at = [&](io::str offset) { return strings.at(offset); };

		auto branch = at(header.git.branch), author_name = at(header.git.author.name),
		     author_email = at(header.git.author.email), committer_name = at(header.git.committer.name),
		     committer_email = at(header.git.committer.email), message = at(header.git.message);

		if (!in.skip((header.entries.offset - (header.strings.offset + header.strings.size)) * sizeof(uint32_t))) {
			return {};
		}

		std::vector<std::unique_ptr<cov::report::build>> builds{};
		if (!load_resources(builds, in, strings, header.file_list.sha1(),
		                    static_cast<uint32_t>(header.entries.size * sizeof(uint32_t)), header.entries.count)) {
			return {};
		}

		ec.clear();
		// v1 has only one date and no time zones
		auto const committed = header.git.committed.to_seconds();
		auto const commit = commit_info::create(
		    header.git.commit_id.sha1(), branch, {.name = author_name, .email = author_email, .date = committed},
		    {.name = committer_name, .email = committer_email, .date = committed}, {}, message);
		return make_ref<impl>(header.file_list.sha1(), id,
		                      cov::report::info{
		                          .parent_id = git::oid{header.parent.sha1()},
		                          .add_time_utc = header.added.to_seconds(),
		                          .stats = header.stats,
		                      },
		                      commit, std::move(builds));
	}

}  // namespace cov::io::v1::handlers
