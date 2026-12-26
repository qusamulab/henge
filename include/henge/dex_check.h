/* Static check of an APK's Java code against henge-vm's class library (vm/dex/dex_check.c). */
#ifndef HENGE_DEX_CHECK_H
#define HENGE_DEX_CHECK_H

#include "henge/apk.h"

#include <stddef.h>

/* What the APK's DEX files refer to that neither they nor henge define, one reference per line, sorted:
 *   class Landroid/foo/Bar;
 *   field Landroid/foo/Bar;->nameI
 *   method Landroid/foo/Bar;->name(I)V
 * Nothing is executed; reflection is not seen, and a reference may be in code the app never reaches.
 * Returns malloc'd text ("" if nothing is missing), or NULL with a message in err. */
char *henge_dex_check(const henge_apk *apk, char *err, size_t errlen);
/* The same for DEX files in memory. */
char *henge_dex_check_mem(const unsigned char *const *data, const size_t *sizes, size_t count, char *err, size_t errlen);

#endif
