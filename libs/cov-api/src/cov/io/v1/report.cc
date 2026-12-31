// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/strings.hh>
#include <cov/io/types.hh>
#include <cov/io/v1/report.hh>
#include <cov/memory.hh>
#include <cov/repository.hh>
#include <limits>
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

		constexpr uint32_t uint_32(size_t value) {
			return static_cast<uint32_t>(value & std::numeric_limits<uint32_t>::max());
		}
		static_assert(sizeof(1ull) > 4);
		static_assert(uint_32(std::numeric_limits<size_t>::max()) == 0xFFFF'FFFF);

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

				builds.push_back(
				    mk_unique<report_build_impl>(entry.build.sha1(), files_id, strings.at(entry.propset), entry.stats));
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
		return make_ref<impl>(header.file_list.sha1(), id, header.parent.sha1(), commit, header.added.to_seconds(),
		                      header.stats, std::move(builds));
	}

	bool report::store(ref_ptr<counted> const& value, write_stream& out) const {
		auto const obj = as_a<cov::report>(static_cast<object const*>(value.get()));
		if (!obj) return false;

		// The commit_info inside of a v1 report does not need any repository
		std::error_code ec{};
		auto const commit = obj->git(repository{}, ec);
		if (!commit || ec) return false;
		auto const author = commit->author();
		auto const committer = commit->committer();

		auto stg = [&] {
			strings_builder strings{};
			strings.insert(commit->branch());
			strings.insert(author.name);
			strings.insert(author.email);
			strings.insert(committer.name);
			strings.insert(committer.email);
			strings.insert(commit->message());

			for (auto const& entry : obj->entries()) {
				strings.insert(entry->props_json());
			}

			return strings.build();
		}();

		auto const locate = [&, size = stg.size()](std::string_view value) {
			auto const offset = stg.locate_or(value, size + 1);
			auto const offset32 = uint_32(offset);
			if (offset != offset32) throw false;
			return static_cast<io::str>(offset32);
		};

		auto const time_stamp = [](sys_seconds time) {
			timestamp ts{};
			ts = time;
			return ts;
		};

		auto const id_or_zero = [](git::oid const* id) { return id ? id->id : git::oid{}.id; };

		auto const* build = obj->single_build();

		v1::report report{
		    .strings = stg.after<v1::report>(),
		    .parent = id_or_zero(obj->parent_id()),
		    .file_list = id_or_zero(build ? build->files_id() : nullptr),
		    .entries = stg.align_array<v1::report, v1::report::entry>(obj->entries().size()),
		    .added = time_stamp(obj->add_time_utc()),
		    .git = {.branch = locate(commit->branch()),
		            .author = {.name = locate(author.name), .email = locate(author.email)},
		            .committer = {.name = locate(committer.name), .email = locate(committer.email)},
		            .message = locate(commit->message()),
		            .commit_id = commit->commit_id().id,
		            .committed = time_stamp(committer.date)},
		    .stats = obj->stats(),
		};

		if (!out.store(report)) return false;
		if (!out.store({stg.data(), stg.size()})) return false;

		for (auto const& entry : obj->entries()) {
			auto& in = *entry;

			if (!out.store(v1::report::entry{
			        .build = in.build_id().id,
			        .propset = locate(in.props_json()),
			        .stats = in.stats(),
			    }))
				return false;
		}

		return true;
	}
}  // namespace cov::io::v1::handlers
