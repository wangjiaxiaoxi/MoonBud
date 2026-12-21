#pragma once
/* Fixed redacted phases; signed SDK error numbers are useful without a URL,
 * address, account data, payload or activation code. */
typedef enum {
    XZ_CFG_ENTER=1,XZ_CFG_IDENTITY=2,XZ_CFG_RESPONSE_MEM=3,XZ_CFG_HTTP_INIT=4,
    XZ_CFG_HTTP_CALL=5,XZ_CFG_HTTP_RESULT=6,XZ_CFG_PARSE=7,XZ_CFG_PROBE=8,
    XZ_CFG_DEADLINE=9,XZ_CFG_PROBE_RESULT=10
} xz_config_stage_t;
