#include <concepts>
#include <initializer_list>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "gtest.hpp"
#include "tests.hpp"

// Helper to determine the SSO capacity buffer boundary dynamically
namespace {
constexpr std::size_t get_sso_capacity() {
    std::string s;
    return s.capacity();
}
}  // namespace

// =============================================================================
// 1. SSO Boundary & Growth/Shrink Permutation Tests
// =============================================================================

TEST(string_growth_shrink, append_sso_to_heap) {
    std::size_t const sso_cap = get_sso_capacity();

    // Start strictly within SSO
    std::string s(sso_cap / 2, 'a');
    CHECK_LE(s.size(), sso_cap);

    // Cross the SSO threshold into heap allocation
    std::string to_add(sso_cap, 'b');
    s.append(to_add);

    CHECK_GT(s.size(), sso_cap);
    CHECK_GE(s.capacity(), s.size());

    // Verify contents
    std::string expected(sso_cap / 2, 'a');
    expected += std::string(sso_cap, 'b');
    CHECK_EQ(s, expected);
    CHECK_EQ(s[s.size()], '\0');  // Null terminator invariant
}

TEST(string_growth_shrink, insert_sso_to_heap_at_boundaries) {
    std::size_t const sso_cap = get_sso_capacity();

    // 1. Insert at begin() forcing heap allocation
    {
        std::string s(sso_cap - 1, 'x');
        s.insert(0, 10, 'y');  // pos = 0
        CHECK_GT(s.size(), sso_cap);
        CHECK_EQ(s.substr(0, 10), std::string(10, 'y'));
        CHECK_EQ(s.substr(10), std::string(sso_cap - 1, 'x'));
        CHECK_EQ(s[s.size()], '\0');
    }

    // 2. Insert in middle forcing heap allocation
    {
        std::string s(sso_cap, 'a');
        s.insert(sso_cap / 2, "INSERTED_LONG_STRING_OVERFLOWING_SSO");
        CHECK_GT(s.size(), sso_cap);
        CHECK_EQ(s[sso_cap / 2], 'I');
        CHECK_EQ(s[s.size()], '\0');
    }

    // 3. Insert at end() forcing heap allocation
    {
        std::string s(sso_cap, 'm');
        s.insert(s.size(), 32, 'z');
        CHECK_GT(s.size(), sso_cap);
        CHECK_EQ(s.substr(sso_cap), std::string(32, 'z'));
        CHECK_EQ(s[s.size()], '\0');
    }
}

TEST(string_growth_shrink, replace_size_permutations) {
    std::size_t const sso_cap = get_sso_capacity();

    // Case 1: Grow within SSO (short -> slightly longer, still <= SSO)
    {
        std::string s = "hello";
        s.replace(1, 3, "ipp");  // "hippo"
        CHECK_EQ(s, "hippo");
        CHECK_LE(s.size(), sso_cap);
        CHECK_EQ(s[s.size()], '\0');
    }

    // Case 2: Grow from SSO -> Heap
    {
        std::string s = "prefix_suffix";
        std::string huge(sso_cap * 2, 'X');
        s.replace(7, 0, huge);  // insert in middle via replace
        CHECK_GT(s.size(), sso_cap);
        CHECK_EQ(s.substr(0, 7), "prefix_");
        CHECK_EQ(s.substr(7, huge.size()), huge);
        CHECK_EQ(s.substr(7 + huge.size()), "suffix");
        CHECK_EQ(s[s.size()], '\0');
    }

    // Case 3: Shrink (Heap -> Heap, smaller size)
    {
        std::string s(sso_cap * 3, 'A');
        s.replace(10, sso_cap * 2, "B");
        CHECK_EQ(s.size(), (sso_cap * 3) - (sso_cap * 2) + 1);
        CHECK_EQ(s[10], 'B');
        CHECK_EQ(s[s.size()], '\0');
    }

    // Case 4: Replace same length (no size change)
    {
        std::string s = "abcdef";
        s.replace(2, 3, "XYZ");
        CHECK_EQ(s, "abXYZf");
        CHECK_EQ(s.size(), 6uz);
        CHECK_EQ(s[s.size()], '\0');
    }
}

TEST(string_growth_shrink, erase_shrink_permutations) {
    size_t len = 400;
    std::string s(len, 'k');

    // Erase prefix
    s.erase(0, 10);
    CHECK_EQ(s.size(), len - 10);
    CHECK_EQ(s[s.size()], '\0');

    // Erase middle
    s.erase(50, 50);
    CHECK_EQ(s.size(), len - 50 - 10);
    CHECK_EQ(s[s.size()], '\0');

    // Erase to end
    s.erase(s.size() - 5);
    CHECK_EQ(s[s.size()], '\0');

    // Erase everything
    s.erase();
    CHECK_EQ(s.size(), 0uz);
    CHECK_TRUE(s.empty());
    CHECK_EQ(s[0], '\0');
}

// =============================================================================
// 2. Strict Aliasing & Self-Referential Operation Tests
// =============================================================================

TEST(string_aliasing, append_self_reference_reallocation) {
    std::size_t const sso_cap = get_sso_capacity();

    // // 1. Self append via reference (operator+=(const basic_string&))
    // {
    //     std::string s(sso_cap - 2, 'a');
    //     s += s;  // Must reallocate to heap, source must not be read after free
    //     CHECK_EQ(s.size(), (sso_cap - 2) * 2);
    //     CHECK_EQ(s, std::string((sso_cap - 2) * 2, 'a'));
    //     CHECK_EQ(s[s.size()], '\0');
    // }

    // 2. Append substring pointing into internal storage (const charT* aliasing)
    {
        std::string s = "abcdefghijklmnop";
        // Ensure next append forces reallocation
        s.reserve(sso_cap);
        s.resize(sso_cap, 'x');
        s[0] = 'H';
        s[1] = 'E';
        s[2] = 'A';
        s[3] = 'D';

        char const* internal_ptr = s.data();
        // Passing raw pointer pointing into buffer that will be reallocated
        s.append(internal_ptr, 4);

        CHECK_EQ(s.substr(s.size() - 4), "HEAD");
        CHECK_EQ(s[s.size()], '\0');
    }

    // // 3. Append string_view pointing directly to self
    // {
    //     std::string s       = "token_";
    //     std::string_view sv = s;  // Aliases s
    //     // Append repeatedly to force multiple reallocations
    //     for (int i = 0; i < 5; ++i) {
    //         sv = s;
    //         s.append(sv);
    //     }
    //     CHECK_EQ(s[s.size()], '\0');
    // }
}

TEST(string_aliasing, assign_self_reference) {
    // 1. Self copy-assignment
    {
        std::string s = "self_assign_content_beyond_sso_capacity_threshold";
        s.assign(s);
        CHECK_EQ(s, "self_assign_content_beyond_sso_capacity_threshold");
        CHECK_EQ(s[s.size()], '\0');
    }

    // 2. Assign overlapping subrange via string_view / pointer
    {
        std::string s = "0123456789ABCDEF";
        // Replaces entire content with a slice of its own internal buffer
        s.assign(s.data() + 2, 8);
        CHECK_EQ(s, "23456789");
        CHECK_EQ(s[s.size()], '\0');
    }

    // 3. Assign subrange on large heap string
    {
        std::string s(1024, 'z');
        s[0] = 'S';
        s[1] = 'T';
        s[2] = 'A';
        s[3] = 'R';
        s[4] = 'T';
        s.assign(s, 0, 5);
        CHECK_EQ(s, "START");
        CHECK_EQ(s.size(), 5uz);
        CHECK_EQ(s[s.size()], '\0');
    }
}

TEST(string_aliasing, insert_self_reference_reallocation) {
    std::size_t const sso_cap = get_sso_capacity();

    // 1. Self insert where insertion point is 0 and causes reallocation
    {
        std::string s(sso_cap - 1, 'X');
        s.insert(0, s);  // Forces heap growth, s is read while reallocation happens
        CHECK_EQ(s.size(), (sso_cap - 1) * 2);
        CHECK_EQ(s, std::string((sso_cap - 1) * 2, 'X'));
        CHECK_EQ(s[s.size()], '\0');
    }

    // 2. Self insert in the middle from a string_view into self
    {
        std::string s = "AAABBB";
        std::string_view sv(s.data() + 3, 3);  // "BBB"
        s.insert(0, sv);                       // Insert "BBB" at 0 -> "BBBAAABBB"
        CHECK_EQ(s, "BBBAAABBB");
        CHECK_EQ(s[s.size()], '\0');
    }

    // 3. Insert raw pointer into self that shifts during insertion
    {
        std::string s = "0123456789";
        // Insert "345" right before '3' (pos = 3).
        // If the implementation shifts elements before copying from pointer,
        // it may read overwritten elements.
        s.insert(3, s.data() + 3, 3);
        CHECK_EQ(s, "0123453456789");
        CHECK_EQ(s[s.size()], '\0');
    }

    // 4. Insert raw pointer from earlier part into later part
    {
        std::string s = "0123456789";
        s.insert(8, s.data() + 1, 3);  // Insert "123" at position 8
        CHECK_EQ(s, "0123456712389");
        CHECK_EQ(s[s.size()], '\0');
    }
}

TEST(string_aliasing, replace_self_reference_and_overlap) {
    // 1. Overlapping replace: Source overlaps replacement destination (Grow)
    {
        std::string s = "abcdefghij";
        s.replace(2, 3, s.data() + 1, 6);
        CHECK_EQ(s, "abbcdefgfghij");
        CHECK_EQ(s.size(), 13uz);
        CHECK_EQ(s[s.size()], '\0');
    }

    // 2. Overlapping replace: Source overlaps replacement destination (Shrink)
    {
        std::string s = "0123456789ABCDEF";
        // Replace "3456789" with "01" (shrink)
        s.replace(3, 7, s.data(), 2);
        CHECK_EQ(s, "01201ABCDEF");
        CHECK_EQ(s[s.size()], '\0');
    }

    // 3. Replace that causes reallocation using string_view of self
    {
        std::size_t const sso_cap = get_sso_capacity();
        std::string s(sso_cap - 2, 'x');
        s[0] = 'Y';
        // Replace last character with full self string_view -> triggers reallocation
        std::string_view sv = s;
        s.replace(s.size() - 1, 1, sv);

        CHECK_GT(s.size(), sso_cap);
        CHECK_EQ(s.front(), 'Y');
        CHECK_EQ(s[sso_cap - 3], 'Y');
        CHECK_EQ(s[s.size()], '\0');
    }
}

// =============================================================================
// 3. Comprehensive Standard Overload Coverage
// =============================================================================

TEST(string_overloads, append_variants) {
    std::string s = "init";

    // char
    s.append(2, '!');
    CHECK_EQ(s, "init!!");

    // const char*
    s.append("_cstr");
    CHECK_EQ(s, "init!!_cstr");

    // const char*, size_type
    s.append("_slice_extra", 6);
    CHECK_EQ(s, "init!!_cstr_slice");

    // initializer_list
    s.append({'_', 'i', 'l'});
    CHECK_EQ(s, "init!!_cstr_slice_il");

    // InputIterator
    std::vector<char> vec = {'_', 'i', 't'};
    s.append(vec.begin(), vec.end());
    CHECK_EQ(s, "init!!_cstr_slice_il_it");

    // Range (C++23)
    std::vector<char> rg = {'_', 'r', 'g'};
    s.append_range(rg);
    CHECK_EQ(s, "init!!_cstr_slice_il_it_rg");

    // operator+= variations
    s += '_';
    s += "plus";
    s += {'_', 'e', 'q'};
    CHECK_EQ(s, "init!!_cstr_slice_il_it_rg_plus_eq");
}

TEST(string_overloads, insert_variants) {
    std::string s = "world";

    // iterator + single char
    auto it1 = s.insert(s.begin(), 'H');
    CHECK_EQ(*it1, 'H');
    CHECK_EQ(s, "Hworld");

    // iterator + count char
    auto it2 = s.insert(s.begin() + 1, 2, 'e');
    CHECK_EQ(*it2, 'e');
    CHECK_EQ(s, "Heeworld");

    // iterator + iterator range
    std::string mid = "llo_";
    auto it3        = s.insert(s.begin() + 3, mid.begin(), mid.end());
    CHECK_EQ(*it3, 'l');
    CHECK_EQ(s, "Heello_world");

    // iterator + initializer_list
    s.insert(s.end(), {'!', '?'});
    CHECK_EQ(s, "Heello_world!?");

    // insert_range (C++23)
    std::vector<char> sp = {' '};
    s.insert_range(s.begin() + 6, sp);
    CHECK_EQ(s, "Heello _world!?");
}

TEST(string_overloads, erase_and_pop_back) {
    std::string s = "0123456789";

    // pop_back
    s.pop_back();
    CHECK_EQ(s, "012345678");

    // iterator erase single
    auto it1 = s.erase(s.begin() + 4);  // removes '4'
    CHECK_EQ(*it1, '5');
    CHECK_EQ(s, "01235678");

    // iterator erase range
    auto it2 = s.erase(s.begin() + 1, s.begin() + 4);  // removes '1', '2', '3'
    CHECK_EQ(*it2, '5');
    CHECK_EQ(s, "05678");

    // pos, n erase (n > size() - pos)
    s.erase(2, 100);
    CHECK_EQ(s, "05");

    // Out of range check
    bool caught = false;
    try {
        s.erase(10);
    } catch (std::out_of_range const&) { caught = true; }
    CHECK_TRUE(caught);
}

TEST(string_overloads, replace_variants) {
    std::string s = "The quick red fox";

    // const char*, n
    s.replace(10, 3, "brown", 5);
    CHECK_EQ(s, "The quick brown fox");

    // count char
    s.replace(0, 3, 1, 'A');
    CHECK_EQ(s, "A quick brown fox");

    // Iterators + Range
    std::vector<char> replacement = {'s', 'l', 'o', 'w'};
    s.replace_with_range(s.begin() + 2, s.begin() + 7, replacement);
    CHECK_EQ(s, "A slow brown fox");

    // Iterators + initializer list
    s.replace(s.end() - 3, s.end(), {'c', 'a', 't'});
    CHECK_EQ(s, "A slow brown cat");
}

TEST(string_overloads, copy_and_swap) {
    // 1. copy
    std::string const s = "extract_content";
    char buf[16]        = {0};

    // Exact copy of partial string
    std::size_t copied = s.copy(buf, 7, 0);
    CHECK_EQ(copied, 7uz);
    CHECK_EQ(std::string_view(buf, 7), "extract");

    // Copy with n > size() - pos
    char buf2[16] = {0};
    copied        = s.copy(buf2, 50, 8);
    CHECK_EQ(copied, 7uz);
    CHECK_EQ(std::string_view(buf2, 7), "content");

    // 2. swap (SSO to Heap swap)
    std::size_t const sso_cap = get_sso_capacity();
    std::string small_s       = "small";
    std::string large_s(sso_cap * 3, 'L');

    small_s.swap(large_s);

    CHECK_EQ(small_s.size(), sso_cap * 3);
    CHECK_EQ(small_s.front(), 'L');
    CHECK_EQ(large_s, "small");
    CHECK_EQ(small_s[small_s.size()], '\0');
    CHECK_EQ(large_s[large_s.size()], '\0');
}

// =============================================================================
// 1. std::string::find
// =============================================================================

TEST(string_find, basic_matching_and_misses) {
    std::string const s = "abracadabra";

    // Substring match
    CHECK_EQ(s.find("abra"), 0uz);
    CHECK_EQ(s.find("cad"), 4uz);
    CHECK_EQ(s.find("abra", 1uz), 7uz);  // pos after first occurrence
    CHECK_EQ(s.find("xyz"), std::string::npos);

    // Single character match
    CHECK_EQ(s.find('a'), 0uz);
    CHECK_EQ(s.find('c'), 4uz);
    CHECK_EQ(s.find('a', 1uz), 3uz);
    CHECK_EQ(s.find('z'), std::string::npos);

    // Needle longer than haystack
    CHECK_EQ(s.find("abracadabrapoly"), std::string::npos);
}

TEST(string_find, empty_needle_and_pos_boundaries) {
    std::string const s = "abc";

    // [string.find] p1: Empty needle returns pos if pos <= size(), else npos
    CHECK_EQ(s.find("", 0uz), 0uz);
    CHECK_EQ(s.find("", 1uz), 1uz);
    CHECK_EQ(s.find("", 3uz), 3uz);                // pos == size()
    CHECK_EQ(s.find("", 4uz), std::string::npos);  // pos > size()

    // On an empty string
    std::string const empty;
    CHECK_EQ(empty.find("", 0uz), 0uz);
    CHECK_EQ(empty.find("", 1uz), std::string::npos);
    CHECK_EQ(empty.find("a"), std::string::npos);
    CHECK_EQ(empty.find('a'), std::string::npos);

    // pos >= size() on non-empty needle
    CHECK_EQ(s.find("b", 5uz), std::string::npos);
    CHECK_EQ(s.find('b', 5uz), std::string::npos);
}

TEST(string_find, embedded_null_and_overloads) {
    // String with internal null bytes: "a\0b\0c" (len 5)
    std::string const s("a\0b\0c", 5);

    CHECK_EQ(s.find('\0'), 1uz);
    CHECK_EQ(s.find('\0', 2uz), 3uz);

    // find(const charT* s, size_type pos, size_type n)
    CHECK_EQ(s.find("b\0c", 0uz, 3uz), 2uz);

    // string_view overload
    std::string_view sv("b\0c", 3);
    CHECK_EQ(s.find(sv), 2uz);

    // Aliasing: searching a subslice of own buffer
    CHECK_EQ(s.find(s.data() + 2, 0uz, 3uz), 2uz);
}

// =============================================================================
// 2. std::string::rfind
// =============================================================================

TEST(string_rfind, basic_reverse_matching) {
    std::string const s = "bananas";

    CHECK_EQ(s.rfind("an"), 3uz);
    CHECK_EQ(s.rfind("an", 2uz), 1uz);  // search constrained to pos <= 2
    CHECK_EQ(s.rfind("ba"), 0uz);
    CHECK_EQ(s.rfind("xyz"), std::string::npos);

    CHECK_EQ(s.rfind('a'), 5uz);
    CHECK_EQ(s.rfind('a', 4uz), 3uz);
    CHECK_EQ(s.rfind('a', 0uz), std::string::npos);
    CHECK_EQ(s.rfind('b', 0uz), 0uz);
}

TEST(string_rfind, pos_clamping_and_empty_needle) {
    std::string const s = "test";

    // pos >= size() clamps to size()
    CHECK_EQ(s.rfind("st", 100uz), 2uz);
    CHECK_EQ(s.rfind("st", std::string::npos), 2uz);

    // [string.rfind] Empty needle returns min(pos, size())
    CHECK_EQ(s.rfind("", 100uz), 4uz);
    CHECK_EQ(s.rfind("", std::string::npos), 4uz);
    CHECK_EQ(s.rfind("", 2uz), 2uz);
    CHECK_EQ(s.rfind("", 0uz), 0uz);

    // Empty string
    std::string const empty;
    CHECK_EQ(empty.rfind("", 0uz), 0uz);
    CHECK_EQ(empty.rfind("", 5uz), 0uz);
    CHECK_EQ(empty.rfind("a"), std::string::npos);

    // Match starts at 0 <= pos (2uz), so it succeeds and returns 0uz
    CHECK_EQ(s.rfind("test", 2uz), 0uz);

    // Needle starts after pos -> yields npos ("st" starts at 2, pos is 1)
    CHECK_EQ(s.rfind("st", 1uz), std::string::npos);
}

TEST(string_rfind, embedded_null_and_aliasing) {
    // Indices:
    // [0..3]:  "null"
    // [4]:     '\0'
    // [5..8]:  "byte"
    // [9]:     '\0'
    // [10..13]:"null"
    std::string const s("null\0byte\0null", 14);

    CHECK_EQ(s.rfind("null"), 10uz);      // Starts at index 10
    CHECK_EQ(s.rfind("null", 9uz), 0uz);   // pos < 10, finds first match at 0
    CHECK_EQ(s.rfind('\0'), 9uz);          // Last null is at index 9
    CHECK_EQ(s.rfind('\0', 8uz), 4uz);     // Null before pos 8 is at index 4

    // Self-aliased rfind: pointing to second "null" at index 10
    CHECK_EQ(s.rfind(s.data() + 10, std::string::npos, 4uz), 10uz);
}

// =============================================================================
// 3. std::string::find_first_of and std::string::find_last_of
// =============================================================================

TEST(string_first_last_of, matching_character_sets) {
    std::string const s = "hello world, 123!";

    // find_first_of
    CHECK_EQ(s.find_first_of("od"), 4uz);           // 'o' at index 4
    CHECK_EQ(s.find_first_of("od", 5uz), 7uz);      // 'o' at index 7
    CHECK_EQ(s.find_first_of("0123456789"), 13uz);  // '1' at index 13
    CHECK_EQ(s.find_first_of('w'), 6uz);
    CHECK_EQ(s.find_first_of("xyz"), std::string::npos);

    // find_last_of
    CHECK_EQ(s.find_last_of("od"), 10uz);          // 'd' at index 10
    CHECK_EQ(s.find_last_of("od", 9uz), 7uz);      // 'o' at index 7
    CHECK_EQ(s.find_last_of("0123456789"), 15uz);  // '3' at index 15
    CHECK_EQ(s.find_last_of('l'), 9uz);
    CHECK_EQ(s.find_last_of("xyz"), std::string::npos);
}

TEST(string_first_last_of, empty_set_and_boundaries) {
    std::string const s = "abcdef";

    // Standard rule: searching for any char in an empty set always yields npos
    CHECK_EQ(s.find_first_of(""), std::string::npos);
    CHECK_EQ(s.find_first_of("", 2uz), std::string::npos);
    CHECK_EQ(s.find_last_of(""), std::string::npos);
    CHECK_EQ(s.find_last_of("", 2uz), std::string::npos);

    // pos out-of-range boundaries
    CHECK_EQ(s.find_first_of("abc", 50uz), std::string::npos);
    CHECK_EQ(s.find_last_of("abc", 0uz), 0uz);  // finds 'a' at 0
    CHECK_EQ(s.find_last_of("bc", 0uz), std::string::npos);

    // Empty string
    std::string const empty;
    CHECK_EQ(empty.find_first_of("abc"), std::string::npos);
    CHECK_EQ(empty.find_last_of("abc"), std::string::npos);
}

// =============================================================================
// 4. std::string::find_first_not_of and std::string::find_last_not_of
// =============================================================================

TEST(string_first_last_not_of, inverted_set_matching) {
    std::string const s = "   \t\n  target string  \t ";

    // Trimming whitespace indices
    std::string const ws    = " \t\n\r";
    std::size_t const start = s.find_first_not_of(ws);
    std::size_t const end   = s.find_last_not_of(ws);

    CHECK_EQ(start, 7uz);  // 't' in "target"
    CHECK_EQ(end, 19uz);   // 'g' in "string"
    CHECK_EQ(s.substr(start, end - start + 1uz), "target string");

    // Single character overload
    std::string const padded = "---text---";
    CHECK_EQ(padded.find_first_not_of('-'), 3uz);
    CHECK_EQ(padded.find_last_not_of('-'), 6uz);
}

TEST(string_first_last_not_of, edge_cases_and_empty_set) {
    std::string const s = "aaaa";

    // All characters match the set -> returns npos
    CHECK_EQ(s.find_first_not_of('a'), std::string::npos);
    CHECK_EQ(s.find_last_not_of('a'), std::string::npos);
    CHECK_EQ(s.find_first_not_of("a"), std::string::npos);
    CHECK_EQ(s.find_last_not_of("a"), std::string::npos);

    // CRITICAL STANDARD GOTCHA:
    // With an empty set "", EVERY character in s is not in the set!
    // find_first_not_of("", pos) must return pos (if pos < size())
    // find_last_not_of("", pos) must return min(pos, size() - 1)
    CHECK_EQ(s.find_first_not_of(""), 0uz);
    CHECK_EQ(s.find_first_not_of("", 2uz), 2uz);
    CHECK_EQ(s.find_first_not_of("", 4uz), std::string::npos);  // pos >= size()

    CHECK_EQ(s.find_last_not_of(""), 3uz);  // min(npos, 3) = 3
    CHECK_EQ(s.find_last_not_of("", 1uz), 1uz);

    // Empty string
    std::string const empty;
    CHECK_EQ(empty.find_first_not_of(""), std::string::npos);
    CHECK_EQ(empty.find_first_not_of("abc"), std::string::npos);
    CHECK_EQ(empty.find_last_not_of(""), std::string::npos);
    CHECK_EQ(empty.find_last_not_of("abc"), std::string::npos);
}

// =============================================================================
// 5. std::string::contains (C++23)
// =============================================================================

TEST(string_contains, all_overloads) {
    std::string const s = "freestanding c++26 stdlib";

    // 1. charT
    CHECK_TRUE(s.contains('f'));
    CHECK_TRUE(s.contains('+'));
    CHECK_TRUE(s.contains('b'));
    CHECK_FALSE(s.contains('z'));
    CHECK_FALSE(s.contains('\0'));

    // 2. const charT*
    CHECK_TRUE(s.contains("c++26"));
    CHECK_TRUE(s.contains("freestanding"));
    CHECK_TRUE(s.contains("stdlib"));
    CHECK_TRUE(s.contains(""));  // Every string contains empty string
    CHECK_FALSE(s.contains("llvm"));

    // 3. basic_string_view
    std::string_view sv1 = "c++26";
    std::string_view sv2 = "missing";
    CHECK_TRUE(s.contains(sv1));
    CHECK_FALSE(s.contains(sv2));

    // Empty string contains tests
    std::string const empty;
    CHECK_TRUE(empty.contains(""));
    CHECK_FALSE(empty.contains('a'));
    CHECK_FALSE(empty.contains("a"));
    CHECK_FALSE(empty.contains(std::string_view("a")));
}

TEST(string_contains, embedded_null_and_heap) {
    // Large heap string (beyond SSO)
    std::string const large(1024uz, 'x');
    std::string needle = "xxxx";
    CHECK_TRUE(large.contains(needle));
    CHECK_FALSE(large.contains("y"));

    // Embedded nulls
    std::string const with_null("prefix\0suffix", 13uz);
    CHECK_TRUE(with_null.contains('\0'));
    CHECK_TRUE(with_null.contains(std::string_view("\0suffix", 7uz)));
    CHECK_FALSE(with_null.contains(std::string_view("\0wrong", 6uz)));
}

TEST_MAIN()
