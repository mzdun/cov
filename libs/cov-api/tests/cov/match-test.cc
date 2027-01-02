// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <array>
#include <cov/hash/match.hh>
#include <cov/hash/md5.hh>   //*
#include <cov/hash/sha1.hh>  //*
#include <string_view>
#include <utility>
#include <print>  //*

using namespace std::literals;

namespace hash {
	std::ostream& operator<<(std::ostream& os, algorithm alg) {
#define CASE(NAME)        \
	case algorithm::NAME: \
		return os << "algorithm::" #NAME ""sv
		switch (alg) {
			CASE(unknown);
			CASE(md5);
			CASE(sha1);
			CASE(sha256);
		}
#undef CASE
		return os << "algorithm{"sv << std::to_underlying(alg) << '}';
	}

	std::ostream& operator<<(std::ostream& os, matching m) {
#define CASE(NAME)       \
	case matching::NAME: \
		return os << "matching::" #NAME ""sv
		switch (m) {
			CASE(none);
			CASE(exactly);
			CASE(with_different_newlines);
		}
#undef CASE
		return os << "matching{"sv << std::to_underlying(m) << '}';
	}
};  // namespace hash

namespace hash::testing {
	struct digest_testcase {
		std::string_view digest;
		std::pair<algorithm, std::string_view> expected;

		friend std::ostream& operator<<(std::ostream& os, digest_testcase const& tc) {
			return os << '"' << tc.digest << "\"sv"sv;
		}
	};

	struct match_testcase {
		std::string_view name;
		std::string_view digest;
		std::string_view contents;
		matching expected;

		friend std::ostream& operator<<(std::ostream& os, match_testcase const& tc) { return os << tc.name; }
	};

	class digest : public ::testing::TestWithParam<digest_testcase> {};
	TEST_P(digest, parse) {
		auto const& [input, expected] = GetParam();
		auto const actual = parse_digest(input);
		EXPECT_EQ(actual, expected);
	}

	class match : public ::testing::TestWithParam<match_testcase> {};
	TEST_P(match, simple) {
		auto const& [_, digest, contents, expected] = GetParam();
		auto const actual = ::hash::match(digest, git::bytes{contents});
		EXPECT_EQ(actual, expected);
	}

	TEST_P(match, direct) {
		auto const& [_, digest, contents, expected] = GetParam();
		auto const& [algo, hex] = ::hash::parse_digest(digest);
		auto const actual = ::hash::match(algo, hex, git::bytes{contents});
		EXPECT_EQ(actual, expected);
	}

	consteval digest_testcase make_digest(std::string_view input, algorithm alg, std::string_view hex) {
		return {.digest = input, .expected = {alg, hex}};
	}

	static constexpr auto digest_tests = std::array{
	    make_digest("md5:0123456789abcdef"sv, algorithm::md5, "0123456789abcdef"sv),
	    make_digest("sha:0123456789abcdef"sv, algorithm::sha1, "0123456789abcdef"sv),
	    make_digest("sha1:0123456789abcdef"sv, algorithm::sha1, "0123456789abcdef"sv),
	    make_digest("sha256:0123456789abcdef"sv, algorithm::sha256, "0123456789abcdef"sv),
	    // canary for future expansions
	    make_digest("sha512:0123456789abcdef"sv, algorithm::unknown, "0123456789abcdef"sv),
	    make_digest("no-such:0123456789abcdef"sv, algorithm::unknown, "0123456789abcdef"sv),
	    make_digest(":0123456789abcdef"sv, algorithm::unknown, "0123456789abcdef"sv),
	    make_digest("md5,0123456789abcdef"sv, algorithm::unknown, "md5,0123456789abcdef"sv),
	};

	static constexpr auto multiline_linux = "first line\nsecond line\nthird line\n"sv;
	static constexpr auto multiline_linux_md5 = "md5:d967459726a9efe87fbaf589c7218a59"sv;
	static constexpr auto multiline_linux_sha1 = "sha1:8681039c1677414d9b7bf89177432686f4cb3e25"sv;
	static constexpr auto multiline_linux_sha = "sha:8681039c1677414d9b7bf89177432686f4cb3e25"sv;
	static constexpr auto multiline_linux_sha256 =
	    "sha256:9abafa0639f1e151c04ef75dfaeb2572c71ab55f5967435508d7cad70d7662d5"sv;
	static constexpr auto multiline_dos = "first line\r\nsecond line\r\nthird line\r\n"sv;
	static constexpr auto multiline_dos_md5 = "md5:5fb0817dd3d5802b05a7a2d7142b354e"sv;
	static constexpr auto multiline_dos_sha1 = "sha1:90930406ee36a4cf7fb066385b79caa102022208"sv;
	static constexpr auto multiline_dos_sha = "sha:90930406ee36a4cf7fb066385b79caa102022208"sv;
	static constexpr auto multiline_dos_sha256 =
	    "sha256:56b14fbccf8b720464187c1beea5f4a37e41c3d87cad95dcbe4183092477885e"sv;
	static constexpr auto multiline_unmatched = "First line\nSecond line\nThird line\n"sv;
	static constexpr auto multiline_digest_unknown = "sha512:00000000000000000000000000000000000000"sv;
	static constexpr auto multiline_digest_missing = "00000000000000000000000000000000000000"sv;

	TEST(digest_of, known) {
		for (auto const digest : {multiline_linux_md5, multiline_linux_sha1, multiline_linux_sha256}) {
			EXPECT_EQ(digest, digest_of(parse_digest(digest).first, git::bytes{multiline_linux}));
		}
		EXPECT_EQ(""sv, digest_of(algorithm::unknown, git::bytes{multiline_linux}));
	}

#define make_match(ENDINGS, DIGEST, EXPECTED)                                                                     \
	match_testcase {                                                                                              \
		.name = #ENDINGS " line endings mathing `" #EXPECTED "` for " #DIGEST ""sv, .digest = multiline_##DIGEST, \
		.contents = multiline_##ENDINGS, .expected = matching::EXPECTED,                                          \
	}

#define make_digest_match(DIGEST)                                                                              \
	make_match(linux, linux_##DIGEST, exactly), make_match(dos, dos_##DIGEST, exactly),                        \
	    make_match(linux, dos_##DIGEST, with_different_newlines),                                              \
	    make_match(dos, linux_##DIGEST, with_different_newlines), make_match(unmatched, linux_##DIGEST, none), \
	    make_match(unmatched, dos_##DIGEST, none)

	static constexpr auto match_tests = std::array{
	    make_digest_match(md5),
	    make_digest_match(sha1),
	    make_digest_match(sha),
	    make_digest_match(sha256),
	    make_match(linux, digest_unknown, none),
	    make_match(linux, digest_missing, none),
	};

	INSTANTIATE_TEST_SUITE_P(hash, digest, ::testing::ValuesIn(digest_tests));
	INSTANTIATE_TEST_SUITE_P(hash, match, ::testing::ValuesIn(match_tests));
}  // namespace hash::testing
