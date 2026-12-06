#ifndef VT_RULE_STORE_H
#define VT_RULE_STORE_H
#include <stdint.h>
/* 1 valid, 0 absent, -1 invalid/unreadable. No caller-chosen output path. */
int vou_rule_builtin_status(const char *root);
int vou_rule_custom_status(const char *root,const char *title);
int vou_rule_install_builtin(const char *root,const char *bundled);
int vou_rule_import_custom(const char *root,const char *title,uint64_t nonce);
int vou_rule_disable_custom(const char *root,const char *title,uint64_t nonce);
#endif
