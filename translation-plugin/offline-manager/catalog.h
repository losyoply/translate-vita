/* GPL-3.0. Published index metadata and durable per-title selection.
 * Use only when the import worker is joined. Never activate a game plugin. */
#ifndef VOU_CATALOG_H
#define VOU_CATALOG_H
#include "offline_ui.h"
#include <stdint.h>
#define VOU_PACK_MAX 128u
typedef struct {char id[18],source[VOU_FILE_NAME];uint32_t rows;uint64_t bytes;} VouPack;
typedef struct {VouPack packs[VOU_PACK_MAX];unsigned count,invalid,truncated,selected;int error;} VouCatalog;
int vou_pack_id(const char *id);
int vou_catalog_scan(VouCatalog *,const char *root,const char *title);
int vou_catalog_select(VouCatalog *,const char *root,const char *title,unsigned index);
int vou_policy_get(const char *root,const char *title,unsigned *mode,unsigned *fuzzy);
int vou_policy_set(const char *root,const char *title,unsigned mode,unsigned fuzzy);
#endif
