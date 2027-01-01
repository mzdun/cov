// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <git2/repository.h>
#include <gtest/gtest.h>
#include <cov/app/raw_object.hh>
#include <cov/git2/error.hh>
#include <cov/git2/global.hh>
#include <cov/report.hh>
#include <filesystem>
#include <string>
#include <string_view>
#include "setup.hh"

namespace cov::app::testing {
	using namespace std::literals;

	TEST(raw_object, parts_of_coverage) {
		git::init memory{};
		auto const root = setup::test_dir() / "raw_object"sv;
		std::error_code ec{};
		std::filesystem::remove_all(root, ec);
		std::filesystem::create_directories(root);

		git_repository* git{};
		ASSERT_EQ(0, git_repository_init(&git, setup::get_path(root / "git"sv).c_str(), true));
		git_repository_free(git);
		auto repo = cov::repository::init(root, root / "cov"sv, root / "git"sv, ec);
		ASSERT_FALSE(ec) << ec.message();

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
}  // namespace cov::app::testing
