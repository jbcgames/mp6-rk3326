#ifndef REL_FRAMEWORK_MSL_ASSERTION_H
#define REL_FRAMEWORK_MSL_ASSERTION_H

#ifdef __cplusplus
extern "C" {
#endif
void __msl_assertion_failed(const char *expression, const char *file, int line);
#ifdef __cplusplus
}
#endif

#endif
