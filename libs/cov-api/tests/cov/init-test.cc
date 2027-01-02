// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <algorithm>
#include <cov/discover.hh>
#include <cov/error.hh>
#include <cov/git2/config.hh>
#include <cov/git2/global.hh>
#include <cov/init.hh>
#include <cov/io/file.hh>
#include <cstdio>
#include <string>
#include <vector>
#include "path-utils.hh"
#include "setup.hh"

#ifdef _WIN32
#define NOMINMAX
#include <Windows.h>
#endif

namespace cov::testing {
	std::optional<std::string> core_gitdir(path const& base_dir) {
		auto config = git::config::create();
		if (config.add_file_ondisk(setup::get_path(base_dir / "config"sv).c_str())) return std::nullopt;
		return config.get_string("core.gitdir");
	}

	struct init_test {
		std::string_view name{};
		struct {
			std::string_view location{};
			std::string_view git{};
			init_options opts{};
		} repo{};
		std::vector<path_info> steps{};
		struct {
			std::string_view expected_git{};
			bool error{false};
			bool may_have_root_name{false};
		} expected{};

		friend std::ostream& operator<<(std::ostream& out, init_test const& param) { return out << param.name; }
	};

	class init : public ::testing::TestWithParam<init_test> {
	protected:
		void assert_tree(path const& result, std::string_view const& gitdir, bool may_have_root_name) {
			std::vector<entry_t> entries;
			for (auto const& entry : recursive_directory_iterator{result}) {
				entries.push_back({setup::get_path(proximate(entry.path(), result)), entry.status().type()});
			}
			std::sort(entries.begin(), entries.end());

			std::vector<entry_t> const expected_tree{
			    {"HEAD"s, file_type::regular},
			    {"config"s, file_type::regular},
			    {"gitdir"s, file_type::regular},
			    {"objects"s, file_type::directory},
			    {"objects/coverage"s, file_type::directory},
			    {"objects/pack"s, file_type::directory},
			    {"refs"s, file_type::directory},
			    {"refs/heads"s, file_type::directory},
			    {"refs/tags"s, file_type::directory},
			};

			ASSERT_EQ(expected_tree, entries);

			auto dir = core_gitdir(result);
			ASSERT_TRUE(dir);
			auto const git = setup::make_u8path(gitdir);
			auto const actual = setup::make_u8path(*dir);
			if (git != actual && may_have_root_name) {
				if (actual.has_root_name()) *dir = setup::get_path("/" / actual.relative_path());
			}
			ASSERT_EQ(gitdir, *dir);
		}

		template <std::same_as<path_info>... PathInfo>
		void make_setup(PathInfo&&... items) {
			std::error_code ec{};
			path_info::op({items...}, ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}
	};

	TEST_P(init, repo) {
		auto const& [_, repo, steps, expected] = GetParam();

		git::init init{};

		std::error_code ec{};
		path_info::op(steps, ec);
		ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';

		auto const result =
		    init_repository(setup::test_dir() / repo.location, setup::test_dir() / repo.git, ec, repo.opts);

		if (!expected.error) {
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ' ' << ec.value()
			                 << ')';
			ASSERT_EQ(setup::get_path(setup::test_dir() / repo.location), setup::get_path(result));

			assert_tree(result, expected.expected_git, expected.may_have_root_name);
		} else {
			ASSERT_TRUE(ec);
			ASSERT_TRUE(result.empty());
		}
	}

#ifdef _WIN32
	// Picks a drive letter not in use. A letter mapped to an unreachable network share would make the test wait for
	// the server for about a minute.
	std::string_view other_drive_git() {
		static std::string const result = [] {
			auto const used = GetLogicalDrives();
			auto letter = 'Z';
			while (letter > 'D' && (used & (1u << (letter - 'A'))))
				--letter;
			return std::string{letter} + ":/1234567890aswedferckarek/project/.git";
		}();
		return result;
	}
#endif

	static init_test const tests[] = {
	    {
	        "inside_git"sv,
	        {"iniside_git/.git/.covdata"sv, "iniside_git/.git"sv},
	        make_setup(remove_all("iniside_git"sv), create_directories("iniside_git/.git"sv)),
	        {".."sv},
	    },

	    {
	        "outside_git"sv,
	        {
	            "outside_git/.covdata"sv,
	            "/1234567890aswedferckarek/project/.git"sv,
	        },
	        make_setup(remove_all("outside_git"sv), create_directories("outside_git"sv)),
	        {
	            .expected_git = "/1234567890aswedferckarek/project/.git"sv,
	            .may_have_root_name = true,
	        },
	    },

#ifdef WIN32
	    {
	        "outside_git_win32"sv,
	        {
	            "outside_git/.covdata"sv,
	            other_drive_git(),
	        },
	        make_setup(remove_all("outside_git"sv), create_directories("outside_git"sv)),
	        {other_drive_git()},
	    },
#endif

	    {
	        "beside_git"sv,
	        {"beside_git/.covdata"sv, "beside_git/project/.git"sv},
	        make_setup(remove_all("beside_git"sv), create_directories("beside_git"sv)),
	        {"../project/.git"sv},
	    },

	    {
	        "preexisting"sv,
	        {"preexisting"sv},
	        make_setup(remove_all("preexisting"sv),
	                   create_directories("preexisting/objects/coverage"sv),
	                   touch("preexisting/config"sv),
	                   touch("preexisting/HEAD"sv)),
	        {.error = true},
	    },

	    {
	        "preexisting_reinit"sv,
	        {"preexisting"sv, {}, {.flags = init_options::reinit}},
	        make_setup(remove_all("preexisting"sv),
	                   create_directories("preexisting/objects/coverage"sv),
	                   touch("preexisting/config"sv),
	                   touch("preexisting/HEAD"sv)),
	        {".."sv},
	    },

	    {
	        "with_cleanup"sv,
	        {"with_cleanup"sv, {}, {.flags = init_options::reinit}},
	        make_setup(remove_all("with_cleanup"sv),
	                   create_directories("with_cleanup/objects"sv),
	                   touch("with_cleanup/objects/pack"sv)),
	        {.error = true},
	    },

	    {
	        "with_cleanup_2"sv,
	        {"with_cleanup"sv, {}, {.flags = init_options::reinit}},
	        make_setup(remove_all("with_cleanup"sv),
	                   create_directories("with_cleanup/objects"sv),
	                   create_directories("with_cleanup/HEAD"sv)),
	        {.error = true},
	    },
	};

	INSTANTIATE_TEST_SUITE_P(tests, init, ::testing::ValuesIn(tests));

	class init_link : public ::testing::Test {
	protected:
		void SetUp() override {
			std::error_code ec{};
			path_info::op({remove_all("init_link"sv), create_directories("init_link/project/.git"sv)}, ec);
			ASSERT_FALSE(ec) << ec.message();
		}

		std::error_code run(path const& cov_dir, int flags) {
			std::error_code ec{};
			init_repository(cov_dir, git_dir_, ec, {.flags = flags});
			return ec;
		}

		std::string link_text() const {
			auto const in = io::fopen(link_);
			return in ? in.read_line() : std::string{};
		}

		path discovered() const {
			std::error_code ec{};
			return discover_repository(git_dir_, ec);
		}

		git::init memory_{};
		path root_{weakly_canonical(setup::test_dir() / "init_link"sv)};
		path git_dir_{root_ / "project/.git"sv};
		path link_{git_dir_ / ".covdata"sv};
	};

	TEST_F(init_link, outside) {
		ASSERT_FALSE(run(root_ / "first"sv, init_options::link));
		EXPECT_EQ("covdata: ../../first"sv, link_text());
		EXPECT_EQ(root_ / "first"sv, discovered());
	}

	TEST_F(init_link, existing_link) {
		ASSERT_FALSE(run(root_ / "first"sv, init_options::link));

		EXPECT_EQ(errc::already_linked, run(root_ / "second"sv, init_options::link));
		EXPECT_FALSE(exists(root_ / "second"sv));
		EXPECT_EQ(root_ / "first"sv, discovered());

		// neither of them is removed
		ASSERT_FALSE(run(root_ / "second"sv, init_options::link | init_options::reinit));
		EXPECT_EQ(root_ / "second"sv, discovered());
		EXPECT_TRUE(exists(root_ / "first/HEAD"sv));
	}

	TEST_F(init_link, existing_repository) {
		ASSERT_FALSE(run(link_, 0));
		EXPECT_EQ(errc::already_linked, run(root_ / "first"sv, init_options::link));
		EXPECT_EQ(link_, discovered());

		ASSERT_FALSE(run(root_ / "first"sv, init_options::link | init_options::reinit));
		EXPECT_TRUE(is_regular_file(link_));
		EXPECT_EQ(root_ / "first"sv, discovered());
	}

	TEST_F(init_link, link_to_nothing) {
		ASSERT_FALSE(run(root_ / "first"sv, init_options::link));
		remove_all(root_ / "first"sv);
		EXPECT_EQ(errc::already_linked, run(root_ / "second"sv, init_options::link));
		EXPECT_EQ("covdata: ../../first"sv, link_text());
	}

	TEST_F(init_link, repository_in_place_of_link) {
		ASSERT_FALSE(run(root_ / "first"sv, init_options::link));

		EXPECT_EQ(std::errc::file_exists, run(link_, 0));
		EXPECT_EQ(root_ / "first"sv, discovered());

		ASSERT_FALSE(run(link_, init_options::reinit));
		EXPECT_EQ(link_, discovered());
		EXPECT_TRUE(exists(root_ / "first/HEAD"sv));
	}

	TEST_F(init_link, existing_target) {
		ASSERT_FALSE(run(root_ / "first"sv, 0));
		EXPECT_EQ(std::errc::file_exists, run(root_ / "first"sv, init_options::link));
		EXPECT_FALSE(exists(link_));
	}
}  // namespace cov::testing
