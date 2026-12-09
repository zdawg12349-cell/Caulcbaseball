// RETRO DIAMOND 9 - minimal host test framework
#ifndef RD9_TEST_FRAMEWORK_H
#define RD9_TEST_FRAMEWORK_H

#include <math.h>
#include <stdio.h>

struct TestCase {
    const char *name;
    void (*fn)(void);
    TestCase *next;
};

void test_register(TestCase *t);
void test_fail(const char *file, int line, const char *expr, const char *detail);
extern int g_testChecks;

struct TestRegistrar {
    TestRegistrar(TestCase *t) { test_register(t); }
};

#define TEST(name)                                                     \
    static void name(void);                                            \
    static TestCase name##_case = {#name, name, 0};                    \
    static TestRegistrar name##_reg(&name##_case);                     \
    static void name(void)

#define CHECK(expr)                                                    \
    do {                                                               \
        g_testChecks++;                                                \
        if (!(expr)) test_fail(__FILE__, __LINE__, #expr, 0);          \
    } while (0)

#define CHECK_EQ(a, b)                                                 \
    do {                                                               \
        g_testChecks++;                                                \
        long long va_ = (long long)(a), vb_ = (long long)(b);          \
        if (va_ != vb_) {                                              \
            char d_[96];                                               \
            snprintf(d_, sizeof(d_), "%lld != %lld", va_, vb_);        \
            test_fail(__FILE__, __LINE__, #a " == " #b, d_);           \
        }                                                              \
    } while (0)

#define CHECK_NEAR(a, b, tol)                                          \
    do {                                                               \
        g_testChecks++;                                                \
        double va_ = (double)(a), vb_ = (double)(b);                   \
        if (fabs(va_ - vb_) > (tol)) {                                 \
            char d_[96];                                               \
            snprintf(d_, sizeof(d_), "%.4f vs %.4f (tol %.4f)", va_, vb_, (double)(tol)); \
            test_fail(__FILE__, __LINE__, #a " ~ " #b, d_);            \
        }                                                              \
    } while (0)

#define CHECK_RANGE(v, lo, hi)                                         \
    do {                                                               \
        g_testChecks++;                                                \
        double vv_ = (double)(v);                                      \
        if (vv_ < (double)(lo) || vv_ > (double)(hi)) {                \
            char d_[96];                                               \
            snprintf(d_, sizeof(d_), "%.4f not in [%.4f, %.4f]", vv_, (double)(lo), (double)(hi)); \
            test_fail(__FILE__, __LINE__, #v, d_);                     \
        }                                                              \
    } while (0)

// Shared helpers (test_main.cpp)
void test_engine_init(void);   // math tables, stadium, player models, input

#endif
