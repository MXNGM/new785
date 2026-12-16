#pragma once

// TE_ASSERT checks invariants. Active in Debug and in builds with TE_FORCE_ASSERTS
// (the profile preset); compiled out in Release (the condition is NOT evaluated).
// TE_VERIFY always evaluates its condition, but only checks it when asserts are on.

namespace te::detail {
[[noreturn]] void assertFailed(const char* expression, const char* message, const char* file, int line);
} // namespace te::detail

#if defined(TE_ENABLE_ASSERTS)

#define TE_ASSERT(cond)                                                                            \
    do {                                                                                           \
        if (!(cond)) [[unlikely]]                                                                  \
            ::te::detail::assertFailed(#cond, nullptr, __FILE__, __LINE__);                        \
    } while (0)

#define TE_ASSERT_MSG(cond, msg)                                                                   \
    do {                                                                                           \
        if (!(cond)) [[unlikely]]                                                                  \
            ::te::detail::assertFailed(#cond, (msg), __FILE__, __LINE__);                          \
    } while (0)

#define TE_VERIFY(cond) TE_ASSERT(cond)

#else

#define TE_ASSERT(cond) ((void)0)
#define TE_ASSERT_MSG(cond, msg) ((void)0)
#define TE_VERIFY(cond) ((void)(cond))

#endif

#define TE_UNREACHABLE() ::te::detail::assertFailed("unreachable", nullptr, __FILE__, __LINE__)
