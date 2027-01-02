// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <gtest/gtest.h>
#include <algorithm>
#include <cov/branch.hh>
#include <cov/error.hh>
#include <cov/tag.hh>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>
#include "path-utils.hh"

namespace cov::testing {
	using namespace ::std::literals;

	TEST(branch, valid_name) {
		EXPECT_TRUE(cov::branch::is_valid_name("HEAD"sv));
		EXPECT_TRUE(cov::branch::is_valid_name("v1.2.3"sv));
		EXPECT_TRUE(cov::branch::is_valid_name("domain/section"sv));
	}

	TEST(branch, invalid_name) {
		EXPECT_FALSE(cov::branch::is_valid_name(".hidden"sv));
		EXPECT_FALSE(cov::branch::is_valid_name("from..to"sv));
		EXPECT_FALSE(cov::branch::is_valid_name("domain.lock/section"sv));
		EXPECT_FALSE(cov::branch::is_valid_name("/domain/section"sv));
		EXPECT_FALSE(cov::branch::is_valid_name("domain/section/"sv));
	}

	static constexpr git_oid id = {GIT_OID_SHA1, {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xAA,
	                                              0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x00, 0x12, 0x34, 0x56, 0x78}};
	static constexpr auto ID_ = "112233445566778899aabbccddeeff0012345678\n"sv;

	TEST(branch, lookup) {
		{
			std::error_code ec{};
			path_info::op(make_setup(remove_all("branch-lookup"sv), create_directories("branch-lookup"sv),
			                         touch("branch-lookup/refs/heads/feat/task-1"sv, ID_)),
			              ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}

		auto refs = cov::references::make_refs(setup::test_dir() / "branch-lookup"sv);
		ASSERT_TRUE(refs);

		auto branch = cov::branch::lookup("feat/task-1"sv, *refs);
		ASSERT_TRUE(branch);
		ASSERT_EQ(obj_branch, branch->type());
		ASSERT_TRUE(is_a<cov::branch>(static_cast<object*>(branch.get())));
		ASSERT_TRUE(!is_a<cov::tag>(static_cast<object*>(branch.get())));
		ASSERT_TRUE(branch->id());
		ASSERT_EQ(id, *branch->id());
		ASSERT_EQ("feat/task-1"sv, branch->name());
	}

	TEST(branch, from_empty_to_hollow) {
		ref_ptr<reference> to_nothing{};
		auto branch = cov::branch::from(std::move(to_nothing));
		ASSERT_FALSE(branch);
	}

	TEST(branch, lookup_dangling) {
		{
			std::error_code ec{};
			path_info::op(
			    make_setup(remove_all("branch-lookup-dangling"sv), create_directories("branch-lookup-dangling"sv),
			               touch("branch-lookup-dangling/refs/heads/feat/task-1"sv, "ref: refs/not-a-commitish\n"sv)),
			    ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}

		auto refs = cov::references::make_refs(setup::test_dir() / "branch-lookup-dangling"sv);
		ASSERT_TRUE(refs);

		auto branch = cov::branch::lookup("feat/task-1"sv, *refs);
		ASSERT_TRUE(branch);
		ASSERT_FALSE(branch->id());
		ASSERT_EQ("feat/task-1"sv, branch->name());

		auto null_ref_looked_up = refs->lookup("refs/not-a-commitish"sv);
		ASSERT_FALSE(null_ref_looked_up);
		auto task_1 = refs->lookup("refs/heads/feat/task-1"sv);
		ASSERT_TRUE(task_1);
		auto null_ref = task_1->peel_target();
		ASSERT_TRUE(null_ref);
		ASSERT_FALSE(null_ref->direct_target());
		ASSERT_TRUE(null_ref->symbolic_target().empty());
		ASSERT_EQ("not-a-commitish"sv, null_ref->shorthand());
		ASSERT_EQ("refs/not-a-commitish"sv, null_ref->name());

		auto peeled = null_ref->peel_target();
		ASSERT_EQ(peeled, null_ref);
	}

	struct loop_test {
		std::string_view dirname;
		// {name, target}; the first one is looked up
		std::vector<std::pair<std::string_view, std::string_view>> refs;
		reference_type expected;
	};

	static void peel(loop_test const& test) {
		auto const root = std::string{test.dirname};
		auto const main = root + "/refs/heads/main";
		std::vector<path_info> steps{
		    {root, path_kind::remove_all},
		    {root, path_kind::create_directories},
		    {main, path_kind::touch, ID_},
		};
		std::vector<std::string> names{}, contents{};
		names.reserve(test.refs.size());
		contents.reserve(test.refs.size());
		for (auto const& [name, target] : test.refs) {
			names.push_back(root + "/refs/heads/" + std::string{name});
			contents.push_back("ref: refs/heads/" + std::string{target} + "\n");
			steps.push_back({names.back(), path_kind::touch, contents.back()});
		}

		std::error_code ec{};
		path_info::op(steps, ec);
		ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';

		auto refs = cov::references::make_refs(setup::test_dir() / root);
		ASSERT_TRUE(refs);

		auto const start = refs->lookup("refs/heads/" + std::string{test.refs.front().first});
		ASSERT_TRUE(start);
		auto const peeled = start->peel_target();
		ASSERT_TRUE(peeled);
		ASSERT_EQ(test.expected, peeled->reference_type());
		ASSERT_EQ(test.expected == reference_type::direct, peeled->direct_target() != nullptr);
		ASSERT_TRUE(peeled->symbolic_target().empty());
		ASSERT_EQ(peeled, peeled->peel_target());

		auto const branch = cov::branch::lookup(test.refs.front().first, *refs);
		ASSERT_TRUE(branch);
		ASSERT_EQ(test.expected == reference_type::direct, branch->id() != nullptr);

		refs->copy_ref(start, "copy"sv, true, false, ec);
		if (test.expected == reference_type::loop) {
			ASSERT_EQ(errc::reference_loop, ec);
			ASSERT_FALSE(refs->lookup("refs/heads/copy"sv));
		} else {
			ASSERT_FALSE(ec);
		}
	}

	TEST(branch, peel_self_reference) { peel({"branch-peel-self"sv, {{"start"sv, "start"sv}}, reference_type::loop}); }

	TEST(branch, peel_loop_further_on) {
		peel({"branch-peel-loop"sv,
		      {{"start"sv, "loop/one"sv},
		       {"loop/one"sv, "loop/two"sv},
		       {"loop/two"sv, "loop/three"sv},
		       {"loop/three"sv, "loop/four"sv},
		       {"loop/four"sv, "loop/five"sv},
		       {"loop/five"sv, "loop/six"sv},
		       {"loop/six"sv, "loop/back-to-one"sv},
		       {"loop/back-to-one"sv, "loop/one"sv}},
		      reference_type::loop});
	}

	TEST(branch, peel_long_chain) {
		peel({"branch-peel-chain"sv,
		      {{"start"sv, "one"sv},
		       {"one"sv, "two"sv},
		       {"two"sv, "three"sv},
		       {"three"sv, "four"sv},
		       {"four"sv, "five"sv},
		       {"five"sv, "six"sv},
		       {"six"sv, "main"sv}},
		      reference_type::direct});
	}

	TEST(branch, create) {
		{
			std::error_code ec{};
			path_info::op(make_setup(remove_all("branch-create"sv), create_directories("branch-create"sv)), ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}

		auto refs = cov::references::make_refs(setup::test_dir() / "branch-create"sv);
		ASSERT_TRUE(refs);

		auto branch = cov::branch::create("feat/task-1"sv, id, *refs);
		ASSERT_TRUE(branch);
		ASSERT_TRUE(branch->id());
		ASSERT_EQ(id, *branch->id());
		ASSERT_EQ("feat/task-1"sv, branch->name());

		auto in = io::fopen(setup::test_dir() / "branch-create/refs/heads/feat/task-1"sv);
		auto contents = in.read();
		auto view = std::string_view{reinterpret_cast<char const*>(contents.data()), contents.size()};
		ASSERT_EQ(ID_, view);
	}

	TEST(branch, iterate) {
		std::vector<std::string_view> expected{"feat/task-1"sv, "main"sv};

		{
			std::error_code ec{};
			path_info::op(make_setup(remove_all("branch-iterate"sv), create_directories("branch-iterate"sv),
			                         touch("branch-iterate/refs/heads/main"sv, ID_),
			                         touch("branch-iterate/refs/heads/feat/task-1"sv, ID_),
			                         touch("branch-iterate/refs/tags/moving"sv, ID_),
			                         touch("branch-iterate/refs/tags/release/v1.2.3"sv, ID_)),
			              ec);
			ASSERT_FALSE(ec) << "   Error: " << ec.message() << " (" << ec.category().name() << ')';
		}

		auto refs = cov::references::make_refs(setup::test_dir() / "branch-iterate"sv);
		ASSERT_TRUE(refs);

		auto iter = cov::branch::iterator(*refs);
		ASSERT_TRUE(iter);
		ASSERT_EQ(obj_branch_list, iter->type());
		ASSERT_TRUE(is_a<cov::branch_list>(static_cast<object*>(iter.get())));
		ASSERT_TRUE(!is_a<cov::tag_list>(static_cast<object*>(iter.get())));

		std::vector<ref_ptr<cov::branch>> branchs{};
		std::copy(iter->begin(), iter->end(), std::back_inserter(branchs));
		std::vector<std::string_view> names{};
		names.reserve(branchs.size());
		std::transform(branchs.begin(), branchs.end(), std::back_inserter(names),
		               [](auto& tag) { return tag->name(); });
		std::sort(names.begin(), names.end());
		ASSERT_EQ(expected, names);
	}
}  // namespace cov::testing
