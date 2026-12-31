// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <cov/git2/bytes.hh>
#include <cov/io/read_stream.hh>
#include <cov/io/v1/db_object.hh>
#include <cov/io/v1/files.hh>
#include <vector>
#include "setup.hh"

namespace cov::testing {
	using namespace std::literals;
	using namespace git::literals;

	TEST(files, load) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x05\x00\x00\x00"
		    "\x00\x00\x00\x00"

		    // entries
		    "\x05\x00\x00\x00"
		    "\x0E\x00\x00\x00"
		    "\x00\x00\x00\x00"sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		ASSERT_TRUE(result);
		ASSERT_TRUE(result->is_object());
		auto const obj = static_cast<object const*>(result.get());
		ASSERT_EQ(obj_files, obj->type());
		auto const lines = as_a<cov::files>(obj);
		ASSERT_TRUE(lines);
		ASSERT_TRUE(lines->entries().empty());
	}

	TEST(files, load_basic) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x05\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x08\x00\x00\x00"
		    "\x0E\x00\x00\x00"
		    "\x01\x00\x00\x00"

		    "file path\0\0\0"

		    // - path
		    "\x00\x00\x00\x00"
		    // - contents
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - line_total
		    "\xE2\x04\x00\x00"

		    // - lines
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"

		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		ASSERT_TRUE(result);
		ASSERT_TRUE(result->is_object());
		auto const obj = static_cast<object const*>(result.get());
		ASSERT_EQ(obj_files, obj->type());
		auto const files = as_a<cov::files>(obj);
		ASSERT_TRUE(files);
		ASSERT_EQ(1, files->entries().size());

		ASSERT_TRUE(files->by_path("file path"sv));
		ASSERT_FALSE(files->by_path("another path"sv));
	}

	TEST(files, load_ext) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x05\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x08\x00\x00\x00"
		    "\x1C\x00\x00\x00"
		    "\x01\x00\x00\x00"

		    "file path\0\0\0"

		    // - path
		    "\x00\x00\x00\x00"
		    // - contents
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - line_total
		    "\xE2\x04\x00\x00"
		    // - lines
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - functions
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - branches
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		ASSERT_TRUE(result);
		ASSERT_TRUE(result->is_object());
		auto const obj = static_cast<object const*>(result.get());
		ASSERT_EQ(obj_files, obj->type());
		auto const files = as_a<cov::files>(obj);
		ASSERT_TRUE(files);
		ASSERT_EQ(1, files->entries().size());
		ASSERT_TRUE(files->by_path("file path"sv));
		ASSERT_FALSE(files->by_path("another path"sv));
	}

	TEST(files, partial_load_1_no_header) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x05\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x08\x00\x00\x00"
		    "\x0E\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(files, partial_load_2_A_strings_inside_header) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x00\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x08\x00\x00\x00"
		    "\x0E\x00\x00\x00"
		    "\x01\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(files, partial_load_2_B_entry_too_small) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x05\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x08\x00\x00\x00"
		    "\x07\x00\x00\x00"
		    "\x01\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(files, partial_load_2_C_entries_before_strings) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x0C\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x05\x00\x00\x00"
		    "\x07\x00\x00\x00"
		    "\x01\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(files, partial_load_3_strings_too_far) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x08\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x0B\x00\x00\x00"
		    "\x0E\x00\x00\x00"
		    "\x01\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(files, partial_load_4_not_enough_data_for_strings) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x05\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x08\x00\x00\x00"
		    "\x0E\x00\x00\x00"
		    "\x01\x00\x00\x00"

		    // strings
		    "\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(files, partial_load_5_entries_too_far) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x05\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x09\x00\x00\x00"
		    "\x1C\x00\x00\x00"
		    "\x01\x00\x00\x00"

		    // strings
		    "file path\0\0\0"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(files, partial_load_6_not_enough_data_for_entry) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x05\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x08\x00\x00\x00"
		    "\x1C\x00\x00\x00"
		    "\x01\x00\x00\x00"

		    // strings
		    "file path\0\0\0"

		    // - path
		    "\x00\x00\x00\x00"
		    // - contents
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - total
		    "\xE2\x04\x00\x00"
		    // - lines
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(files, partial_load_7_entry_path_invalid) {
		static constexpr auto s =
		    "list\x00\x00\x01\x00"

		    // strings
		    "\x05\x00\x00\x00"
		    "\x03\x00\x00\x00"

		    // entries
		    "\x08\x00\x00\x00"
		    "\x0E\x00\x00\x00"
		    "\x01\x00\x00\x00"

		    // strings
		    "file path\0\0\0"

		    // - path
		    "\x00\x01\x00\x00"
		    // - contents
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    // - total
		    "\xE2\x04\x00\x00"
		    // - lines
		    "\x2C\x01\x00\x00"
		    "\x2B\x01\x00\x00"
		    "\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00\x00"
		    "\x00\x00\x00\x00"
		    ""sv;
		io::bytes_read_stream stream{git::bytes{s.data(), s.size()}};

		io::v1::db_object dbo{};
		dbo.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();

		std::error_code ec{};
		auto const result = dbo.load(git::oid{}, stream, ec);
		ASSERT_TRUE(ec);
		ASSERT_FALSE(result);
	}

	TEST(files, remove) {
		files::builder builder{};
		builder.add_nfo({.path = "Alpha"})
		    .add_nfo({.path = "Beta"})
		    .add_nfo({.path = "Gamma"})
		    .add_nfo({.path = "Delta"});
		ASSERT_TRUE(builder.remove("Beta"));
		ASSERT_FALSE(builder.remove("Epsilon"));
		std::vector<std::string_view> expected = {"Alpha", "Delta", "Gamma"};
		auto result = builder.release();
		std::vector<std::string_view> actual{};
		actual.reserve(result.size());
		for (auto const& ptr : result)
			actual.push_back(ptr->path());
		ASSERT_EQ(expected, actual);
	}
}  // namespace cov::testing
