/**
 * @file src/include/lp/resource.h
 * @brief embedded SexyOS executable metadata
 */
#ifndef LP_RESOURCE_H
#define LP_RESOURCE_H

#include "lp/types.h"

#define LP_RES_MAGIC "SXRS"
#define LP_RES_VERSION 1
#define LP_RES_UI 0x0001
#define LP_RES_META 3

typedef struct __attribute__((packed)) {
	char magic[4];
	UINT16 version;
	UINT16 flags;
	UINT16 width;
	UINT16 height;
	UINT16 format;
	char name[32];
	UINT16 preferred_w;
	UINT16 preferred_h;
	char icon[32];
} LPAppResource;

#define LP_APP_RESOURCE(label, iconname, pw, ph)                                                                       \
	__attribute__((section(".sexyres"), used)) static const LPAppResource lp_app_resource =                            \
		{{'S', 'X', 'R', 'S'}, LP_RES_VERSION, LP_RES_UI, 0, 0, LP_RES_META, label,                                    \
		 (UINT16)(pw),		   (UINT16)(ph),   iconname}

#endif
