// Copyright (c) 2024 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <algorithm>
#include <c++filt/expression.hh>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace std::literals;

static constexpr auto BASIC_LEVEL = 2;

#define dbg_print_(LEVEL, ...)                        \
	do {                                              \
		if (debug_level >= (BASIC_LEVEL + (LEVEL))) { \
			fmt::print(__VA_ARGS__);                  \
		}                                             \
	} while (false)

#define dbg_print(...) dbg_print_(0, __VA_ARGS__)
#define dbg_print_2(...) dbg_print_(1, __VA_ARGS__)

namespace cxx_filt {
	namespace {
		struct all_but_first {
			std::string_view sep{};
			bool first{true};

			std::string_view get() noexcept {
				if (first) {
					first = false;
					return {};
				}
				return sep;
			}
		};

		template <typename Cb>
		std::string to_string(ArgumentList const& args, Cb on_item) {
			std::string result{};
			all_but_first comma{.sep = ", "sv};

			result.append(str_from_token(args.start));
			for (auto const& item : args.items) {
				result.append(comma.get());
				result.append(on_item(item));
			}
			result.append(str_from_token(args.stop));

			return result;
		}

		Expression expand(Expression& result, std::span<Expression::Union const> suffix_items) {
			result.items.insert(result.items.end(), suffix_items.begin(), suffix_items.end());
			return result;
		}

		Expression expand(Expression&& result, std::span<Expression::Union const> suffix_items) {
			result.items.insert(result.items.end(), suffix_items.begin(), suffix_items.end());
			return result;
		}

		// Takes the qualifiers of a reference off the end of the type it is
		// matched with, so that `$1 const` on `int const` refers to `int`.
		// There is nothing to refer to, if the type does not end with them.
		std::optional<Expression> without(Expression const& type, Cvrs const& cvrs) {
			auto const& expected = cvrs.levels;
			auto const& actual = type.cvrs.levels;
			if (expected.size() > actual.size()) return std::nullopt;

			auto const length = static_cast<std::ptrdiff_t>(actual.size() - expected.size());
			if (!std::equal(expected.begin(), expected.end(), std::next(actual.begin(), length))) return std::nullopt;

			auto result = type;
			result.cvrs.levels.resize(static_cast<size_t>(length));
			return result;
		}
	}  // namespace

	std::string ArgumentList::str() const {
		return to_string(*this, [](auto const& item) { return item.str(); });
	}

	std::string ArgumentList::repr() const {
		return to_string(*this, [](auto const& item) { return item.repr(); });
	}

	bool ArgumentList::matches(ArgumentList const& oth, Refs& refs, int debug_level) const noexcept {
		if (start != oth.start) {
			dbg_print_2("   > {} != {}\n", dbg_from_token(start), dbg_from_token(oth.start));
			return false;
		}

		if (stop != oth.stop) {
			dbg_print_2("   > {} != {}\n", dbg_from_token(stop), dbg_from_token(oth.stop));
			return false;
		}

		if (items.size() != oth.items.size()) {
			dbg_print_2("   > '{}' and '{}' have mismatching lengths: {} vs {}\n", str(), oth.str(), items.size(),
			            oth.items.size());
			return false;
		}

		auto it = oth.items.begin();
		for (auto const& left : items) {
			auto const& right = *it++;
			if (!left.matches(right, refs, debug_level)) {
				return false;
			}
		}

		return true;
	}

	ArgumentList ArgumentList::replace_with(Refs const& refs) const {
		ArgumentList result{.start = start, .stop = stop, .items = {}};
		result.items.reserve(items.size());
		for (auto const& item : items) {
			result.items.push_back(item.replace_with(refs));
		}

		return result;
	}

	ArgumentList ArgumentList::simplified(Replacements const& replacements, int debug_level) const {
		auto result = *this;
		for (auto& item : result.items) {
			item = item.simplified(replacements, debug_level);
		}

		return result;
	}

	std::string Expression::str() const {
		std::string result{};

		for (auto const& item : items) {
			std::visit(overloaded([&result](std::string const& tok) { result.append(tok); },
			                      [&result](Reference const& tok) { result.append(tok.id); },
			                      [&result](ArgumentList const& tok) { result.append(tok.str()); }),
			           item);
		}
		for (auto const& level : cvrs.levels) {
			if (level.has_const) result.append(" const"sv);
			if (level.has_volatile) result.append(" volatile"sv);
			result.append(str_from_token(level.level_end));
		}

		return result;
	}

	std::string Expression::repr() const {
		std::string result{};
		result.append("Expr["sv);
		for (auto const& level : cvrs.levels) {
			if (level.has_const) result.push_back('c');
			if (level.has_volatile) result.push_back('v');
			result.append(str_from_token(level.level_end));
		}
		result.append("]{"sv);

		all_but_first comma{.sep = ", "sv};
		for (auto const& item : items) {
			result.append(comma.get());
			std::visit(overloaded([&result](std::string const& tok) { result.append(fmt::format("\"{}\"", tok)); },
			                      [&result](Reference const& tok) { result.append(tok.id); },
			                      [&result](ArgumentList const& tok) { result.append(tok.repr()); }),
			           item);
		}
		result.push_back('}');
		return result;
	}

	// The types contain each other, so these need all of them to be complete.
	bool ArgumentList::operator==(ArgumentList const&) const noexcept = default;
	bool Expression::operator==(Expression const&) const noexcept = default;
	bool Statement::operator==(Statement const&) const noexcept = default;

	bool Expression::matches(Expression const& oth, Refs& refs, cvr_eq cvr_eq_policy, int debug_level) const noexcept {
		if (items.size() == 1 && std::holds_alternative<Reference>(items.front())) {
			auto const& ref_id = std::get<Reference>(items.front()).id;
			auto it = refs.lower_bound(ref_id);
			if (it == refs.end() || it->first != ref_id) {
				auto type = without(oth, cvrs);
				if (!type) {
					dbg_print_2("   > '{}' and '{}' have mismatching CVRs\n", str(), oth.str());
					return false;
				}
				dbg_print_2("   > [{}] = {}\n", ref_id, type->str());
				refs.insert(it, {ref_id, std::move(*type)});
				return true;
			}
			auto const matcher = it->second.with(cvrs);
			dbg_print_2("   > [{}] {} on {}\n", ref_id, matcher.repr(), oth.repr());
			return matcher.matches(oth, refs, cvr_eq_policy, debug_level);
		}

		if (items.size() != oth.items.size()) {
			dbg_print_2("   > '{}' and '{}' have mismatching lengths: {} vs {}\n", str(), oth.str(), items.size(),
			            oth.items.size());
			return false;
		}

		if (cvr_eq_policy == cvr_eq::important) {
			if (cvrs != oth.cvrs) {
				dbg_print_2("   > '{}' and '{}' have mismatching CVRs\n", str(), oth.str());
				return false;
			}
		}

		auto it = oth.items.begin();
		for (auto const& left : items) {
			auto const* left_ptr = &left;
			auto const& right = *it++;

			if (left_ptr->index() != right.index()) {
				return false;
			}

			auto const* left_str = std::get_if<std::string>(left_ptr);
			auto const* left_args = std::get_if<ArgumentList>(left_ptr);

			if (left_str) {
				auto const& right_str = std::get<std::string>(right);
				if (*left_str != right_str) {
					dbg_print_2("   > \"{}\" != \"{}\"\n", *left_str, right_str);
					return false;
				}
				dbg_print_2("   > \"{}\" == \"{}\"\n", *left_str, right_str);
				continue;
			}

			if (left_args) {
				auto const& right_args = std::get<ArgumentList>(right);
				if (!left_args->matches(right_args, refs, debug_level)) {
					dbg_print_2("   > {} != {}\n", left_args->repr(), right_args.str());
					return false;
				}
				dbg_print_2("   > {} == {}\n", left_args->repr(), right_args.str());
				continue;
			}

			return false;
		}
		return true;
	}

	bool Expression::matches_prefix(Expression const& oth,
	                                Refs& refs,
	                                cvr_eq cvr_eq_policy,
	                                int debug_level) const noexcept {
		if (items.size() >= oth.items.size()) {
			return false;
		}

		auto const prefix = oth.prefix_with_length_from(*this);
		return matches(prefix, refs, cvr_eq_policy, debug_level);
	}

	std::optional<Refs> Expression::matches(Expression const& oth, int debug_level) const noexcept {
		Refs result{};
		if (!matches(oth, result, cvr_eq::unimportant, debug_level)) return std::nullopt;
		return {std::move(result)};
	}

	std::optional<Refs> Expression::matches_prefix(Expression const& oth, int debug_level) const noexcept {
		Refs result{};
		if (!matches_prefix(oth, result, cvr_eq::unimportant, debug_level)) return std::nullopt;
		return {std::move(result)};
	}

	Expression Expression::replace_with(Refs const& refs,
	                                    Cvrs const& original_cvrs,
	                                    std::span<Union const> suffix_items) const {
		if (items.size() == 1 && std::holds_alternative<Reference>(items.front())) {
			auto const& ref_id = std::get<Reference>(items.front()).id;
			auto it = refs.find(ref_id);
			if (it == refs.end()) {
				return expand({.items = {"?"s}, .cvrs = cvrs}, suffix_items);
			}
			return expand(it->second.with(cvrs), suffix_items);
		}

		auto result = Expression{.cvrs = original_cvrs};
		result.items.reserve(items.size() + suffix_items.size());

		for (auto const& item : items) {
			if (std::holds_alternative<ArgumentList>(item)) {
				result.items.push_back(std::get<ArgumentList>(item).replace_with(refs));
			} else {
				result.items.push_back(item);
			}
		}

		return expand(result, suffix_items);
	}

	void Expression::replace_expression(Expression const& replacement,
	                                    Refs const& refs,
	                                    int debug_level,
	                                    std::span<Union const> suffix_items) {
		auto next_result = replacement.replace_with(refs, cvrs, suffix_items);

		dbg_print("-- {}\n", str());
		dbg_print("   > matched as {}", next_result.str());

#ifndef NDEBUG
		dbg_print(" with {{");
		for (auto const& [key, expr] : refs) {
			dbg_print(" {}: {},", key, expr.str());
		}
		dbg_print(" }}");
#endif
		dbg_print("\n");

		items = std::move(next_result.items);
		cvrs = std::move(next_result.cvrs);
	}

	bool Expression::replaced_after_matching(Expression const& matcher,
	                                         Expression const& replacement,
	                                         int debug_level) {
		auto const suffix_items = suffix(matcher.items.size());

		if (auto const match = matcher.matches(*this, debug_level); match) {
			replace_expression(replacement, *match, debug_level, suffix_items);
			return true;
		}

		if (auto const match = matcher.matches_prefix(*this, debug_level); match) {
			replace_expression(replacement, *match, debug_level, suffix_items);
			return true;
		}

		return false;
	}

	Expression Expression::simplified(Replacements const& replacements, int debug_level) const {
		auto result = *this;

		for (auto& item : result.items) {
			if (std::holds_alternative<ArgumentList>(item)) {
				item = std::get<ArgumentList>(item).simplified(replacements, debug_level);
			}
		}

		auto modified = true;
		while (modified) {
			modified = false;
			auto const prev = result;

			for (auto const& [matcher, replacement] : replacements) {
				dbg_print_2("\n - trying '{}' on '{}'\n", matcher.repr(), result.repr());

				// a replacement, which changes nothing, would match forever
				if (result.replaced_after_matching(matcher, replacement, debug_level) && result != prev) {
					modified = true;
					break;
				}
			}
		}

		return result;
	}

	Expression Expression::prefix(size_t length) const {
		auto const diff = static_cast<difference_type>(length);
		if (diff < 1) {
			return {};
		}

		if (length >= items.size()) {
			return *this;
		}

		return {
		    .items{items.begin(), std::next(items.begin(), diff)},
		};
	}

	std::vector<Expression::Union> Expression::suffix(size_t offset) const {
		auto const diff = static_cast<difference_type>(offset);
		if (diff < 1) {
			return items;
		}

		if (offset >= items.size()) {
			return {};
		}

		return {std::next(items.begin(), diff), items.end()};
	}

	std::string Statement::str() const {
		std::string result{};
		all_but_first space{.sep = " "sv};
		for (auto const& expr : items) {
			result.append(space.get());
			result.append(expr.str());
		}
		return result;
	}

	std::string Statement::repr() const {
		std::string result{};
		all_but_first comma{.sep = " "sv};
		for (auto const& expr : items) {
			result.append(comma.get());
			result.append(expr.repr());
		}
		return result;
	}

	bool Statement::matches(Statement const& oth, Refs& refs, int debug_level) const noexcept {
		if (items.size() != oth.items.size()) {
			dbg_print("   > '{}' and '{}' have mismatching lengths: {} vs {}\n", str(), oth.str(), items.size(),
			          oth.items.size());
			return false;
		}

		auto it = oth.items.begin();
		for (auto const& left : items) {
			auto const& right = *it++;
			if (!left.matches(right, refs, cvr_eq::important, debug_level)) {
				return false;
			}
		}

		return true;
	}

	Statement Statement::replace_with(Refs const& refs) const {
		auto result = *this;
		if (!result.items.empty()) {
			auto& item = result.items.back();
			item = item.replace_with(refs, item.cvrs);
		}

		return result;
	}

	Statement Statement::simplified(Replacements const& replacements, int debug_level) const {
		auto result = *this;
		for (auto& item : result.items) {
			item = item.simplified(replacements, debug_level);
		}

		return result;
	}

}  // namespace cxx_filt
