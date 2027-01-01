// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/encoding.hh>
#include <string>
#include <string_view>

namespace cov::testing {
	using namespace std::literals;

#define BAD "\xEF\xBF\xBD"

	TEST(encoding, valid_utf8) {
		for (auto const text : {""sv, "ascii\n"sv, "za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87"sv, "\xE0\xA0\x80"sv,
		                        "\xED\x9F\xBF\xEE\x80\x80"sv, "\xF0\x90\x80\x80"sv, "\xF4\x8F\xBF\xBF"sv}) {
			EXPECT_TRUE(is_utf8(text)) << text;
			for (auto const encoding : {""sv, "UTF-8"sv, "utf8"sv}) {
				EXPECT_EQ(text, to_utf8(text, encoding));
			}
		}
	}

	TEST(encoding, invalid_utf8) {
		struct {
			std::string_view text;
			std::string_view expected;
		} const tests[] = {
		    {"Pawe\xB3 J."sv, "Pawe" BAD " J."sv},
		    {"\xC0\xAF"sv, BAD BAD ""sv},
		    {"\xC5"sv, BAD ""sv},
		    {"\xC5z"sv, BAD "z"sv},
		    {"\xE2\x82"sv, BAD ""sv},
		    {"\xE2\x82z"sv, BAD "z"sv},
		    {"\xE0\x80\x80"sv, BAD BAD BAD ""sv},
		    {"\xED\xA0\x80"sv, BAD BAD BAD ""sv},
		    {"\xF4\x90\x80\x80"sv, BAD BAD BAD BAD ""sv},
		    {"\xFF"sv, BAD ""sv},
		};
		for (auto const& [text, expected] : tests) {
			EXPECT_FALSE(is_utf8(text)) << expected;
			EXPECT_EQ(expected, to_utf8(text, {}));
			EXPECT_TRUE(is_utf8(to_utf8(text, {})));
		}
	}

	TEST(encoding, known) {
		EXPECT_EQ(""sv, to_utf8({}, "ISO-8859-2"sv));
		EXPECT_EQ("Pawe\xC5\x82, zmie\xC5\x84 \xC4\x99"sv, to_utf8("Pawe\xB3, zmie\xF1 \xEA"sv, "ISO-8859-2"sv));
		EXPECT_EQ("Pawe\xC5\x82"sv, to_utf8("Pawe\xB3"sv, "latin2"sv));
		EXPECT_EQ("\xC5\x9B"sv, to_utf8("\x9C"sv, "windows-1250"sv));
		EXPECT_EQ("\xE6\x97\xA5\xE6\x9C\xAC <"sv, to_utf8("\x93\xFA\x96\x7B <"sv, "Shift_JIS"sv));
		// has '<' inside of a character
		EXPECT_EQ("\xE5\xAE\x9F"sv, to_utf8("\x1B$B<B\x1B(B"sv, "ISO-2022-JP"sv));
		// longer than any internal buffer
		std::string source(5000, '\xB3'), expected{};
		for (size_t index = 0; index < source.size(); ++index)
			expected += "\xC5\x82"sv;
		EXPECT_EQ(expected, to_utf8(source, "ISO-8859-2"sv));
	}

	TEST(encoding, not_valid_in_known) {
		// not a lead byte, then a character without the second byte
		EXPECT_EQ("a" BAD "b"sv, to_utf8("a\xFF"
		                                 "b"sv,
		                                 "EUC-JP"sv));
		EXPECT_EQ("a" BAD ""sv, to_utf8("a\xC6"sv, "EUC-JP"sv));
	}

	TEST(encoding, unknown) {
		for (auto const encoding :
		     {"no-such-encoding"sv, "../ISO-8859-2"sv, "ISO-8859-2//IGNORE"sv, "ISO-8859-2,swaplfnl"sv, "ISO 8859"sv}) {
			EXPECT_EQ("Pawe" BAD " \xC5\x82"sv, to_utf8("Pawe\xB3 \xC5\x82"sv, encoding)) << encoding;
		}
		EXPECT_EQ("text"sv, to_utf8("text"sv, std::string(100, 'x')));
	}
}  // namespace cov::testing
