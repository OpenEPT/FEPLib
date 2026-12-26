/* SPDX-License-Identifier: Apache-2.0 */
/**
 * @file    test_legacy.c
 * @brief   Tests of the 1.x OpenEPT_ED_* compatibility API against a recording 1.x platform.
 */

#include <stdio.h>
#include <string.h>
#include "openept_ed.h"

static int  g_checks;
static int  g_failures;
static char g_log[512];
static size_t g_log_len;
static const char *g_rx;
static int  g_platform_init_result;

#define CHECK(cond)                                                                 \
    do {                                                                            \
        g_checks++;                                                                 \
        if (!(cond)) {                                                              \
            g_failures++;                                                           \
            printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                \
        }                                                                           \
    } while (0)

static void log_append(const char *s)
{
    size_t n = strlen(s);
    if (g_log_len + n < sizeof(g_log))
    {
        memcpy(&g_log[g_log_len], s, n + 1u);
        g_log_len += n;
    }
}

static void log_reset(void)
{
    g_log_len = 0u;
    g_log[0]  = '\0';
}

/* ---- 1.x platform implemented by the "application" ---- */

int OpenEPT_ED_Platform_Init(void)            { return g_platform_init_result; }
int OpenEPT_ED_Platform_SyncUp(void)          { log_append("<H>"); return 0; }
int OpenEPT_ED_Platform_SyncDown(void)        { log_append("<L>"); return 0; }

int OpenEPT_ED_Platform_Send(char character)
{
    char s[2] = { character, '\0' };
    log_append(s);
    return 0;
}

int OpenEPT_ED_Platform_Read(char *character)
{
    if (*g_rx == '\0')
    {
        return 1; /* timeout */
    }
    *character = *g_rx++;
    return 0;
}

int main(void)
{
    printf("FEPLib legacy API tests\n");

    g_platform_init_result = 1; /* 1.x ESP platform returned 1 from Init */
    CHECK(OpenEPT_ED_Init() == OPEN_EPT_STATUS_ERROR);

    g_platform_init_result = 0;
    log_reset();
    CHECK(OpenEPT_ED_Init() == OPEN_EPT_STATUS_OK);
    CHECK(strcmp(g_log, "<L>") == 0);

    log_reset();
    g_rx = "OK\r";
    CHECK(OpenEPT_ED_Start() == OPEN_EPT_STATUS_OK);
    CHECK(OpenEPT_ED_SetEPFast((uint8_t *)"abc", 3u) == OPEN_EPT_STATUS_OK);
    CHECK(OpenEPT_ED_Record() == OPEN_EPT_STATUS_OK);
    CHECK(OpenEPT_ED_SendEPName((uint8_t *)"late", 4u) == OPEN_EPT_STATUS_OK);
    CHECK(OpenEPT_ED_SendInfo("hi") == OPEN_EPT_STATUS_OK);
    g_rx = "OK\r";
    CHECK(OpenEPT_ED_Stop() == OPEN_EPT_STATUS_OK);
    CHECK(strcmp(g_log, "0:START\r<H>1:abc\r<L>1:late\r2:hi\r0:STOP\r") == 0);
    if (strcmp(g_log, "0:START\r<H>1:abc\r<L>1:late\r2:hi\r0:STOP\r") != 0)
    {
        printf("    actual log: \"%s\"\n", g_log);
    }

    CHECK(OpenEPT_ED_SetEPFast((uint8_t *)"", 0u) == OPEN_EPT_STATUS_ERROR);
    CHECK(OpenEPT_ED_Instance() != NULL);

    printf("%d checks, %d failures\n", g_checks, g_failures);
    return (g_failures == 0) ? 0 : 1;
}
