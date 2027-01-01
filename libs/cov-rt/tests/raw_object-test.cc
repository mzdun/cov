// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <git2/repository.h>
#include <gtest/gtest.h>
#include <cov/app/raw_object.hh>
#include <cov/git2/error.hh>
#include <cov/git2/global.hh>
#include <cov/io/safe_stream.hh>
#include <cov/report.hh>
#include <filesystem>
#include <string>
#include <string_view>
#include "../../cov-api/tests/cov/v1_objects.hh"
#include "setup.hh"

namespace cov::app::testing {
	using namespace std::literals;

	namespace {
		cov::repository init_repo(std::filesystem::path const& root) {
			std::error_code ec{};
			std::filesystem::remove_all(root, ec);
			std::filesystem::create_directories(root);

			git_repository* git{};
			EXPECT_EQ(0, git_repository_init(&git, setup::get_path(root / "git"sv).c_str(), true));
			git_repository_free(git);
			auto repo = cov::repository::init(root, root / "cov"sv, root / "git"sv, ec);
			EXPECT_FALSE(ec) << ec.message();
			return repo;
		}

		git::oid write_bytes(std::filesystem::path const& root, std::string_view bytes) {
			io::safe_z_stream out{root / "cov/objects/coverage"sv, "object"sv};
			EXPECT_TRUE(out.opened());
			EXPECT_EQ(bytes.size(), out.write(git::bytes{bytes}));
			return out.finish();
		}
	}  // namespace

	TEST(raw_object, parts_of_coverage) {
		git::init memory{};
		auto const root = setup::test_dir() / "raw_object"sv;
		std::error_code ec{};
		auto repo = init_repo(root);

		git::oid contents_id{}, lines_id{}, file_id{};
		ASSERT_TRUE(repo.write(contents_id, git::bytes{"text"sv}));
		auto const lines = line_coverage::create(3, {{.value = 7, .is_null = 0}});
		ASSERT_TRUE(repo.write(lines_id, lines));
		ASSERT_TRUE(repo.write(file_id, file_coverage::create({}, contents_id, lines_id, git::oid{}, git::oid{})));

		auto const name = file_id.str();
		auto const found = find_raw_object(repo, name, "lines"sv, ec);
		ASSERT_FALSE(ec) << ec.message();
		ASSERT_TRUE(found);
		EXPECT_EQ("lines"sv, found->type);
		EXPECT_EQ(lines_id, found->id);
		EXPECT_EQ("\3\0\0\0\7\0\0\0"sv,
		          (std::string_view{reinterpret_cast<char const*>(found->contents.data()), found->contents.size()}));

		// the same object in the old format
		auto const other = find_raw_object(repo, name, "lnes"sv, ec);
		ASSERT_FALSE(ec) << ec.message();
		ASSERT_TRUE(other);
		EXPECT_EQ("lines"sv, other->type);

		auto const contents = find_raw_object(repo, name, "blob"sv, ec);
		ASSERT_FALSE(ec) << ec.message();
		ASSERT_TRUE(contents);
		EXPECT_EQ(contents_id, contents->id);

		EXPECT_FALSE(find_raw_object(repo, name, "functions"sv, ec));
		EXPECT_EQ(git::errc::notfound, ec);
	}

	TEST(raw_object, files_of_old_report) {
		namespace v1 = cov::testing::v1;

		git::init memory{};
		auto const root = setup::test_dir() / "raw_object-v1"sv;
		std::error_code ec{};
		auto const repo = init_repo(root);

		ASSERT_EQ(v1::files_id, write_bytes(root, v1::files_v1));
		ASSERT_EQ(v1::build_id, write_bytes(root, v1::build_v1));

		// one of the builds is not there
		auto const incomplete = write_bytes(root, v1::report_with_two_builds_v1).str();
		EXPECT_FALSE(find_raw_object(repo, incomplete, "files"sv, ec));
		EXPECT_TRUE(ec);
		ec.clear();

		// two builds with the same list of files
		auto const raw = [](git::oid const& id) {
			return std::string_view{reinterpret_cast<char const*>(id.id.id), GIT_OID_SHA1_SIZE};
		};
		std::string bytes{v1::report_with_two_builds_v1};
		auto const pos = bytes.find(raw(git::oid::from("909192939495969798999a9b9c9d9e9fa0a1a2a3"sv)));
		ASSERT_NE(std::string::npos, pos);
		bytes.replace(pos, GIT_OID_SHA1_SIZE, raw(v1::build_id));

		auto const found = find_raw_object(repo, write_bytes(root, bytes).str(), "files"sv, ec);
		ASSERT_FALSE(ec) << ec.message();
		ASSERT_TRUE(found);
		EXPECT_EQ("list"sv, found->type);
		EXPECT_EQ(v1::files_id, found->id);
	}

	TEST(raw_object, unknown_type) {
		git::init memory{};
		auto const root = setup::test_dir() / "raw_object-unknown"sv;
		std::error_code ec{};
		auto const repo = init_repo(root);

		// e.g. from a newer version
		auto const id = write_bytes(root, "unknown 4\0text"sv);
		auto const found = find_raw_object(repo, id.str(), "lines"sv, ec);
		ASSERT_FALSE(ec) << ec.message();
		ASSERT_TRUE(found);
		EXPECT_EQ("unknown"sv, found->type);
		EXPECT_EQ(id, found->id);
	}
}  // namespace cov::app::testing
