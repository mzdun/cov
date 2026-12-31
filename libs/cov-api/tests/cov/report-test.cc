// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <git2/oid.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <array>
#include <cov/git2/bytes.hh>
#include <cov/git2/error.hh>
#include <cov/io/read_stream.hh>
#include <cov/io/v1/db_object.hh>
#include <cov/io/v1/report.hh>
#include <cov/repository.hh>
#include <ranges>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include "setup.hh"
#include "test_stream.hh"

namespace cov::testing {
	using namespace std::literals;
	namespace {
		static constexpr auto tested_text =
		    "rprt\x00\x00\x01\x00"

		    // strings
		    "\x25\x00\x00\x00"
		    "\x17\x00\x00\x00"

		    // parent report
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // builds ref
		    "\x3C\x00\x00\x00"
		    "\x0D\x00\x00\x00"
		    "\x02\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"
		    // - branch (str)
		    "\x3E\x00\x00\x00"
		    // - author (report_email)
		    "\x2D\x00\x00\x00"
		    "\x46\x00\x00\x00"
		    // - committer (report_email)
		    "\x2D\x00\x00\x00"
		    "\x46\x00\x00\x00"
		    // - message (str)
		    "\x1E\x00\x00\x00"
		    // - commit_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - committed (timestamp)
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // strings
		    // 3456789'123456789'123456789
		    "\"prop\":\"set#1\"\x00"    //  0, 15 :: 0x00
		    "\"prop\":\"set#2\"\x00"    // 15, 15 :: 0x0F
		    "Initial commit\x00"        // 30, 15 :: 0x1E
		    "Johnny Appleseed\x00"      // 45, 17 :: 0x2D
		    "develop\x00"               // 62,  8 :: 0x3E
		    "johnny@appleseed.com\x00"  // 70, 21 :: 0x46
		    "\x00"

		    // prop=set#1
		    // - build_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - propset
		    "\x00\x00\x00\x00"
		    // - stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // prop=set#2
		    // - build_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - propset
		    "\x0F\x00\x00\x00"
		    // - stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    ""sv;
	}  // namespace

	struct report_impl : counted_impl<cov::report> {
		git::oid const& oid() const noexcept override { return state.oid; }
		git::oid const* parent_id() const noexcept override { return nullptr; }
		git::oid const* git_id() const noexcept override { return nullptr; }
		ref_ptr<commit_info> git(repository const&, std::error_code&) const override { return state.commit; }
		ref_ptr<cov::files> files(repository const&, std::error_code&) const override { return {}; }
		sys_seconds add_time_utc() const noexcept override { return state.add_time_utc; }
		io::v1::coverage_stats const& stats() const noexcept override { return state.stats; }
		std::span<std::unique_ptr<cov::report::build> const> entries() const noexcept override { return state.entries; }

		struct state_type {
			git::oid oid;
			ref_ptr<commit_info> commit;
			sys_seconds add_time_utc;
			io::v1::coverage_stats stats;
			std::vector<std::unique_ptr<cov::report::build>> entries;
		} state;
	};

	TEST(report, load) {
		io::bytes_read_stream stream{git::bytes{tested_text.data(), tested_text.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		ASSERT_TRUE(result);
		ASSERT_TRUE(result->is_object());
		auto const obj = static_cast<object const*>(result.get());
		ASSERT_EQ(obj_report, obj->type());
		auto const rprt = as_a<cov::report>(obj);
		ASSERT_TRUE(rprt);

		ASSERT_FALSE(rprt->git_id());
		auto const commit = rprt->git(repository{}, ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(commit);
		ASSERT_EQ(obj_commit_info, commit->type());
		ASSERT_FALSE(commit->oid());
		ASSERT_EQ("develop"sv, commit->branch());
		ASSERT_EQ("Johnny Appleseed"sv, commit->author().name);
		ASSERT_EQ("johnny@appleseed.com"sv, commit->author().email);
		ASSERT_EQ(sys_seconds{0x11223344556677s}, commit->author().date);
		ASSERT_EQ("Johnny Appleseed"sv, commit->committer().name);
		ASSERT_EQ("johnny@appleseed.com"sv, commit->committer().email);
		ASSERT_EQ(sys_seconds{0x11223344556677s}, commit->committer().date);
		ASSERT_EQ(0, commit->committer().utc_offset.count());
		ASSERT_EQ(""sv, commit->encoding());
		ASSERT_EQ("Initial commit"sv, commit->message());
		ASSERT_TRUE(commit->commit_id().is_zero());
		ASSERT_EQ(sys_seconds{0x11223344556677s}, rprt->add_time_utc());
		ASSERT_EQ(1250u, rprt->stats().lines_total);
		ASSERT_EQ(300u, rprt->stats().lines.relevant);
		ASSERT_EQ(299u, rprt->stats().lines.visited);
		ASSERT_FALSE(rprt->parent_id());
		ASSERT_FALSE(rprt->single_build());
		// there is no list to find, and there is no repository to look in
		ASSERT_FALSE(rprt->files(repository{}, ec));
		ASSERT_EQ(ec, git::errc::notfound);

		ASSERT_EQ(2, rprt->entries().size());

		static constexpr std::string_view props[] = {
		    "\"prop\":\"set#1\""sv,
		    "\"prop\":\"set#2\""sv,
		};

		auto prop = props;

		for (auto const& entry : rprt->entries()) {
			auto copy = *prop++;
			ASSERT_TRUE(entry->build_id().is_zero());
			ASSERT_EQ(copy, entry->props_json());
			ASSERT_EQ(1250u, entry->stats().lines_total);
			ASSERT_EQ(300u, entry->stats().lines.relevant);
			ASSERT_EQ(299u, entry->stats().lines.visited);
		}
	}

	TEST(report, load_partial) {
		auto const data = tested_text.substr(0, sizeof(io::v1::report) + sizeof(io::v1::file_header));
		io::bytes_read_stream stream{git::bytes{data.data(), data.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(report, load_partial_no_header) {
		// no file header sizeof means two uints less for report header
		auto const data = tested_text.substr(0, sizeof(io::v1::report));
		io::bytes_read_stream stream{git::bytes{data.data(), data.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(report, load_partial_strings_in_header) {
		auto const data =
		    "rprt\x00\x00\x01\x00"

		    // strings
		    "\x20\x00\x00\x00"
		    "\x10\x00\x00\x00"

		    // parent report
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // builds ref
		    "\x35\x00\x00\x00"
		    "\x0D\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"
		    // - branch (str)
		    "\x20\x00\x00\x00"
		    // - author (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - committer (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - message (str)
		    "\x00\x00\x00\x00"
		    // - commit_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - committed (timestamp)
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{data.data(), data.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(report, load_partial_entry_too_little) {
		auto const data =
		    "rprt\x00\x00\x01\x00"

		    // strings
		    "\x25\x00\x00\x00"
		    "\x10\x00\x00\x00"

		    // parent report
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // builds ref
		    "\x35\x00\x00\x00"
		    "\x0A\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"
		    // - branch (str)
		    "\x20\x00\x00\x00"
		    // - author (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - committer (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - message (str)
		    "\x00\x00\x00\x00"
		    // - commit_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - committed (timestamp)
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{data.data(), data.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(report, load_partial_builds_inside_strings) {
		auto const data =
		    "rprt\x00\x00\x01\x00"

		    // strings
		    "\x25\x00\x00\x00"
		    "\x17\x00\x00\x00"

		    // parent report
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // builds ref
		    "\x3A\x00\x00\x00"
		    "\x0D\x00\x00\x00"
		    "\x02\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"
		    // - branch (str)
		    "\x3E\x00\x00\x00"
		    // - author (report_email)
		    "\x2D\x00\x00\x00"
		    "\x46\x00\x00\x00"
		    // - committer (report_email)
		    "\x2D\x00\x00\x00"
		    "\x46\x00\x00\x00"
		    // - message (str)
		    "\x1E\x00\x00\x00"
		    // - commit_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - committed (timestamp)
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // strings
		    // 3456789'123456789'123456789
		    "\"prop\":\"set#1\"\x00"  //  0, 15 :: 0x00
		    "\"prop\":\"set#2\"\x00"  // 15, 15 :: 0x0F
		    "Initial commit\x00"      // 30, 15 :: 0x1E
		    "Johnny Appleseed\x00"    // 45, 17 :: 0x2D
		    "develop\x00"             // 62,  8 :: 0x3E
		    "johnny@a.com\x00"        // 70, 21 :: 0x46
		    "\x00"

		    // prop=set#1
		    // - build_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - propset
		    "\x00\x00\x00\x00"
		    // - stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // prop=set#2
		    // - build_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - propset
		    "\x0F\x00\x00\x00"
		    // - stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    ""sv;
		io::bytes_read_stream stream{git::bytes{data.data(), data.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(report, load_partial_strings_invalid) {
		std::vector<char> data{tested_text.begin(), tested_text.end()};
		auto& header = *reinterpret_cast<io::v1::report*>((reinterpret_cast<std::uint32_t*>(data.data()) + 2));
		auto const out_of_bounds = static_cast<cov::io::str>(header.strings.size * sizeof(std::uint32_t));
		std::array<io::str*, 6> str_refs = {
		    &header.git.branch,         &header.git.author.name,     &header.git.author.email,
		    &header.git.committer.name, &header.git.committer.email, &header.git.message,
		};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		for (auto& ref : str_refs) {
			io::bytes_read_stream stream{git::bytes{data.data(), data.size()}};

			auto const orig = *ref;
			*ref = out_of_bounds;

			std::error_code ec{};
			auto const result = dbo.load(git::oid{}, stream, ec);
			ASSERT_TRUE(ec);
			ASSERT_FALSE(result);
			*ref = orig;
		}
	}

	TEST(report, load_partial_no_strings) {
		auto const data =
		    "rprt\x00\x00\x01\x00"

		    // strings
		    "\x25\x00\x00\x00"
		    "\x10\x00\x00\x00"

		    // parent report
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // builds ref
		    "\x35\x00\x00\x00"
		    "\x0D\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"
		    // - branch (str)
		    "\x20\x00\x00\x00"
		    // - author (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - committer (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - message (str)
		    "\x00\x00\x00\x00"
		    // - commit_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - committed (timestamp)
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{data.data(), data.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(report, load_partial_strings_too_far) {
		auto const data =
		    "rprt\x00\x00\x01\x00"

		    // strings
		    "\x26\x00\x00\x00"
		    "\x10\x00\x00\x00"

		    // parent report
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // builds ref
		    "\x36\x00\x00\x00"
		    "\x0D\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"
		    // - branch (str)
		    "\x20\x00\x00\x00"
		    // - author (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - committer (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - message (str)
		    "\x00\x00\x00\x00"
		    // - commit_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - committed (timestamp)
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{data.data(), data.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(report, load_partial_no_builds) {
		auto const data =
		    "rprt\x00\x00\x01\x00"

		    // strings
		    "\x25\x00\x00\x00"
		    "\x18\x00\x00\x00"

		    // parent report
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // builds ref
		    "\x3D\x00\x00\x00"
		    "\x0D\x00\x00\x00"
		    "\x02\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"
		    // - branch (str)
		    "\x20\x00\x00\x00"
		    // - author (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - committer (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - message (str)
		    "\x00\x00\x00\x00"
		    // - commit_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - committed (timestamp)
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // strings
		    // 3456789'123456789'123456789
		    "Initial commit\x00"        //  0, 15 :: 0x00
		    "Johnny Appleseed\x00"      // 15, 17 :: 0x0F
		    "develop\x00"               // 32,  8 :: 0x20
		    "johnny@appleseed.com\x00"  // 40, 21 :: 0x28
		    "{\"prop\":\"set#1\"}\x00"  // 61, 17 :: 0x3D
		    "{\"prop\":\"set#2\"}\x00"  // 78, 17 :: 0x4E
		    "\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{data.data(), data.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(report, load_partial_builds_too_far) {
		auto const data =
		    "rprt\x00\x00\x01\x00"

		    // strings
		    "\x25\x00\x00\x00"
		    "\x18\x00\x00\x00"

		    // parent report
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // builds ref
		    "\x3E\x00\x00\x00"
		    "\x0D\x00\x00\x00"
		    "\x02\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"
		    // - branch (str)
		    "\x20\x00\x00\x00"
		    // - author (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - committer (report_email)
		    "\x0F\x00\x00\x00"
		    "\x28\x00\x00\x00"
		    // - message (str)
		    "\x00\x00\x00\x00"
		    // - commit_id (oid)
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - committed (timestamp)
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // strings
		    // 3456789'123456789'123456789
		    "Initial commit\x00"        //  0, 15 :: 0x00
		    "Johnny Appleseed\x00"      // 15, 17 :: 0x0F
		    "develop\x00"               // 32,  8 :: 0x20
		    "johnny@appleseed.com\x00"  // 40, 21 :: 0x28
		    "{\"prop\":\"set#1\"}\x00"  // 61, 17 :: 0x3D
		    "{\"prop\":\"set#2\"}\x00"  // 78, 17 :: 0x4E
		    "\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{data.data(), data.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(report, store) {
		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		auto const obj = make_ref<report_impl>();
		obj->state = {.oid = {},
		              .commit = commit_info::create(git::oid{}, "develop"sv,
		                                            {.name = "Johnny Appleseed"sv,
		                                             .email = "johnny@appleseed.com"sv,
		                                             .date = sys_seconds{0x11223344556677s}},
		                                            {.name = "Johnny Appleseed"sv,
		                                             .email = "johnny@appleseed.com"sv,
		                                             .date = sys_seconds{0x11223344556677s}},
		                                            {}, "Initial commit"sv),
		              .add_time_utc = sys_seconds{0x11223344556677s},
		              .stats =
		                  {
		                      .lines_total = 1250,
		                      .lines = {.relevant = 300, .visited = 299},
		                      .functions = io::v1::stats::init(),
		                      .branches = io::v1::stats::init(),
		                  },
		              .entries = cov::report::builder{}
		                             .add_nfo({
		                                 .build_id{},
		                                 .props = "\"prop\":\"set#1\"",
		                                 .stats =
		                                     {
		                                         .lines_total = 1250,
		                                         .lines = {.relevant = 300, .visited = 299},
		                                         .functions = io::v1::stats::init(),
		                                         .branches = io::v1::stats::init(),
		                                     },
		                             })
		                             .add_nfo(
		                                 {
		                                     .build_id{},
		                                     .props = "\"prop\":\"set#2\"",
		                                     .stats =
		                                         {
		                                             .lines_total = 1250,
		                                             .lines = {.relevant = 300, .visited = 299},
		                                             .functions = io::v1::stats::init(),
		                                             .branches = io::v1::stats::init(),
		                                         },
		                                 })
		                             .release()};

		for (size_t limit = 4 * sizeof(uint32_t); limit < tested_text.size(); limit += sizeof(uint32_t)) {
			test_stream stream{};
			stream.free_size = limit;

			auto const result = dbo.store(obj, stream);
			ASSERT_FALSE(result);
			ASSERT_EQ(tested_text.substr(0, limit), stream.view());
		}

		{
			test_stream stream{};
			auto const result = dbo.store(obj, stream);
			ASSERT_TRUE(result);
			ASSERT_EQ(tested_text, stream.view());
		}
	}

	TEST(report, v1_file_list) {
		auto const files_id = git::oid::from("7698a173c0f8b9c38bd853ba767c71df40b9f669"sv);

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();

		auto const reload = [&](std::vector<std::unique_ptr<cov::report::build>>&& builds) {
			auto const obj = cov::report::create(git::oid{}, commit_info::create(git::oid{}, {}, {}, {}, {}, {}), {},
			                                     {}, std::move(builds));
			test_stream out{};
			if (!dbo.store(obj, out)) return ref_ptr<cov::report>{};
			auto const text = out.view();
			io::bytes_read_stream in{git::bytes{text.data(), text.size()}};
			std::error_code ec{};
			auto const result = dbo.load(git::oid{}, in, ec);
			if (ec || !result || !result->is_object()) return ref_ptr<cov::report>{};
			return as_a<cov::report>(ref_ptr{borrow(static_cast<object*>(result.get()))});
		};

		auto const single = reload(cov::report::builder{}.add_nfo({.files_id = files_id}).release());
		ASSERT_TRUE(single);
		ASSERT_TRUE(single->single_build());
		ASSERT_TRUE(single->single_build()->files_id());
		ASSERT_EQ(files_id, *single->single_build()->files_id());

		// v1 has only one list, so it does not know which list is from which build
		auto const both = reload(cov::report::builder{}
		                             .add_nfo({.files_id = files_id, .props = R"("os":"linux")"})
		                             .add_nfo({.files_id = files_id, .props = R"("os":"win32")"})
		                             .release());
		ASSERT_TRUE(both);
		ASSERT_FALSE(both->single_build());
		ASSERT_EQ(2, both->entries().size());
		for (auto const& build : both->entries())
			ASSERT_FALSE(build->files_id());
	}

	TEST(report, stats_calc) {
		static constexpr io::v1::coverage_stats stats{
		    .lines_total = 1'000'000,
		    .lines = {.relevant = 1'000'000, .visited = 657'823},
		    .functions = io::v1::stats::init(),
		    .branches = io::v1::stats::init(),
		};

		static constexpr std::tuple<unsigned char, io::v1::stats::ratio<>> tests[] = {
		    {0u, {66u, 0u, 0u}},         {1u, {65u, 8u, 1u}},       {2u, {65u, 78u, 2u}},
		    {3u, {65u, 782u, 3u}},       {4u, {65u, 7823u, 4u}},    {5u, {65u, 78230u, 5u}},
		    {6u, {65u, 782300u, 6u}},    {7u, {65u, 7823000u, 7u}}, {8u, {65u, 78230000u, 8u}},
		    {9u, {65u, 782300000u, 9u}},
		};

		for (auto const& [digits, expected] : tests) {
			auto const actual = stats.lines.calc(digits);
			EXPECT_EQ(expected, actual) << "Digits: " << static_cast<unsigned>(digits);
		}
	}

	TEST(report, build_builder) {
		cov::report::builder builder{};
		builder.add_nfo({.props = R"("os":"qnx")"})
		    .add_nfo({.props = R"("os":"ubuntu")"})
		    .add_nfo({.props = R"("os":"win32")"})
		    .add_nfo({.props = R"("os":"win64")"});
		ASSERT_TRUE(builder.remove(R"("os":"qnx")"));
		ASSERT_FALSE(builder.remove(R"("os":"windows")"));
		std::vector<std::string_view> expected = {R"("os":"ubuntu")", R"("os":"win32")", R"("os":"win64")"};

		auto result = builder.release();
		std::vector<std::string_view> actual{};
		actual.reserve(result.size());
		for (auto const& ptr : result) {
			actual.push_back(ptr->props_json());
		}
		ASSERT_EQ(expected, actual);
	}

	TEST(report, cmd_line_props) {
		std::array args = {
		    "prop5=false"s,        "prop6='single'"s,    "prop7='missing"s,  "prop8=  still missing' "s,
		    "prop1=value"s,        "prop2=\"123\""s,     "prop3   = 123"s,   "prop4=true"s,
		    "   prop11=\"mixed'"s, "prop12='mixed\"\t"s, "prop9=\"missing"s, "prop10=still missing\"\n\r"s,
		};
		auto const expected =
		    "\"prop5\":false,"
		    "\"prop6\":\"single\","
		    "\"prop7\":\"missing\","
		    "\"prop8\":\"still missing'\","
		    "\"prop1\":\"value\","
		    "\"prop2\":\"123\","
		    "\"prop3\":123,"
		    "\"prop4\":true,"
		    "\"prop11\":\"mixed'\","
		    "\"prop12\":\"mixed\\\"\","
		    "\"prop9\":\"missing\","
		    "\"prop10\":\"still missing\\\"\""sv;
		auto const actual = cov::report::builder::properties(args);
		ASSERT_EQ(expected, actual);
	}
}  // namespace cov::testing
