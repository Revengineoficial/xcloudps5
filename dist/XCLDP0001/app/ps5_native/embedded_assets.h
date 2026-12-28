#ifndef XCLOUDPS5_EMBEDDED_ASSETS_H
#define XCLOUDPS5_EMBEDDED_ASSETS_H

#include <stddef.h>

typedef struct {
    const char *path;
    const char *mime;
    const char *etag;
    const unsigned char *data;
    size_t len;
    int cacheable;
} EmbeddedAsset;

extern const EmbeddedAsset g_embedded_assets[];
extern const size_t g_embedded_asset_count;

const EmbeddedAsset *find_embedded_asset(const char *path);

#endif
