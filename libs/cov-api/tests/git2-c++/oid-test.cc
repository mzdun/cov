// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/git2/oid.hh>
#include <cov/git2/oid_hash.hh>
#include <string>

namespace git::testing {
	using namespace ::std::literals;

	struct oid_param {
		git_oid_t type{};
		// of "abc"
		std::string_view text{};

		friend std::ostream& operator<<(std::ostream& out, oid_param const& param) { return out << param.text; }
	};

	class oid_type : public ::testing::TestWithParam<oid_param> {};

	TEST_P(oid_type, text) {
		auto const [type, text] = GetParam();
		auto const id = oid::from(text, type);
		EXPECT_FALSE(id.is_zero());
		EXPECT_EQ(type, id.type());
		EXPECT_EQ(text.size(), id.hex_size());
		EXPECT_EQ(text, id.str());
		EXPECT_EQ(text, oid_view{id}.str());
		EXPECT_EQ(text.substr(0, 9), id.str(9));
		EXPECT_EQ(text, id.str(1000));
		EXPECT_EQ(std::string{text.substr(0, 2)} + "/" + std::string{text.substr(2)}, id.path());
		EXPECT_EQ(id, operator""_oid(text.data(), text.size()));
	}

	TEST_P(oid_type, too_long) {
		auto const [type, text] = GetParam();
		EXPECT_TRUE(oid::from(std::string{text} + "0", type).is_zero());
	}

	TEST_P(oid_type, not_hex) {
		auto const [type, text] = GetParam();
		EXPECT_TRUE(oid::from("12345xyz"sv, type).is_zero());
		EXPECT_TRUE(oid::from({}, type).is_zero());
	}

	TEST_P(oid_type, hash) {
		auto const [type, text] = GetParam();
		oid_hash engine{type};
		engine.update(git::bytes{"a"sv});
		engine.update(git::bytes{"bc"sv});
		EXPECT_EQ(oid::from(text, type), engine.finalize());
	}

	INSTANTIATE_TEST_SUITE_P(
	    types,
	    oid_type,
	    ::testing::Values(oid_param{GIT_OID_SHA1, "a9993e364706816aba3e25717850c26c9cd0d89d"sv},
	                      oid_param{GIT_OID_SHA256,
	                                "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"sv}));

	TEST(oid, short_ids_of_different_types) {
		EXPECT_NE(oid::from("12345678"sv, GIT_OID_SHA1), oid::from("12345678"sv, GIT_OID_SHA256));
	}
}  // namespace git::testing
