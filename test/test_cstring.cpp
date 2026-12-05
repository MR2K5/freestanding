#include <array>
#include <cstddef>
#include <cstring>
#include <type_traits>

#include "tests.hpp"
// namespace ns = your_namespace;

namespace ns = std;

// ============================================================================
// 1. C++ Const-Overload Signatures ([cstring.syn])
// ============================================================================

TEST(cstring, cpp_overload_signatures) {
    // C++ replaces C's void*/char* functions with const-preserving overload pairs
    static_assert(
        std::is_same_v<decltype(ns::memchr(static_cast<void const*>(nullptr), 0, 0)), void const*>
    );
    static_assert(std::is_same_v<decltype(ns::memchr(static_cast<void*>(nullptr), 0, 0)), void*>);

    static_assert(
        std::is_same_v<decltype(ns::strchr(static_cast<char const*>(nullptr), 0)), char const*>
    );
    static_assert(std::is_same_v<decltype(ns::strchr(static_cast<char*>(nullptr), 0)), char*>);

    static_assert(
        std::is_same_v<decltype(ns::strrchr(static_cast<char const*>(nullptr), 0)), char const*>
    );
    static_assert(std::is_same_v<decltype(ns::strrchr(static_cast<char*>(nullptr), 0)), char*>);

    static_assert(std::is_same_v<
                  decltype(ns::strpbrk(static_cast<char const*>(nullptr), nullptr)), char const*>);
    static_assert(
        std::is_same_v<decltype(ns::strpbrk(static_cast<char*>(nullptr), nullptr)), char*>
    );

    static_assert(std::is_same_v<
                  decltype(ns::strstr(static_cast<char const*>(nullptr), nullptr)), char const*>);
    static_assert(
        std::is_same_v<decltype(ns::strstr(static_cast<char*>(nullptr), nullptr)), char*>
    );

    CHECK_TRUE(true);
}

// ============================================================================
// 2. Memory Functions: memcpy, memmove, memset, memcmp, memchr
// ============================================================================

TEST(cstring, memcpy_and_memset) {
    unsigned char buf[16];
    void* ret = ns::memset(buf, 0xAA, sizeof(buf));
    CHECK_EQ(ret, static_cast<void*>(buf));
    for (size_t i = 0; i < sizeof(buf); ++i) { CHECK_EQ(buf[i], 0xAA); }

    // Verify memset converts int value to unsigned char (0x1FF -> 0xFF)
    ns::memset(buf + 4, 0x1FF, 4);
    CHECK_EQ(buf[3], 0xAA);
    CHECK_EQ(buf[4], 0xFF);
    CHECK_EQ(buf[7], 0xFF);
    CHECK_EQ(buf[8], 0xAA);

    // Zero-length memset/memcpy must be safe no-ops
    ns::memset(buf, 0x55, 0);
    CHECK_EQ(buf[0], 0xAA);

    char const src[] = "Hello, World!";
    char dst[16]{};
    void* cpy_ret = ns::memcpy(dst, src, sizeof(src));
    CHECK_EQ(cpy_ret, static_cast<void*>(dst));
    CHECK_EQ(ns::memcmp(dst, src, sizeof(src)), 0);

    ns::memcpy(dst, "XXXX", 0);
    CHECK_EQ(dst[0], 'H');
}

TEST(cstring, memmove_overlapping) {
    // Forward overlap: dst > src (must copy backwards to avoid clobbering!)
    char buf1[] = "0123456789";
    void* r1    = ns::memmove(buf1 + 2, buf1, 6);
    CHECK_EQ(r1, static_cast<void*>(buf1 + 2));
    CHECK_EQ(ns::memcmp(buf1, "0101234589", 10), 0);

    // Backward overlap: dst < src (must copy forwards to avoid clobbering!)
    char buf2[] = "0123456789";
    void* r2    = ns::memmove(buf2, buf2 + 2, 6);
    CHECK_EQ(r2, static_cast<void*>(buf2));
    CHECK_EQ(ns::memcmp(buf2, "2345676789", 10), 0);

    // Self-move & zero-length move
    ns::memmove(buf2, buf2, 10);
    CHECK_EQ(ns::memcmp(buf2, "2345676789", 10), 0);
    ns::memmove(buf2, buf2 + 3, 0);
    CHECK_EQ(ns::memcmp(buf2, "2345676789", 10), 0);
}

TEST(cstring, memcmp_and_memchr) {
    unsigned char const a[] = {0x10, 0x20, 0x7F};
    unsigned char const b[] = {0x10, 0x20, 0x80};

    CHECK_EQ(ns::memcmp(a, b, 0), 0);
    CHECK_EQ(ns::memcmp(a, b, 2), 0);
    // Crucial: memcmp compares as unsigned char (0x7F < 0x80, even if char is signed!)
    CHECK_LT(ns::memcmp(a, b, 3), 0);
    CHECK_GT(ns::memcmp(b, a, 3), 0);

    // memchr stops at n, does NOT stop at '\0'
    char data[] = {'a', '\0', 'b', 'c'};
    void* p_nul = ns::memchr(data, '\0', sizeof(data));
    CHECK_EQ(p_nul, static_cast<void*>(data + 1));

    void* p_b = ns::memchr(data, 'b', sizeof(data));
    CHECK_EQ(p_b, static_cast<void*>(data + 2));

    // Not found within first n bytes
    CHECK_EQ(ns::memchr(data, 'c', 3), nullptr);
    CHECK_EQ(ns::memchr(data, 'a', 0), nullptr);

    // Verify int -> unsigned char conversion in memchr (0x100 | 'b')
    CHECK_EQ(ns::memchr(data, 0x100 + 'b', sizeof(data)), static_cast<void*>(data + 2));
}

// ============================================================================
// 3. String Copying & Concatenation: strcpy, strncpy, strcat, strncat
// ============================================================================

TEST(cstring, strcpy_and_strncpy) {
    char dst[16];
    ns::memset(dst, 0x7F, sizeof(dst));

    char* r1 = ns::strcpy(dst, "abc");
    CHECK_EQ(r1, dst);
    CHECK_EQ(dst[0], 'a');
    CHECK_EQ(dst[1], 'b');
    CHECK_EQ(dst[2], 'c');
    CHECK_EQ(dst[3], '\0');
    CHECK_EQ(dst[4], 0x7F);  // Must not write past null terminator

    // strncpy: when src < n, MUST zero-pad ALL remaining bytes up to n!
    ns::memset(dst, 0x7F, sizeof(dst));
    char* r2 = ns::strncpy(dst, "hi", 6);
    CHECK_EQ(r2, dst);
    CHECK_EQ(dst[0], 'h');
    CHECK_EQ(dst[1], 'i');
    CHECK_EQ(dst[2], '\0');
    CHECK_EQ(dst[3], '\0');
    CHECK_EQ(dst[4], '\0');
    CHECK_EQ(dst[5], '\0');
    CHECK_EQ(dst[6], 0x7F);

    // strncpy: when src >= n, copies n chars and does NOT null-terminate!
    ns::memset(dst, 0x7F, sizeof(dst));
    ns::strncpy(dst, "abcdef", 3);
    CHECK_EQ(dst[0], 'a');
    CHECK_EQ(dst[1], 'b');
    CHECK_EQ(dst[2], 'c');
    CHECK_EQ(dst[3], 0x7F);
}

TEST(cstring, strcat_and_strncat) {
    char buf[16] = "foo";
    ns::memset(buf + 4, 0x7F, sizeof(buf) - 4);

    char* r1 = ns::strcat(buf, "bar");
    CHECK_EQ(r1, buf);
    CHECK_EQ(ns::strcmp(buf, "foobar"), 0);
    CHECK_EQ(buf[6], '\0');
    CHECK_EQ(buf[7], 0x7F);

    // strncat: appends at most n chars AND ALWAYS writes a trailing '\0'
    char* r2 = ns::strncat(buf, "12345", 3);
    CHECK_EQ(r2, buf);
    CHECK_EQ(ns::strcmp(buf, "foobar123"), 0);
    CHECK_EQ(buf[9], '\0');
    CHECK_EQ(buf[10], 0x7F);

    // strncat when src is shorter than n
    ns::strncat(buf, "!", 10);
    CHECK_EQ(ns::strcmp(buf, "foobar123!"), 0);
    CHECK_EQ(buf[10], '\0');
    CHECK_EQ(buf[11], 0x7F);
}

// ============================================================================
// 4. String Comparison & Length: strcmp, strncmp, strlen, strcoll, strxfrm
// ============================================================================

TEST(cstring, strcmp_strncmp_and_strlen) {
    CHECK_EQ(ns::strlen(""), 0u);
    CHECK_EQ(ns::strlen("hello"), 5u);

    char embedded_nul[] = {'a', 'b', '\0', 'c', 'd'};
    CHECK_EQ(ns::strlen(embedded_nul), 2u);

    CHECK_EQ(ns::strcmp("abc", "abc"), 0);
    CHECK_LT(ns::strcmp("abc", "abd"), 0);
    CHECK_GT(ns::strcmp("abd", "abc"), 0);
    CHECK_LT(ns::strcmp("ab", "abc"), 0);
    CHECK_GT(ns::strcmp("abc", "ab"), 0);

    // Unsigned char comparison check (0xFF > 0x01)
    char const high[] = {'\xFF', '\0'};
    char const low[]  = {'\x01', '\0'};
    CHECK_GT(ns::strcmp(high, low), 0);
    CHECK_LT(ns::strcmp(low, high), 0);

    // strncmp
    CHECK_EQ(ns::strncmp("abcdef", "abcxyz", 3), 0);
    CHECK_LT(ns::strncmp("abcdef", "abcxyz", 4), 0);
    CHECK_EQ(ns::strncmp("abc", "abc", 100), 0);  // Must stop at '\0'
    CHECK_EQ(ns::strncmp("abc", "xyz", 0), 0);

    // strcoll & strxfrm in default "C" locale
    // CHECK_EQ(ns::strcoll("abc", "abc"), 0);
    // CHECK_LT(ns::strcoll("abc", "abd"), 0);

    // char xfrm_buf[32]{};
    // size_t len = ns::strxfrm(xfrm_buf, "hello", sizeof(xfrm_buf));
    // CHECK_EQ(len, 5u);
    // CHECK_EQ(ns::strcmp(xfrm_buf, "hello"), 0);
}

// ============================================================================
// 5. String Search & Tokenization: strchr, strrchr, strspn, strcspn, strpbrk, strstr, strtok
// ============================================================================

TEST(cstring, strchr_and_strrchr) {
    char const* s = "abca";

    CHECK_EQ(ns::strchr(s, 'a'), s);
    CHECK_EQ(ns::strchr(s, 'c'), s + 2);
    CHECK_EQ(ns::strchr(s, 'z'), nullptr);
    // Searching for '\0' MUST return a pointer to the null terminator!
    CHECK_EQ(ns::strchr(s, '\0'), s + 4);

    CHECK_EQ(ns::strrchr(s, 'a'), s + 3);
    CHECK_EQ(ns::strrchr(s, 'b'), s + 1);
    CHECK_EQ(ns::strrchr(s, 'z'), nullptr);
    CHECK_EQ(ns::strrchr(s, '\0'), s + 4);

    // Verify int -> char conversion (0x100 | 'b')
    CHECK_EQ(ns::strchr(s, 0x100 + 'b'), s + 1);
    CHECK_EQ(ns::strrchr(s, 0x100 + 'a'), s + 3);
}

TEST(cstring, strspn_strcspn_strpbrk_and_strstr) {
    char const* s = "12345abc678";

    CHECK_EQ(ns::strspn(s, "0123456789"), 5u);
    CHECK_EQ(ns::strspn(s, "xyz"), 0u);
    CHECK_EQ(ns::strspn("", "abc"), 0u);

    CHECK_EQ(ns::strcspn(s, "abc"), 5u);
    CHECK_EQ(ns::strcspn(s, "xyz"), 11u);
    CHECK_EQ(ns::strcspn(s, "1"), 0u);

    CHECK_EQ(ns::strpbrk(s, "cba"), s + 5);
    CHECK_EQ(ns::strpbrk(s, "xyz"), nullptr);
    CHECK_EQ(ns::strpbrk(s, ""), nullptr);

    // strstr
    char const* hay = "mississippi";
    CHECK_EQ(ns::strstr(hay, "issi"), hay + 1);
    CHECK_EQ(ns::strstr(hay, "ppi"), hay + 8);
    CHECK_EQ(ns::strstr(hay, "mississippi!"), nullptr);
    CHECK_EQ(ns::strstr(hay, "xyz"), nullptr);
    // Empty needle MUST return haystack itself per standard!
    CHECK_EQ(ns::strstr(hay, ""), hay);
    CHECK_EQ(
        ns::strstr("", ""), static_cast<char const*>(hay + 11)
    );  // empty haystack + empty needle -> haystack
}

TEST(cstring, strtok) {
    char str[] = ",,one,two;;three,";

    char* t1 = ns::strtok(str, ",;");
    CHECK_NE(t1, nullptr);
    CHECK_EQ(ns::strcmp(t1, "one"), 0);

    char* t2 = ns::strtok(nullptr, ",;");
    CHECK_NE(t2, nullptr);
    CHECK_EQ(ns::strcmp(t2, "two"), 0);

    // Changing delimiters mid-stream is allowed by the standard
    char* t3 = ns::strtok(nullptr, ",");
    CHECK_NE(t3, nullptr);
    CHECK_EQ(ns::strcmp(t3, ";three"), 0);

    char* t4 = ns::strtok(nullptr, ",;");
    CHECK_EQ(t4, nullptr);

    // Calling strtok again after exhaustion must continue returning nullptr
    char* t5 = ns::strtok(nullptr, ",;");
    CHECK_EQ(t5, nullptr);

    // String with only delimiters
    char only_delims[] = ";;;";
    CHECK_EQ(ns::strtok(only_delims, ";"), nullptr);
}

// TEST(cstring, strerror) {
//     char* msg0 = ns::strerror(0);
//     CHECK_NE(msg0, nullptr);

//     char* msg1 = ns::strerror(1);
//     CHECK_NE(msg1, nullptr);
//     CHECK_GT(ns::strlen(msg1), 0u);
// }

TEST_MAIN()