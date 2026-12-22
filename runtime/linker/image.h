/* Mach-O side of the mini linker. */
#ifndef HENGE_LINKER_IMAGE_H
#define HENGE_LINKER_IMAGE_H

#include "../internal.h"

struct mach_header;
const struct mach_header *hr_find_header(const char *path, char *resolved_out);
int hr_image_layout(const struct mach_header *mh, uint64_t *shift,
                    const struct henge_island_hdr **island, uint64_t *island_size);
int hr_setup_island(const struct mach_header *mh, const struct henge_island_hdr *is, uint64_t size,
                    const char *path, char *err, size_t errlen);

/* linker.c: links an image dyld has already mapped (caller holds hr_lock). */
henge_image *hr_link_locked(const char *path, char *err, size_t errlen);

#endif
