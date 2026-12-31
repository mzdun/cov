// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <cov/git2/bytes.hh>
#include <cov/io/read_stream.hh>
#include <cov/io/v1/build.hh>
#include <cov/io/v1/db_object.hh>
#include "setup.hh"

namespace cov::testing {
	using namespace std::literals;

	TEST(build, load) {
		static constexpr auto s =
		    "bld \x00\x00\x01\x00"

		    // strings
		    "\x11\x00\x00\x00"
		    "\x01\x00\x00\x00"

		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // propset
		    "\x00\x00\x00\x00"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // strings
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::BUILD, io::v1::handlers::build>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		ASSERT_TRUE(result);
		ASSERT_TRUE(result->is_object());
		auto const obj = static_cast<object const*>(result.get());
		ASSERT_EQ(obj_build, obj->type());
		auto const build = as_a<cov::build>(obj);
		ASSERT_TRUE(build);
		ASSERT_FALSE(build->files_id());
	}

	TEST(build, partial_load_no_space) {
		static constexpr auto s =
		    "bld \x00\x00\x01\x00"

		    // strings
		    "\x12\x00\x00\x00"
		    "\x10\x00\x00\x00"

		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // propset
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::BUILD, io::v1::handlers::build>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(build, partial_load_strings_inside_header) {
		static constexpr auto s =
		    "bld \x00\x00\x01\x00"

		    // strings
		    "\x00\x00\x00\x00"
		    "\x10\x00\x00\x00"

		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // propset
		    "\x00\x00\x00\x00"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::BUILD, io::v1::handlers::build>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(build, partial_load_no_space_for_strings) {
		static constexpr auto s =
		    "bld \x00\x00\x01\x00"

		    // strings
		    "\x12\x00\x00\x00"
		    "\x10\x00\x00\x00"

		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // propset
		    "\x00\x00\x00\x00"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::BUILD, io::v1::handlers::build>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(build, partial_load_no_strings) {
		static constexpr auto s =
		    "bld \x00\x00\x01\x00"

		    // strings
		    "\x11\x00\x00\x00"
		    "\x10\x00\x00\x00"

		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // propset
		    "\x00\x00\x00\x00"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // strings
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::BUILD, io::v1::handlers::build>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(build, partial_load_wrong_string) {
		static constexpr auto s =
		    "bld \x00\x00\x01\x00"

		    // strings
		    "\x11\x00\x00\x00"
		    "\x01\x00\x00\x00"

		    // file list
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // added
		    "\x33\x22\x11\x00\x77\x66\x55\x44"

		    // propset
		    "\x10\x00\x00\x00"

		    // stats
		    "\xE2\x04\x00\x00"
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // strings
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::BUILD, io::v1::handlers::build>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}
}  // namespace cov::testing
