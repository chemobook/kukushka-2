#ifndef KK_VERSION_H
#define KK_VERSION_H

#ifdef __cplusplus
extern "C" {
#endif

/* Firmware version, from firmware/version.txt (or PROJECT_VER). */
const char *kk_version(void);
/* Build date, UTC, YYYY-MM-DD. */
const char *kk_build_date(void);
/* `git describe` of the build, may be empty. */
const char *kk_git_desc(void);
/* Product generation: "2.0" (not the firmware version). */
const char *kk_generation(void);

#ifdef __cplusplus
}
#endif

#endif /* KK_VERSION_H */
