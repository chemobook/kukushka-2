#include "kk_version.h"

#ifndef KK_FW_VERSION
#define KK_FW_VERSION "0.0.0"
#endif
#ifndef KK_BUILD_DATE
#define KK_BUILD_DATE "unknown"
#endif
#ifndef KK_GIT_DESC
#define KK_GIT_DESC ""
#endif

const char *kk_version(void)
{
    return KK_FW_VERSION;
}

const char *kk_build_date(void)
{
    return KK_BUILD_DATE;
}

const char *kk_git_desc(void)
{
    return KK_GIT_DESC;
}

const char *kk_generation(void)
{
    return "2.0";
}
