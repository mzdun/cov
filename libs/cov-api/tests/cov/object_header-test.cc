// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <cov/io/db_object.hh>
#include <cov/io/v1/line_coverage.hh>
#include <cov/report.hh>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include "setup.hh"
#include "test_stream.hh"

namespace cov::testing {
	using namespace std::literals;
	using ::testing::_;
	using ::testing::TestWithParam;
	using ::testing::ValuesIn;

	namespace {
		class mock_typed_handler : public io::db_handler_for<cov::line_coverage> {
		public:
			MOCK_METHOD(ref_ptr<counted>,
			            load,
			            (git::oid_view id, git::bytes payload, std::error_code& ec),
			            (const, override));
			MOCK_METHOD(bool, store, (ref_ptr<counted> const& obj, std::string& payload), (const, override));
		};

		// keeps the payload in the line_count
		struct size_handler : io::db_handler_for<cov::line_coverage> {
			ref_ptr<counted> load(git::oid_view, git::bytes payload, std::error_code&) const override {
				return cov::line_coverage::create(static_cast<uint32_t>(payload.size()), {});
			}
			bool store(ref_ptr<counted> const& obj, std::string& payload) const override {
				auto const* lines = as_a<cov::line_coverage>(static_cast<object const*>(obj.get()));
				payload.append(lines->line_count(), '#');
				return true;
			}
		};

		git::bytes as_bytes(std::string_view text) { return git::bytes{text}; }

		constexpr auto lines_v1 =
		    "lnes\x00\x00\x01\x00"
		    "\x01\x00\x00\x00"
		    "\x20\x00\x00\x80"sv;
	}  // namespace

	struct header_test {
		std::string_view title{};
		std::string_view data{};
		io::errc expected{};

		friend std::ostream& operator<<(std::ostream& out, header_test const& test) { return out << test.title; }
	};

	class bad_object_header : public TestWithParam<header_test> {};

	TEST_P(bad_object_header, load) {
		auto const& [_1, data, expected] = GetParam();

		auto handler = std::make_unique<mock_typed_handler>();
		EXPECT_CALL(*handler, load(_, _, _)).Times(0);
		io::db_object dbo{};
		dbo.add_handler("lines"sv, std::move(handler));

		std::error_code ec{};
		ASSERT_FALSE(dbo.load(git::oid{}, as_bytes(data), ec));
		ASSERT_EQ(ec, expected);
	}

	static constexpr header_test bad_headers[] = {
	    {"empty"sv, ""sv, io::errc::bad_syntax},
	    {"no NUL"sv, "lines 3"sv, io::errc::bad_syntax},
	    {"no space"sv, "lines\0abc"sv, io::errc::bad_syntax},
	    {"space after NUL"sv, "lines\0 3"sv, io::errc::bad_syntax},
	    {"no type"sv, " 3\0abc"sv, io::errc::bad_syntax},
	    {"upper case"sv, "Lines 3\0abc"sv, io::errc::bad_syntax},
	    {"no size"sv, "lines \0"sv, io::errc::bad_syntax},
	    {"two spaces"sv, "lines  3\0abc"sv, io::errc::bad_syntax},
	    {"space after size"sv, "lines 3 \0abc"sv, io::errc::bad_syntax},
	    {"leading zero"sv, "lines 03\0abc"sv, io::errc::bad_syntax},
	    {"zeros"sv, "lines 00\0"sv, io::errc::bad_syntax},
	    {"plus"sv, "lines +3\0abc"sv, io::errc::bad_syntax},
	    {"minus"sv, "lines -3\0abc"sv, io::errc::bad_syntax},
	    {"hexadecimal"sv, "lines 0x3\0abc"sv, io::errc::bad_syntax},
	    {"size wrapping around to 3"sv, "lines 18446744073709551619\0abc"sv, io::errc::bad_syntax},
	    {"truncated"sv, "lines 4\0abc"sv, io::errc::bad_syntax},
	    {"too long"sv, "lines 2\0abc"sv, io::errc::bad_syntax},
	    {"unknown type"sv, "line 3\0abc"sv, io::errc::unknown_type},
	    {"unknown longer type"sv, "liness 3\0abc"sv, io::errc::unknown_type},
	    // still v1, not a wrong header
	    {"unregistered v1"sv, lines_v1, io::errc::unknown_magic},
	    {"v1 with bad version"sv, "lnes\x00\x00\x02\x00"sv, io::errc::unsupported_version},
	    {"only the magic"sv, "lnes"sv, io::errc::bad_syntax},
	    {"less than the magic"sv, "lne"sv, io::errc::bad_syntax},
	};

	INSTANTIATE_TEST_SUITE_P(tests, bad_object_header, ValuesIn(bad_headers));

	TEST(object_header, load) {
		static constexpr auto data = "lines 5\0a\0b c"sv;
		auto const id = git::oid::from("7698a173c0f8b9c38bd853ba767c71df40b9f669"sv);
		auto const obj = cov::line_coverage::create(1, {});

		auto handler = std::make_unique<mock_typed_handler>();
		EXPECT_CALL(*handler, load(_, _, _))
		    .WillOnce([&](git::oid_view actual, git::bytes payload, std::error_code&) -> ref_ptr<counted> {
			    EXPECT_EQ(id, actual.oid());
			    EXPECT_EQ("a\0b c"sv,
			              (std::string_view{reinterpret_cast<char const*>(payload.data()), payload.size()}));
			    return obj;
		    });
		io::db_object dbo{};
		dbo.add_handler("lines"sv, std::move(handler));

		std::error_code ec{};
		auto const result = dbo.load(id, as_bytes(data), ec);
		ASSERT_FALSE(ec);
		ASSERT_EQ(obj.get(), result.get());
	}

	TEST(object_header, load_empty_payload) {
		io::db_object dbo{};
		dbo.add_handler<size_handler>("lines"sv);

		std::error_code ec{};
		ASSERT_TRUE(dbo.load(git::oid{}, as_bytes("lines 0\0"sv), ec));
		ASSERT_FALSE(ec);
	}

	TEST(object_header, removed_handler) {
		io::db_object dbo{};
		std::error_code ec{};

		dbo.add_handler<size_handler>("lines"sv);
		dbo.remove_handler("functions"sv);
		ASSERT_TRUE(dbo.load(git::oid{}, as_bytes("lines 0\0"sv), ec));

		dbo.add_handler("lines"sv, {});
		ASSERT_FALSE(dbo.load(git::oid{}, as_bytes("lines 0\0"sv), ec));
		ASSERT_EQ(ec, io::errc::unknown_type);
	}

	TEST(object_header, store) {
		io::db_object dbo{};
		dbo.add_handler<size_handler>("lines"sv);

		for (auto const& [count, expected] : {std::pair{0u, "lines 0\0"sv}, std::pair{3u, "lines 3\0###"sv},
		                                      std::pair{12u, "lines 12\0############"sv}}) {
			test_stream out{};
			ASSERT_TRUE(dbo.store(cov::line_coverage::create(count, {}), out));
			ASSERT_EQ(expected, out.view());

			std::error_code ec{};
			auto const loaded = dbo.load(git::oid{}, as_bytes(out.view()), ec);
			ASSERT_FALSE(ec);
			ASSERT_TRUE(loaded);
			auto const* lines = as_a<cov::line_coverage>(static_cast<object const*>(loaded.get()));
			ASSERT_TRUE(lines);
			ASSERT_EQ(count, lines->line_count());
		}
	}

	TEST(object_header, store_limited) {
		static constexpr auto expected = "lines 3\0###"sv;
		io::db_object dbo{};
		dbo.add_handler<size_handler>("lines"sv);

		for (size_t limit = 0; limit < expected.size(); ++limit) {
			test_stream out{};
			out.free_size = limit;
			ASSERT_FALSE(dbo.store(cov::line_coverage::create(3, {}), out)) << limit;
		}
	}

	TEST(object_header, nothing_is_stored_after_an_error) {
		auto handler = std::make_unique<mock_typed_handler>();
		EXPECT_CALL(*handler, store(_, _)).WillOnce([](ref_ptr<counted> const&, std::string& payload) {
			payload = "partial"s;
			return false;
		});
		io::db_object dbo{};
		dbo.add_handler("lines"sv, std::move(handler));
		dbo.v1().add_handler<io::v1::OBJECT::COVERAGE, io::v1::handlers::line_coverage>();

		test_stream out{};
		ASSERT_FALSE(dbo.store(cov::line_coverage::create(33, {}), out));
		ASSERT_EQ(""sv, out.view());
		ASSERT_FALSE(dbo.store({}, out));
	}

	TEST(object_header, both_formats) {
		io::db_object dbo{};
		dbo.v1().add_handler<io::v1::OBJECT::COVERAGE, io::v1::handlers::line_coverage>();
		auto const lines = cov::line_coverage::create(33, {});

		{
			// the old format is only read
			test_stream out{};
			ASSERT_FALSE(dbo.store(lines, out));
			ASSERT_EQ(""sv, out.view());
		}

		dbo.add_handler<size_handler>("lines"sv);
		{
			test_stream out{};
			ASSERT_TRUE(dbo.store(lines, out));
			ASSERT_EQ("lines 33\0"s + std::string(33, '#'), out.view());
		}
		{
			// the other types are not affected
			test_stream out{};
			ASSERT_FALSE(dbo.store(cov::function_coverage::create({}), out));
		}

		std::error_code ec{};
		auto const loaded = dbo.load(git::oid{}, as_bytes(lines_v1), ec);
		ASSERT_FALSE(ec);
		ASSERT_TRUE(loaded);
		auto const* old = as_a<cov::line_coverage>(static_cast<object const*>(loaded.get()));
		ASSERT_TRUE(old);
		ASSERT_EQ(33u, old->line_count());
	}
}  // namespace cov::testing
