/* SPDX-License-Identifier: MIT */
#include "video.h"
#include "rgb565.h"
#include "h264bsd_decoder.h"

struct VideoDecoder {
    storage_t storage;
    enum { FAILED, NEED_IDR, PLAYING } state;
};

static int start(VideoDecoder *decoder)
{
    decoder->state = h264bsdInit(&decoder->storage, 1) ? FAILED : NEED_IDR;
    return decoder->state == NEED_IDR;
}

VideoDecoder *video_open(void)
{
    VideoDecoder *decoder = malloc(sizeof(*decoder));
    if (decoder && !start(decoder)) {
        free(decoder);
        return NULL;
    }
    return decoder;
}

void video_close(VideoDecoder *decoder)
{
    if (decoder) {
        h264bsdShutdown(&decoder->storage);
        free(decoder);
    }
}

int video_reset(VideoDecoder *decoder)
{
    if (!decoder)
        return 0;
    h264bsdShutdown(&decoder->storage);
    return start(decoder);
}

/* nal_unit_type of the NAL unit at the next Annex B start code, or 0. */
static unsigned nal_type(const u8 *data, u32 size)
{
    u32 i = 0;
    while (i < size && !data[i])
        ++i;
    return i + 1 < size && data[i] == 1 ? data[i + 1] & 31 : 0;
}

enum VideoResult video_decode(VideoDecoder *decoder, u8 *data, u32 size, u16 *pixels)
{
    if (!decoder || decoder->state == FAILED)
        return VIDEO_ERROR;
    storage_t *storage = &decoder->storage;
    int need_idr = decoder->state == NEED_IDR;
    decoder->state = FAILED;
    if (!data || !pixels || size < 4 || data[0] || data[1] ||
        !(data[2] == 1 || (!data[2] && data[3] == 1)))
        return VIDEO_ERROR;
    int headers = 0, config = 0, slice = 0;
    while (size) {
        unsigned type = nal_type(data, size);
        if (type == 1 && need_idr && !slice) {
            /* Depends on a picture we never decoded: drop it unparsed. */
            decoder->state = NEED_IDR;
            return VIDEO_WAIT;
        }
        config |= type == 7 || type == 8;
        slice |= type == 1 || type == 5;
        u32 used = 0;
        u32 result = h264bsdDecode(storage, data, size, 0, &used);
        if (result == H264BSD_HDRS_RDY) {
            /* The decoder resubmits the first slice after activating the SPS. */
            u32 matrix = h264bsdMatrixCoefficients(storage);
            const vuiParameters_t *vui = storage->activeSps->vuiParameters;
            /* The Android 11 test encoder fills all three colour fields with zero. */
            if (!matrix && vui && !vui->colourPrimaries && !vui->transferCharacteristics)
                matrix = 2;  /* Use the same BT.601 fallback as unspecified colour. */
            if (headers || used || h264bsdProfile(storage) != 66 ||
                h264bsdPicWidth(storage) != VIDEO_WIDTH / 16 ||
                h264bsdPicHeight(storage) != VIDEO_HEIGHT / 16 ||
                storage->activeSps->frameCroppingFlag || h264bsdVideoRange(storage) ||
                (matrix != 2 && matrix != 5 && matrix != 6))
                return VIDEO_ERROR;
            headers = 1;
            continue;
        }
        if (!used || used > size)
            return VIDEO_ERROR;
        if (result == H264BSD_PIC_RDY && used == size) {
            u32 id, idr, errors;
            u8 *yuv = h264bsdNextOutputPicture(storage, &id, &idr, &errors);
            if (!yuv || errors || (need_idr && (!headers || !idr)))
                return VIDEO_ERROR;
            rgb565(yuv, pixels);
            decoder->state = PLAYING;
            return VIDEO_FRAME;
        }
        if (result != H264BSD_RDY)
            return VIDEO_ERROR;
        data += used;
        size -= used;
    }
    /* A slice that did not complete its picture is a truncated access unit. */
    if (!config || slice)
        return VIDEO_ERROR;
    decoder->state = need_idr ? NEED_IDR : PLAYING;
    return VIDEO_WAIT;
}
