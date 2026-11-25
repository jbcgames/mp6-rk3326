#ifndef FRAMEWORK_ASSERTION_H
#define FRAMEWORK_ASSERTION_H

#ifdef __cplusplus
extern "C" {
#endif
void __msl_assertion_failed(const char *expression, const char *file, int line);
#ifdef __cplusplus
}
#endif

#endif
