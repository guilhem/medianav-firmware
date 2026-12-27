/* SPDX-License-Identifier: MIT */
/* Lab extensions for the pinned receiver. Replace when upstream exposes these operations. */
#include "receiver.c"

uint32_t lab_bound_keys(const rtaa_receiver *r)
{
    return r->bound_keys;
}

int lab_video_focus(rtaa_receiver *r, bool projected)
{
    if (!ready(r, RTAA_VIDEO) || !r->channels[RTAA_VIDEO].setup)
        return RTAA_ESTATE;
    int rc = projected ? RTAA_OK : rtaa_receiver_release_input(r, now(r) * 1000);
    if (!rc)
        rc = send_video_focus(r, projected ? 1 : 2, true);
    return rc ? fail(r, rc) : RTAA_OK;
}
