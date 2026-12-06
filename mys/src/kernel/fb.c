/**
 * @file src/kernel/fb.c
 * @brief kernel framebuffer info (GOP on UEFI, VBE on BIOS)
 */
#include "lp/gfx.h"
#include "kplatform.h"

LP_API int lp_framebuffer_info(LPFramebuffer *out)
{
    return kplatform_fb_info(out);
}
