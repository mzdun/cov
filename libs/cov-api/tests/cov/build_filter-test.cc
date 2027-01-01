// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <cov/build_filter.hh>
#include <string>
#include <string_view>
#include <vector>

namespace cov::testing {
	using namespace std::literals;

	namespace {
		bool matches(std::vector<std::string> const& props,
		             std::string_view build_props,
		             build_filter::repeated policy = build_filter::repeated::any) {
			report::builder builder{};
			builder.add_nfo({.props = build_props});
			auto const builds = builder.release();
			return build_filter{props, policy}.matches(*builds.front());
		}
	}  // namespace

	TEST(build_filter, matches) {
		constexpr auto props = R"("os":"linux", "sanitizer":false, "version":15)"sv;
		EXPECT_TRUE(matches({}, props));
		EXPECT_TRUE(matches({"os=linux"s}, props));
		EXPECT_TRUE(matches({"os='linux'"s, "sanitizer=off"s, "version=15"s}, props));
		EXPECT_FALSE(matches({"os=linux"s, "sanitizer=on"s}, props));
		EXPECT_FALSE(matches({"version='15'"s}, props));
		EXPECT_FALSE(matches({"arch=arm64"s}, props));
	}

	TEST(build_filter, repeated_names) {
		using enum build_filter::repeated;
		constexpr auto props = R"("os":"linux")"sv;
		EXPECT_TRUE(matches({"os=windows"s, "os=linux"s}, props, any));
		EXPECT_FALSE(matches({"os=windows"s, "os=macos"s}, props, any));
		EXPECT_FALSE(matches({"os=windows"s, "os=linux"s}, props, all));
		EXPECT_TRUE(matches({"os=linux"s, "os=linux"s}, props, all));
	}
}  // namespace cov::testing
