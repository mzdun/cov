// Copyright (c) 2024 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <c++filt/types.hh>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace cxx_filt {

	struct CvrLevel {
		bool has_const{false};
		bool has_volatile{false};
		Token level_end{};  // *, &, &&

		bool active() const noexcept {
			return has_const || has_volatile || level_end != Token::NONE;
		}

		bool operator==(CvrLevel const&) const noexcept = default;
	};

	struct Cvrs {
		std::vector<CvrLevel> levels{};

		void merge(Cvrs const& external) {
			levels.insert(levels.end(), external.levels.begin(),
			              external.levels.end());
			collapse();
		}

		void collapse() {}

		bool operator==(Cvrs const&) const noexcept = default;
	};

	struct Statement;
	struct Expression;
	struct ArgumentList;

	using Refs = std::map<std::string, Expression>;
	using Replacements = std::vector<std::pair<Expression, Expression>>;

	struct ArgumentList {
		Token start{}, stop{};
		std::vector<Statement> items;

		std::string str() const;
		std::string repr() const;
		bool matches(ArgumentList const& oth,
		             Refs& refs,
		             int debug_level = 0) const noexcept;
		ArgumentList replace_with(Refs const& refs) const;
		ArgumentList simplified(Replacements const& replacements,
		                        int debug_level = 0) const;
	};

	enum class cvr_eq : bool {
		important = true,
		unimportant = false,
	};

	struct Expression {
		using Union = std::variant<std::string, Reference, ArgumentList>;
		using difference_type = std::vector<Union>::difference_type;

		std::vector<Union> items{};
		Cvrs cvrs{};

		inline Expression with(Cvrs const& external) const;

		std::string str() const;
		std::string repr() const;
		bool matches(Expression const& oth,
		             Refs& refs,
		             cvr_eq cvr_eq_policy,
		             int debug_level = 0) const noexcept;
		bool matches_prefix(Expression const& oth,
		                    Refs& refs,
		                    cvr_eq cvr_eq_policy,
		                    int debug_level = 0) const noexcept;
		std::optional<Refs> matches(Expression const& oth,
		                            int debug_level) const noexcept;
		std::optional<Refs> matches_prefix(Expression const& oth,
		                                   int debug_level = 0) const noexcept;
		Expression replace_with(Refs const& refs,
		                        Cvrs const& cvrs,
		                        std::span<Union const> suffix_items = {}) const;
		void replace_expression(Expression const& replacement,
		                        Refs const& refs,
		                        int debug_level,
		                        std::span<Union const> suffix_items = {});
		bool replaced_after_matching(Expression const& matcher,
		                             Expression const& replacement,
		                             int debug_level = 0);
		Expression simplified(Replacements const& replacements,
		                      int debug_level = 0) const;

		inline Expression prefix_with_length_from(
		    Expression const& length_from) const;

		Expression prefix(size_t length) const;
		std::vector<Union> suffix(size_t offset) const;
	};

	struct Statement {
		std::vector<Expression> items{};

		Cvrs const& cvrs() const { return items.front().cvrs; }
		Statement with(Cvrs const& external) const {
			auto copy = *this;
			copy.items.back().with(external);
			return copy;
		}

		std::string str() const;
		std::string repr() const;
		bool matches(Statement const& oth,
		             Refs& refs,
		             int debug_level) const noexcept;
		Statement replace_with(Refs const& refs) const;
		Statement simplified(Replacements const& replacements,
		                     int debug_level) const;
	};

	inline Expression Expression::with(Cvrs const& external) const {
		auto copy = *this;
		copy.cvrs.merge(external);
		return copy;
	}  // GCOV_EXCL_LINE[GCC]

	inline Expression Expression::prefix_with_length_from(
	    Expression const& length_from) const {
		return prefix(length_from.items.size());
	}

}  // namespace cxx_filt
