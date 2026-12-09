// RETRO DIAMOND 9 - test runner
#include "test_framework.h"
#include "engine/renderer.h"
#include "entities/player.h"
#include "entities/stadium.h"
#include "platform/input.h"
#include <string.h>

static TestCase *s_head = 0, *s_tail = 0;
static int s_failures = 0;
static const char *s_current = "";
int g_testChecks = 0;

void test_register(TestCase *t) {
    if (s_tail) s_tail->next = t;
    else s_head = t;
    s_tail = t;
}

void test_fail(const char *file, int line, const char *expr, const char *detail) {
    s_failures++;
    printf("    FAIL %s:%d [%s] %s%s%s\n", file, line, s_current, expr, detail ? " -> " : "", detail ? detail : "");
}

void test_engine_init(void) {
    static bool done = false;
    if (done) return;
    done = true;
    r_init();
    stadium_build();
    player_model_init();
    input_init();
}

int main(int argc, char **argv) {
    const char *filter = argc > 1 ? argv[1] : 0;
    int run = 0, failedTests = 0;
    for (TestCase *t = s_head; t; t = t->next) {
        if (filter && !strstr(t->name, filter)) continue;
        s_current = t->name;
        int before = s_failures;
        printf("  %-52s ", t->name);
        fflush(stdout);
        t->fn();
        run++;
        if (s_failures != before) {
            failedTests++;
            printf("  ^ FAILED\n");
        } else {
            printf("ok\n");
        }
    }
    printf("\n%d tests, %d checks, %d failed tests, %d failed checks\n", run, g_testChecks, failedTests, s_failures);
    return s_failures ? 1 : 0;
}
