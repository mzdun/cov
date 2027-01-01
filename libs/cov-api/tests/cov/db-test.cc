// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/db.hh>
#include <cov/hash/sha1.hh>
#include <cov/io/error.hh>
#include <cov/io/types.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <cov/zstream.hh>
#include <cstdio>
#include <filesystem>
#include <map>
#include "db-helper.hh"
#include "path-utils.hh"
#include "write-report.hh"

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
		    .head = {.commit = git::oid::from("36109a1c35e0d5cf3e5e68d896c8b1b4be565525"),
		             .branch = "develop"s,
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
		auto const expected_props = R"("build_type":"Debug", "os":"qnx")"sv;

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

			ASSERT_TRUE(write_report(*backend, report_id,
			                         {.parent = rprt.parent,
			                          .commit = rprt.head.info(),
			                          .files_id = files_id,
			                          .added = rprt.add_time_utc,
			                          .props = props,
			                          .stats = total}));
		}
		ASSERT_EQ("dc3a916fec2da2b1e2f59c55dbf0412be3f4a2a0"sv, report_id.str());

		// read
		{
			auto cvg_report = backend->lookup<cov::report>(report_id);
			ASSERT_TRUE(cvg_report);
			std::error_code ec{};
			ASSERT_TRUE(cvg_report->git_id());
			ASSERT_FALSE(cvg_report->update_time_utc());
			// there is no repository to look in
			ASSERT_FALSE(cvg_report->git(cov::repository{}, ec));
			ASSERT_EQ(ec, git::errc::notfound);
			auto const commit = backend->lookup<cov::commit_info>(*cvg_report->git_id());
			ASSERT_TRUE(commit);
			ASSERT_TRUE(commit->oid());
			ASSERT_EQ(*cvg_report->git_id(), *commit->oid());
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
			ASSERT_TRUE(cvg_build->git_id());
			ASSERT_EQ(*cvg_report->git_id(), *cvg_build->git_id());
			ASSERT_TRUE(builds[0]->hits());
			ASSERT_EQ(any_hits(), *builds[0]->hits());
			ASSERT_TRUE(cvg_build->hits());
			ASSERT_EQ(any_hits(), *cvg_build->hits());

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
				ASSERT_EQ(cov::obj_file_coverage, coverage->type());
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
			auto const commit_id = git::oid::from("36109a1c35e0d5cf3e5e68d896c8b1b4be565525");
			ASSERT_TRUE(
			    write_report(*backend, report_id, {.commit = cov::commit_info::create(commit_id, {}, {}, {}, {}, {})}));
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

	namespace {
		git::oid write_object(std::filesystem::path const& root, std::string_view text, size_t cut = 0) {
			auto const id = git::oid::from(hash::sha1::once({text.data(), text.size()}).str());
			buffer_zstream z{zstream::deflate};
			z.append({text.data(), text.size()});
			auto const block = z.close();

			auto const path = root / id.path();
			create_directories(path.parent_path());
			auto f = io::fopen(path, "wb");
			f.store(block.data.data(), block.data.size() - cut);
			return id;
		}

		std::string_view as_view(raw_object const& object) {
			return {reinterpret_cast<char const*>(object.contents.data()), object.contents.size()};
		}
	}  // namespace

	TEST(db, load_raw) {
		auto const root = setup::test_dir() / "load_raw"sv;
		{
			std::error_code ec{};
			path_info::op(make_setup(remove_all("load_raw"sv), create_directories("load_raw"sv)), ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}

		auto const backend = backend::loose_backend(root);
		static constexpr struct {
			std::string_view object{}, type{}, contents{};
		} tests[] = {
		    {"lines 4\0a\0\r\n"sv, "lines"sv, "a\0\r\n"sv},
		    {"future 0\0"sv, "future"sv, ""sv},
		    {"rprt\0\0\1\0data"sv, "rprt"sv, "rprt\0\0\1\0data"sv},
		    {"bld\x20\0\0\1\0data"sv, "bld"sv, "bld\x20\0\0\1\0data"sv},
		};
		for (auto const& [object, type, contents] : tests) {
			auto const id = write_object(root, object);
			for (auto const length : {size_t{GIT_OID_SHA1_HEXSIZE}, size_t{8}}) {
				std::error_code ec{};
				auto const actual = backend->load_raw(id, length, ec);
				ASSERT_FALSE(ec) << type << ": " << ec.message();
				ASSERT_TRUE(actual) << type;
				EXPECT_EQ(type, actual->type);
				EXPECT_EQ(contents, as_view(*actual));
			}
		}

		std::error_code ec{};
		auto const missing = git::oid::from("36109a1c35e0d5cf3e5e68d896c8b1b4be565525"s);
		EXPECT_FALSE(backend->load_raw(missing, GIT_OID_SHA1_HEXSIZE, ec));
		EXPECT_EQ(git::errc::notfound, ec);
		ec.clear();
		EXPECT_FALSE(backend->load_raw(missing, 8, ec));
		EXPECT_EQ(git::errc::notfound, ec);
		ec.clear();
		EXPECT_FALSE(backend->load_raw(missing, 2, ec));
		EXPECT_EQ(git::errc::notfound, ec);
	}

	TEST(db, load_raw_damaged) {
		auto const root = setup::test_dir() / "load_raw_damaged"sv;
		{
			std::error_code ec{};
			path_info::op(make_setup(remove_all("load_raw_damaged"sv), create_directories("load_raw_damaged"sv)), ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}

		auto const backend = backend::loose_backend(root);
		auto const not_deflated = git::oid::from("36109a1c35e0d5cf3e5e68d896c8b1b4be565525"s);
		create_directories((root / not_deflated.path()).parent_path());
		io::fopen(root / not_deflated.path(), "wb").store("not a z-stream", 14);

		for (auto const& id : {
		         write_object(root, "lines 10\0too short"sv),
		         write_object(root, "no header"sv),
		         // this used to never end
		         write_object(root, "lines 26\0abcdefghijklmnopqrstuvwxyz"sv, 12),
		         not_deflated,
		     }) {
			std::error_code ec{};
			EXPECT_FALSE(backend->load_raw(id, GIT_OID_SHA1_HEXSIZE, ec));
			EXPECT_EQ(io::errc::bad_syntax, ec);
			EXPECT_FALSE(backend->lookup<cov::object>(id));
		}
	}
}  // namespace cov::testing
