// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/db.hh>
#include <cov/hash/sha1.hh>
#include <cov/io/types.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <cstdio>
#include <filesystem>
#include <map>
#include "db-helper.hh"
#include "path-utils.hh"

namespace cov::testing {
	using namespace std::literals;

	TEST(db, full_report) {
		git::oid report_id{};

		{
			std::error_code ec{};
			path_info::op(make_setup(remove_all("full_report"sv), create_directories("full_report"sv)), ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}

		auto backend = backend::loose_backend(setup::test_dir() / "full_report"sv);
		ASSERT_TRUE(backend);

		report rprt = {
		    .add_time_utc = sys_seconds{0x11223344556677s},
		    .head = {.branch = "develop"s,
		             .author_name = "Johnny Appleseed"s,
		             .author_email = "johnny@appleseed.com"s,
		             .committer_name = "Johnny Appleseed"s,
		             .committer_email = "johnny@appleseed.com"s,
		             .message = "Initial commit"s,
		             .commit_time_utc = sys_seconds{0x11223344556677s}},
		    .files = {{.name = "main.cpp"sv, .lines = {{10, 1}, {11, 1}, {12, 1}, {15, 0}, {16, 0}, {18, 0}, {19, 0}}},
		              {.name = "module.cpp"sv,
		               .lines = {{10, 15},
		                         {11, 15},
		                         {12, 10},
		                         {13, 5},
		                         {14, 15},
		                         {100, 15},
		                         {101, 15},
		                         {102, 10},
		                         {103, 5},
		                         {104, 15}},
		               .finish = 20}}};
		auto const props = "{ \"os\": \"qnx\",  \"build_type\": \"Debug\" }"sv;
		auto const expected_props = "\"os\":\"qnx\",\"build_type\":\"Debug\""sv;

		// write
		{
			static const git::oid zero_id{};

			auto total = io::v1::coverage_stats::init();
			files::builder files{};
			for (auto const& file : rprt.files) {
				auto cvg_object = from_lines(file.lines, file.finish);
				ASSERT_TRUE(cvg_object);
				git::oid line_cvg_id{};
				ASSERT_TRUE(backend->write(line_cvg_id, cvg_object));

				auto file_stats = stats(*cvg_object);
				total += file_stats;

				ASSERT_TRUE(file.add_to(files, *backend, file_stats, line_cvg_id, zero_id, zero_id));
			}

			auto cvg_files = files.extract(git::oid{});
			ASSERT_TRUE(cvg_files);
			git::oid files_id{};
			ASSERT_TRUE(backend->write(files_id, cvg_files));

			cov::report::builder builds{};

			auto cvg_build = cov::build::create(files_id, rprt.add_time_utc, props, total);
			ASSERT_TRUE(cvg_build);
			git::oid build_id{};
			ASSERT_TRUE(backend->write(build_id, cvg_build));
			builds.add_nfo({.build_id = build_id, .files_id = files_id, .props = props, .stats = total});

			auto cvg_report =
			    cov::report::create(rprt.parent, rprt.head.info(), rprt.add_time_utc, total, builds.release());
			ASSERT_TRUE(cvg_report);
			ASSERT_TRUE(backend->write(report_id, cvg_report));
		}
		ASSERT_EQ("18b239ee1476fe8e7f183d322a2a4a497dcb2404"sv, report_id.str());

		// read
		{
			auto cvg_report = backend->lookup<cov::report>(report_id);
			ASSERT_TRUE(cvg_report);
			std::error_code ec{};
			ASSERT_FALSE(cvg_report->git_id());
			auto const commit = cvg_report->git(cov::repository{}, ec);
			ASSERT_FALSE(ec);
			ASSERT_TRUE(commit);
			ASSERT_FALSE(commit->oid());
			ASSERT_EQ(rprt.head.commit, commit->commit_id());
			ASSERT_EQ(rprt.head.branch, commit->branch());
			ASSERT_EQ(rprt.head.author_name, commit->author().name);
			ASSERT_EQ(rprt.head.author_email, commit->author().email);
			ASSERT_EQ(rprt.head.commit_time_utc, commit->author().date);
			ASSERT_EQ(rprt.head.committer_name, commit->committer().name);
			ASSERT_EQ(rprt.head.committer_email, commit->committer().email);
			ASSERT_EQ(rprt.head.commit_time_utc, commit->committer().date);
			ASSERT_EQ(""sv, commit->encoding());
			ASSERT_EQ(rprt.head.message, commit->message());
			ASSERT_EQ(rprt.add_time_utc, cvg_report->add_time_utc());

			auto builds = cvg_report->entries();
			ASSERT_EQ(1, builds.size());
			ASSERT_EQ(expected_props, builds[0]->props_json());

			auto cvg_build = backend->lookup<cov::build>(builds[0]->build_id());
			cov::object_with_id const* obj_build = cvg_build.get();
			ASSERT_TRUE(cvg_build);
			ASSERT_EQ(cov::obj_build, obj_build->type());
			ASSERT_EQ(builds[0]->build_id(), obj_build->oid());
			ASSERT_EQ(rprt.add_time_utc, cvg_build->collect_time_utc());
			ASSERT_EQ(expected_props, cvg_build->props_json());
			ASSERT_EQ(builds[0].get(), cvg_report->single_build());
			ASSERT_TRUE(builds[0]->files_id());
			ASSERT_TRUE(cvg_build->files_id());
			ASSERT_EQ(*builds[0]->files_id(), *cvg_build->files_id());
			ASSERT_FALSE(cvg_build->git_id());
			ASSERT_FALSE(cvg_build->git(cov::repository{}, ec));
			ASSERT_FALSE(ec);

			auto cvg_files = backend->lookup<cov::files>(*builds[0]->files_id());
			ASSERT_TRUE(cvg_files);
			auto entries = cvg_files->entries();
			ASSERT_EQ(rprt.files.size(), entries.size());

			auto const count = entries.size();
			for (auto index = 0u; index < count; ++index) {
				auto& entry = entries[index];
				auto& file = rprt.files[index];
				ASSERT_EQ(file.name, entry->path());

				ASSERT_TRUE(entry->coverage_id());
				auto const coverage = backend->lookup<cov::file_coverage>(*entry->coverage_id());
				ASSERT_TRUE(coverage);
				ASSERT_TRUE(coverage->oid());
				ASSERT_EQ(*entry->coverage_id(), *coverage->oid());
				ASSERT_EQ(entry->stats(), coverage->stats());
				ASSERT_TRUE(coverage->contents_id());
				ASSERT_EQ(file.contents_id(), *coverage->contents_id());
				ASSERT_TRUE(coverage->lines_id());
				ASSERT_FALSE(coverage->functions_id());
				ASSERT_FALSE(coverage->branches_id());
				ASSERT_FALSE(entry->recount_functions_id());

				auto cvg_lines = backend->lookup<cov::line_coverage>(*coverage->lines_id());
				ASSERT_TRUE(cvg_lines);
				unsigned finish{0};
				auto const cvg = from_coverage(*cvg_lines, finish);
				ASSERT_EQ(file.finish, finish);
				ASSERT_EQ(file.lines, cvg);
			}
		}
	}

	TEST(db, read_nonexisting) {
		git::oid report_id{};

		{
			std::error_code ec{};
			path_info::op(make_setup(remove_all("read_nonexisting"sv), create_directories("read_nonexisting"sv)), ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';

			ASSERT_EQ(0, git_oid_from_string(&report_id.id, "2b875786ee42e4141e8004ff9a91fc212b00f1f5", GIT_OID_SHA1));
		}

		auto backend = backend::loose_backend(setup::test_dir() / "read_nonexisting"sv);
		ASSERT_TRUE(backend);

		auto cvg_report = backend->lookup<cov::report>(report_id);
		ASSERT_FALSE(cvg_report);
	}

	struct none : counted_impl<object> {
		obj_type type() const noexcept override {
#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
// warning: the result of the conversion is unspecified because
// ‘std::numeric_limits<unsigned int>::max()’ is outside the range of type
// ‘cov::obj_type’
//
// Which is kinda the point...
#endif
			return static_cast<obj_type>(std::numeric_limits<std::underlying_type_t<obj_type>>::max());
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif
		};
	};

}  // namespace cov::testing

namespace cov {
	template <>
	inline bool object::is_a<cov::testing::none>() const noexcept {
		return false;
	}
}  // namespace cov

namespace cov::testing {
	TEST(db, read_unknown) {
		git::oid report_id{};

		{
			std::error_code ec{};
			path_info::op(make_setup(remove_all("read_unknown"sv), create_directories("read_unknown"sv)), ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}

		auto backend = backend::loose_backend(setup::test_dir() / "read_unknown"sv);
		ASSERT_TRUE(backend);

		{
			git::oid z{};
			auto cvg_report = cov::report::create(z, cov::commit_info::create(z, {}, {}, {}, {}, {}), {}, {}, {});
			ASSERT_TRUE(cvg_report);
			ASSERT_TRUE(backend->write(report_id, cvg_report));
		}

		auto cvg_report = backend->lookup<none>(report_id);
		ASSERT_FALSE(cvg_report);
	}

	TEST(db, write_unknown) {
		git::oid report_id{};

		{
			std::error_code ec{};
			path_info::op(make_setup(remove_all("write_unknown"sv), create_directories("write_unknown"sv)), ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}

		auto backend = backend::loose_backend(setup::test_dir() / "write_unknown"sv);
		ASSERT_TRUE(backend);

		auto none_ref = make_ref<none>();
		ASSERT_TRUE(none_ref);
		ASSERT_FALSE(backend->write(report_id, none_ref));
	}

	TEST(db, failed_z_stream) {
		git::oid oid{};

		static constexpr auto text = "not a z-stream"sv;

		auto sha = hash::sha1::once({text.data(), text.size()}).str();
		git_oid_from_string(&oid.id, sha.c_str(), GIT_OID_SHA1);
		sha.insert(2, 1, '/');

		{
			std::error_code ec{};
			path_info::op(make_setup(remove_all("failed_z_stream"sv), create_directories("failed_z_stream"sv)), ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';

			auto const path = setup::test_dir() / ("failed_z_stream/" + sha);
			create_directories(path.parent_path());
			auto f = io::fopen(path, "w");
			f.store(text.data(), text.size());
		}

		auto backend = backend::loose_backend(setup::test_dir() / "failed_z_stream"sv);
		ASSERT_TRUE(backend);

		auto obj = backend->lookup<none>(oid);
		ASSERT_FALSE(obj);
	}
}  // namespace cov::testing
